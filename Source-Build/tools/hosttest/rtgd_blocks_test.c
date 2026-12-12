// SPDX-License-Identifier: AGPL-3.0-only
/* Real rtgd policy. No system daemon mappings, page eviction or RTG ioctls. */
#include <assert.h>
#include "../rtgd_blocks.c"

static char storage[OWLY_FILE_BLOCK_BYTES];
static struct {
    unsigned mask, refs, samples, locks, reads;
    unsigned drop_at_sample;
    int lock_errno;
    bool allow_lock, fail_sample, fail_read, lose_page, lose_after_lock, copied;
} fake;

static int sample(const void *ptr, size_t bytes, char *out) {
    assert(ptr == storage && bytes == sizeof(storage));
    ++fake.samples;
    if (fake.samples == fake.drop_at_sample) fake.mask = 7;
    if (fake.fail_sample) return -1;
    for (unsigned j = 0; j < PAGES; ++j) {
        if (fake.mask & (1u << j)) out[j] |= MINCORE_INCORE;
        if (fake.refs & (1u << j)) out[j] |= MINCORE_REFERENCED;
    }
    if (fake.copied) out[2] |= MINCORE_COPIED;
    return 0;
}

static int try_lock(const void *ptr, size_t bytes) {
    assert(ptr == storage && bytes == sizeof(storage) && fake.mask == 15);
    ++fake.locks;
    if (fake.lose_after_lock) fake.mask = 7;
    if (fake.allow_lock) return 0;
    errno = fake.lock_errno;
    return -1;
}

static bool reference(const char *ptr) {
    assert(ptr == storage && fake.mask == 15);
    ++fake.reads;
    if (fake.fail_read) return false;
    if (fake.lose_page) fake.mask = 7;
    fake.refs = 15;
    return true;
}

static struct report run(struct block *b, bool maintain) {
    const struct block_io io = {sample, try_lock, reference};
    struct report r = {0};
    inspect_block(b, &io, maintain, &r);
    assert(r.total == 1 && r.resident + r.partial + r.absent + r.failed == 1);
    assert(r.locked + r.warm <= r.resident);
    return r;
}

static void reset_io(unsigned mask) {
    memset(&fake, 0, sizeof(fake));
    fake.mask = mask;
    fake.lock_errno = EPERM;
}

static void test_policy(void) {
    for (unsigned mask = 0; mask < 16; ++mask) {
        for (unsigned refs = 0; refs < 16; ++refs) {
            reset_io(mask);
            fake.refs = refs;
            struct block b = {.addr = storage};
            struct report snap = run(&b, false);
            assert(!fake.locks && !fake.reads && !snap.locked);
            struct report r = run(&b, true);
            if (mask != 15) {
                assert(!fake.locks && !fake.reads && !r.resident);
                assert(mask ? r.partial : r.absent);
                assert(b.resident_mask == mask);
            } else {
                assert(r.warm && r.lock_error == EPERM && !r.locked);
                assert(fake.locks == 1 && fake.reads == (refs != 15));
                assert(run(&b, true).warm && fake.locks == 1 && fake.reads == (refs != 15));
                fake.refs = 7;
                assert(run(&b, true).warm && fake.locks == 1 && fake.reads == 1u + (refs != 15));
            }
        }
    }
    reset_io(15);
    fake.allow_lock = true;
    struct block b = {.addr = storage};
    assert(run(&b, true).locked && run(&b, true).locked && fake.locks == 1 && !fake.reads);
    reset_io(15);
    b = (struct block){.addr = storage};
    fake.lose_after_lock = true;
    assert(run(&b, true).partial && !fake.reads && fake.locks == 1);
    assert(b.resident_mask == 7);
    struct plan example = {.source = JOURNAL};
    struct report gap = {.total = 1, .partial = 1, .first_gap = 0xaa4001,
                         .gap_pages = b.resident_mask};
    char line[384];
    describe(line, sizeof(line), &example, &gap, false);
    assert(strstr(line, "first_partial=bluetoothd@0xaa4000 resident_mask=0x7"));
    fake.mask = 15;
    fake.lose_page = true;
    assert(run(&b, true).partial && fake.reads == 1);
    fake.mask = 15;
    fake.refs = 0;
    fake.fail_read = true;
    assert(run(&b, true).failed && fake.reads == 2);
    fake.copied = true;
    assert(run(&b, true).failed && fake.reads == 2);
    fake.fail_sample = true;
    assert(run(&b, true).failed && fake.reads == 2);
    b.addr = NULL;
    assert(run(&b, true).failed);
    puts("PASS all 256 residency/reference combinations, lock refusal, races, COW and read errors");
}

