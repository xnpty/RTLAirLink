/* SPDX-License-Identifier: GPL-2.0 */
#include "rtw89_country_vote.hpp"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_alpha2_validation(void)
{
    char out[2] = {0, 0};

    assert(rtw89NormalizeCountryAlpha2("VN", out) && out[0] == 'V' && out[1] == 'N');
    assert(rtw89NormalizeCountryAlpha2("vn", out) && out[0] == 'V' && out[1] == 'N');
    assert(rtw89NormalizeCountryAlpha2("us", out) && out[0] == 'U' && out[1] == 'S');
    assert(rtw89NormalizeCountryAlpha2("JP", out) && out[0] == 'J' && out[1] == 'P');
    assert(rtw89NormalizeCountryAlpha2("TR", out) && out[0] == 'T' && out[1] == 'R');
    assert(rtw89NormalizeCountryAlpha2("IL", out) && out[0] == 'I' && out[1] == 'L');
    assert(rtw89NormalizeCountryAlpha2("DE", out) && out[0] == 'D' && out[1] == 'E');
    assert(rtw89NormalizeCountryAlpha2("ZA", out) && out[0] == 'Z' && out[1] == 'A');
    assert(rtw89NormalizeCountryAlpha2("EU", out) && out[0] == 'E' && out[1] == 'U');
    assert(rtw89NormalizeCountryAlpha2("QA", out) && out[0] == 'Q' && out[1] == 'A');

    /* Reject placeholders, world domain, Apple X* codes, and invalid bytes. */
    assert(!rtw89ValidCountryAlpha2("00"));
    assert(!rtw89ValidCountryAlpha2("ZZ"));
    assert(!rtw89ValidCountryAlpha2("zz"));
    assert(!rtw89ValidCountryAlpha2("XX"));
    assert(!rtw89ValidCountryAlpha2("XZ"));
    assert(!rtw89ValidCountryAlpha2("X0"));
    assert(!rtw89ValidCountryAlpha2("X2"));
    assert(!rtw89ValidCountryAlpha2("x2"));
    assert(!rtw89ValidCountryAlpha2("AA"));
    assert(!rtw89ValidCountryAlpha2("QM"));
    assert(!rtw89ValidCountryAlpha2("QZ"));
    assert(!rtw89ValidCountryAlpha2("Q2"));
    assert(!rtw89ValidCountryAlpha2("E0"));
    assert(!rtw89ValidCountryAlpha2("  "));
    assert(!rtw89ValidCountryAlpha2("\0\0"));
    assert(!rtw89NormalizeCountryAlpha2(nullptr, out));
    assert(!rtw89NormalizeCountryAlpha2("VN", nullptr));
}

static void test_country_ie_parsing(void)
{
    char out[2] = {0, 0};

    /* SSID IE (eid=0, len=4) + Country IE (eid=7, len=6, "VN " + 1 triplet). */
    const uint8_t valid_ies[] = {
        0, 4, 'T', 'e', 's', 't',
        7, 6, 'V', 'N', ' ', 1, 13, 20,
    };
    assert(rtw89ExtractCountryIe(valid_ies, sizeof(valid_ies), out));
    assert(out[0] == 'V' && out[1] == 'N');

    /* Minimal 3-byte Country String IE. */
    const uint8_t min_ie[] = { 7, 3, 'd', 'e', ' ' };
    assert(rtw89ExtractCountryIe(min_ie, sizeof(min_ie), out));
    assert(out[0] == 'D' && out[1] == 'E');

    /* Placeholder Country IE ("XX ") followed by nothing -> reject. */
    const uint8_t placeholder_ie[] = { 7, 6, 'X', 'X', ' ', 1, 11, 20 };
    assert(!rtw89ExtractCountryIe(placeholder_ie, sizeof(placeholder_ie), out));

    /* Truncated IE length exceeding buffer -> must not overread. */
    const uint8_t trunc_ie[] = { 7, 10, 'U', 'S', ' ' };
    assert(!rtw89ExtractCountryIe(trunc_ie, sizeof(trunc_ie), out));

    /* Too-short Country IE (len=2) -> reject. */
    const uint8_t short_ie[] = { 7, 2, 'U', 'S' };
    assert(!rtw89ExtractCountryIe(short_ie, sizeof(short_ie), out));

    /* Preceding IE truncated -> stop cleanly. */
    const uint8_t bad_prev[] = { 0, 50, 'A', 'B', 7, 6, 'U', 'S', ' ', 1, 11, 20 };
    assert(!rtw89ExtractCountryIe(bad_prev, sizeof(bad_prev), out));

    assert(!rtw89ExtractCountryIe(nullptr, 10, out));
    assert(!rtw89ExtractCountryIe(valid_ies, 0, out));
}

static void test_strict_majority_voter(void)
{
    char out[2] = {0, 0};

    /* Single AP must NOT adopt before association (prevents 1 rogue AP). */
    {
        Rtw89CountryVoter v;
        v.add("US");
        assert(!v.winner(out));
    }

    /* 2 agreeing APs -> adopt. */
    {
        Rtw89CountryVoter v;
        v.add("VN");
        v.add("VN");
        assert(v.winner(out) && out[0] == 'V' && out[1] == 'N');
    }

    /* 1-vs-1 conflict -> reject. */
    {
        Rtw89CountryVoter v;
        v.add("VN");
        v.add("US");
        assert(!v.winner(out));
    }

    /* 2-vs-1 strict majority -> adopt. */
    {
        Rtw89CountryVoter v;
        v.add("VN");
        v.add("US");
        v.add("vn");
        assert(v.winner(out) && out[0] == 'V' && out[1] == 'N');
    }

    /* 3-vs-1 strict majority (observed live boot case) -> adopt. */
    {
        Rtw89CountryVoter v;
        v.add("VN");
        v.add("US");
        v.add("VN");
        v.add("VN");
        assert(v.winner(out) && out[0] == 'V' && out[1] == 'N');
    }

    /* 2-vs-2 tie -> reject. */
    {
        Rtw89CountryVoter v;
        v.add("TR");
        v.add("US");
        v.add("TR");
        v.add("US");
        assert(!v.winner(out));
    }

    /* 2-vs-1-vs-1 plurality without >50% -> reject. */
    {
        Rtw89CountryVoter v;
        v.add("US");
        v.add("US");
        v.add("TR");
        v.add("DE");
        assert(!v.winner(out));
    }

    /* Placeholders ignored and do not dilute real votes. */
    {
        Rtw89CountryVoter v;
        v.add("ZZ");
        v.add("XX");
        v.add("00");
        v.add("JP");
        v.add("JP");
        assert(v.winner(out) && out[0] == 'J' && out[1] == 'P');
    }

    /* Overflow past kMaxCountries still counts total accurately (cannot falsely win). */
    {
        Rtw89CountryVoter v;
        const char *codes[] = {
            "AT", "BE", "BG", "CH", "CY", "CZ", "DE", "DK",
            "EE", "ES", "FI", "FR", "GB", "GR", "HR", "HU",
            "IE", "IS", "IT", "LT",
        };
        v.add("US");
        v.add("US");
        for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); i++)
            v.add(codes[i]);
        assert(!v.winner(out));
    }
}

int main(void)
{
    test_alpha2_validation();
    test_country_ie_parsing();
    test_strict_majority_voter();
    printf("country_vote_test: OK\n");
    return 0;
}
