/*
 * hd.h  HD rendering support (integer scale K)
 *
 * Scripts keep using 640x480 "logical" coordinates, while everything below the
 * script boundary (cmd*.c handlers, modules/Gpx handlers) works in physical
 * pixels, i.e. logical values multiplied by K. See doc/hd.md.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
*/
#ifndef __HD_H__
#define __HD_H__

#include <stdbool.h>
#include <stdint.h>

#define HD_MAX_SCALE 4

#include "ags.h"
#include "cg.h"
#include "pack.h"

// Integer scale factor (1..HD_MAX_SCALE), decided once at startup.
extern int hd_scale;
static inline int hd_k(void) { return hd_scale; }

// Logical -> physical.
static inline int hd_up(int v) { return v * hd_scale; }
// Physical -> logical (floor, also for negative values).
static inline int hd_down(int v) {
	return v >= 0 ? v / hd_scale : -((-v + hd_scale - 1) / hd_scale);
}

// Sets the scale factor. Returns false (and leaves it unchanged) if k is
// out of range.
// Test hook: called with the physical rectangle of every string drawn.
// Test option -test-notext: strings are not drawn at all.
extern bool hd_test_notext;
extern void (*hd_text_hook)(const SDL_Rect *r);

bool hd_set_scale(int k);
// Directory (relative to the game folder) holding HD CGs. Default "hd".
void hd_set_dir(const char *dir);
const char *hd_get_dir(void);

// Prints a warning (once per command name) when a command that has not been
// audited for HD rendering is executed with K > 1.
void hd_warn_unaudited(const char *name);
#define HD_UNAUDITED(name, call) do { \
	if (hd_scale > 1) hd_warn_unaudited(name); \
	call; \
} while (0)

// Enlarges a surface by an integer factor with nearest-neighbor sampling
// (pixels and alpha plane). Replaces the buffers of `sf`. Returns false on
// failure, leaving `sf` untouched.
bool sf_scale_nearest(surface_t *sf, int k);

// Same for a decoded CG (pixels, alpha plane, display offset and size).
bool cgdata_scale_nearest(cgdata *cg, int k);

// Converts a freshly decoded CG (consumed) to physical resolution: the HD file
// `hd_dir/CG<no+1>.webp|.qnt` if it exists and has the expected size, else the
// original enlarged K times (nearest). `no` is the 0-based ALD index.
cgdata *hd_load_cg(int no, cgdata *orig);

// Same, but with allow_files == false the `hd_dir` files are not consulted
// (used for a replacement original coming from a language pack).
cgdata *hd_load_cg_ex(int no, cgdata *orig, bool allow_files);

// Looks the CG up in the packs at scale K = hd_k(). If a pack holds it at that
// scale (with meta), returns it decoded directly, without touching the original
// (display offset and type from the entry meta). Otherwise returns NULL and sets
// *replaced_original when a language pack provides a replacement for the
// original, in which case the caller must pass `allow_files = false` to
// hd_load_cg_ex().
cgdata *hd_pack_cg(int no, bool *replaced_original);

// Draws the outline of a rectangle (physical coordinates) whose line is
// `hd_scale` pixels thick, growing inward. Used for 1-logical-pixel frames.
void hd_drawRectangle(int x, int y, int w, int h, int col);

#endif /* __HD_H__ */
