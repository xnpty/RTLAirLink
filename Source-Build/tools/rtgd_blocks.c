// SPDX-License-Identifier: AGPL-3.0-only
/*
 * Best-effort residency for compressed file blocks observed by RTLAirBridge.
 * A single 4K page fault can require verification of an entire 16K block.
 * Work only on complete blocks. Never request a known missing page, write to
 * a file, or map one executable. A concurrent reclaim can still win the race
 * after mincore. A successful refresh is not a lock.
 */
#include "rtgd_blocks.h"
#include "../../Bridge-Source/src/OwlyFileBlocks.h"
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <unistd.h>

enum { PAGES = OWLY_FILE_BLOCK_BYTES / OWLY_VM_PAGE_BYTES };
_Static_assert(sizeof(struct owly_file_blocks) == 68 && PAGES == 4, "block journal V1");

enum source { NONE, LEGACY, JOURNAL };
struct plan {
    enum source source;
    struct owly_file_blocks blocks;
    unsigned missing, unexpected;
    bool known_layout;
};

struct block {
    const char *addr;
    int lock_error;
    unsigned resident_mask;
    unsigned retry_ticks, retries;
    bool locked;
};

struct report {
    unsigned total, resident, locked, warm, partial, absent, failed;
    unsigned denied, pending_retry;
    int lock_error;
    uint32_t first_gap, gap_pages;
};

struct monitor {
    struct plan plan;
    struct block maps[OWLY_MAX_FILE_BLOCKS];
    struct report last;
    uint64_t next_ms;
    bool reported;
};
static struct monitor monitor;

static bool valid_entries(const struct owly_file_blocks *blocks) {
    if (blocks->overflow > 1) return false;
    for (unsigned i = 0; i < OWLY_MAX_FILE_BLOCKS; ++i) {
        uint32_t entry = blocks->entries[i];
        if (!entry) continue;
        uint32_t id = owly_block_file(entry);
        if (id != OWLY_FILE_BLUETOOTHD && id != OWLY_FILE_WIFIP2PD) return false;
        for (unsigned j = 0; j < i; ++j)
            if (blocks->entries[j] == entry) return false;
    }
    return true;
}

static bool number_is(CFDictionaryRef props, CFStringRef key, int64_t expected) {
    CFTypeRef value = CFDictionaryGetValue(props, key);
    int64_t n;
    return value && CFGetTypeID(value) == CFNumberGetTypeID() &&
           CFNumberGetValue(value, kCFNumberSInt64Type, &n) && n == expected;
}

/* Use the observed 25G241 list to audit coverage, never to fill holes in
 * a live journal. New layouts must supply their own offsets. */
static struct owly_file_blocks layout_25g241(bool bt, bool dns) {
    struct owly_file_blocks expected = {0};
    if (bt) {
        static const uint32_t offsets[] = {
            0x1fc000, 0x228000, 0x238000, 0x33c000, 0x410000, 0x514000, 0xa78000, 0xaa4000
        };
        for (unsigned i = 0; i < sizeof(offsets)/sizeof(offsets[0]); ++i)
            owly_note_block(&expected, OWLY_FILE_BLUETOOTHD, offsets[i]);
    }
    if (dns) owly_note_block(&expected, OWLY_FILE_WIFIP2PD, 0x34000);
    return expected;
}

static unsigned count_missing(const struct owly_file_blocks *expected,
                              const struct owly_file_blocks *observed) {
    unsigned missing = 0;
    for (unsigned i = 0; i < OWLY_MAX_FILE_BLOCKS; ++i) {
        if (!expected->entries[i]) continue;
        unsigned j = 0;
        while (j < OWLY_MAX_FILE_BLOCKS && observed->entries[j] != expected->entries[i]) ++j;
        if (j == OWLY_MAX_FILE_BLOCKS) ++missing;
    }
    return missing;
}

