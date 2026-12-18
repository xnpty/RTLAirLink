/* SPDX-License-Identifier: AGPL-3.0-only */
#include "OwlyBT5Patch.hpp"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#if defined(__x86_64__) && defined(__APPLE__)
#include <sys/mman.h>
#endif

static constexpr size_t kPageSize = 4096;

static void testPathMatch()
{
    assert(OwlyBT5Patch::isBluetoothdPath("/usr/sbin/bluetoothd"));
    assert(!OwlyBT5Patch::isBluetoothdPath(nullptr));
    assert(!OwlyBT5Patch::isBluetoothdPath(""));
    assert(!OwlyBT5Patch::isBluetoothdPath("/usr/sbin/BlueTool"));
    assert(!OwlyBT5Patch::isBluetoothdPath("/usr/sbin/bluetoothd2"));
    assert(!OwlyBT5Patch::isBluetoothdPath("/usr/sbin/bluetooth"));
    assert(!OwlyBT5Patch::isBluetoothdPath("/tmp/usr/sbin/bluetoothd"));
}

static void testNullAndShortBuffers()
{
    uint8_t tiny[8] = {};
    assert(OwlyBT5Patch::applyPagePatches(nullptr, kPageSize) == 0);
    assert(OwlyBT5Patch::applyPagePatches(tiny, 0) == 0);
    assert(OwlyBT5Patch::applyPagePatches(tiny, sizeof(tiny)) == 0);
}

