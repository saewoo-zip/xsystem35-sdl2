/*
 * preload.h  Background decoding of the HD CGs held by the packs
 *
 * After the packs open, worker threads decode every CG that hd_pack_cg()
 * would decode directly (see hd_cg.c), so that loader() finds it in memory.
 * Everything except the workers' decode runs on the main thread.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
*/
#ifndef __PRELOAD_H__
#define __PRELOAD_H__

#include <stdbool.h>
#include <stdint.h>
#include "cg.h"
#include "pack.h"

// Result of hd_decode_pack_cg().
enum { HD_DECODE_OK, HD_DECODE_FAILED, HD_DECODE_BAD_SIZE };
typedef struct {
	int code;
	int w, h;   // decoded size (HD_DECODE_BAD_SIZE)
} hd_decode_err;

// Pure decode of a pack hit of scale k (hd_cg.c); thread-safe. Returns NULL on
// failure with *err set; hd_decode_warn() logs it (main thread).
cgdata *hd_decode_pack_cg(const pack_hit *hit, int k, hd_decode_err *err);
void hd_decode_warn(int no, const pack_hit *hit, int k, const hd_decode_err *err);

// Budget in MiB (-preload-mb). 0 turns preload off. Call before preload_start().
void preload_set_budget_mb(int mb);
// Starts the workers. Needs hd_k() > 1, the packs and cg_init() done.
void preload_start(void);
// Moves finished decodes into the store. Never blocks. Main thread.
void preload_drain(void);
// Returns the preloaded CG `no` with refcnt incremented (it stays `cached`, so
// release_cg() does not free it), or NULL if the normal path must be used. May
// decode on the calling thread or wait for a worker; *instant is set when it
// was already in the store. Main thread.
cgdata *preload_get(int no, bool *instant);
// The pack layers changed (language switch): rebuild the jobs, keeping the
// entries whose payload is unchanged.
void preload_relayer(void);
// Stops the workers, prints the statistics (XSYS35_PRELOAD_STATS=1), frees the store.
void preload_shutdown(void);
// Gives back a CG from preload_get() (frees it if its entry was dropped meanwhile).
void preload_release(cgdata *cg);
// Time accounting of one CG load that missed the CG cache: preload_clock() at
// the start, preload_note_load() at the end. `hit` = served from the store.
uint64_t preload_clock(void);
void preload_note_load(uint64_t t0, bool hit);
// -test-preload: waits for every job, compares the store with fresh decodes
// and returns the number of failures.
int preload_selftest(void);

#endif /* __PRELOAD_H__ */
