/* SPDX-License-Identifier: GPL-2.0 */
#ifndef OWLY_AWDL_HT_H
#define OWLY_AWDL_HT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Legacy4C GET154: version followed by the complete EID45/length26 IE.
 * getHtCapabilityIE copies bytes 4..31, then builds AWDL TLV7 from the
 * capability body (skipping EID/length). Returning just the 26-byte body
 * shifts the MCS map and prevents remote peers from enabling their cache.
 * Legacy4C GET214: version followed by the complete EID191/length12 VHT IE
 * (bytes 4..17, total 18 bytes).
 */
#define OWLY_AWDL_HT_REPLY_BYTES 32u
#define OWLY_AWDL_VHT_REPLY_BYTES 18u
#define OWLY_AWDL_HE_REPLY_BYTES 40u
static inline bool owly_awdl_build_ht_full(void *output, size_t capacity,
                                           uint16_t rx_mcs, uint8_t ampdu_factor,
                                           uint8_t ampdu_density, uint16_t cap_info)
{
    if (!output || capacity < OWLY_AWDL_HT_REPLY_BYTES || !(uint8_t)rx_mcs ||
        ampdu_factor > 3u || ampdu_density > 7u) return false;
    uint8_t reply[OWLY_AWDL_HT_REPLY_BYTES] = {0};
    /* Preserve safe HT capabilities supported by both radio and AWDL:
     * LDPC (0x0001), 40 MHz (0x0002), SMPS disabled (0x000c),
     * SGI20 (0x0020), SGI40 (0x0040), TX_STBC (0x0080), RX_STBC_1 (0x0100). */
    const uint16_t safe_cap = (uint16_t)((cap_info & 0x01e3u) | 0x000cu);
    reply[0] = 1;             /* APPLE80211_VERSION, little endian */
    reply[4] = 45; reply[5] = 26;
    reply[6] = (uint8_t)safe_cap;
    reply[7] = (uint8_t)(safe_cap >> 8);
    reply[8] = (uint8_t)((ampdu_factor & 3u) | ((ampdu_density & 7u) << 2));
    reply[9] = (uint8_t)rx_mcs;
    reply[10] = (uint8_t)(rx_mcs >> 8);
    reply[21] = 1;          /* TX MCS set defined and equal to RX */
    memcpy(output, reply, sizeof(reply));
    return true;
}

static inline bool owly_awdl_build_ht(void *output, size_t capacity,
                                     uint8_t rx_mcs0, uint8_t ampdu_density)
{
    return owly_awdl_build_ht_full(output, capacity, rx_mcs0, 0u, ampdu_density, 0x000cu);
}

static inline bool owly_awdl_build_vht(void *output, size_t capacity,
                                       uint32_t vht_cap_info,
                                       uint16_t rx_mcs_map, uint16_t tx_mcs_map)
{
    if (!output || capacity < OWLY_AWDL_VHT_REPLY_BYTES ||
        (rx_mcs_map & 3u) == 3u || (tx_mcs_map & 3u) == 3u)
        return false;
    /* Keep safe 80 MHz VHT capability bits:
     * MAX_MPDU (0x3, capped at 7991=1), RXLDPC (0x10), SGI80 (0x20),
     * TXSTBC (0x80), RXSTBC_1 (0x100), MAX_AMPDU_EXP (0x03800000).
     * Never advertise 160/80+80 MHz or beamforming on AWDL. */
    uint32_t max_mpdu = vht_cap_info & 3u;
    if (max_mpdu > 1u) max_mpdu = 1u; /* 7991 bytes */
    uint32_t safe_cap = max_mpdu |
                        (vht_cap_info & (0x00000010u | 0x00000020u | 0x00000080u | 0x03800000u));
    if (vht_cap_info & 0x00000700u)
        safe_cap |= 0x00000100u; /* RX_STBC_1 */
    uint8_t reply[OWLY_AWDL_VHT_REPLY_BYTES] = {0};
    reply[0] = 1;             /* APPLE80211_VERSION, little endian */
    reply[4] = 191;           /* WLAN_EID_VHT_CAPABILITY (0xbf) */
    reply[5] = 12;            /* IE length = 12 */
    reply[6] = (uint8_t)safe_cap;
    reply[7] = (uint8_t)(safe_cap >> 8);
    reply[8] = (uint8_t)(safe_cap >> 16);
    reply[9] = (uint8_t)(safe_cap >> 24);
    reply[10] = (uint8_t)rx_mcs_map;
    reply[11] = (uint8_t)(rx_mcs_map >> 8);
    /* bytes 12..13: rx_highest = 0 */
    reply[14] = (uint8_t)tx_mcs_map;
    reply[15] = (uint8_t)(tx_mcs_map >> 8);
    /* bytes 16..17: tx_highest = 0 */
    memcpy(output, reply, sizeof(reply));
    return true;
}

/* macOS Tahoe AppleBCMWLANCore::getHE_CAPABILITY / wifip2pd GET570 (0x23a) ABI:
 * 40-byte struct (0x28):
 *   +0x00..+0x03: APPLE80211_VERSION (1, LE)
 *   +0x08..+0x0d: HE MAC capability info (6 bytes)
 *   +0x0e:        7-bit Channel Width Set (phy_cap_info[0] >> 1; bit1=80MHz, bit2=160MHz)
 *   +0x0f..+0x18: HE PHY capability info bytes 1..10
 *   +0x1a..+0x1b: rx_mcs_80 (LE)
 *   +0x1c..+0x1d: tx_mcs_80 (LE, decoded by wifip2pd at +0x1c)
 *   +0x1e..+0x25: rx/tx MCS maps for 160 / 80+80 MHz (0xffff when capped to 80 MHz)
 */
static inline bool owly_awdl_build_he(void *output, size_t capacity,
                                      const uint8_t mac_cap[6],
                                      const uint8_t phy_cap[11],
                                      uint16_t rx_mcs_80, uint16_t tx_mcs_80)
{
    if (!output || capacity < OWLY_AWDL_HE_REPLY_BYTES || !mac_cap || !phy_cap ||
        (rx_mcs_80 & 3u) == 3u || (tx_mcs_80 & 3u) == 3u)
        return false;
    uint8_t reply[OWLY_AWDL_HE_REPLY_BYTES] = {0};
    reply[0] = 1;             /* APPLE80211_VERSION, little endian */
    memcpy(reply + 0x08, mac_cap, 6u);
    /* Preserve safe 80 MHz channel width bits (bit0=40MHz 2.4G, bit1=40/80MHz 5G,
     * bit5=242-tone RU 5G); never claim 160 or 80+80 MHz on AWDL. */
    reply[0x0e] = (uint8_t)((phy_cap[0] >> 1) & 0x23u);
    if (!(reply[0x0e] & 0x02u) && (phy_cap[0] & 0x04u))
        reply[0x0e] |= 0x02u;
    memcpy(reply + 0x0f, phy_cap + 1, 10u);
    reply[0x1a] = (uint8_t)rx_mcs_80;
    reply[0x1b] = (uint8_t)(rx_mcs_80 >> 8);
    reply[0x1c] = (uint8_t)tx_mcs_80;
    reply[0x1d] = (uint8_t)(tx_mcs_80 >> 8);
    /* 160 MHz and 80+80 MHz unsupported on RTL8852BE / AWDL 80 MHz. */
    memset(reply + 0x1e, 0xff, 8u);
    memcpy(output, reply, sizeof(reply));
    return true;
}
#endif