static struct plan decode_plan(CFDictionaryRef props, const char *os_build) {
    struct plan plan = {0};
    if (!props || CFDictionaryGetValue(props, CFSTR("OwlyEB1BT5RouteInstalled")) != kCFBooleanTrue)
        return plan;
    bool bt = CFDictionaryGetValue(props, CFSTR("OwlyEB1BT5Enabled")) == kCFBooleanTrue;
    bool dns = CFDictionaryGetValue(props, CFSTR("OwlyEB1P2PDNSEnabled")) == kCFBooleanTrue;
    if (!bt && !dns) return plan;
    if (CFDictionaryGetValue(props, CFSTR("OwlyEB1UserCowPatchedPages")) != NULL)
        return plan;
    CFTypeRef version = CFDictionaryGetValue(props, CFSTR("OwlyEB1Version"));
    bool known = version && CFEqual(version, CFSTR("1.1.0")) && !strcmp(os_build, "25G241");
    CFTypeRef data = CFDictionaryGetValue(props, CFSTR(OWLY_FILE_BLOCKS_KEY));
    if (data) {
        if (CFGetTypeID(data) != CFDataGetTypeID() ||
            CFDataGetLength(data) != (CFIndex)sizeof(plan.blocks))
            return plan;
        struct owly_file_blocks blocks;
        memcpy(&blocks, CFDataGetBytePtr(data), sizeof(blocks));
        if (!valid_entries(&blocks)) return plan;
        plan.source = JOURNAL;
        plan.blocks.overflow = blocks.overflow;
        for (unsigned i = 0; i < OWLY_MAX_FILE_BLOCKS; ++i) {
            uint32_t entry = blocks.entries[i], id = owly_block_file(entry);
            if ((bt && id == OWLY_FILE_BLUETOOTHD) || (dns && id == OWLY_FILE_WIFIP2PD))
                plan.blocks.entries[i] = entry;
        }
        plan.known_layout = known;
        if (known) {
            struct owly_file_blocks expected = layout_25g241(bt, dns);
            plan.missing = count_missing(&expected, &plan.blocks);
            plan.unexpected = count_missing(&plan.blocks, &expected);
        }
        return plan;
    }

    /* Upgrade before the next boot. Only this stock bridge/build combination
     * has verified file offsets. Never use this table for another layout. */
    if (!known) return plan;
    plan.known_layout = true;
    struct owly_file_blocks expected = layout_25g241(bt, dns);
    plan.blocks = layout_25g241(bt && number_is(props, CFSTR("OwlyEB1BT5PatchMask"), 0x3fff),
                               dns && number_is(props, CFSTR("OwlyEB1P2PDNSPatchMask"), 1));
    plan.missing = count_missing(&expected, &plan.blocks);
    if (plan.blocks.entries[0]) plan.source = LEGACY;
    return plan;
}

static struct plan read_plan(void) {
    struct plan plan = {0};
    if (getpagesize() != OWLY_VM_PAGE_BYTES) return plan;
    io_service_t bridge = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("RTLAirBridge"));
    if (!bridge) return plan;
    CFMutableDictionaryRef props = NULL;
    if (IORegistryEntryCreateCFProperties(bridge, &props, kCFAllocatorDefault, 0) == KERN_SUCCESS && props) {
        static char build[64];
        size_t size = sizeof(build);
        if (!build[0] &&
            sysctlbyname("kern.osversion", build, &size, NULL, 0) != 0) build[0] = 0;
        plan = decode_plan(props, build);
        CFRelease(props);
    }
    IOObjectRelease(bridge);
    return plan;
}

static bool file_matches(const struct stat *st, uint32_t entry, enum source source) {
    uint32_t file = owly_block_file(entry);
    if (file != OWLY_FILE_BLUETOOTHD && file != OWLY_FILE_WIFIP2PD) return false;
    if (!S_ISREG(st->st_mode) || st->st_uid || (st->st_mode & (S_IWGRP | S_IWOTH)) ||
        !(st->st_flags & UF_COMPRESSED) ||
        (off_t)owly_block_start(entry) + OWLY_FILE_BLOCK_BYTES > st->st_size) return false;
    return source == JOURNAL ||
           (source == LEGACY && st->st_size == (file == OWLY_FILE_BLUETOOTHD ? 23555568 : 12954368));
}

static const char *map_block(uint32_t entry, enum source source) {
    const char *path;
    switch (owly_block_file(entry)) {
        case OWLY_FILE_BLUETOOTHD: path = "/usr/sbin/bluetoothd"; break;
        case OWLY_FILE_WIFIP2PD: path = "/usr/libexec/wifip2pd"; break;
        default: return NULL;
    }
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return NULL;
    struct stat st;
    void *ptr = MAP_FAILED;
    if (!fstat(fd, &st) && file_matches(&st, entry, source))
        ptr = mmap(NULL, OWLY_FILE_BLOCK_BYTES, PROT_READ, MAP_SHARED, fd, owly_block_start(entry));
    close(fd);
    return ptr == MAP_FAILED ? NULL : ptr;
}

