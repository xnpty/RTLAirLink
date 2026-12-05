/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Pure IEEE 802.11k / 802.11v / 802.11r (Mesh Roaming) frame parsing,
 * encoding, and FT key hierarchy helpers. Plain C with no Linux/kernel
 * dependencies so the userspace self-test exercises the exact production code.
 */
#ifndef _RTW89_ROAM_H
#define _RTW89_ROAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "rtw89_crypto.h"

#define RTW89_ROAM_MAX_NEIGHBORS        16u
#define RTW89_FT_R0KH_MAX_LEN           48u
#define RTW89_FT_MDID_LEN               2u
#define RTW89_FT_PMK_NAME_LEN           16u
#define RTW89_FT_IE_FIXED_LEN           82u /* mic_ctrl(2) + mic(16) + anonce(32) + snonce(32) */

/* 802.11k Radio Measurement Action codes (Category 5) */
#define RTW89_RRM_ACTION_NEIGHBOR_REQ   4u
#define RTW89_RRM_ACTION_NEIGHBOR_RESP  5u

/* 802.11v WNM Action codes (Category 10) */
#define RTW89_WNM_ACTION_BTM_QUERY      6u
#define RTW89_WNM_ACTION_BTM_REQ        7u
#define RTW89_WNM_ACTION_BTM_RESP       8u

/* 802.11v BTM Request Mode bits (IEEE 802.11-2020 9.6.13.9) */
#define RTW89_BTM_MODE_PREF_CAND_LIST   0x01u
#define RTW89_BTM_MODE_ABRIDGED         0x02u
#define RTW89_BTM_MODE_DISASSOC_IMM     0x04u
#define RTW89_BTM_MODE_BSS_TERM_INC     0x08u
#define RTW89_BTM_MODE_ESS_DISASSOC_IMM 0x10u

/* 802.11v BTM Response Status codes */
#define RTW89_BTM_STATUS_ACCEPT         0u
#define RTW89_BTM_STATUS_REJECT_UNSPEC  1u
#define RTW89_BTM_STATUS_REJECT_NO_CAND 7u

/* 802.11r FTIE subelement IDs (IEEE 802.11-2020 Table 9-257) */
#define RTW89_FTIE_SUBELEM_R1KH_ID      1u
#define RTW89_FTIE_SUBELEM_GTK          2u
#define RTW89_FTIE_SUBELEM_R0KH_ID      3u
#define RTW89_FTIE_SUBELEM_IGTK         4u

/* Neighbor Report subelement IDs */
#define RTW89_NEIGHBOR_SUBELEM_PREF     3u

/* Extended Capabilities byte 2 bit 3 = bit 19 (BSS Transition) */
#define RTW89_EXT_CAPA3_BSS_TRANSITION  0x08u

/* RRM Enabled Capabilities byte 0 bit 1 (Neighbor Report) */
#define RTW89_RRM_CAPA0_NEIGHBOR_REPORT 0x02u

struct rtw89_roam_neighbor {
    uint8_t bssid[6];
    uint32_t bssid_info;
    uint8_t op_class;
    uint8_t channel;
    uint8_t phy_type;
    uint8_t preference;         /* 0..255 (higher = more preferred; 128 default) */
    uint16_t freq;              /* MHz, 0 if unknown */
};

struct rtw89_btm_req {
    uint8_t dialog_token;
    uint8_t req_mode;
    uint16_t disassoc_timer;    /* TBTTs */
    uint8_t validity_interval;  /* TBTTs */
    uint8_t n_candidates;
    struct rtw89_roam_neighbor candidates[RTW89_ROAM_MAX_NEIGHBORS];
};

struct rtw89_ft_mdie {
    uint8_t mdid[RTW89_FT_MDID_LEN];
    uint8_t ft_capab;
};

struct rtw89_ft_ie {
    uint16_t mic_ctrl;
    uint8_t mic[16];
    uint8_t anonce[32];
    uint8_t snonce[32];
    bool has_r1kh;
    uint8_t r1kh_id[6];
    uint8_t r0kh_len;
    uint8_t r0kh_id[RTW89_FT_R0KH_MAX_LEN];
    const uint8_t *gtk_sub;
    size_t gtk_sub_len;
    const uint8_t *raw;         /* pointer to EID 55 header inside caller's IEs */
    size_t raw_len;             /* total IE length including EID + length byte */
};