static void test_shortages(void) {
    const int errors[] = {EINTR, EAGAIN, ENOMEM};
    for (unsigned i = 0; i < sizeof(errors)/sizeof(errors[0]); ++i) {
        reset_io(15);
        fake.lock_errno = errors[i];
        struct block b = {.addr = storage};
        assert(run(&b, true).pending_retry && b.retry_ticks == 2 && fake.locks == 1);
        fake.mask = 7;
        for (unsigned t = 0; t < 50; ++t) assert(run(&b, true).partial);
        assert(fake.locks == 1 && b.retry_ticks == 2);
        fake.mask = 15;
        assert(run(&b, true).pending_retry && fake.locks == 1);
        fake.allow_lock = true;
        struct report recovered = run(&b, true);
        assert(recovered.locked && !recovered.pending_retry && !recovered.denied &&
               !recovered.lock_error && fake.locks == 2);
        reset_io(15);
        fake.lock_errno = errors[i];
        b = (struct block){.addr = storage};
        for (unsigned t = 0; t < 256; ++t) {
            struct report r = run(&b, true);
            assert(r.lock_error == errors[i] && !r.denied && !r.locked);
            assert(fake.locks == 1u + (t >= 2) + (t >= 10) + (t >= 42));
        }
    }
    reset_io(15);
    struct block b = {.addr = storage};
    fake.lock_errno = EAGAIN;
    assert(run(&b, true).pending_retry);
    fake.lock_errno = EPERM;
    assert(run(&b, true).pending_retry);
    for (unsigned t = 0; t < 256; ++t) {
        struct report r = run(&b, true);
        assert(r.denied && !r.pending_retry && r.lock_error == EPERM && fake.locks == 2);
    }
    reset_io(15);
    b = (struct block){.addr = storage};
    fake.drop_at_sample = 3;
    assert(run(&b, true).partial && !fake.reads && fake.locks == 1);
    assert(b.resident_mask == 7);
    reset_io(15);
    fake.lock_errno = ENOTSUP;
    b = (struct block){.addr = storage};
    assert(run(&b, true).failed && !fake.reads && !b.locked);
    assert(run(&b, true).failed && fake.locks == 1 && !fake.reads);
    puts("PASS transient lock recovery, bounded backoff, permission denial and late eviction");
}

/* A counterexample to treating a successful snapshot as a repair. Use
 * synthetic data only. Refill missing pages from a pristine test buffer,
 * preserving the resident pages as in the four-page hypothesis for #4. */
