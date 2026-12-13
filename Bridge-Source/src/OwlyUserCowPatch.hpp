/* SPDX-License-Identifier: AGPL-3.0-only */
#ifndef OWLY_USER_COW_PATCH_HPP
#define OWLY_USER_COW_PATCH_HPP

#include <mach-o/loader.h>
#include <mach/machine.h>
#include <mach/vm_prot.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace OwlyUserCowPatch {

enum class Target : uint8_t {
    None = 0,
    Bluetoothd = 1,
    Wifip2pd = 2
};

inline bool processNameMatches(Target target, const char *comm)
{
    if (!comm) return false;
    const char *expected = nullptr;
    size_t len = 0;
    if (target == Target::Bluetoothd) {
        static constexpr char kName[] = "bluetoothd";
        expected = kName;
        len = sizeof(kName);
    } else if (target == Target::Wifip2pd) {
        static constexpr char kName[] = "wifip2pd";
        expected = kName;
        len = sizeof(kName);
    } else {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        if (comm[i] != expected[i]) return false;
    }
    return true;
}

class PendingExecTable {
public:
    static constexpr size_t kCapacity = 16;

    bool record(uintptr_t thread, Target target)
    {
        if (thread == 0 || target == Target::None) return false;

        // Refresh an existing pending entry for the same kernel thread first
        // (e.g. if an earlier execve aborted before task_set_main_thread_qos).
        for (;;) {
            bool sawBusy = false;
            for (size_t i = 0; i < kCapacity; ++i) {
                const uint32_t st = __atomic_load_n(&slots_[i].state, __ATOMIC_ACQUIRE);
                if (st == kStateBusy) {
                    sawBusy = true;
                    continue;
                }
                if (st != kStateReady) continue;
                uint32_t expected = kStateReady;
                if (!__atomic_compare_exchange_n(&slots_[i].state, &expected, kStateBusy,
                                                 false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                    sawBusy = true;
                    continue;
                }
                if (slots_[i].thread == thread) {
                    slots_[i].target = target;
                    __atomic_store_n(&slots_[i].state, kStateReady, __ATOMIC_RELEASE);
                    return true;
                }
                __atomic_store_n(&slots_[i].state, kStateReady, __ATOMIC_RELEASE);
            }
            if (!sawBusy) break;
        }

        // Otherwise claim the first free slot.
        for (;;) {
            bool sawBusy = false;
            for (size_t i = 0; i < kCapacity; ++i) {
                const uint32_t st = __atomic_load_n(&slots_[i].state, __ATOMIC_ACQUIRE);
                if (st == kStateBusy) {
                    sawBusy = true;
                    continue;
                }
                if (st != kStateFree) continue;
                uint32_t expected = kStateFree;
                if (!__atomic_compare_exchange_n(&slots_[i].state, &expected, kStateBusy,
                                                 false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                    sawBusy = true;
                    continue;
                }
                slots_[i].thread = thread;
                slots_[i].target = target;
                __atomic_store_n(&slots_[i].state, kStateReady, __ATOMIC_RELEASE);
                return true;
            }
            if (!sawBusy) break;
        }
        return false;
    }

    Target take(uintptr_t thread)
    {
        if (thread == 0) return Target::None;
        for (;;) {
            bool sawBusy = false;
            for (size_t i = 0; i < kCapacity; ++i) {
                const uint32_t st = __atomic_load_n(&slots_[i].state, __ATOMIC_ACQUIRE);
                if (st == kStateBusy) {
                    sawBusy = true;
                    continue;
                }
                if (st != kStateReady) continue;
                uint32_t expected = kStateReady;
                if (!__atomic_compare_exchange_n(&slots_[i].state, &expected, kStateBusy,
                                                 false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                    sawBusy = true;
                    continue;
                }
                if (slots_[i].thread == thread) {
                    const Target found = slots_[i].target;
                    slots_[i].thread = 0;
                    slots_[i].target = Target::None;
                    __atomic_store_n(&slots_[i].state, kStateFree, __ATOMIC_RELEASE);
                    return found;
                }
                __atomic_store_n(&slots_[i].state, kStateReady, __ATOMIC_RELEASE);
            }
            if (!sawBusy) break;
        }
        return Target::None;
    }

private:
    static constexpr uint32_t kStateFree = 0;
    static constexpr uint32_t kStateBusy = 1;
    static constexpr uint32_t kStateReady = 2;

    struct Slot {
        uint32_t state = kStateFree;
        uintptr_t thread = 0;
        Target target = Target::None;
    };

    Slot slots_[kCapacity] {};
};

struct TextRange {
    uint64_t base = 0;
    uint64_t size = 0;
};

static constexpr size_t kPageSize = 4096;
static constexpr uint64_t kMaxTextSegmentBytes = 64ULL * 1024ULL * 1024ULL;

template <typename ReadFn>
inline bool parseTextSegment(ReadFn &&readMem, uint64_t imageBase,
                             uint8_t *cmdBuf, size_t cmdBufCap, TextRange &out)
{
    out = TextRange{};
    if (!imageBase || !cmdBuf || cmdBufCap < sizeof(load_command)) return false;

    mach_header_64 header {};
    if (!readMem(imageBase, &header, sizeof(header))) return false;
    if (header.magic != MH_MAGIC_64 || header.cputype != CPU_TYPE_X86_64) return false;
    if (header.sizeofcmds == 0 || header.sizeofcmds > cmdBufCap) return false;
    if (header.ncmds == 0 || header.ncmds > header.sizeofcmds / sizeof(load_command))
        return false;

    if (!readMem(imageBase + sizeof(header), cmdBuf, header.sizeofcmds)) return false;

    size_t offset = 0;
    size_t left = header.sizeofcmds;
    for (uint32_t i = 0; i < header.ncmds; ++i) {
        if (left < sizeof(load_command)) return false;
        load_command cmd {};
        memcpy(&cmd, cmdBuf + offset, sizeof(cmd));
        if (cmd.cmdsize < sizeof(load_command) || cmd.cmdsize > left) return false;

        if (cmd.cmd == LC_SEGMENT_64) {
            if (cmd.cmdsize < sizeof(segment_command_64)) return false;
            segment_command_64 seg {};
            memcpy(&seg, cmdBuf + offset, sizeof(seg));
            if (memcmp(seg.segname, "__TEXT\0", 7) == 0) {
                if (seg.vmsize < kPageSize || seg.filesize < kPageSize ||
                    seg.vmsize > kMaxTextSegmentBytes) {
                    return false;
                }
                const uint64_t rawSize = seg.vmsize < seg.filesize ? seg.vmsize : seg.filesize;
                const uint64_t alignedSize = rawSize & ~(static_cast<uint64_t>(kPageSize) - 1ULL);
                if (alignedSize < kPageSize) return false;
                out.base = imageBase;
                out.size = alignedSize;
                return true;
            }
        }
        offset += cmd.cmdsize;
        left -= cmd.cmdsize;
    }
    return false;
}

struct PatchResult {
    uint32_t appliedMask = 0;
    uint32_t patchedPages = 0;
    uint32_t failures = 0;
    bool csRelaxed = false;
};

template <typename Ops, typename PatchFn>
inline PatchResult applyTextCowPatches(Ops &ops, uint64_t textBase, uint64_t textSize,
                                       uint8_t *pageBuf, size_t pageSize,
                                       uint32_t fullMask, PatchFn &&patchPage)
{
    PatchResult result {};
    if (!textBase || !pageBuf || pageSize < kPageSize ||
        (pageSize & (pageSize - 1)) != 0 || textSize < pageSize) {
        return result;
    }

    static constexpr vm_prot_t kProtReadWriteCopy =
        VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY;
    static constexpr vm_prot_t kProtReadExec =
        VM_PROT_READ | VM_PROT_EXECUTE;

    for (uint64_t off = 0; off + pageSize <= textSize; off += pageSize) {
        const uint64_t va = textBase + off;
        if (!ops.readPage(va, pageBuf, pageSize)) {
            result.failures++;
            continue;
        }
        const uint32_t applied = patchPage(pageBuf, pageSize, result.appliedMask);
        if (applied == 0) continue;

        if (!result.csRelaxed) {
            ops.prepareProcess();
            result.csRelaxed = true;
        }
        if (!ops.protectPage(va, pageSize, false, kProtReadWriteCopy)) {
            result.failures++;
            continue;
        }

        const bool wrote = ops.writePage(va, pageBuf, pageSize);
        const bool restored = ops.protectPage(va, pageSize, false, kProtReadExec);
        // Best-effort restore of max protection to R|X on the private shadow entry.
        (void)ops.protectPage(va, pageSize, true, kProtReadExec);

        if (!wrote || !restored) {
            result.failures++;
            continue;
        }

        result.appliedMask |= applied;
        result.patchedPages++;
        if (fullMask != 0 && (result.appliedMask & fullMask) == fullMask)
            break;
    }
    return result;
}

} // namespace OwlyUserCowPatch

#endif