static inline uint16_t rtw89_roam_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline uint32_t rtw89_roam_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Convert IEEE 802.11 Global Operating Class + Channel Number to center frequency (MHz). */
static inline uint16_t rtw89_roam_opclass_chan_to_freq(uint8_t op_class, uint8_t chan)
{
    if (!chan)
        return 0;
    /* 6 GHz Global Operating Classes (131..137) */
    if (op_class >= 131u && op_class <= 137u) {
        if (chan == 2u)
            return 5935u;
        if (chan <= 233u)
            return (uint16_t)(5950u + (uint16_t)chan * 5u);
        return 0;
    }
    /* 2.4 GHz Global Operating Classes (81..84) */
    if (op_class >= 81u && op_class <= 84u) {
        if (chan <= 13u)
            return (uint16_t)(2407u + (uint16_t)chan * 5u);
        if (chan == 14u)
            return 2484u;
        return 0;
    }
    /* 5 GHz Global Operating Classes (115..130) */
    if (op_class >= 115u && op_class <= 130u) {
        if (chan >= 32u && chan <= 177u)
            return (uint16_t)(5000u + (uint16_t)chan * 5u);
        return 0;
    }
    /* Fallback by channel number for regional/legacy operating classes. */
    if (chan <= 13u)
        return (uint16_t)(2407u + (uint16_t)chan * 5u);
    if (chan == 14u)
        return 2484u;
    if (chan >= 32u && chan <= 177u)
        return (uint16_t)(5000u + (uint16_t)chan * 5u);
    return 0;
}

/* Parse all Neighbor Report IEs (EID 52) from @ies, deduplicate by BSSID, and sort by preference. */
static inline size_t rtw89_roam_parse_neighbors(const uint8_t *ies, size_t ies_len,
                                                struct rtw89_roam_neighbor *out, size_t max_out)
{
    size_t pos = 0, count = 0;

    if (!ies || !out || !max_out)
        return 0;
    while (pos + 2u <= ies_len) {
        const uint8_t eid = ies[pos];
        const size_t elen = ies[pos + 1u];
        if (elen > ies_len - pos - 2u)
            break;
        if (eid == 52u && elen >= 13u) {
            const uint8_t *v = ies + pos + 2u;
            struct rtw89_roam_neighbor n;
            memset(&n, 0, sizeof(n));
            memcpy(n.bssid, v, 6u);
            n.bssid_info = rtw89_roam_le32(v + 6u);
            n.op_class = v[10];
            n.channel = v[11];
            n.phy_type = v[12];
            n.preference = 128u;
            n.freq = rtw89_roam_opclass_chan_to_freq(n.op_class, n.channel);

            /* Parse optional Neighbor Report subelements. */
            for (size_t sub = 13u; sub + 2u <= elen;) {
                const uint8_t sid = v[sub];
                const size_t slen = v[sub + 1u];
                if (slen > elen - sub - 2u)
                    break;
                if (sid == RTW89_NEIGHBOR_SUBELEM_PREF && slen >= 1u)
                    n.preference = v[sub + 2u];
                sub += 2u + slen;
            }

            /* Ignore zero/multicast BSSIDs. */
            if (!(n.bssid[0] & 1u) &&
                (n.bssid[0] | n.bssid[1] | n.bssid[2] | n.bssid[3] | n.bssid[4] | n.bssid[5])) {
                bool merged = false;
                for (size_t i = 0; i < count; i++) {
                    if (!memcmp(out[i].bssid, n.bssid, 6u)) {
                        if (n.preference > out[i].preference)
                            out[i] = n;
                        merged = true;
                        break;
                    }
                }
                if (!merged && count < max_out)
                    out[count++] = n;
            }
        }
        pos += 2u + elen;
    }

    /* Stable insertion sort descending by preference. */
    for (size_t i = 1; i < count; i++) {
        struct rtw89_roam_neighbor key = out[i];
        size_t j = i;
        while (j > 0 && out[j - 1u].preference < key.preference) {
            out[j] = out[j - 1u];
            j--;
        }
        out[j] = key;
    }
    return count;
}

/* Parse WNM BTM Request body starting at dialog_token (after category=10, action=7). */
static inline bool rtw89_roam_parse_btm_req(const uint8_t *body, size_t body_len,
                                            struct rtw89_btm_req *out)
{
    size_t pos;

    if (!body || !out || body_len < 5u)
        return false;
    memset(out, 0, sizeof(*out));
    out->dialog_token = body[0];
    out->req_mode = body[1];
    out->disassoc_timer = rtw89_roam_le16(body + 2u);
    out->validity_interval = body[4];
    pos = 5u;