static void test_partial_refill(void) {
    static unsigned char original[OWLY_FILE_BLOCK_BYTES];
    static unsigned char cached[OWLY_FILE_BLOCK_BYTES];
    static unsigned char assembled[OWLY_FILE_BLOCK_BYTES];
    memset(original, 0x31, sizeof(original));
    memcpy(cached, original, sizeof(cached));
    cached[2 * OWLY_VM_PAGE_BYTES + 10] ^= 1;
    unsigned mixed = 0, clean = 0, no_refill = 0;
    for (unsigned retained = 0; retained < 16; ++retained) {
        reset_io(15);
        fake.refs = 15;
        struct block b = {.addr = storage};
        struct report before = run(&b, true);
        assert(before.warm == 1 && !before.locked && before.denied == 1);
        /* Simulate reclaim between samples, even after a warm report. */
        fake.mask = retained;
        fake.refs = 0;
        struct report after = run(&b, true);
        if (retained == 15) {
            assert(after.warm && fake.reads == 1);
            ++no_refill;
            continue;
        }
        assert(!fake.reads && !after.warm && !after.locked);
        assert(retained ? after.partial : after.absent);
        for (unsigned page = 0; page < PAGES; ++page) {
            unsigned pos = page * OWLY_VM_PAGE_BYTES;
            const unsigned char *from = retained & (1u << page) ? cached : original;
            memcpy(assembled + pos, from + pos, OWLY_VM_PAGE_BYTES);
        }
        bool different = memcmp(assembled, original, sizeof(original)) != 0;
        assert(different == !!(retained & 4));
        if (retained == 7) assert(different && after.partial && b.resident_mask == 7);
        if (different) ++mixed;
        else ++clean;
    }
    assert(mixed == 7 && clean == 8 && no_refill == 1);
    puts("MODEL only: 7 mixed, 8 clean, 1 no refill. A warm snapshot cannot guarantee integrity.");
}

static void set_number(CFMutableDictionaryRef d, CFStringRef key, int n) {
    CFNumberRef value = CFNumberCreate(NULL, kCFNumberIntType, &n);
    CFDictionarySetValue(d, key, value);
    CFRelease(value);
}

static void set_data(CFMutableDictionaryRef d, const struct owly_file_blocks *blocks, CFIndex n) {
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)blocks, n);
    CFDictionarySetValue(d, CFSTR(OWLY_FILE_BLOCKS_KEY), data);
    CFRelease(data);
}