/* Read only this process's own file view. If it becomes unreadable, use the
 * return code instead of taking a synchronous SIGBUS in the RTG loop. */
static bool reference_block(const char *addr) {
    char scratch[OWLY_FILE_BLOCK_BYTES];
    mach_vm_size_t copied = 0;
    return mach_vm_read_overwrite(mach_task_self(), (mach_vm_address_t)addr, sizeof(scratch),
                                  (mach_vm_address_t)scratch, &copied) == KERN_SUCCESS &&
           copied == sizeof(scratch);
}

struct block_io {
    int (*sample)(const void *, size_t, char *);
    int (*lock)(const void *, size_t);
    bool (*reference)(const char *);
};
/* Check only our own mapping. A wire count alone also describes a private
 * copy, which no longer retains the file's pages. */
static bool verified_file_wire(const void *addr, size_t len) {
    const mach_vm_address_t start = (mach_vm_address_t)addr;
    mach_vm_address_t region = start;
    mach_vm_size_t size = 0;
    natural_t depth = 1;
    vm_region_submap_info_data_64_t info = {0};
    mach_msg_type_number_t count = VM_REGION_SUBMAP_INFO_COUNT_64;
    kern_return_t rc = mach_vm_region_recurse(mach_task_self(), &region, &size, &depth,
                                              (vm_region_recurse_info_t)&info, &count);
    return rc == KERN_SUCCESS && region <= start && size >= len && start - region <= size - len &&
           !info.is_submap && info.protection == VM_PROT_READ && info.external_pager &&
           !info.shadow_depth && info.user_wired_count && !info.pages_dirtied;
}

static int lock_file_view(const void *addr, size_t len) {
    if (mlock(addr, len)) return -1;
    if (verified_file_wire(addr, len)) return 0;
    munlock(addr, len);
    errno = ENOTSUP;
    return -1;
}

static const struct block_io system_io = { mincore, lock_file_view, reference_block };

static int sample_block(const struct block_io *io, struct block *block, bool *referenced) {
    char vector[PAGES] = {0};
    block->resident_mask = 0;
    if (io->sample(block->addr, OWLY_FILE_BLOCK_BYTES, vector)) return -1;
    int resident = 0;
    *referenced = true;
    for (unsigned i = 0; i < PAGES; ++i) {
        unsigned bits = (unsigned char)vector[i];
        if (bits & (MINCORE_COPIED | MINCORE_ANONYMOUS)) return -1;
        if (bits & MINCORE_INCORE) {
            block->resident_mask |= 1u << i;
            ++resident;
        }
        if (!(bits & MINCORE_REFERENCED)) *referenced = false;
    }
    return resident;
}

static void inspect_block(struct block *block, const struct block_io *io,
                          bool maintain, struct report *report) {
    ++report->total;
    bool referenced = false;
    int n = block->addr ? sample_block(io, block, &referenced) : -1;
    if (maintain && n == PAGES && !block->locked) {
        /* Never retry a protection refusal. For a shortage, back off for
         * 2, 8 and 32 complete samples. A partial group is never touched. */
        if (!block->lock_error || (block->retry_ticks && --block->retry_ticks == 0)) {
            block->locked = !io->lock(block->addr, OWLY_FILE_BLOCK_BYTES);
            block->lock_error = block->locked ? 0 : (errno ? errno : EIO);
            if (block->retries < 3 && (block->lock_error == EAGAIN ||
                block->lock_error == ENOMEM || block->lock_error == EINTR)) {
                block->retry_ticks = 2u << (2 * block->retries);
                ++block->retries;
            }
            n = sample_block(io, block, &referenced);
        }
        /* A cold mapping may already be in the process of being reclaimed.
         * Check for a gap again immediately before attempting a read. */
        if (block->lock_error == ENOTSUP) n = -1;
        if (n == PAGES && !block->locked && !referenced)
            n = sample_block(io, block, &referenced);
        if (n == PAGES && !block->locked && !referenced) {
            if (!io->reference(block->addr)) n = -1;
            else n = sample_block(io, block, &referenced);
        }
    }
    if (block->lock_error == EPERM || block->lock_error == EACCES) ++report->denied;
    if (block->retry_ticks) ++report->pending_retry;
    if (block->lock_error && (!report->lock_error || block->lock_error == EPERM))
        report->lock_error = block->lock_error;
    if (n < 0) ++report->failed;
    else if (n == 0) ++report->absent;
    else if (n < PAGES) ++report->partial;
    else {
        ++report->resident;
        if (block->locked) ++report->locked;
        else if (referenced) ++report->warm;
    }
}