static void testSingleRulesAndMasks()
{
    // Test RIP-relative displacement preservation for SpecAdvSets & ExtScans.
    uint8_t page[kPageSize];
    memset(page, 0xcc, sizeof(page));

    const uint8_t specOrig[21] = {
        0x48,0x8b,0x08, 0x48,0x89,0xc7,
        0xff,0x91,0xc0,0x09,0x00,0x00,
        0x41,0x89,0xc6, 0x88,0x05, 0xfd,0xbb,0x72,0x00
    };
    const uint8_t specWant[21] = {
        0x48,0x8b,0x08, 0x48,0x89,0xc7,
        0xb8,0x01,0x00,0x00,0x00,0x90,
        0x41,0x89,0xc6, 0x88,0x05, 0xfd,0xbb,0x72,0x00
    };
    memcpy(page + 0xcae, specOrig, sizeof(specOrig));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == OwlyBT5Patch::kBitSpecAdvSets);
    assert(memcmp(page + 0xcae, specWant, sizeof(specWant)) == 0);
    assert(page[0xcad] == 0xcc && page[0xcae + sizeof(specWant)] == 0xcc);
    // Idempotent on already-patched page.
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);
    assert(memcmp(page + 0xcae, specWant, sizeof(specWant)) == 0);

    // Different RIP displacement (future minor OS build) still matches & preserves disp32.
    memset(page, 0xcc, sizeof(page));
    uint8_t extOrig[21] = {
        0x48,0x8b,0x08, 0x48,0x89,0xc7,
        0xff,0x91,0xa8,0x09,0x00,0x00,
        0x41,0x89,0xc6, 0x88,0x05, 0x12,0x34,0x56,0x78
    };
    const uint8_t extWant[21] = {
        0x48,0x8b,0x08, 0x48,0x89,0xc7,
        0xb8,0x01,0x00,0x00,0x00,0x90,
        0x41,0x89,0xc6, 0x88,0x05, 0x12,0x34,0x56,0x78
    };
    memcpy(page + 0x4c0, extOrig, sizeof(extOrig));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == OwlyBT5Patch::kBitExtScans);
    assert(memcmp(page + 0x4c0, extWant, sizeof(extWant)) == 0);
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);

    // EnhancedConn rule (Rule 9) preserves RIP displacement & patches *0x9b0(%rcx).
    memset(page, 0xcc, sizeof(page));
    uint8_t enhOrig[21] = {
        0x48,0x8b,0x08, 0x48,0x89,0xc7,
        0xff,0x91,0xb0,0x09,0x00,0x00,
        0x41,0x89,0xc6, 0x88,0x05, 0x63,0xb9,0x72,0x00
    };
    const uint8_t enhWant[21] = {
        0x48,0x8b,0x08, 0x48,0x89,0xc7,
        0xb8,0x01,0x00,0x00,0x00,0x90,
        0x41,0x89,0xc6, 0x88,0x05, 0x63,0xb9,0x72,0x00
    };
    memcpy(page + 0xf58, enhOrig, sizeof(enhOrig));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == OwlyBT5Patch::kBitEnhancedConn);
    assert(memcmp(page + 0xf58, enhWant, sizeof(enhWant)) == 0);
    assert(page[0xf57] == 0xcc && page[0xf58 + sizeof(enhWant)] == 0xcc);
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);

    // Negative check: flipping any non-masked byte prevents patching.
    memset(page, 0xcc, sizeof(page));
    extOrig[8] = 0xb8; // unused vtable offset
    memcpy(page + 0x4c0, extOrig, sizeof(extOrig));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);
    assert(memcmp(page + 0x4c0, extOrig, sizeof(extOrig)) == 0);

    // ScanNoDupFilter rule preserves callback RIP displacement & patches only Filter_Duplicates load.
    memset(page, 0xcc, sizeof(page));
    const uint8_t scanOrig[37] = {
        0x0f,0xb6,0x0d, 0x55,0x3c,0x91,0x00,
        0x48,0x8d,0x35, 0x48,0x05,0x00,0x00,
        0x84,0xc0, 0x74,0x1c,
        0xbf,0xd8,0x00,0x00,0x00,
        0xba,0x01,0x00,0x00,0x00,
        0x45,0x31,0xc0,
        0x45,0x31,0xc9,
        0x31,0xc0,
        0xe8
    };
    const uint8_t scanWant[37] = {
        0xb9,0x00,0x00,0x00,0x00, 0x90,0x90,
        0x48,0x8d,0x35, 0x48,0x05,0x00,0x00,
        0x84,0xc0, 0x74,0x1c,
        0xbf,0xd8,0x00,0x00,0x00,
        0xba,0x01,0x00,0x00,0x00,
        0x45,0x31,0xc0,
        0x45,0x31,0xc9,
        0x31,0xc0,
        0xe8
    };
    memcpy(page + 0x842, scanOrig, sizeof(scanOrig));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == OwlyBT5Patch::kBitScanNoDupFilter);
    assert(memcmp(page + 0x842, scanWant, sizeof(scanWant)) == 0);
    assert(page[0x841] == 0xcc && page[0x842 + sizeof(scanWant)] == 0xcc);
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);

    // MultiAdvAddrEnable rule NOPs only xorl %edi,%edi + callq setSupportsMultiAdvSetAddr.
    memset(page, 0xcc, sizeof(page));
    const uint8_t addrEnOrig[32] = {
        0x83,0xb8,0x34,0x03,0x00,0x00,0x03,
        0x77,0x2a,
        0x31,0xff,
        0xe8,0x3e,0x6b,0xce,0xff,
        0xe8,0xbf,0x30,0xe8,0xff,
        0x83,0xb8,0x34,0x03,0x00,0x00,0x00,
        0x75,0x15,
        0x31,0xff
    };
    const uint8_t addrEnWant[32] = {
        0x83,0xb8,0x34,0x03,0x00,0x00,0x03,
        0x77,0x2a,
        0x90,0x90,
        0x90,0x90,0x90,0x90,0x90,
        0xe8,0xbf,0x30,0xe8,0xff,
        0x83,0xb8,0x34,0x03,0x00,0x00,0x00,
        0x75,0x15,
        0x31,0xff
    };
    memcpy(page + 0xe9e, addrEnOrig, sizeof(addrEnOrig));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == OwlyBT5Patch::kBitMultiAdvAddrEnable);
    assert(memcmp(page + 0xe9e, addrEnWant, sizeof(addrEnWant)) == 0);
    assert(page[0xe9d] == 0xcc && page[0xe9e + sizeof(addrEnWant)] == 0xcc);
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);

    // AlwaysSetAdvRand rule preserves rel32 jump displacement and RIP displacement.
    memset(page, 0xcc, sizeof(page));
    const uint8_t alwaysOrig[52] = {
        0x44,0x8b,0x04,0x3a,
        0x44,0x33,0x84,0x08,0x0e,0x0d,0x00,0x00,
        0x8b,0x54,0x3a,0x03,
        0x33,0x94,0x08,0x11,0x0d,0x00,0x00,
        0x44,0x09,0xc2,
        0x0f,0x84,0x80,0x00,0x00,0x00,
        0x80,0x3d,0xcc,0x2a,0x92,0x00,0x00,
        0x74,0x77,
        0x48,0x8d,0x3c,0x08,
        0x48,0x81,0xc7,0x0e,0x0d,0x00,0x00
    };
    const uint8_t alwaysWant[52] = {
        0x80,0xbc,0x08,0x0e,0x0d,0x00,0x00,0x01,
        0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,
        0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,
        0x90,0x90,
        0x0f,0x85,0x80,0x00,0x00,0x00,
        0x80,0x3d,0xcc,0x2a,0x92,0x00,0x00,
        0x74,0x77,
        0x48,0x8d,0x3c,0x08,
        0x48,0x81,0xc7,0x0e,0x0d,0x00,0x00
    };
    memcpy(page + 0x20d, alwaysOrig, sizeof(alwaysOrig));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == OwlyBT5Patch::kBitAlwaysSetAdvRand);
    assert(memcmp(page + 0x20d, alwaysWant, sizeof(alwaysWant)) == 0);
    assert(page[0x20c] == 0xcc && page[0x20d + sizeof(alwaysWant)] == 0xcc);
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);

    // HciTimeoutRecover rule (Rule 15): jbe (0x76) -> jb (0x72), preserving rel8/rel32/disp32.
    memset(page, 0xcc, sizeof(page));
    uint8_t tmoOrig[39] = {
        0x41,0x81,0xfe,0x6d,0x02,0x00,0x00,
        0x75,0x3a,
        0xe8,0x59,0x2a,0x00,0x00,
        0x41,0x89,0xc7,
        0xe8,0x5e,0x2a,0x00,0x00,
        0x41,0x38,0xc7,
        0x76,0x2f,
        0x48,0x8b,0x05,0x98,0x3c,0x9a,0x00,
        0x48,0x85,0xc0,
        0x0f,0x84
    };
    uint8_t tmoWant[39];
    memcpy(tmoWant, tmoOrig, sizeof(tmoOrig));
    tmoWant[25] = 0x72;
    memcpy(page + 0x2ce, tmoOrig, sizeof(tmoOrig));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == OwlyBT5Patch::kBitHciTimeoutRecover);
    assert(memcmp(page + 0x2ce, tmoWant, sizeof(tmoWant)) == 0);
    assert(page[0x2cd] == 0xcc && page[0x2ce + sizeof(tmoWant)] == 0xcc);
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);

    // Shifted minor build displacements still match and are preserved.
    memset(page, 0xcc, sizeof(page));
    tmoOrig[8] = 0x44;
    tmoOrig[10] = 0x11; tmoOrig[11] = 0x22;
    tmoOrig[18] = 0x33; tmoOrig[19] = 0x44;
    tmoOrig[26] = 0x31;
    tmoOrig[30] = 0xaa; tmoOrig[31] = 0xbb;
    memcpy(tmoWant, tmoOrig, sizeof(tmoOrig));
    tmoWant[25] = 0x72;
    memcpy(page + 0x2ce, tmoOrig, sizeof(tmoOrig));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == OwlyBT5Patch::kBitHciTimeoutRecover);
    assert(memcmp(page + 0x2ce, tmoWant, sizeof(tmoWant)) == 0);

    // Negative check: mutating an unmasked status constant or opcode fails closed.
    memset(page, 0xcc, sizeof(page));
    tmoOrig[3] = 0x6e;
    memcpy(page + 0x2ce, tmoOrig, sizeof(tmoOrig));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);
    assert(memcmp(page + 0x2ce, tmoOrig, sizeof(tmoOrig)) == 0);

    // EventMaskPage2Opt rule (Rule 16): exact 25G241 bytes match once, preserve
    // masked disp32/rel32 fields, are idempotent, and fail closed on opcode drift.
    static constexpr uint8_t kEvtMaskP2Orig[219] = {
        0x48,0x8d,0x05,0x4d,0x14,0x9e,0x00,0x80,0x78,0x08,0x0c,0x0f,0x82,0xbe,0x00,0x00,
        0x00,0x55,0x48,0x89,0xe5,0x41,0x56,0x53,0xbf,0x85,0x00,0x00,0x00,0xe8,0x20,0x1b,
        0x05,0x00,0x0f,0xb7,0x40,0x04,0x3d,0xff,0x3f,0x00,0x00,0x77,0x30,0x89,0xc1,0xc1,
        0xe9,0x08,0x48,0x8d,0x15,0x43,0x15,0x9e,0x00,0x0f,0xb6,0x0c,0x11,0x85,0xc1,0x74,
        0x1c,0x80,0x0d,0x55,0x6f,0x9b,0x00,0x02,0x48,0x8d,0x05,0xad,0xa5,0x9a,0x00,0xb1,
        0x59,0x88,0x88,0x94,0x01,0x00,0x00,0x88,0x88,0x6c,0x11,0x00,0x00,0x48,0x8d,0x35,
        0xc1,0x19,0x00,0x00,0x48,0x8d,0x15,0x2f,0x6f,0x9b,0x00,0xbf,0x7e,0x00,0x00,0x00,
        0x31,0xc0,0xe8,0x1d,0x21,0x00,0x00,0x85,0xc0,0x74,0x4f,0x89,0xc3,0xbf,0x02,0x00,
        0x00,0x00,0xbe,0x2e,0x00,0x00,0x00,0xe8,0x2b,0x71,0xf7,0xff,0x84,0xc0,0x74,0x2c,
        0x48,0x8d,0x3d,0x81,0x28,0x7b,0x00,0x31,0xc0,0xe8,0x4c,0xea,0x0d,0x00,0xbf,0x2e,
        0x00,0x00,0x00,0xe8,0xe5,0x48,0xf5,0xff,0x49,0x89,0xc6,0x48,0x89,0xc7,0xbe,0x10,
        0x00,0x00,0x00,0xe8,0x98,0xe0,0x70,0x00,0x84,0xc0,0x75,0x1f,0x48,0x8b,0x3d,0xa9,
        0x6e,0x9b,0x00,0x89,0xde,0xe8,0x0d,0xe3,0x0d,0x00,0x5b,0x41,0x5e,0x5d,0xc3,0x48,
        0x8b,0x3d,0x96,0x6e,0x9b,0x00,0xe9,0x66,0xe2,0x0d,0x00
    };
    memset(page, 0xcc, sizeof(page));
    memcpy(page + 0xc34, kEvtMaskP2Orig, sizeof(kEvtMaskP2Orig));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == OwlyBT5Patch::kBitEventMaskPage2Opt);
    // Unpatched RIP-relative displacement of gSupportedCommands and cmd_id 0x7e stay intact.
    assert(page[0xc34 + 0x35] == 0x43 && page[0xc34 + 0x36] == 0x15 &&
           page[0xc34 + 0x37] == 0x9e && page[0xc34 + 0x38] == 0x00);
    assert(page[0xc34 + 0x6c] == 0x7e);
    assert(page[0xc33] == 0xcc && page[0xc34 + sizeof(kEvtMaskP2Orig)] == 0xcc);
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);

    // Mutating cmd_id (0x7e), HCI version (0x0c), or EncChange v2 event (0x59) fails closed.
    static constexpr size_t kBadOffs[4] = {0x0a, 0x19, 0x50, 0x6c};
    for (size_t badOff : kBadOffs) {
        memset(page, 0xcc, sizeof(page));
        memcpy(page + 0xc34, kEvtMaskP2Orig, sizeof(kEvtMaskP2Orig));
        page[0xc34 + badOff] ^= 0x01;
        assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);
    }
}