static void test_sources(void) {
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                                         &kCFTypeDictionaryValueCallBacks);
    assert(decode_plan(NULL, "").source == NONE);
    assert(decode_plan(d, "25G241").source == NONE);
    CFDictionarySetValue(d, CFSTR("OwlyEB1Version"), CFSTR("1.1.0"));
    CFDictionarySetValue(d, CFSTR("OwlyEB1BT5RouteInstalled"), kCFBooleanTrue);
    CFDictionarySetValue(d, CFSTR("OwlyEB1BT5Enabled"), kCFBooleanTrue);
    CFDictionarySetValue(d, CFSTR("OwlyEB1P2PDNSEnabled"), kCFBooleanTrue);
    set_number(d, CFSTR("OwlyEB1BT5PatchMask"), 0x1ff);
    assert(decode_plan(d, "25G241").source == NONE);
    set_number(d, CFSTR("OwlyEB1BT5PatchMask"), 0x3fff);
    set_number(d, CFSTR("OwlyEB1P2PDNSPatchMask"), 1);
    assert(decode_plan(d, "25G342").source == NONE);
    struct plan legacy = decode_plan(d, "25G241");
    assert(legacy.source == LEGACY && valid_entries(&legacy.blocks));
    assert(legacy.known_layout && !legacy.missing);
    assert(legacy.blocks.entries[7] == 0xaa4001 && legacy.blocks.entries[8] == 0x34002 &&
           !legacy.blocks.entries[9] && !legacy.blocks.overflow);
    struct owly_file_blocks blocks = {0};
    set_data(d, &blocks, sizeof(blocks));
    struct plan empty = decode_plan(d, "25G241");
    assert(empty.source == JOURNAL && empty.missing == 9 && !empty.blocks.entries[0]);
    struct report nine = {.total = 9, .resident = 9, .warm = 9};
    for (unsigned i = 0; i < 9; ++i) {
        struct owly_file_blocks swapped = legacy.blocks;
        swapped.entries[15] = swapped.entries[i];
        swapped.entries[i] = 0;
        set_data(d, &swapped, sizeof(swapped));
        struct plan observed = decode_plan(d, "25G241");
        assert(complete_snapshot(&observed, &nine));
        swapped.entries[15] = 0;
        set_data(d, &swapped, sizeof(swapped));
        observed = decode_plan(d, "25G241");
        struct report eight = {.total = 8, .resident = 8, .warm = 8};
        assert(observed.missing == 1 && !complete_snapshot(&observed, &eight));
        char buf[384];
        describe(buf, sizeof(buf), &observed, &eight, true);
        assert(strstr(buf, "coverage=incomplete missing=1") && strstr(buf, "locks=unobserved"));
        assert(!strstr(buf, "locked=") && !strstr(buf, "lock_errno="));
        swapped.entries[15] = 0x14001;
        set_data(d, &swapped, sizeof(swapped));
        observed = decode_plan(d, "25G241");
        assert(observed.missing == 1 && observed.unexpected == 1 && !complete_snapshot(&observed, &nine));
    }
    struct owly_file_blocks extra = legacy.blocks;
    extra.entries[15] = 0x14001;
    set_data(d, &extra, sizeof(extra));
    struct plan additional = decode_plan(d, "25G241");
    struct report ten = {.total = 10, .resident = 10, .warm = 10};
    assert(!additional.missing && additional.unexpected == 1 && !complete_snapshot(&additional, &ten));
    char description[384];
    describe(description, sizeof(description), &additional, &ten, true);
    assert(strstr(description, "coverage=different missing=0 unexpected=1"));
    extra = legacy.blocks;
    extra.overflow = 1;
    set_data(d, &extra, sizeof(extra));
    struct plan overflow = decode_plan(d, "25G241");
    assert(!complete_snapshot(&overflow, &nine));
    describe(description, sizeof(description), &overflow, &nine, true);
    assert(strstr(description, "overflow=1 coverage=incomplete"));
    set_data(d, &legacy.blocks, sizeof(legacy.blocks));
    struct plan unknown = decode_plan(d, "25G342");
    assert(unknown.source == JOURNAL && !complete_snapshot(&unknown, &nine));
    describe(description, sizeof(description), &unknown, &nine, true);
    assert(strstr(description, "coverage=unknown"));
    describe(description, sizeof(description), &legacy, &nine, false);
    assert(strstr(description, "coverage=matched missing=0 unexpected=0 locked=0"));
    owly_note_block(&blocks, OWLY_FILE_BLUETOOTHD, 0x413000);
    owly_note_block(&blocks, OWLY_FILE_BLUETOOTHD, 0x410000);
    owly_note_block(&blocks, OWLY_FILE_WIFIP2PD, 0x34000);
    set_data(d, &blocks, sizeof(blocks));
    struct plan plan = decode_plan(d, "25G342");
    assert(!plan.known_layout && !plan.missing);
    assert(plan.source == JOURNAL && plan.blocks.entries[0] == 0x410001 &&
           plan.blocks.entries[1] == 0x34002 && !plan.blocks.entries[2]);
    assert(decode_plan(d, "25G241").source == JOURNAL);
    CFDictionarySetValue(d, CFSTR("OwlyEB1BT5Enabled"), kCFBooleanFalse);
    assert(!decode_plan(d, "25G241").blocks.entries[0]);
    assert(!decode_plan(d, "25G241").missing);
    blocks.overflow = 1;
    set_data(d, &blocks, sizeof(blocks));
    assert(decode_plan(d, "25G241").blocks.overflow);
    blocks.entries[2] = blocks.entries[0];
    set_data(d, &blocks, sizeof(blocks));
    assert(decode_plan(d, "25G241").source == NONE);
    blocks.entries[2] = 0x8003;
    set_data(d, &blocks, sizeof(blocks));
    assert(decode_plan(d, "25G241").source == NONE);
    set_data(d, &blocks, sizeof(blocks)-1);
    assert(decode_plan(d, "25G241").source == NONE);
    CFDictionarySetValue(d, CFSTR(OWLY_FILE_BLOCKS_KEY), kCFBooleanTrue);
    assert(decode_plan(d, "25G241").source == NONE);
    CFRelease(d);

    struct stat st = {.st_mode = S_IFREG | 0755, .st_size = 23555568, .st_flags = UF_COMPRESSED};
    assert(file_matches(&st, 0xaa4001, LEGACY));
    assert(!file_matches(&st, 0x34002, LEGACY));
    assert(!file_matches(&st, 0x34003, JOURNAL));
    st.st_size = 12954368;
    assert(file_matches(&st, 0x34002, LEGACY));
    assert(!file_matches(&st, 0x1000001, JOURNAL));
    assert(!file_matches(&st, 0xffffc001, JOURNAL));
    st.st_uid = 1;
    assert(!file_matches(&st, 0x34002, JOURNAL));
    st.st_uid = 0;
    st.st_mode |= S_IWGRP;
    assert(!file_matches(&st, 0x34002, JOURNAL));
    st.st_mode &= ~S_IWGRP;
    st.st_flags = 0;
    assert(!file_matches(&st, 0x34002, JOURNAL));
    puts("PASS live journal precedence, exact coverage, overflow, unknown layout, owner and file bounds");
}

