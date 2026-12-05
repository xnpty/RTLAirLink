/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Fast boot regulatory country adoption helpers for RTLAirLinkNative.
 *
 * Pure freestanding C++ (no IOKit/macOS kernel dependencies) so the exact same
 * validation, IEEE 802.11d Country IE (EID 7) parsing, and strict-majority
 * scan voting logic is unit-tested on the host under ASan/UBSan.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

static inline bool rtw89NormalizeCountryAlpha2(const char raw[2], char out[2])
{
    if (!raw || !out)
        return false;
    char a = raw[0];
    char b = raw[1];
    if (a >= 'a' && a <= 'z')
        a = static_cast<char>(a - 'a' + 'A');
    if (b >= 'a' && b <= 'z')
        b = static_cast<char>(b - 'a' + 'A');
    if (a < 'A' || a > 'Z' || b < 'A' || b > 'Z')
        return false;
    /* Reject ISO 3166-1 user-assigned / Apple unset placeholders:
     * "ZZ" (macOS unset), "AA", "QM".."QZ", and "XA".."XZ" ("XX", "XZ", etc.). */
    if (a == 'X' || (a == 'Z' && b == 'Z') || (a == 'A' && b == 'A') ||
        (a == 'Q' && b >= 'M' && b <= 'Z'))
        return false;
    out[0] = a;
    out[1] = b;
    return true;
}

static inline bool rtw89ValidCountryAlpha2(const char raw[2])
{
    char tmp[2];
    return rtw89NormalizeCountryAlpha2(raw, tmp);
}

/*
 * Parse IEEE 802.11d Country Information Element (Element ID 7).
 * Requires at least the 3-octet Country String (2-octet alpha2 + environment).
 */
static inline bool rtw89ExtractCountryIe(const uint8_t *ies, size_t len, char out[2])
{
    if (!ies || !out)
        return false;
    for (size_t pos = 0; pos + 2 <= len; ) {
        const uint8_t eid = ies[pos];
        const size_t ieLen = ies[pos + 1];
        if (ieLen > len - pos - 2)
            break;
        if (eid == 7 && ieLen >= 3) {
            const char raw[2] = {
                static_cast<char>(ies[pos + 2]),
                static_cast<char>(ies[pos + 3]),
            };
            if (rtw89NormalizeCountryAlpha2(raw, out))
                return true;
        }
        pos += 2 + ieLen;
    }
    return false;
}

/*
 * Strict-majority 802.11d country voter across distinct cached BSSIDs.
 * Requires >= 2 APs and strictly > 50% of all APs advertising a valid country,
 * preventing a single misconfigured neighbor AP from unlocking prohibited 5 GHz
 * channels (e.g. U-NII-3 in TR/JP/IL/ETSI) before association.
 */
struct Rtw89CountryVoter {
    static constexpr unsigned int kMaxCountries = 16;
    struct Entry {
        char cc[2];
        uint16_t count;
    };
    Entry entries[kMaxCountries] = {};
    unsigned int used = 0;
    unsigned int total = 0;

    void add(const char raw[2])
    {
        char cc[2];
        if (!rtw89NormalizeCountryAlpha2(raw, cc))
            return;
        total++;
        for (unsigned int i = 0; i < used; i++) {
            if (entries[i].cc[0] == cc[0] && entries[i].cc[1] == cc[1]) {
                entries[i].count++;
                return;
            }
        }
        if (used < kMaxCountries) {
            entries[used].cc[0] = cc[0];
            entries[used].cc[1] = cc[1];
            entries[used].count = 1;
            used++;
        }
    }

    void addFromIes(const uint8_t *ies, size_t len)
    {
        char cc[2];
        if (rtw89ExtractCountryIe(ies, len, cc))
            add(cc);
    }

    bool winner(char out[2]) const
    {
        if (!out || total < 2)
            return false;
        unsigned int bestIdx = 0;
        unsigned int bestCount = 0;
        for (unsigned int i = 0; i < used; i++) {
            if (entries[i].count > bestCount) {
                bestCount = entries[i].count;
                bestIdx = i;
            }
        }
        if (bestCount < 2 || bestCount * 2 <= total)
            return false;
        out[0] = entries[bestIdx].cc[0];
        out[1] = entries[bestIdx].cc[1];
        return true;
    }
};