static void testSharedPageAndBoundaries()
{
    // Both Chipset ctor rules live in the same 4KB page (0x33971e & 0x3397ee).
    uint8_t page[kPageSize];
    memset(page, 0x55, sizeof(page));
    memcpy(page + 0x71e, OwlyBT5Patch::kMultiAdvDefFind, sizeof(OwlyBT5Patch::kMultiAdvDefFind));
    memcpy(page + 0x7ee, OwlyBT5Patch::kMultiAdvKeepFind, sizeof(OwlyBT5Patch::kMultiAdvKeepFind));
    const uint32_t expectedMask =
        OwlyBT5Patch::kBitMultiAdvDefault | OwlyBT5Patch::kBitMultiAdvOverride;
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == expectedMask);
    assert(page[0x71e + 5] == 0x90 && page[0x71e + 6] == 0x90);
    for (size_t i = 0; i < 6; i++)
        assert(page[0x7ee + 3 + i] == 0x90);
    assert(page[0x71d] == 0x55 && page[0x7ee + sizeof(OwlyBT5Patch::kMultiAdvKeepFind)] == 0x55);
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);

    // Event mask rule right at end boundary of 4KB page.
    memset(page, 0xaa, sizeof(page));
    const size_t endOff = kPageSize - sizeof(OwlyBT5Patch::kEventMaskFind);
    memcpy(page + endOff, OwlyBT5Patch::kEventMaskFind, sizeof(OwlyBT5Patch::kEventMaskFind));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == OwlyBT5Patch::kBitLeEventMask);
    const uint8_t wantMask[16] = {
        0x7f,0x1a,0x06,0x00,0x00,0x00,0x00,0x00,
        0x7f,0xfa,0x86,0x3f,0xff,0xf3,0x0b,0x00
    };
    assert(memcmp(page + endOff, wantMask, sizeof(wantMask)) == 0);
    assert(page[endOff - 1] == 0xaa);
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);

    // Combined bitmask covers all 16 rules (15 pattern rules + 1 zero-cave rule).
    uint32_t all = OwlyBT5Patch::kRpaBridgeCave.bit;
    for (const auto &r : OwlyBT5Patch::kRules) all |= r.bit;
    assert(all == OwlyBT5Patch::kAllRulesMask);
}

