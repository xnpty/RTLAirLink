/* SPDX-License-Identifier: AGPL-3.0-only */
#include "OwlyBT5Patch.hpp"
#include "OwlyP2PDNSPatch.hpp"
#include "OwlyUserCowPatch.hpp"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <thread>
#include <vector>

static constexpr size_t kPageSize = 4096;

namespace {

struct ProtectEvent {
    uint64_t addr;
    bool setMax;
    vm_prot_t prot;
};

struct SimulatedProcessVM {
    uint64_t baseAddr = 0x100000000ULL;
    std::vector<uint8_t> sharedUbc;
    std::vector<uint8_t> sharedSnapshot;
    std::map<uint64_t, std::vector<uint8_t>> cowPages;
    std::map<uint64_t, vm_prot_t> curProt;
    std::map<uint64_t, vm_prot_t> maxProt;
    std::vector<ProtectEvent> protectEvents;
    uint32_t prepareCalls = 0;
    uint32_t readPageCalls = 0;
    uint32_t writePageCalls = 0;
    uint64_t failProtectAddr = 0;
    uint64_t failWriteAddr = 0;

    void init(size_t numPages)
    {
        sharedUbc.assign(numPages * kPageSize, 0xCC);
        cowPages.clear();
        curProt.clear();
        maxProt.clear();
        protectEvents.clear();
        prepareCalls = 0;
        readPageCalls = 0;
        writePageCalls = 0;
        failProtectAddr = 0;
        failWriteAddr = 0;
        for (size_t i = 0; i < numPages; ++i) {
            const uint64_t va = baseAddr + i * kPageSize;
            curProt[va] = VM_PROT_READ | VM_PROT_EXECUTE;
            maxProt[va] = VM_PROT_READ | VM_PROT_EXECUTE;
        }
    }

    void freezeSharedSnapshot()
    {
        sharedSnapshot = sharedUbc;
    }

    bool readMem(uint64_t addr, void *dst, size_t size) const
    {
        if (addr < baseAddr) return false;
        const uint64_t off = addr - baseAddr;
        if (off > sharedUbc.size() || size > sharedUbc.size() - off) return false;
        const auto *bytes = static_cast<const uint8_t *>(sharedUbc.data());
        auto *out = static_cast<uint8_t *>(dst);
        for (size_t i = 0; i < size; ++i) {
            const uint64_t curVa = addr + i;
            const uint64_t pageVa = curVa & ~(static_cast<uint64_t>(kPageSize) - 1ULL);
            const auto it = cowPages.find(pageVa);
            if (it != cowPages.end()) {
                out[i] = it->second[curVa - pageVa];
            } else {
                out[i] = bytes[off + i];
            }
        }
        return true;
    }

    bool readPage(uint64_t addr, void *dst, size_t size)
    {
        readPageCalls++;
        return readMem(addr, dst, size);
    }

    void prepareProcess()
    {
        prepareCalls++;
    }

    bool protectPage(uint64_t addr, size_t size, bool setMax, vm_prot_t prot)
    {
        assert(size == kPageSize);
        protectEvents.push_back({addr, setMax, prot});
        if (addr == failProtectAddr) return false;
        if (!setMax && (prot & (VM_PROT_WRITE | VM_PROT_EXECUTE)) == (VM_PROT_WRITE | VM_PROT_EXECUTE))
            return false;

        if (!setMax && (prot & VM_PROT_WRITE)) {
            if ((prot & VM_PROT_COPY) == 0) return false;
            if (!prepareCalls) return false;
            // VM_PROT_COPY allocates a private COW shadow page for this process only,
            // initialized from shared UBC backing store if not yet shadowed.
            if (cowPages.find(addr) == cowPages.end()) {
                const uint64_t off = addr - baseAddr;
                std::vector<uint8_t> shadow(sharedUbc.begin() + off, sharedUbc.begin() + off + kPageSize);
                cowPages[addr] = std::move(shadow);
            }
            curProt[addr] = prot & ~VM_PROT_COPY;
            maxProt[addr] |= VM_PROT_WRITE;
            return true;
        }

        if (setMax) {
            maxProt[addr] = prot;
            curProt[addr] &= prot;
        } else {
            curProt[addr] = prot;
        }
        return true;
    }

