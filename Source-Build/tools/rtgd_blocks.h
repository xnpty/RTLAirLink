/* SPDX-License-Identifier: AGPL-3.0-only */
#ifndef RTGD_BLOCKS_H
#define RTGD_BLOCKS_H

#include <stdint.h>

/* Owned by the single-threaded rtgd loop. No extra worker, service or IPC. */
void rtgd_blocks_tick(uint64_t now_ms, void (*log_fn)(const char *, ...));
void rtgd_blocks_stop(void);
int rtgd_blocks_check(void);

#endif