    /* Optional BSS Termination Duration subelement (12 bytes fixed: id=4, len=10, TSF[8], dur[2]). */
    if (out->req_mode & RTW89_BTM_MODE_BSS_TERM_INC) {
        if (pos + 12u > body_len)
            return false;
        pos += 12u;
    }
    /* Optional Session Information URL (1 byte length + URL bytes). */
    if (out->req_mode & RTW89_BTM_MODE_ESS_DISASSOC_IMM) {
        if (pos + 1u > body_len)
            return false;
        const size_t url_len = body[pos];
        pos += 1u;
        if (url_len > body_len - pos)
            return false;
        pos += url_len;
    }
    if ((out->req_mode & RTW89_BTM_MODE_PREF_CAND_LIST) && pos < body_len) {
        out->n_candidates = (uint8_t)rtw89_roam_parse_neighbors(
            body + pos, body_len - pos, out->candidates, RTW89_ROAM_MAX_NEIGHBORS);
    }
    return true;
}

/* Build WNM BTM Response action body (starting with category=10, action=8). */
static inline size_t rtw89_roam_build_btm_resp(uint8_t dialog_token, uint8_t status,
                                               uint8_t bss_term_delay,
                                               const uint8_t *target_bssid,
                                               uint8_t *out, size_t out_max)
{
    const bool with_target = (status == RTW89_BTM_STATUS_ACCEPT && target_bssid != NULL);
    const size_t need = with_target ? 11u : 5u;

    if (!out || out_max < need)
        return 0;
    out[0] = 10u; /* WLAN_CATEGORY_WNM */
    out[1] = RTW89_WNM_ACTION_BTM_RESP;
    out[2] = dialog_token;
    out[3] = status;
    out[4] = bss_term_delay;
    if (with_target)
        memcpy(out + 5u, target_bssid, 6u);
    return need;
}

/* Find and parse Mobility Domain IE (EID 54, length 3). */
static inline bool rtw89_ft_parse_mdie(const uint8_t *ies, size_t ies_len,
                                       struct rtw89_ft_mdie *out)
{
    if (!ies || !out)
        return false;
    for (size_t pos = 0; pos + 2u <= ies_len;) {
        const uint8_t eid = ies[pos];
        const size_t elen = ies[pos + 1u];
        if (elen > ies_len - pos - 2u)
            break;
        if (eid == 54u && elen == 3u) {
            out->mdid[0] = ies[pos + 2u];
            out->mdid[1] = ies[pos + 3u];
            out->ft_capab = ies[pos + 4u];
            return true;
        }
        pos += 2u + elen;
    }
    return false;
}

/* Find and parse Fast BSS Transition IE (EID 55, length >= 82) and its subelements. */
static inline bool rtw89_ft_parse_ftie(const uint8_t *ies, size_t ies_len,
                                       struct rtw89_ft_ie *out)
{
    if (!ies || !out)
        return false;
    memset(out, 0, sizeof(*out));
    for (size_t pos = 0; pos + 2u <= ies_len;) {
        const uint8_t eid = ies[pos];
        const size_t elen = ies[pos + 1u];
        if (elen > ies_len - pos - 2u)
            break;
        if (eid == 55u && elen >= RTW89_FT_IE_FIXED_LEN) {
            const uint8_t *v = ies + pos + 2u;
            out->raw = ies + pos;
            out->raw_len = 2u + elen;
            out->mic_ctrl = rtw89_roam_le16(v);
            memcpy(out->mic, v + 2u, 16u);
            memcpy(out->anonce, v + 18u, 32u);
            memcpy(out->snonce, v + 50u, 32u);
            for (size_t sub = RTW89_FT_IE_FIXED_LEN; sub + 2u <= elen;) {
                const uint8_t sid = v[sub];
                const size_t slen = v[sub + 1u];
                if (slen > elen - sub - 2u)
                    break;
                const uint8_t *sv = v + sub + 2u;
                if (sid == RTW89_FTIE_SUBELEM_R1KH_ID && slen == 6u) {
                    memcpy(out->r1kh_id, sv, 6u);
                    out->has_r1kh = true;
                } else if (sid == RTW89_FTIE_SUBELEM_R0KH_ID &&
                           slen >= 1u && slen <= RTW89_FT_R0KH_MAX_LEN) {
                    memcpy(out->r0kh_id, sv, slen);
                    out->r0kh_len = (uint8_t)slen;
                } else if (sid == RTW89_FTIE_SUBELEM_GTK && slen >= 11u) {
                    out->gtk_sub = sv;
                    out->gtk_sub_len = slen;
                }
                sub += 2u + slen;
            }
            return true;
        }
        pos += 2u + elen;
    }
    return false;
}