    bool writePage(uint64_t addr, const void *src, size_t size)
    {
        writePageCalls++;
        if (addr == failWriteAddr) return false;
        assert(size == kPageSize);
        assert((curProt[addr] & VM_PROT_WRITE) != 0);
        assert((curProt[addr] & VM_PROT_EXECUTE) == 0);
        auto it = cowPages.find(addr);
        assert(it != cowPages.end());
        memcpy(it->second.data(), src, kPageSize);
        return true;
    }

    void assertSharedUbcPristine() const
    {
        assert(sharedUbc == sharedSnapshot);
    }
};

void buildSyntheticMachO(std::vector<uint8_t> &buf, uint32_t cpuType, uint64_t textVmSize,
                         uint64_t textFileSize, bool includeTextSeg)
{
    mach_header_64 hdr {};
    hdr.magic = MH_MAGIC_64;
    hdr.cputype = static_cast<cpu_type_t>(cpuType);
    hdr.ncmds = includeTextSeg ? 2u : 1u;

    uuid_command uuidCmd {};
    uuidCmd.cmd = LC_UUID;
    uuidCmd.cmdsize = sizeof(uuidCmd);

    segment_command_64 textSeg {};
    textSeg.cmd = LC_SEGMENT_64;
    textSeg.cmdsize = sizeof(textSeg);
    memcpy(textSeg.segname, "__TEXT", 6);
    textSeg.vmaddr = 0x100000000ULL;
    textSeg.vmsize = textVmSize;
    textSeg.fileoff = 0;
    textSeg.filesize = textFileSize;
    textSeg.maxprot = VM_PROT_READ | VM_PROT_EXECUTE;
    textSeg.initprot = VM_PROT_READ | VM_PROT_EXECUTE;

    hdr.sizeofcmds = sizeof(uuidCmd) + (includeTextSeg ? sizeof(textSeg) : 0u);
    memcpy(buf.data(), &hdr, sizeof(hdr));
    memcpy(buf.data() + sizeof(hdr), &uuidCmd, sizeof(uuidCmd));
    if (includeTextSeg) {
        memcpy(buf.data() + sizeof(hdr) + sizeof(uuidCmd), &textSeg, sizeof(textSeg));
    }
}

void testPendingExecTable()
{
    OwlyUserCowPatch::PendingExecTable table;
    assert(!table.record(0, OwlyUserCowPatch::Target::Bluetoothd));
    assert(!table.record(0x100, OwlyUserCowPatch::Target::None));
    assert(table.take(0) == OwlyUserCowPatch::Target::None);
    assert(table.take(0x100) == OwlyUserCowPatch::Target::None);

    // Record + take across threads.
    assert(table.record(0x101, OwlyUserCowPatch::Target::Bluetoothd));
    assert(table.record(0x102, OwlyUserCowPatch::Target::Wifip2pd));
    assert(table.take(0x101) == OwlyUserCowPatch::Target::Bluetoothd);
    assert(table.take(0x101) == OwlyUserCowPatch::Target::None);
    assert(table.take(0x102) == OwlyUserCowPatch::Target::Wifip2pd);
    assert(table.take(0x102) == OwlyUserCowPatch::Target::None);

    // Overwrite stale entry on same thread without leaking a slot.
    assert(table.record(0x200, OwlyUserCowPatch::Target::Bluetoothd));
    assert(table.record(0x200, OwlyUserCowPatch::Target::Wifip2pd));
    assert(table.take(0x200) == OwlyUserCowPatch::Target::Wifip2pd);
    assert(table.take(0x200) == OwlyUserCowPatch::Target::None);

    // Capacity bound (16 slots) and recovery after freeing one slot.
    for (uintptr_t t = 1; t <= OwlyUserCowPatch::PendingExecTable::kCapacity; ++t) {
        assert(table.record(0x1000 + t, OwlyUserCowPatch::Target::Bluetoothd));
    }
    assert(!table.record(0x2000, OwlyUserCowPatch::Target::Wifip2pd));
    assert(table.take(0x1001) == OwlyUserCowPatch::Target::Bluetoothd);
    assert(table.record(0x2000, OwlyUserCowPatch::Target::Wifip2pd));
    assert(table.take(0x2000) == OwlyUserCowPatch::Target::Wifip2pd);
    for (uintptr_t t = 2; t <= OwlyUserCowPatch::PendingExecTable::kCapacity; ++t) {
        assert(table.take(0x1000 + t) == OwlyUserCowPatch::Target::Bluetoothd);
    }

    // Concurrent stress test under ASan/UBSan.
    std::vector<std::thread> threads;
    for (uintptr_t tid = 1; tid <= 8; ++tid) {
        threads.emplace_back([&table, tid]() {
            const uintptr_t key = 0x80000ULL + tid * 8;
            for (int iter = 0; iter < 2000; ++iter) {
                const auto want = (iter & 1) ? OwlyUserCowPatch::Target::Wifip2pd
                                             : OwlyUserCowPatch::Target::Bluetoothd;
                assert(table.record(key, want));
                assert(table.take(key) == want);
                assert(table.take(key) == OwlyUserCowPatch::Target::None);
            }
        });
    }
    for (auto &th : threads) th.join();
}

void testProcessNameMatches()
{
    assert(OwlyUserCowPatch::processNameMatches(OwlyUserCowPatch::Target::Bluetoothd, "bluetoothd"));
    assert(OwlyUserCowPatch::processNameMatches(OwlyUserCowPatch::Target::Wifip2pd, "wifip2pd"));
    assert(!OwlyUserCowPatch::processNameMatches(OwlyUserCowPatch::Target::Bluetoothd, "wifip2pd"));
    assert(!OwlyUserCowPatch::processNameMatches(OwlyUserCowPatch::Target::Wifip2pd, "bluetoothd"));
    assert(!OwlyUserCowPatch::processNameMatches(OwlyUserCowPatch::Target::Bluetoothd, "launchd"));
    assert(!OwlyUserCowPatch::processNameMatches(OwlyUserCowPatch::Target::Bluetoothd, "bluetoothd2"));
    assert(!OwlyUserCowPatch::processNameMatches(OwlyUserCowPatch::Target::Wifip2pd, "wifip2pd2"));
    assert(!OwlyUserCowPatch::processNameMatches(OwlyUserCowPatch::Target::Bluetoothd, ""));
    assert(!OwlyUserCowPatch::processNameMatches(OwlyUserCowPatch::Target::Bluetoothd, nullptr));
    assert(!OwlyUserCowPatch::processNameMatches(OwlyUserCowPatch::Target::None, "bluetoothd"));
}

void testParseTextSegment()
{
    std::vector<uint8_t> image(16 * kPageSize, 0);
    std::vector<uint8_t> cmdBuf(8192, 0);
    auto reader = [&image](uint64_t addr, void *dst, size_t size) -> bool {
        if (addr < 0x100000000ULL) return false;
        const uint64_t off = addr - 0x100000000ULL;
        if (off > image.size() || size > image.size() - off) return false;
        memcpy(dst, image.data() + off, size);
        return true;
    };

    OwlyUserCowPatch::TextRange out {};
    buildSyntheticMachO(image, CPU_TYPE_X86_64, 10 * kPageSize + 0x300, 10 * kPageSize + 0x100, true);
    assert(OwlyUserCowPatch::parseTextSegment(reader, 0x100000000ULL, cmdBuf.data(), cmdBuf.size(), out));
    assert(out.base == 0x100000000ULL);
    assert(out.size == 10 * kPageSize);

    // Reject missing __TEXT.
    buildSyntheticMachO(image, CPU_TYPE_X86_64, 8 * kPageSize, 8 * kPageSize, false);
    assert(!OwlyUserCowPatch::parseTextSegment(reader, 0x100000000ULL, cmdBuf.data(), cmdBuf.size(), out));

    // Reject wrong arch.
    buildSyntheticMachO(image, CPU_TYPE_ARM64, 8 * kPageSize, 8 * kPageSize, true);
    assert(!OwlyUserCowPatch::parseTextSegment(reader, 0x100000000ULL, cmdBuf.data(), cmdBuf.size(), out));

    // Reject oversized __TEXT (> 64 MiB).
    buildSyntheticMachO(image, CPU_TYPE_X86_64, 128ULL * 1024 * 1024, 128ULL * 1024 * 1024, true);
    assert(!OwlyUserCowPatch::parseTextSegment(reader, 0x100000000ULL, cmdBuf.data(), cmdBuf.size(), out));

    // Reject bad magic.
    image[0] = 0;
    assert(!OwlyUserCowPatch::parseTextSegment(reader, 0x100000000ULL, cmdBuf.data(), cmdBuf.size(), out));
}

void testBluetoothdCowAndPristineSharedPages()
{
    SimulatedProcessVM vm;
    vm.init(8);
    buildSyntheticMachO(vm.sharedUbc, CPU_TYPE_X86_64, 8 * kPageSize, 8 * kPageSize, true);

    // Page 2: SpecAdv rule (bit 0).
    const uint8_t specOrig[21] = {
        0x48,0x8b,0x08, 0x48,0x89,0xc7,
        0xff,0x91,0xc0,0x09,0x00,0x00,
        0x41,0x89,0xc6, 0x88,0x05, 0xfd,0xbb,0x72,0x00
    };
    memcpy(vm.sharedUbc.data() + 2 * kPageSize + 0x200, specOrig, sizeof(specOrig));

    // Page 4: EventMask rule (bit 4) and MultiAdvDef rule (bit 2).
    memcpy(vm.sharedUbc.data() + 4 * kPageSize + 0x100,
           OwlyBT5Patch::kEventMaskFind, sizeof(OwlyBT5Patch::kEventMaskFind));
    memcpy(vm.sharedUbc.data() + 4 * kPageSize + 0x500,
           OwlyBT5Patch::kMultiAdvDefFind, sizeof(OwlyBT5Patch::kMultiAdvDefFind));

    // Page 6: ZeroCave RPA bridge rule (bit 9).
    memcpy(vm.sharedUbc.data() + 6 * kPageSize + 0x100,
           OwlyBT5Patch::kRpaBridgeAnchor, sizeof(OwlyBT5Patch::kRpaBridgeAnchor));
    memset(vm.sharedUbc.data() + 6 * kPageSize + 0x100 + sizeof(OwlyBT5Patch::kRpaBridgeAnchor),
           0x00, 16 + sizeof(OwlyBT5Patch::kRpaBridgeCode));

    vm.freezeSharedSnapshot();

    std::vector<uint8_t> cmdBuf(8192, 0);
    std::vector<uint8_t> pageBuf(kPageSize, 0);
    OwlyUserCowPatch::TextRange text {};
    assert(OwlyUserCowPatch::parseTextSegment(
        [&vm](uint64_t addr, void *dst, size_t sz) { return vm.readMem(addr, dst, sz); },
        vm.baseAddr, cmdBuf.data(), cmdBuf.size(), text));
    assert(text.size == 8 * kPageSize);

    const auto res = OwlyUserCowPatch::applyTextCowPatches(
        vm, text.base, text.size, pageBuf.data(), pageBuf.size(), OwlyBT5Patch::kAllRulesMask,
        [](uint8_t *buf, size_t sz, uint32_t skip) {
            return OwlyBT5Patch::applyPagePatches(buf, sz, skip);
        });

    vm.assertSharedUbcPristine();
    assert(res.failures == 0);
    assert(res.patchedPages == 3);
    assert(res.csRelaxed);
    assert(vm.prepareCalls == 1);

    const uint32_t expectMask =
        OwlyBT5Patch::kBitSpecAdvSets |
        OwlyBT5Patch::kBitLeEventMask |
        OwlyBT5Patch::kBitMultiAdvDefault |
        OwlyBT5Patch::kBitRpaBridgeCode;
    assert(res.appliedMask == expectMask);

    // Only the 3 patched pages have private COW shadows; the other 5 pages stay shared!
    assert(vm.cowPages.size() == 3);
    assert(vm.cowPages.count(vm.baseAddr + 2 * kPageSize) == 1);
    assert(vm.cowPages.count(vm.baseAddr + 4 * kPageSize) == 1);
    assert(vm.cowPages.count(vm.baseAddr + 6 * kPageSize) == 1);

    // Verify all COW pages end up strictly R|X (never left writable).
    for (const auto &entry : vm.cowPages) {
        assert(vm.curProt[entry.first] == (VM_PROT_READ | VM_PROT_EXECUTE));
        assert(vm.maxProt[entry.first] == (VM_PROT_READ | VM_PROT_EXECUTE));
    }

    // Verify protection ordering per patched page: R|W|COPY -> R|X (cur) -> R|X (max).
    assert(vm.protectEvents.size() == 9);
    for (size_t i = 0; i < 3; ++i) {
        assert(vm.protectEvents[i * 3 + 0].setMax == false);
        assert(vm.protectEvents[i * 3 + 0].prot == (VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY));
        assert(vm.protectEvents[i * 3 + 1].setMax == false);
        assert(vm.protectEvents[i * 3 + 1].prot == (VM_PROT_READ | VM_PROT_EXECUTE));
        assert(vm.protectEvents[i * 3 + 2].setMax == true);
        assert(vm.protectEvents[i * 3 + 2].prot == (VM_PROT_READ | VM_PROT_EXECUTE));
    }

    // Reading back via VM sees patched instructions, while sharedUbc still has originals!
    uint8_t check[kPageSize] {};
    assert(vm.readMem(vm.baseAddr + 2 * kPageSize, check, kPageSize));
    assert(OwlyBT5Patch::applyPagePatches(check, kPageSize) == 0);
    assert(vm.readMem(vm.baseAddr + 4 * kPageSize, check, kPageSize));
    assert(OwlyBT5Patch::applyPagePatches(check, kPageSize) == 0);
}

void testWifip2pdEarlyExitAndNoMatch()
{
    // 1. Early exit as soon as kAllRulesMask (1 bit) matches at page 1 of a 10-page segment.
    SimulatedProcessVM vm;
    vm.init(10);
    buildSyntheticMachO(vm.sharedUbc, CPU_TYPE_X86_64, 10 * kPageSize, 10 * kPageSize, true);
    memcpy(vm.sharedUbc.data() + 1 * kPageSize + 0xa83,
           OwlyP2PDNSPatch::kSkipRemoveAAAAFind,
           sizeof(OwlyP2PDNSPatch::kSkipRemoveAAAAFind));
    vm.freezeSharedSnapshot();

    std::vector<uint8_t> pageBuf(kPageSize, 0);
    const auto res = OwlyUserCowPatch::applyTextCowPatches(
        vm, vm.baseAddr, 10 * kPageSize, pageBuf.data(), pageBuf.size(),
        OwlyP2PDNSPatch::kAllRulesMask,
        [](uint8_t *buf, size_t sz, uint32_t skip) {
            return OwlyP2PDNSPatch::applyPagePatches(buf, sz, skip);
        });

    vm.assertSharedUbcPristine();
    assert(res.appliedMask == OwlyP2PDNSPatch::kAllRulesMask);
    assert(res.patchedPages == 1);
    assert(res.failures == 0);
    assert(vm.prepareCalls == 1);
    assert(vm.readPageCalls == 2); // Only scanned pages 0 and 1!
    assert(vm.cowPages.size() == 1);

    // 2. Unrecognized image: zero writes, zero COW pages, prepareProcess never called.
    vm.init(4);
    vm.freezeSharedSnapshot();
    const auto emptyRes = OwlyUserCowPatch::applyTextCowPatches(
        vm, vm.baseAddr, 4 * kPageSize, pageBuf.data(), pageBuf.size(),
        OwlyP2PDNSPatch::kAllRulesMask,
        [](uint8_t *buf, size_t sz, uint32_t skip) {
            return OwlyP2PDNSPatch::applyPagePatches(buf, sz, skip);
        });
    vm.assertSharedUbcPristine();
    assert(emptyRes.appliedMask == 0);
    assert(emptyRes.patchedPages == 0);
    assert(emptyRes.failures == 0);
    assert(!emptyRes.csRelaxed);
    assert(vm.prepareCalls == 0);
    assert(vm.cowPages.empty());
}

void testFailureHandling()
{
    SimulatedProcessVM vm;
    vm.init(4);
    buildSyntheticMachO(vm.sharedUbc, CPU_TYPE_X86_64, 4 * kPageSize, 4 * kPageSize, true);
    memcpy(vm.sharedUbc.data() + 1 * kPageSize + 0x100,
           OwlyBT5Patch::kEventMaskFind, sizeof(OwlyBT5Patch::kEventMaskFind));
    memcpy(vm.sharedUbc.data() + 2 * kPageSize + 0x100,
           OwlyBT5Patch::kMultiAdvDefFind, sizeof(OwlyBT5Patch::kMultiAdvDefFind));
    vm.freezeSharedSnapshot();

    // Case A: protect(R|W|COPY) fails on page 1 -> fail closed (no write on page 1), page 2 still succeeds.
    vm.failProtectAddr = vm.baseAddr + 1 * kPageSize;
    std::vector<uint8_t> pageBuf(kPageSize, 0);
    auto resA = OwlyUserCowPatch::applyTextCowPatches(
        vm, vm.baseAddr, 4 * kPageSize, pageBuf.data(), pageBuf.size(),
        OwlyBT5Patch::kAllRulesMask,
        [](uint8_t *buf, size_t sz, uint32_t skip) {
            return OwlyBT5Patch::applyPagePatches(buf, sz, skip);
        });
    vm.assertSharedUbcPristine();
    assert(resA.failures == 1);
    assert(resA.patchedPages == 1);
    assert(resA.appliedMask == OwlyBT5Patch::kBitMultiAdvDefault);
    assert(vm.writePageCalls == 1);
    assert(vm.cowPages.count(vm.baseAddr + 1 * kPageSize) == 0);
    assert(vm.cowPages.count(vm.baseAddr + 2 * kPageSize) == 1);

    // Case B: writePage fails on page 1 -> protection MUST still be restored to R|X.
    vm.init(4);
    buildSyntheticMachO(vm.sharedUbc, CPU_TYPE_X86_64, 4 * kPageSize, 4 * kPageSize, true);
    memcpy(vm.sharedUbc.data() + 1 * kPageSize + 0x100,
           OwlyBT5Patch::kEventMaskFind, sizeof(OwlyBT5Patch::kEventMaskFind));
    vm.freezeSharedSnapshot();
    vm.failWriteAddr = vm.baseAddr + 1 * kPageSize;
    auto resB = OwlyUserCowPatch::applyTextCowPatches(
        vm, vm.baseAddr, 4 * kPageSize, pageBuf.data(), pageBuf.size(),
        OwlyBT5Patch::kAllRulesMask,
        [](uint8_t *buf, size_t sz, uint32_t skip) {
            return OwlyBT5Patch::applyPagePatches(buf, sz, skip);
        });
    vm.assertSharedUbcPristine();
    assert(resB.failures == 1);
    assert(resB.patchedPages == 0);
    assert(resB.appliedMask == 0);
    assert(vm.curProt[vm.baseAddr + 1 * kPageSize] == (VM_PROT_READ | VM_PROT_EXECUTE));
    assert(vm.maxProt[vm.baseAddr + 1 * kPageSize] == (VM_PROT_READ | VM_PROT_EXECUTE));
}

} // namespace

int main()
{
    testPendingExecTable();
    testProcessNameMatches();
    testParseTextSegment();
    testBluetoothdCowAndPristineSharedPages();
    testWifip2pdEarlyExitAndNoMatch();
    testFailureHandling();
    printf("PASS OwlyUserCowPatch: shared UBC pristine, per-page COW isolation, W^X ordering, early exit, failure recovery\n");
    return 0;
}