static int denied_lock(const void *addr, size_t len) {
    assert(addr && len == OWLY_FILE_BLOCK_BYTES);
    errno = EPERM;
    return -1;
}

static void test_file_view(void) {
    char path[] = "/tmp/rtgd-test.XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0 && !unlink(path));
    memset(storage, 0x5a, sizeof(storage));
    assert(write(fd, storage, sizeof(storage)) == (ssize_t)sizeof(storage));
    /* Writeback of a newly dirty page can clear its reference bit between
     * reference_block and mincore. Start with a clean file like the SSV. */
    assert(!fsync(fd));
    char *copy = mmap(NULL, sizeof(storage), PROT_READ, MAP_PRIVATE, fd, 0);
    assert(copy != MAP_FAILED);
    int private_rc = lock_file_view(copy, sizeof(storage));
    assert(private_rc != 0 && !verified_file_wire(copy, sizeof(storage)));
    assert(!munmap(copy, sizeof(storage)));
    char *view = mmap(NULL, sizeof(storage), PROT_READ, MAP_SHARED, fd, 0);
    assert(view != MAP_FAILED && !close(fd));
    /* Use the real sample and read with the lock refusal seen on Tahoe.
     * No system executable is opened. */
    const struct block_io refused = {mincore, denied_lock, reference_block};
    struct block fallback = {.addr = view};
    struct report observed = {0};
    inspect_block(&fallback, &refused, true, &observed);
    assert(observed.lock_error == EPERM && observed.warm && !observed.locked);
    struct block b = {.addr = view};
    assert(!verified_file_wire(view, sizeof(storage)));
    bool referenced = false;
    assert(sample_block(&system_io, &b, &referenced) == PAGES && referenced);
    struct report r = {0};
    inspect_block(&b, &system_io, true, &r);
#if __has_feature(address_sanitizer)
    /* Apple ASan can emulate a successful mlock with a zero wire count.
     * The policy must reject that observation instead of counting it. */
    if (r.lock_error == ENOTSUP) {
        assert(r.failed == 1 && !r.locked && !b.locked && !r.warm);
        puts("PASS unconfirmed ASan lock excluded from the locked count");
    } else {
        assert(r.resident && (r.locked || r.warm));
    }
#else
    assert(r.resident == 1 && r.locked == 1 && b.locked && !r.lock_error);
    puts("PASS native mlock verified against a file-backed, read-only temporary mapping");
#endif
    assert(b.locked == verified_file_wire(view, sizeof(storage)));
    assert(!memcmp(view, storage, sizeof(storage)));
    unmap_block(&b);
    assert(!b.addr && !b.locked);
    unmap_block(&b);
    puts("PASS read-only shared temporary file, EPERM fallback, unchanged data and teardown");
}

int main(void) {
    test_policy();
    test_shortages();
    test_partial_refill();
    test_sources();
    test_file_view();
    return 0;
}
