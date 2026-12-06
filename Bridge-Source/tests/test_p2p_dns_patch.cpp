/* SPDX-License-Identifier: AGPL-3.0-only */
#include "OwlyP2PDNSPatch.hpp"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static constexpr size_t kPageSize = 4096;

static int32_t readLe32(const uint8_t *p)
{
    uint32_t v = static_cast<uint32_t>(p[0]) |
                 (static_cast<uint32_t>(p[1]) << 8) |
                 (static_cast<uint32_t>(p[2]) << 16) |
                 (static_cast<uint32_t>(p[3]) << 24);
    int32_t out = 0;
    memcpy(&out, &v, sizeof(out));
    return out;
}

static void testPathMatch()
{
    assert(OwlyP2PDNSPatch::isWifip2pdPath("/usr/libexec/wifip2pd"));
    assert(!OwlyP2PDNSPatch::isWifip2pdPath(nullptr));
    assert(!OwlyP2PDNSPatch::isWifip2pdPath(""));
    assert(!OwlyP2PDNSPatch::isWifip2pdPath("/usr/sbin/bluetoothd"));
    assert(!OwlyP2PDNSPatch::isWifip2pdPath("/usr/libexec/wifip2p"));
    assert(!OwlyP2PDNSPatch::isWifip2pdPath("/usr/libexec/wifip2pd2"));
    assert(!OwlyP2PDNSPatch::isWifip2pdPath("/tmp/usr/libexec/wifip2pd"));
}

static void testNullAndShortBuffers()
{
    uint8_t tiny[sizeof(OwlyP2PDNSPatch::kSkipRemoveAAAAFind) - 1] = {};
    assert(OwlyP2PDNSPatch::applyPagePatches(nullptr, kPageSize) == 0);
    assert(OwlyP2PDNSPatch::applyPagePatches(tiny, 0) == 0);
    assert(OwlyP2PDNSPatch::applyPagePatches(tiny, sizeof(tiny)) == 0);
}

static void testPatchAndBranchTarget()
{
    uint8_t page[kPageSize];
    memset(page, 0xcc, sizeof(page));

    // Exact page-local offset in macOS 26.7.1 (25G241) universal wifip2pd (0x34a83).
    constexpr size_t kOff = 0xa83;
    constexpr size_t kPatLen = sizeof(OwlyP2PDNSPatch::kSkipRemoveAAAAFind);
    static_assert(kOff + kPatLen <= kPageSize, "pattern must fit within one 4KB page");

    memcpy(page + kOff, OwlyP2PDNSPatch::kSkipRemoveAAAAFind, kPatLen);

    const uint64_t branchAddr = 0x100030a83ull + OwlyP2PDNSPatch::kSkipRemoveAAAAOff;
    const int32_t origRel = readLe32(page + kOff + OwlyP2PDNSPatch::kSkipRemoveAAAAOff + 2);
    const uint64_t origTarget = branchAddr + 6u + static_cast<uint64_t>(static_cast<int64_t>(origRel));
    assert(origTarget == 0x100031066ull);

    const uint32_t mask = OwlyP2PDNSPatch::applyPagePatches(page, sizeof(page));
    assert(mask == OwlyP2PDNSPatch::kBitSkipRemoveAAAA);
    assert(mask == OwlyP2PDNSPatch::kAllRulesMask);

    // Surrounding guard bytes and unpatched instruction bytes remain verbatim.
    assert(page[kOff - 1] == 0xcc);
    assert(page[kOff + kPatLen] == 0xcc);
    assert(memcmp(page + kOff, OwlyP2PDNSPatch::kSkipRemoveAAAAFind,
                  OwlyP2PDNSPatch::kSkipRemoveAAAAOff) == 0);
    constexpr size_t kTailOff = OwlyP2PDNSPatch::kSkipRemoveAAAAOff +
                                sizeof(OwlyP2PDNSPatch::kSkipRemoveAAAARepl);
    assert(memcmp(page + kOff + kTailOff,
                  OwlyP2PDNSPatch::kSkipRemoveAAAAFind + kTailOff,
                  kPatLen - kTailOff) == 0);

    // Patched instruction is `jmp 0x100031066; nop` with identical destination.
    const uint8_t *patched = page + kOff + OwlyP2PDNSPatch::kSkipRemoveAAAAOff;
    assert(patched[0] == 0xe9);
    assert(patched[5] == 0x90);
    const int32_t newRel = readLe32(patched + 1);
    const uint64_t newTarget = branchAddr + 5u + static_cast<uint64_t>(static_cast<int64_t>(newRel));
    assert(newTarget == origTarget);

    // Re-scanning an already-patched page is a no-op (idempotent).
    uint8_t snapshot[kPageSize];
    memcpy(snapshot, page, sizeof(page));
    assert(OwlyP2PDNSPatch::applyPagePatches(page, sizeof(page)) == 0);
    assert(memcmp(page, snapshot, sizeof(page)) == 0);
}

static void testFailClosedOnAnyBitFlip()
{
    constexpr size_t kPatLen = sizeof(OwlyP2PDNSPatch::kSkipRemoveAAAAFind);
    uint8_t page[kPageSize];
    uint8_t expect[kPageSize];

    for (size_t i = 0; i < kPatLen; i++) {
        for (unsigned bit = 0; bit < 8; bit++) {
            memset(page, 0x90, sizeof(page));
            memcpy(page + 0x200, OwlyP2PDNSPatch::kSkipRemoveAAAAFind, kPatLen);
            page[0x200 + i] ^= static_cast<uint8_t>(1u << bit);
            memcpy(expect, page, sizeof(page));
            assert(OwlyP2PDNSPatch::applyPagePatches(page, sizeof(page)) == 0);
            assert(memcmp(page, expect, sizeof(page)) == 0);
        }
    }
}

static void testBoundaries()
{
    constexpr size_t kPatLen = sizeof(OwlyP2PDNSPatch::kSkipRemoveAAAAFind);
    uint8_t page[kPageSize];

    // Offset 0.
    memset(page, 0x00, sizeof(page));
    memcpy(page, OwlyP2PDNSPatch::kSkipRemoveAAAAFind, kPatLen);
    assert(OwlyP2PDNSPatch::applyPagePatches(page, sizeof(page)) ==
           OwlyP2PDNSPatch::kBitSkipRemoveAAAA);

    // Exact end of page.
    memset(page, 0x00, sizeof(page));
    memcpy(page + kPageSize - kPatLen, OwlyP2PDNSPatch::kSkipRemoveAAAAFind, kPatLen);
    assert(OwlyP2PDNSPatch::applyPagePatches(page, sizeof(page)) ==
           OwlyP2PDNSPatch::kBitSkipRemoveAAAA);

    // Truncated by 1 byte at end of page must not match or touch memory.
    memset(page, 0x00, sizeof(page));
    memcpy(page + kPageSize - kPatLen + 1, OwlyP2PDNSPatch::kSkipRemoveAAAAFind, kPatLen - 1);
    uint8_t expect[kPageSize];
    memcpy(expect, page, sizeof(page));
    assert(OwlyP2PDNSPatch::applyPagePatches(page, sizeof(page)) == 0);
    assert(memcmp(page, expect, sizeof(page)) == 0);
}

int main()
{
    testPathMatch();
    testNullAndShortBuffers();
    testPatchAndBranchTarget();
    testFailClosedOnAnyBitFlip();
    testBoundaries();
    printf("PASS OwlyP2PDNSPatch: path guard, branch target, fail-closed bit flips, boundaries, idempotency\n");
    return 0;
}