static void testRpaBridgePageRules()
{
    uint8_t page[kPageSize];

    // Rule 10: __eh_frame anchor + 16B zero gap + 400B zero cave on page 0xaa2000.
    memset(page, 0x00, sizeof(page));
    memset(page, 0xcc, 0xac8);
    memcpy(page + 0xac8, OwlyBT5Patch::kRpaBridgeAnchor, sizeof(OwlyBT5Patch::kRpaBridgeAnchor));
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == OwlyBT5Patch::kBitRpaBridgeCode);
    assert(memcmp(page + 0xb30, OwlyBT5Patch::kRpaBridgeCode, sizeof(OwlyBT5Patch::kRpaBridgeCode)) == 0);
    // Idempotent once code cave is non-zero.
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);

    // Negative check: a single non-zero byte inside the zero cave blocks patching.
    memset(page, 0x00, sizeof(page));
    memcpy(page + 0xac8, OwlyBT5Patch::kRpaBridgeAnchor, sizeof(OwlyBT5Patch::kRpaBridgeAnchor));
    page[0xb30 + 200] = 0x01;
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);

    // Rule 11: resolveRPA hook on page 0x227000; fails closed on 1-byte disp change.
    memset(page, 0xcc, sizeof(page));
    memcpy(page + 0x27b, OwlyBT5Patch::kRpaRecFind, sizeof(OwlyBT5Patch::kRpaRecFind));
    page[0x27b + 17] ^= 0x01; // mutate gResolvCache rel32
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);
    page[0x27b + 17] ^= 0x01;
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == OwlyBT5Patch::kBitRpaRecordHook);
    const uint8_t wantCallA[6] = {0xe8,0x82,0xb8,0x87,0x00,0x90};
    assert(memcmp(page + 0x2a9, wantCallA, sizeof(wantCallA)) == 0);
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);

    // Rules 12, 13, 14 all share page 0x235000 (AddFAL, RemFAL, ClearFAL).
    // Verify Rules 12 & 13 fail closed on a 1-byte __TEXT->__DATA displacement shift.
    memset(page, 0xcc, sizeof(page));
    memcpy(page + 0x1a5, OwlyBT5Patch::kRpaFalAddFind, sizeof(OwlyBT5Patch::kRpaFalAddFind));
    memcpy(page + 0x4dc, OwlyBT5Patch::kRpaFalRemFind, sizeof(OwlyBT5Patch::kRpaFalRemFind));
    memcpy(page + 0x894, OwlyBT5Patch::kRpaFalClrFind, sizeof(OwlyBT5Patch::kRpaFalClrFind));
    page[0x1a5 + 3] ^= 0x01; // mutate AddFAL __DATA rel32 (0x9035cb)
    page[0x4dc + 3] ^= 0x01; // mutate RemFAL __DATA rel32 (0x903294)
    page[0x894 + 7] ^= 0x01; // mutate ClearFAL __DATA rel32 (0x902ed2)
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);
    page[0x1a5 + 3] ^= 0x01;
    page[0x4dc + 3] ^= 0x01;
    page[0x894 + 7] ^= 0x01;
    const uint32_t falMask = OwlyBT5Patch::kBitRpaFalAddHook |
                             OwlyBT5Patch::kBitRpaFalRemHook |
                             OwlyBT5Patch::kBitRpaFalClearHook;
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == falMask);
    const uint8_t wantCallB[8] = {0xe8,0xef,0xd9,0x86,0x00,0x90,0x90,0x90};
    const uint8_t wantCallC[8] = {0xe8,0x2f,0xd7,0x86,0x00,0x90,0x90,0x90};
    const uint8_t wantCallD[7] = {0xe8,0x02,0xd4,0x86,0x00,0x90,0x90};
    assert(memcmp(page + 0x1fc, wantCallB, sizeof(wantCallB)) == 0);
    assert(memcmp(page + 0x51c, wantCallC, sizeof(wantCallC)) == 0);
    assert(memcmp(page + 0x899, wantCallD, sizeof(wantCallD)) == 0);
    assert(OwlyBT5Patch::applyPagePatches(page, sizeof(page)) == 0);
    assert((OwlyBT5Patch::kCoreRulesMask | OwlyBT5Patch::kRpaBridgeRulesMask |
            OwlyBT5Patch::kRecoveryRulesMask | OwlyBT5Patch::kCompatRulesMask) ==
           OwlyBT5Patch::kAllRulesMask);
}

