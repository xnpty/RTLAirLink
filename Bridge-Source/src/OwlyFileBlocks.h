/* SPDX-License-Identifier: AGPL-3.0-only */
#ifndef OWLY_FILE_BLOCKS_H
#define OWLY_FILE_BLOCKS_H

#include <stdbool.h>
#include <stdint.h>

/* Intel Tahoe uses 4 KiB VM pages. In issue #4 APFS verifies four
 * together. Record file offsets from the pager, including the fat slice
 * offset. No addresses, vnodes or code bytes cross the IORegistry boundary.
 * Each word is one aligned block start with a file ID in its low bits. */
#define OWLY_FILE_BLOCKS_KEY "OwlyEB1FileBlocksV1"
enum {
    OWLY_FILE_BLUETOOTHD = 1,
    OWLY_FILE_WIFIP2PD = 2,
    OWLY_VM_PAGE_BYTES = 4096,
    OWLY_FILE_BLOCK_BYTES = 16384,
    OWLY_MAX_FILE_BLOCKS = 16
};
struct owly_file_blocks {
    uint32_t entries[OWLY_MAX_FILE_BLOCKS];
    uint32_t overflow;
};

static inline uint32_t owly_block_start(uint32_t entry)
{
    return entry & ~(uint32_t)(OWLY_FILE_BLOCK_BYTES - 1);
}

static inline uint32_t owly_block_file(uint32_t entry)
{
    return entry & (OWLY_FILE_BLOCK_BYTES - 1);
}

/* Only use a positive, untainted verdict for an executable page. */
static inline bool owly_valid_code_page(const int *valid, const int *tainted, const int *nx)
{
    /* XNU reports a single 4K subpage or VMP_CS_ALL_TRUE (0xf). */
    return valid && (*valid == 1 || *valid == 0xf) && tainted && !*tainted && nx && !*nx;
}

/* Insert from the validation callback. Slots never move or become empty.
 * If another CPU wins the same slot, recheck its value before advancing. */
static inline void owly_note_block(struct owly_file_blocks *blocks, uint32_t file, uint64_t offset)
{
    if ((file != OWLY_FILE_BLUETOOTHD && file != OWLY_FILE_WIFIP2PD) ||
        offset > UINT32_MAX || (offset & (OWLY_VM_PAGE_BYTES - 1))) {
        __atomic_store_n(&blocks->overflow, 1u, __ATOMIC_RELAXED);
        return;
    }
    const uint32_t entry = owly_block_start((uint32_t)offset) | file;
    for (unsigned i = 0; i < OWLY_MAX_FILE_BLOCKS; ++i) {
        uint32_t seen = __atomic_load_n(&blocks->entries[i], __ATOMIC_RELAXED);
        if (seen == 0 && __atomic_compare_exchange_n(&blocks->entries[i], &seen, entry,
                false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) return;
        if (seen == entry) return;
    }
    __atomic_store_n(&blocks->overflow, 1u, __ATOMIC_RELAXED);
}

static inline struct owly_file_blocks owly_snapshot_blocks(const struct owly_file_blocks *source)
{
    struct owly_file_blocks snapshot;
    for (unsigned i = 0; i < OWLY_MAX_FILE_BLOCKS; ++i)
        snapshot.entries[i] = __atomic_load_n(&source->entries[i], __ATOMIC_RELAXED);
    snapshot.overflow = __atomic_load_n(&source->overflow, __ATOMIC_RELAXED);
    return snapshot;
}

#endif