static void unmap_block(struct block *block) {
    if (block->addr) {
        if (block->locked) munlock(block->addr, OWLY_FILE_BLOCK_BYTES);
        munmap((void *)block->addr, OWLY_FILE_BLOCK_BYTES);
    }
    *block = (struct block){0};
}

static struct report observe(struct monitor *m, struct plan plan, bool maintain) {
    struct report report = {0};
    for (unsigned i = 0; i < OWLY_MAX_FILE_BLOCKS; ++i) {
        uint32_t entry = plan.blocks.entries[i];
        struct block *block = &m->maps[i];
        if (m->plan.source != plan.source || m->plan.blocks.entries[i] != entry)
            unmap_block(block);
        if (!entry) continue;
        if (!block->addr) block->addr = map_block(entry, plan.source);
        unsigned partial = report.partial;
        inspect_block(block, &system_io, maintain, &report);
        if (report.partial != partial && !report.first_gap) {
            report.first_gap = entry;
            report.gap_pages = block->resident_mask;
        }
    }
    m->plan = plan;
    return report;
}

static bool matched_layout(const struct plan *plan) {
    return plan->known_layout && !plan->blocks.overflow && !plan->missing && !plan->unexpected;
}

static bool complete_snapshot(const struct plan *plan, const struct report *r) {
    return matched_layout(plan) && r->total && r->total == r->resident;
}

static void describe(char *buf, size_t size, const struct plan *plan, const struct report *r,
                     bool snapshot) {
    const char *source = plan->source == JOURNAL ? "bridge-v1" :
                         plan->source == LEGACY ? "1.1.0-25G241" : "none";
    const char *coverage = matched_layout(plan) ? "matched" :
        plan->blocks.overflow || plan->missing ? "incomplete" :
        plan->unexpected ? "different" : "unknown";
    char locks[112];
    if (snapshot) snprintf(locks, sizeof(locks), "locks=unobserved");
    else snprintf(locks, sizeof(locks), "locked=%u lock_errno=%d denied=%u pending_retry=%u",
                  r->locked, r->lock_error, r->denied, r->pending_retry);
    int n = snprintf(buf, size, "blocks source=%s total=%u resident=%u warm=%u "
             "partial=%u absent=%u failed=%u overflow=%u coverage=%s missing=%u unexpected=%u %s",
             source, r->total, r->resident, r->warm, r->partial, r->absent, r->failed,
             plan->blocks.overflow, coverage, plan->missing, plan->unexpected, locks);
    if (r->first_gap && n > 0 && (size_t)n < size) {
        const char *file = owly_block_file(r->first_gap) == OWLY_FILE_BLUETOOTHD ?
                           "bluetoothd" : "wifip2pd";
        snprintf(buf + n, size - (size_t)n, " first_partial=%s@0x%x resident_mask=0x%x",
                 file, owly_block_start(r->first_gap), r->gap_pages);
    }
}

void rtgd_blocks_tick(uint64_t now_ms, void (*log_fn)(const char *, ...)) {
    struct monitor *m = &monitor;
    if (now_ms < m->next_ms) return;
    m->next_ms = now_ms + 1000;
    struct plan plan = read_plan();
    bool changed = plan.source != m->plan.source || plan.known_layout != m->plan.known_layout ||
                   plan.missing != m->plan.missing || plan.unexpected != m->plan.unexpected ||
                   memcmp(&plan.blocks, &m->plan.blocks, sizeof(plan.blocks));
    struct report current = observe(m, plan, true);
    if (changed || !m->reported || memcmp(&current, &m->last, sizeof(current))) {
        char buf[384];
        describe(buf, sizeof(buf), &plan, &current, false);
        log_fn("%s", buf);
        m->reported = true;
        m->last = current;
    }
}

void rtgd_blocks_stop(void) {
    for (unsigned i = 0; i < OWLY_MAX_FILE_BLOCKS; ++i) unmap_block(&monitor.maps[i]);
    monitor = (struct monitor){0};
}

int rtgd_blocks_check(void) {
    struct plan plan = read_plan();
    struct report current = observe(&monitor, plan, false);
    char buf[384];
    describe(buf, sizeof(buf), &plan, &current, true);
    printf("Snapshot only (see service log for lock results)\n%s\n", buf);
    rtgd_blocks_stop();
    return complete_snapshot(&plan, &current) ? 0 : 1;
}