#if defined(__x86_64__) && defined(__APPLE__)
struct RpaSlotView {
    uint8_t identity[7];
    uint8_t flags;
    uint8_t rpa[7];
    uint8_t pad1;
    uint8_t wired[7];
    uint8_t pad2;
};
static_assert(sizeof(RpaSlotView) == 24, "slot size mismatch");

static void callStubRecord(const void *fn, uint32_t idLow4, uint8_t *outId,
                           const uint8_t *rpa, uint8_t *outMatched)
{
    register uint32_t r_ecx __asm__("ecx") = idLow4;
    register uint8_t *r_r14 __asm__("r14") = outId;
    register const uint8_t *r_r15 __asm__("r15") = rpa;
    register uint8_t *r_rbx __asm__("rbx") = outMatched;
    __asm__ volatile(
        "callq *%0\n"
        : "+r"(fn), "+c"(r_ecx)
        : "r"(r_r14), "r"(r_r15), "r"(r_rbx)
        : "rax", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "memory", "cc");
}

static void callStubFalLookup(const void *fn, const uint8_t *id,
                              uint32_t *outType, const uint8_t **outAddr)
{
    register const uint8_t *r_r15 __asm__("r15") = id;
    uint32_t resType = 0;
    const uint8_t *resAddr = nullptr;
    __asm__ volatile(
        "callq *%2\n"
        : "=d"(resType), "=c"(resAddr), "+r"(fn)
        : "r"(r_r15)
        : "rax", "rsi", "rdi", "r8", "r9", "r10", "r11", "memory", "cc");
    *outType = resType;
    *outAddr = resAddr;
}

