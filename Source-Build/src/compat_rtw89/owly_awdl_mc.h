/* SPDX-License-Identifier: GPL-2.0 */
/* RTLAirLink integration and release changes dated 2026-11-21. */
#ifndef OWLY_AWDL_MC_H
#define OWLY_AWDL_MC_H
#include <stdbool.h>
#include <stdint.h>

/*
 * Multichannel AWDL: while the station is associated on a channel AWDL does
 * not use, the radio visits the social channel (6) for some of the 16 AWDL
 * slots and spends the rest with the access point, which holds our traffic
 * because we tell it we are asleep (null frame with PM=1) before each visit.
 *
 * An AWDL slot is four 16 TU availability windows (64 TU). Slot n of the
 * sequence is (aw_sequence / 4) & 15, in the clock domain we advertise.
 * Pure policy, no kernel objects: tested by tools/hosttest/selftest.c.
 */
#define OWLY_MC_AW_US 16384u
#define OWLY_MC_SLOT_US (4u * OWLY_MC_AW_US)
/* Arrive this early on the social channel. The caller passes the measured
 * switch time plus a margin (a band change takes 12-21 ms on the
 * RTL8852BE); this is the floor. */
#define OWLY_MC_LEAD_US 3000u
#define OWLY_MC_LEAD_MAX_US 25000u
#define OWLY_MC_DISCOVERY_SLOTS 4u
#define OWLY_MC_INTERACTIVE_SLOTS 8u
#define OWLY_MC_BULK_SLOTS 14u

/* Interleaved order: alternate visits so the access point never waits
 * more than one slot (64 TU) for us while we stay at or under 8 slots. */
static const uint8_t owly_mc_order[16] = {0, 8, 4, 12, 2, 10, 6, 14,
                                          1, 9, 5, 13, 3, 11, 7, 15};

/* Contiguous two-burst order for active data transfer: 14 of 16 slots
 * (0..6 and 8..14 -> 0x7F7F), leaving two 65 ms AP check slots (7 and 15,
 * once every ~524 ms). Cuts channel switches in half (8 -> 4/s) and extends
 * contiguous AWDL burst duration from 196 ms to 458 ms for QUIC ramp-up. */
static const uint8_t owly_mc_busy_order[16] = {0, 1, 2, 3, 4, 5, 6, 8,
                                               9, 10, 11, 12, 13, 14, 7, 15};

/* Choose the slots to spend on the social channel.
 * peer_slots: slots in which the followed peers are on the social channel,
 *   0 when no peer schedule is known (then every slot qualifies).
 * peers: number of AWDL peers heard recently.
 * busy: unicast AWDL data active (interactive Continuity / Clipboard).
 * bulk: sustained high-volume AWDL transfer (AirDrop / Mirroring).
 * discovering: active discovery boost (fresh sync enable or queued mDNS/MI).
 * max_slots: hard ceiling (0 = default 14; e.g. 8 via -owlymc8 / owlymcslots=8).
 *
 * Interactive unicast stays interleaved at <=8 slots (0x5555, max 65 ms AP/AWDL
 * wait) so latency-sensitive Universal Clipboard / Handoff never hit 458 ms
 * AP-blackout stalls; sustained bulk transfers escalate to contiguous two-burst
 * slots (up to 14/16, 0x7F7F) unless capped <=8 by max_slots. */
static inline uint16_t owly_mc_pick_slots_ex(uint16_t peer_slots, unsigned peers,
                                             bool busy, bool bulk,
                                             bool discovering, unsigned max_slots)
{
    unsigned cap;
    if (!max_slots || max_slots > OWLY_MC_BULK_SLOTS)
        max_slots = OWLY_MC_BULK_SLOTS;
    if (max_slots < 2u)
        max_slots = 2u;
    if (busy && bulk)
        cap = max_slots;
    else if (busy)
        cap = max_slots < OWLY_MC_INTERACTIVE_SLOTS ? max_slots : OWLY_MC_INTERACTIVE_SLOTS;
    else if (peers)
        cap = max_slots < 6u ? max_slots : 6u;
    else if (discovering)
        cap = max_slots < OWLY_MC_DISCOVERY_SLOTS ? max_slots : OWLY_MC_DISCOVERY_SLOTS;
    else
        cap = 2u;
    const uint8_t *order = (busy && bulk && cap > OWLY_MC_INTERACTIVE_SLOTS)
                               ? owly_mc_busy_order
                               : owly_mc_order;
    /* Apple needs a channel in slot 0 to use the sequence. Reserve the
     * radio there, then use the remaining budget to overlap peers. */
    uint16_t chosen = 1u;
    unsigned n = 1u;
    if (!peer_slots)
        peer_slots = 0xffffu;
    for (unsigned i = 1; i < 16u && n < cap; i++) {
        const unsigned slot = order[i];
        if (peer_slots & (1u << slot)) {
            chosen |= (uint16_t)(1u << slot);
            n++;
        }
    }
    return chosen;
}

/* Legacy 3-argument helper preserved for existing callers/tests. */
static inline uint16_t owly_mc_pick_slots(uint16_t peer_slots, unsigned peers,
                                          bool busy)
{
    return owly_mc_pick_slots_ex(peer_slots, peers, busy, busy, false, OWLY_MC_BULK_SLOTS);
}

/* Where we are in the 16-slot sequence. sequence/phase_us describe the
 * current AW (phase in [0, AW)). Returns the slot; *until_next_us is the
 * time to the next slot edge. */
static inline unsigned owly_mc_slot(uint16_t sequence, uint32_t phase_us,
                                    uint32_t *until_next_us)
{
    if (phase_us >= OWLY_MC_AW_US)
        phase_us = OWLY_MC_AW_US - 1u;
    if (until_next_us)
        *until_next_us = (3u - (sequence & 3u)) * OWLY_MC_AW_US +
                         (OWLY_MC_AW_US - phase_us);
    return (sequence / 4u) & 15u;
}

/* Should the radio be on the social channel now? True inside a chosen slot
 * and during the lead time before one. */
static inline bool owly_mc_want_social(uint16_t slots, unsigned slot,
                                       uint32_t until_next_us, uint32_t lead_us)
{
    if (slots & (1u << slot))
        return true;
    return until_next_us <= lead_us &&
           (slots & (1u << ((slot + 1u) & 15u)));
}

/* Delay until the next decision point: the lead before the next edge, or
 * just past the edge when the lead has already started. */
static inline uint32_t owly_mc_next_check_us(uint32_t until_next_us, uint32_t lead_us)
{
    if (until_next_us > lead_us + 500u)
        return until_next_us - lead_us;
    return until_next_us + 200u;
}

/* Lead from a smoothed switch time: 1/8 weight per sample, plus 2 ms. */
static inline uint32_t owly_mc_lead(uint32_t *avg_us, uint32_t sample_us)
{
    if (sample_us > OWLY_MC_LEAD_MAX_US)
        sample_us = OWLY_MC_LEAD_MAX_US;
    *avg_us = *avg_us ? *avg_us - *avg_us / 8u + sample_us / 8u : sample_us;
    uint32_t lead = *avg_us + 2000u;
    if (lead < OWLY_MC_LEAD_US)
        lead = OWLY_MC_LEAD_US;
    return lead > OWLY_MC_LEAD_MAX_US ? OWLY_MC_LEAD_MAX_US : lead;
}
#endif