/*
 * IEEE 802.11-2020 12.7.1.7.3:
 * R0-Key-Data = KDF-384(XXKey, "FT-R0", SSIDlen || SSID || MDID || R0KH-IDlen || R0KH-ID || S0KH-ID)
 * PMK-R0 = R0-Key-Data[0..31]
 * PMKR0Name = Truncate-128(SHA-256("FT-R0N" || R0-Key-Data[32..47]))
 */
static inline bool rtw89_ft_derive_pmk_r0(const uint8_t xxkey[32],
                                          const uint8_t *ssid, size_t ssid_len,
                                          const uint8_t mdid[2],
                                          const uint8_t *r0kh_id, size_t r0kh_len,
                                          const uint8_t s0kh_id[6],
                                          uint8_t pmk_r0[32], uint8_t pmkr0_name[16])
{
    uint8_t ctx[1u + 32u + 2u + 1u + RTW89_FT_R0KH_MAX_LEN + 6u];
    uint8_t out48[48];
    uint8_t name_in[6u + 16u];
    uint8_t hash[RTW89_SHA256_LEN];
    size_t pos = 0;

    if (!xxkey || !ssid || !ssid_len || ssid_len > 32u || !mdid ||
        !r0kh_id || !r0kh_len || r0kh_len > RTW89_FT_R0KH_MAX_LEN || !s0kh_id ||
        !pmk_r0 || !pmkr0_name)
        return false;

    ctx[pos++] = (uint8_t)ssid_len;
    memcpy(ctx + pos, ssid, ssid_len); pos += ssid_len;
    memcpy(ctx + pos, mdid, 2u); pos += 2u;
    ctx[pos++] = (uint8_t)r0kh_len;
    memcpy(ctx + pos, r0kh_id, r0kh_len); pos += r0kh_len;
    memcpy(ctx + pos, s0kh_id, 6u); pos += 6u;

    rtw89_kdf_sha256(xxkey, 32u, "FT-R0", ctx, pos, out48, sizeof(out48));
    memcpy(pmk_r0, out48, 32u);

    memcpy(name_in, "FT-R0N", 6u);
    memcpy(name_in + 6u, out48 + 32u, 16u);
    rtw89_sha256(name_in, sizeof(name_in), hash);
    memcpy(pmkr0_name, hash, 16u);

    memset(out48, 0, sizeof(out48));
    memset(name_in, 0, sizeof(name_in));
    memset(hash, 0, sizeof(hash));
    return true;
}

/*
 * IEEE 802.11-2020 12.7.1.7.4:
 * PMK-R1 = KDF-256(PMK-R0, "FT-R1", R1KH-ID || S1KH-ID)
 * PMKR1Name = Truncate-128(SHA-256("FT-R1N" || PMKR0Name || R1KH-ID || S1KH-ID))
 */
static inline void rtw89_ft_derive_pmk_r1(const uint8_t pmk_r0[32],
                                          const uint8_t pmkr0_name[16],
                                          const uint8_t r1kh_id[6],
                                          const uint8_t s1kh_id[6],
                                          uint8_t pmk_r1[32], uint8_t pmkr1_name[16])
{
    uint8_t ctx[12];
    uint8_t name_in[6u + 16u + 6u + 6u];
    uint8_t hash[RTW89_SHA256_LEN];

    memcpy(ctx, r1kh_id, 6u);
    memcpy(ctx + 6u, s1kh_id, 6u);
    rtw89_kdf_sha256(pmk_r0, 32u, "FT-R1", ctx, sizeof(ctx), pmk_r1, 32u);

    memcpy(name_in, "FT-R1N", 6u);
    memcpy(name_in + 6u, pmkr0_name, 16u);
    memcpy(name_in + 22u, r1kh_id, 6u);
    memcpy(name_in + 28u, s1kh_id, 6u);
    rtw89_sha256(name_in, sizeof(name_in), hash);
    memcpy(pmkr1_name, hash, 16u);

    memset(hash, 0, sizeof(hash));
}

/*
 * IEEE 802.11-2020 12.7.1.7.5:
 * PTK = KDF-384(PMK-R1, "FT-PTK", SNonce || ANonce || BSSID || STA-ADDR)
 * KCK = PTK[0..15], KEK = PTK[16..31], TK = PTK[32..47]
 */