static void callStubFalClear(const void *fn)
{
    __asm__ volatile(
        "callq *%0\n"
        : "+r"(fn)
        :
        : "rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "memory", "cc");
}

static void testRpaBridgeStubExecution()
{
    // Map a region replicating bluetoothd's exact RIP-relative offsets from page 0x100aa2000:
    //   +0x00b30: kRpaBridgeCode (400 bytes, RX)
    //   +0x866c8: _VSC.controllerID (int32_t, RW)
    //   +0x96772: gFalPendingFlag (uint8_t, RW)
    //   +0xb0e40: RPA_TABLE[16] (384 bytes, RW)
    //   +0xb0fc0: NEXT_EVICT (uint8_t, RW)
    constexpr size_t kMapSize = 0xb2000;
    uint8_t *base = static_cast<uint8_t *>(
        mmap(nullptr, kMapSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0));
    assert(base != MAP_FAILED);

    memcpy(base + 0xb30, OwlyBT5Patch::kRpaBridgeCode, sizeof(OwlyBT5Patch::kRpaBridgeCode));
    assert(mprotect(base, kPageSize, PROT_READ | PROT_EXEC) == 0);

    const void *fnRec = base + 0xb30;
    const void *fnAdd = base + 0xbf0;
    const void *fnRem = base + 0xc50;
    const void *fnClr = base + 0xca0;

    int32_t *ctrlId = reinterpret_cast<int32_t *>(base + 0x866c8);
    uint8_t *falPending = base + 0x96772;
    RpaSlotView *table = reinterpret_cast<RpaSlotView *>(base + 0xb0e40);

    const uint8_t iphoneId[7] = {0x00, 0x04, 0x99, 0xbb, 0xe0, 0x88, 0xb4};
    const uint8_t rpa1[7]     = {0x01, 0x59, 0x8c, 0x59, 0x90, 0xe7, 0x75};
    const uint8_t rpa2[7]     = {0x01, 0x6a, 0x11, 0x22, 0x33, 0x44, 0x55};
    const uint8_t pubOnly[7]  = {0x00, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff};

    // 1. Broadcom guard (controllerID != 0): displaced writes work, table untouched, passthrough.
    *ctrlId = 1;
    uint8_t outId[7] = {0, 0, 0, 0, iphoneId[4], iphoneId[5], iphoneId[6]};
    uint8_t matched = 0;
    uint32_t idLow4 = 0;
    memcpy(&idLow4, iphoneId, 4);
    callStubRecord(fnRec, idLow4, outId, rpa1, &matched);
    assert(matched == 1 && memcmp(outId, iphoneId, 7) == 0);
    assert(table[0].flags == 0);

    // 2. THIRD_PARTY_DONGLE (controllerID == 0): record -> AddFAL -> rotate -> RemFAL -> AddFAL.
    *ctrlId = 0;
    memset(outId, 0, 4);
    matched = 0;
    callStubRecord(fnRec, idLow4, outId, rpa1, &matched);
    assert(matched == 1 && memcmp(outId, iphoneId, 7) == 0);
    assert(table[0].flags == 0x01);
    assert(memcmp(table[0].identity, iphoneId, 7) == 0);
    assert(memcmp(table[0].rpa, rpa1, 7) == 0);

    // AddFAL substitutes rpa1 and marks wired.
    uint32_t wType = 99;
    const uint8_t *wAddr = nullptr;
    callStubFalLookup(fnAdd, iphoneId, &wType, &wAddr);
    assert(wType == 0x01 && memcmp(wAddr, rpa1 + 1, 6) == 0);
    assert(table[0].flags == 0x03);
    assert(memcmp(table[0].wired, rpa1, 7) == 0);

    // Untracked public device passes through untouched.
    callStubFalLookup(fnAdd, pubOnly, &wType, &wAddr);
    assert(wType == 0x00 && wAddr == pubOnly + 1);

    // Broadcom guard on AddFAL/RemFAL even when table is populated.
    *ctrlId = 2;
    callStubFalLookup(fnAdd, iphoneId, &wType, &wAddr);
    assert(wType == 0x00 && wAddr == iphoneId + 1);
    callStubFalLookup(fnRem, iphoneId, &wType, &wAddr);
    assert(wType == 0x00 && wAddr == iphoneId + 1);
    *ctrlId = 0;

    // RPA rotates from rpa1 -> rpa2 while wired in controller FAL.
    callStubRecord(fnRec, idLow4, outId, rpa2, &matched);
    assert(table[0].flags == 0x03);
    assert(memcmp(table[0].rpa, rpa2, 7) == 0);
    assert(memcmp(table[0].wired, rpa1, 7) == 0);

    // RemFAL must remove rpa1 (the exact wired address), NOT rpa2!
    callStubFalLookup(fnRem, iphoneId, &wType, &wAddr);
    assert(wType == 0x01 && memcmp(wAddr, rpa1 + 1, 6) == 0);
    assert(table[0].flags == 0x01);

    // Next AddFAL picks up fresh rpa2.
    callStubFalLookup(fnAdd, iphoneId, &wType, &wAddr);
    assert(wType == 0x01 && memcmp(wAddr, rpa2 + 1, 6) == 0);
    assert(table[0].flags == 0x03);

    // 3. ClearFAL clears gFalPendingFlag and wired bits while keeping cached RPAs.
    *falPending = 1;
    callStubFalClear(fnClr);
    assert(*falPending == 0);
    assert(table[0].flags == 0x01);
    callStubFalLookup(fnRem, iphoneId, &wType, &wAddr);
    assert(wType == 0x00 && wAddr == iphoneId + 1);
    callStubFalLookup(fnAdd, iphoneId, &wType, &wAddr);
    assert(wType == 0x01 && memcmp(wAddr, rpa2 + 1, 6) == 0);
    assert(table[0].flags == 0x03);

    // 4. Eviction skips wired slots (slot 0 is wired; slots 1..15 unwired -> 17th evicts slot 1).
    for (uint8_t i = 1; i < 16; i++) {
        uint8_t id[7] = {0x00, 0x10, 0x20, 0x30, 0x40, 0x50, i};
        uint8_t r[7]  = {0x01, 0x41, 0x00, 0x00, 0x00, 0x00, i};
        uint8_t dst[7] = {0, 0, 0, 0, id[4], id[5], id[6]};
        uint32_t low4 = 0;
        memcpy(&low4, id, 4);
        callStubRecord(fnRec, low4, dst, r, &matched);
    }
    uint8_t id17[7] = {0x00, 0x99, 0x88, 0x77, 0x66, 0x55, 0x11};
    uint8_t r17[7]  = {0x01, 0x7f, 0xaa, 0xbb, 0xcc, 0xdd, 0x11};
    uint8_t dst17[7] = {0, 0, 0, 0, id17[4], id17[5], id17[6]};
    uint32_t low4_17 = 0;
    memcpy(&low4_17, id17, 4);
    callStubRecord(fnRec, low4_17, dst17, r17, &matched);
    assert(table[0].flags == 0x03 && memcmp(table[0].identity, iphoneId, 7) == 0);
    assert(table[1].flags == 0x01 && memcmp(table[1].identity, id17, 7) == 0);

    // 5. All 16 slots wired -> 18th record safely no-ops without corrupting any slot.
    for (int i = 0; i < 16; i++) table[i].flags = 0x03;
    uint8_t id18[7] = {0x00, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc};
    uint8_t r18[7]  = {0x01, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef};
    uint8_t dst18[7] = {0, 0, 0, 0, id18[4], id18[5], id18[6]};
    uint32_t low4_18 = 0;
    memcpy(&low4_18, id18, 4);
    callStubRecord(fnRec, low4_18, dst18, r18, &matched);
    assert(memcmp(dst18, id18, 7) == 0);
    for (int i = 0; i < 16; i++) {
        assert(table[i].flags == 0x03);
        assert(memcmp(table[i].identity, id18, 7) != 0);
    }

    assert(munmap(base, kMapSize) == 0);
}

struct MockCmdDesc {
    uint16_t flags;
    uint16_t opcode;
    uint16_t supCmd;
    uint8_t pad[18];
};
static_assert(sizeof(MockCmdDesc) == 24, "cmd desc size mismatch");

static struct {
    MockCmdDesc desc85;
    uint32_t lastDescId;
    int sendCalls;
    uint32_t lastSendId;
    void *lastSendCb;
    void *lastSendArg;
    int sendReturn;
    int failCalls;
    void *lastFailChain;
    uint32_t lastFailStatus;
    int advanceCalls;
    void *lastAdvanceChain;
} gMockP2;

static MockCmdDesc *mockGetCmdDesc(uint32_t cid)
{
    gMockP2.lastDescId = cid;
    return &gMockP2.desc85;
}

static int mockSendCmd(uint32_t cid, void *cb, void *arg)
{
    gMockP2.sendCalls++;
    gMockP2.lastSendId = cid;
    gMockP2.lastSendCb = cb;
    gMockP2.lastSendArg = arg;
    return gMockP2.sendReturn;
}

static void mockFailChain(void *chain, uint32_t status)
{
    gMockP2.failCalls++;
    gMockP2.lastFailChain = chain;
    gMockP2.lastFailStatus = status;
}

static void mockAdvanceChain(void *chain)
{
    gMockP2.advanceCalls++;
    gMockP2.lastAdvanceChain = chain;
}

static void writeRel32(uint8_t *base, size_t dispOff, size_t nextOff, size_t targetOff)
{
    const int32_t rel = static_cast<int32_t>(static_cast<int64_t>(targetOff) - static_cast<int64_t>(nextOff));
    memcpy(base + dispOff, &rel, sizeof(rel));
}

static void writeJmpTrampoline(uint8_t *dst, uintptr_t target)
{
    // movabsq $target, %r10; jmpq *%r10
    dst[0] = 0x49;
    dst[1] = 0xba;
    memcpy(dst + 2, &target, sizeof(target));
    dst[10] = 0x41;
    dst[11] = 0xff;
    dst[12] = 0xe2;
}

static void testEventMaskPage2Execution()
{
    constexpr size_t kMapSize = 2 * kPageSize;
    uint8_t *base = static_cast<uint8_t *>(
        mmap(nullptr, kMapSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0));
    assert(base != MAP_FAILED);
    memset(base, 0xcc, kPageSize);
    memset(base + kPageSize, 0x00, kPageSize);

    constexpr size_t kFnOff   = 0x200;
    constexpr size_t kCbOff   = 0x400;
    constexpr size_t kTrDesc  = 0x500;
    constexpr size_t kTrSend  = 0x520;
    constexpr size_t kTrFail  = 0x540;
    constexpr size_t kTrAdv   = 0x560;

    constexpr size_t kHciState = kPageSize + 0x000;
    constexpr size_t kSupCmds  = kPageSize + 0x080;
    constexpr size_t kMaskP2   = kPageSize + 0x100;
    constexpr size_t kCmdTable = kPageSize + 0x200;
    constexpr size_t kChainPtr = kPageSize + 0x300;
    constexpr uint32_t kEvtOffA = 0x14;
    constexpr uint32_t kEvtOffB = 0x44;

    // Seed exact masked template and wire every RIP-relative slot to our sandbox pages.
    memcpy(base + kFnOff, OwlyBT5Patch::kEvtMaskP2Find, sizeof(OwlyBT5Patch::kEvtMaskP2Find));
    writeRel32(base, kFnOff + 0x03, kFnOff + 0x07, kHciState);
    writeRel32(base, kFnOff + 0x1e, kFnOff + 0x22, kTrDesc);
    writeRel32(base, kFnOff + 0x35, kFnOff + 0x39, kSupCmds);
    writeRel32(base, kFnOff + 0x43, kFnOff + 0x48, kMaskP2 + 3);
    writeRel32(base, kFnOff + 0x4b, kFnOff + 0x4f, kCmdTable);
    memcpy(base + kFnOff + 0x53, &kEvtOffA, sizeof(kEvtOffA));
    memcpy(base + kFnOff + 0x59, &kEvtOffB, sizeof(kEvtOffB));
    writeRel32(base, kFnOff + 0x60, kFnOff + 0x64, kCbOff);
    writeRel32(base, kFnOff + 0x67, kFnOff + 0x6b, kMaskP2);
    writeRel32(base, kFnOff + 0x73, kFnOff + 0x77, kTrSend);
    writeRel32(base, kFnOff + 0xbf, kFnOff + 0xc3, kChainPtr);
    writeRel32(base, kFnOff + 0xc6, kFnOff + 0xca, kTrFail);
    writeRel32(base, kFnOff + 0xd2, kFnOff + 0xd6, kChainPtr);
    writeRel32(base, kFnOff + 0xd7, kFnOff + 0xdb, kTrAdv);

    writeJmpTrampoline(base + kTrDesc, reinterpret_cast<uintptr_t>(&mockGetCmdDesc));
    writeJmpTrampoline(base + kTrSend, reinterpret_cast<uintptr_t>(&mockSendCmd));
    writeJmpTrampoline(base + kTrFail, reinterpret_cast<uintptr_t>(&mockFailChain));
    writeJmpTrampoline(base + kTrAdv,  reinterpret_cast<uintptr_t>(&mockAdvanceChain));

    assert(OwlyBT5Patch::applyPagePatches(base, kPageSize) == OwlyBT5Patch::kBitEventMaskPage2Opt);
    assert(OwlyBT5Patch::applyPagePatches(base, kPageSize) == 0);
    assert(mprotect(base, kPageSize, PROT_READ | PROT_EXEC) == 0);

    auto fn = reinterpret_cast<void (*)()>(base + kFnOff);
    uint8_t *hciState = base + kHciState;
    uint8_t *supCmds = base + kSupCmds;
    uint8_t *maskP2 = base + kMaskP2;
    uint8_t *cmdTable = base + kCmdTable;
    void *const fakeChain = reinterpret_cast<void *>(0x12345678ULL);
    memcpy(base + kChainPtr, &fakeChain, sizeof(fakeChain));

    auto reset = [&](uint8_t hciVer, bool supP2, bool supMinKey, uint16_t desc85Sup, int sendRc) {
        memset(&gMockP2, 0, sizeof(gMockP2));
        gMockP2.desc85.supCmd = desc85Sup;
        gMockP2.sendReturn = sendRc;
        memset(hciState, 0, 0x80);
        hciState[0x08] = hciVer;
        memset(supCmds, 0, 0x40);
        if (supP2) supCmds[0x16] |= 0x04;
        if (supMinKey) supCmds[0x2d] |= 0x80;
        memset(maskP2, 0, 8);
        cmdTable[kEvtOffA] = 0x08;
        cmdTable[kEvtOffB] = 0x08;
    };

    // 1. BT 5.2 (hci_ver < 0x0c): stock skip straight to AdvanceCmdChain.
    reset(0x0b, false, true, 0x2d80, 0);
    fn();
    assert(gMockP2.advanceCalls == 1 && gMockP2.lastAdvanceChain == fakeChain);
    assert(gMockP2.sendCalls == 0 && gMockP2.failCalls == 0);
    assert(maskP2[3] == 0x00 && cmdTable[kEvtOffA] == 0x08 && cmdTable[kEvtOffB] == 0x08);

    // 2. BT 5.3 without 0x0C63 even when 0x0C84 IS set: skip cleanly and keep EncChange v1 (0x08).
    reset(0x0c, false, true, 0x2d80, 0);
    fn();
    assert(gMockP2.advanceCalls == 1 && gMockP2.lastAdvanceChain == fakeChain);
    assert(gMockP2.sendCalls == 0 && gMockP2.failCalls == 0);
    assert(maskP2[3] == 0x00 && cmdTable[kEvtOffA] == 0x08 && cmdTable[kEvtOffB] == 0x08);

    // 3. BT 5.3 without 0x0C63 or 0x0C84: skip cleanly.
    reset(0x0c, false, false, 0x2d80, 0);
    fn();
    assert(gMockP2.advanceCalls == 1 && gMockP2.sendCalls == 0 && gMockP2.failCalls == 0);

    // 4. BT 5.3 with 0x0C63 only (no 0x0C84): send 0x7e without setting EncChange v2.
    reset(0x0c, true, false, 0x2d80, 0);
    fn();
    assert(gMockP2.sendCalls == 1 && gMockP2.lastSendId == 0x7e);
    assert(gMockP2.lastSendCb == base + kCbOff && gMockP2.lastSendArg == maskP2);
    assert(gMockP2.advanceCalls == 0 && gMockP2.failCalls == 0);
    assert(maskP2[3] == 0x00 && cmdTable[kEvtOffA] == 0x08 && cmdTable[kEvtOffB] == 0x08);

    // 5. BT 5.3 with both 0x0C63 and 0x0C84: enable EncChange v2 (0x59) and send 0x7e.
    reset(0x0c, true, true, 0x2d80, 0);
    fn();
    assert(gMockP2.sendCalls == 1 && gMockP2.lastSendId == 0x7e);
    assert(gMockP2.advanceCalls == 0 && gMockP2.failCalls == 0);
    assert(maskP2[3] == 0x02 && cmdTable[kEvtOffA] == 0x59 && cmdTable[kEvtOffB] == 0x59);

    // 6. Fallback path (desc85.supCmd > 0x3fff) returning 0x274 skips; other error fails closed.
    reset(0x0c, false, false, 0xffff, 0x274);
    fn();
    assert(gMockP2.sendCalls == 1 && gMockP2.advanceCalls == 1 && gMockP2.failCalls == 0);
    assert(maskP2[3] == 0x00 && cmdTable[kEvtOffA] == 0x08 && cmdTable[kEvtOffB] == 0x08);

    reset(0x0c, true, false, 0x2d80, 0x268);
    fn();
    assert(gMockP2.sendCalls == 1 && gMockP2.advanceCalls == 0 && gMockP2.failCalls == 1);
    assert(gMockP2.lastFailChain == fakeChain && gMockP2.lastFailStatus == 0x268);

    assert(munmap(base, kMapSize) == 0);
}
#endif

int main()
{
    testPathMatch();
    testNullAndShortBuffers();
    testSingleRulesAndMasks();
    testSharedPageAndBoundaries();
    testRpaBridgePageRules();
#if defined(__x86_64__) && defined(__APPLE__)
    testRpaBridgeStubExecution();
    testEventMaskPage2Execution();
#endif
    printf("PASS OwlyBT5Patch: path guard, masked replacement, shared 4KB page, boundaries, idempotency, RPA bridge & EventMaskPage2 execution\n");
    return 0;
}
