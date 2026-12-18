/* SPDX-License-Identifier: AGPL-3.0-only */
#ifndef OWLY_P2P_DNS_PATCH_HPP
#define OWLY_P2P_DNS_PATCH_HPP

#include <stddef.h>
#include <stdint.h>

namespace OwlyP2PDNSPatch {

/* Prevent un-refcounted AWDL D2D peer AAAA record removal in
 * /usr/libexec/wifip2pd on macOS 26.7.1 (25G241, x86_64 UUID
 * 5CD90F0C-572F-3CDF-91EA-8E7D2FB43718).
 *
 * Root cause:
 *  - Each Mac -> iPhone AirDrop v2 transfer opens a transient
 *    AWDLDatapathInitiator for _companion-link._tcp.local (clink-*, ~200-500 ms)
 *    and a long-lived AWDLDatapathInitiator for _asquic._udp.local (kept open
 *    until the peer stops advertising _asquic in its MIF, 24-200+ s). Both
 *    reference the same per-session randomized peer UUID hostname (*.local).
 *  - On initiator teardown (0x1000304c0), after emitting per-service
 *    "Removing SRV for %s %s:%hu", wifip2pd checks only `self.didProvideAAAA`
 *    (0x100030a91) and unconditionally emits a D2DServiceLost (TTL=0 Goodbye)
 *    for the shared peer AAAA record without refcounting other active
 *    initiators referencing the same hostname.
 *  - When clink closes after _asquic starts, mDNSResponder CacheRecordRmv
 *    triggers ReconfirmAntecedents (5000 ms) across all cached SRV records
 *    pointing to that peer hostname, evicting _asquic's 4500 s D2D SRV record
 *    while wifip2pd retains its AWDLDatapathInitiator (and skips re-emitting
 *    Providing SRV record on subsequent Starting resolve calls). Back-to-back
 *    Mac -> iPhone transfers then stall until the 45 s HELLO/ASK timeout.
 *
 * Patch safety:
 *  - Replaces `jne 0x100031066` (0f 85 cb 05 00 00) at 0x100030a95 (universal
 *    file offset 0x34a95, single 4 KB page 0x34000 offset 0xa83..0xaa1) with
 *    `jmp 0x100031066; nop` (e9 cc 05 00 00 90), reusing the compiler's own
 *    `didProvideAAAA == false` path. Destruction of `self.providedHost` runs
 *    unconditionally at 0x100031066 with zero stack or retain/release imbalance.
 *  - Per-service Removing TXT, Removing PTR, and Removing SRV Goodbyes remain
 *    intact. wifip2pd allocates a fresh random UUID hostname per peer session,
 *    and orphan D2D AAAA records expire cleanly at their 4500 s TTL.
 *  - Matches all 31 bytes verbatim including both RIP-relative field-offset
 *    displacements (0x5174f6 didProvideAAAA, 0x5174d6 providedHost) and exact
 *    branch displacement (0x05cb) so any changed wifip2pd build fails closed.
 */

static constexpr uint32_t kBitSkipRemoveAAAA = 1u << 0;
static constexpr uint32_t kAllRulesMask      = 0x1u;

static constexpr size_t kSkipRemoveAAAAOff = 18u;
static constexpr uint8_t kSkipRemoveAAAAFind[31] = {
    0x48,0x8b,0x05,0xf6,0x74,0x51,0x00, /* movq 0x5174f6(%rip), %rax */
    0x48,0x8b,0x9d,0x88,0xfe,0xff,0xff, /* movq -0x178(%rbp), %rbx   */
    0x80,0x3c,0x03,0x01,                /* cmpb $0x1, (%rbx,%rax)    */
    0x0f,0x85,0xcb,0x05,0x00,0x00,      /* jne  0x100031066          */
    0x48,0x8b,0x05,0xd6,0x74,0x51,0x00  /* movq 0x5174d6(%rip), %rax */
};
static constexpr uint8_t kSkipRemoveAAAARepl[6] = {
    0xe9,0xcc,0x05,0x00,0x00,           /* jmp  0x100031066          */
    0x90                                /* nop                       */
};

inline bool isWifip2pdPath(const char *path)
{
    static constexpr char kTarget[] = "/usr/libexec/wifip2pd";
    if (!path) return false;
    for (size_t i = 0; i < sizeof(kTarget); i++) {
        if (path[i] != kTarget[i]) return false;
    }
    return true;
}

inline uint32_t applyPagePatches(uint8_t *page, size_t pageSize, uint32_t skipMask)
{
    if (!page || pageSize < sizeof(kSkipRemoveAAAAFind)) return 0;
    if (kBitSkipRemoveAAAA & skipMask) return 0;
    const size_t limit = pageSize - sizeof(kSkipRemoveAAAAFind);
    const uint8_t firstByte = kSkipRemoveAAAAFind[0];
    for (size_t off = 0; off <= limit; off++) {
        if (page[off] != firstByte) continue;
        bool matched = true;
        for (size_t j = 1; j < sizeof(kSkipRemoveAAAAFind); j++) {
            if (page[off + j] != kSkipRemoveAAAAFind[j]) {
                matched = false;
                break;
            }
        }
        if (!matched) continue;
        for (size_t j = 0; j < sizeof(kSkipRemoveAAAARepl); j++) {
            page[off + kSkipRemoveAAAAOff + j] = kSkipRemoveAAAARepl[j];
        }
        return kBitSkipRemoveAAAA;
    }
    return 0;
}

inline uint32_t applyPagePatches(uint8_t *page, size_t pageSize)
{
    return applyPagePatches(page, pageSize, 0);
}

} // namespace OwlyP2PDNSPatch

#endif