static inline void rtw89_ft_derive_ptk(const uint8_t pmk_r1[32],
                                       const uint8_t snonce[32],
                                       const uint8_t anonce[32],
                                       const uint8_t bssid[6],
                                       const uint8_t sta_addr[6],
                                       uint8_t kck[16], uint8_t kek[16], uint8_t tk[16])
{
    uint8_t ctx[32u + 32u + 6u + 6u];
    uint8_t out48[48];

    memcpy(ctx, snonce, 32u);
    memcpy(ctx + 32u, anonce, 32u);
    memcpy(ctx + 64u, bssid, 6u);
    memcpy(ctx + 70u, sta_addr, 6u);
    rtw89_kdf_sha256(pmk_r1, 32u, "FT-PTK", ctx, sizeof(ctx), out48, sizeof(out48));

    memcpy(kck, out48, 16u);
    memcpy(kek, out48 + 16u, 16u);
    memcpy(tk, out48 + 32u, 16u);
    memset(out48, 0, sizeof(out48));
}

/*
 * IEEE 802.11-2020 12.8.3:
 * MIC = AES-128-CMAC(KCK, STA || BSSID || trans_seq_num || RSNIE || MDIE || FTIE(mic=0) [|| RSNXE])
 * trans_seq_num: 5 for FT Reassociation Request, 6 for FT Reassociation Response.
 */
static inline bool rtw89_ft_compute_mic(const uint8_t kck[16],
                                        const uint8_t sta_addr[6],
                                        const uint8_t bssid[6],
                                        uint8_t trans_seq_num,
                                        const uint8_t *rsnie, size_t rsnie_len,
                                        const uint8_t *mdie, size_t mdie_len,
                                        const uint8_t *ftie, size_t ftie_len,
                                        const uint8_t *rsnxe, size_t rsnxe_len,
                                        uint8_t mic_out[16])
{
    static const uint8_t zero16[16] = { 0 };
    const uint8_t *vec[9];
    size_t lens[9];
    size_t n = 0;

    if (!kck || !sta_addr || !bssid || !rsnie || !rsnie_len || !mdie || !mdie_len ||
        !ftie || ftie_len < 2u + RTW89_FT_IE_FIXED_LEN || !mic_out)
        return false;

    vec[n] = sta_addr;         lens[n++] = 6u;
    vec[n] = bssid;            lens[n++] = 6u;
    vec[n] = &trans_seq_num;   lens[n++] = 1u;
    vec[n] = rsnie;            lens[n++] = rsnie_len;
    vec[n] = mdie;             lens[n++] = mdie_len;
    /* FTIE bytes [0..3]: EID(55), len, mic_ctrl[2]; bytes [4..19] zeroed; [20..] tail. */
    vec[n] = ftie;             lens[n++] = 4u;
    vec[n] = zero16;           lens[n++] = 16u;
    vec[n] = ftie + 20u;       lens[n++] = ftie_len - 20u;
    if (rsnxe && rsnxe_len) {
        vec[n] = rsnxe;        lens[n++] = rsnxe_len;
    }

    rtw89_aes_cmac_vector(kck, n, vec, lens, mic_out);
    return true;
}

/*
 * Unwrap CCMP-128 GTK from FTIE GTK subelement (ID 2):
 * KeyInfo[2] (bits 0..1 = Key ID) || KeyLen[1] (16) || RSC[8] || AES-KW(KEK, GTK[16]).
 */
static inline bool rtw89_ft_unwrap_gtk(const uint8_t kek[16],
                                       const uint8_t *gtk_sub, size_t gtk_sub_len,
                                       int *key_idx_out, uint8_t gtk_out[16],
                                       uint64_t *rsc_out)
{
    uint8_t plain[40];
    size_t wrapped_len;

    if (!kek || !gtk_sub || !key_idx_out || !gtk_out || !rsc_out)
        return false;
    if (gtk_sub_len < 11u + 24u)
        return false;
    if (gtk_sub[2] != 16u) /* CCMP-128 only */
        return false;
    wrapped_len = gtk_sub_len - 11u;
    if ((wrapped_len % 8u) != 0 || wrapped_len < 24u || wrapped_len - 8u > sizeof(plain))
        return false;
    if (!rtw89_aes_unwrap(kek, gtk_sub + 11u, wrapped_len, plain))
        return false;

    *key_idx_out = (int)(gtk_sub[0] & 0x03u);
    *rsc_out = (uint64_t)gtk_sub[3] | ((uint64_t)gtk_sub[4] << 8) |
               ((uint64_t)gtk_sub[5] << 16) | ((uint64_t)gtk_sub[6] << 24) |
               ((uint64_t)gtk_sub[7] << 32) | ((uint64_t)gtk_sub[8] << 40);
    memcpy(gtk_out, plain, 16u);
    memset(plain, 0, sizeof(plain));
    return true;
}

#endif /* _RTW89_ROAM_H */
