/*
 * hd_cg.c  HD rendering support (integer scale K): CG loading and drawing
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
*/

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sdl_compat.h"
#include "portab.h"
#include "system.h"
#include "ags.h"
#include "cg.h"
#include "qnt.h"
#include "hd.h"
#include "pack.h"
#include "preload.h"
#include "ald_manager.h"
#ifdef HAVE_WEBP
#include "webp.h"
#endif

// Reads a whole file; the path is UTF-8. Returns NULL if it cannot be read.
static uint8_t *read_whole_file(const char *path, size_t *size_out) {
	SDL_IOStream *io = SDL_IOFromFile(path, "rb");
	if (!io)
		return NULL;
	int64_t size = SDL_GetIOSize(io);
	uint8_t *buf = size > 0 ? malloc(size + 16) : NULL;
	if (buf) {
		if (SDL_ReadIO(io, buf, size) != (size_t)size) {
			free(buf);
			buf = NULL;
		} else {
			memset(buf + size, 0, 16);
			*size_out = size;
		}
	}
	SDL_CloseIO(io);
	return buf;
}

// Loads an HD replacement of CG `no` (0-based), or NULL if there is none or
// it does not fit `orig`.
static cgdata *load_hd_file(int no, const cgdata *orig, int k) {
	char path[1024];
	cgdata *cg = NULL;
	bool found = false;
	static const char *exts[] = {"webp", "qnt"};

	for (int i = 0; i < 2 && !cg; i++) {
		snprintf(path, sizeof(path), "%s/CG%04d.%s", hd_get_dir(), no + 1, exts[i]);
		size_t size;
		uint8_t *data = read_whole_file(path, &size);
		if (!data)
			continue;
		found = true;
		if (i == 0) {
#ifdef HAVE_WEBP
			if (webp_checkfmt(data))
				cg = cgdata_from_webp(data, size);
#endif
		} else if (qnt_checkfmt(data)) {
			cg = qnt_extract(data);
		}
		free(data);
		if (!cg)
			WARNING("HD: cannot decode %s", path);
	}
	if (!cg) {
		if (found)
			WARNING("HD: CG %d: falling back to the original", no + 1);
		return NULL;
	}
	if (cg->width != orig->width * k || cg->height != orig->height * k) {
		WARNING("HD: %s is %dx%d, expected %dx%d (original %dx%d x %d); falling back",
			path, cg->width, cg->height, orig->width * k, orig->height * k,
			orig->width, orig->height, k);
		cgdata_free(cg);
		return NULL;
	}
	// The display offset and type always come from the original CG.
	cg->type = orig->type;
	cg->x = orig->x * k;
	cg->y = orig->y * k;
	return cg;
}

// Converts a freshly decoded CG (which is consumed) to physical resolution:
// the HD file if there is one, otherwise the original enlarged K times with
// nearest-neighbor sampling.
cgdata *hd_load_cg_ex(int no, cgdata *orig, bool allow_files) {
	int k = hd_k();
	if (k == 1 || !orig)
		return orig;

	// Only true-color CGs can be replaced; 8-bit ones are palette images or
	// alpha maps whose semantics a color image could not keep.
	if (allow_files && orig->depth > 8) {
		cgdata *hd = load_hd_file(no, orig, k);
		if (hd) {
			cgdata_free(orig);
			return hd;
		}
	}
	if (!cgdata_scale_nearest(orig, k))
		NOMEMERR();
	return orig;
}

cgdata *hd_load_cg(int no, cgdata *orig) {
	return hd_load_cg_ex(no, orig, true);
}

// Decodes the payload of a pack hit of scale k directly (the original CG is
// not decoded). Pure: no statistics, no logging, no shared state, so it may
// run on a preload worker. Returns NULL on failure with *err filled in.
cgdata *hd_decode_pack_cg(const pack_hit *hit, int k, hd_decode_err *err) {
	cgdata *cg = NULL;
	uint8_t *data = (uint8_t *)hit->data;
	err->code = HD_DECODE_OK;
	if (hit->size >= 12 && qnt_checkfmt(data)) {
		cg = qnt_extract(data);
	}
#ifdef HAVE_WEBP
	else if (hit->size >= 12 && webp_checkfmt(data)) {
		cg = cgdata_from_webp(data, hit->size);
	}
#endif
	if (!cg) {
		err->code = HD_DECODE_FAILED;
		return NULL;
	}
	if (cg->width != hit->w * k || cg->height != hit->h * k) {
		err->code = HD_DECODE_BAD_SIZE;
		err->w = cg->width;
		err->h = cg->height;
		cgdata_free(cg);
		return NULL;
	}
	cg->type = hit->cgtype;
	cg->x = hit->x * k;
	cg->y = hit->y * k;
	return cg;
}

void hd_decode_warn(int no, const pack_hit *hit, int k, const hd_decode_err *err) {
	if (err->code == HD_DECODE_FAILED)
		WARNING("HD: CG %d: cannot decode the entry of %s; falling back", no + 1, hit->pack_name);
	else if (err->code == HD_DECODE_BAD_SIZE)
		WARNING("HD: CG %d: %s is %dx%d, expected %dx%d (x%d); falling back", no + 1, hit->pack_name,
			err->w, err->h, hit->w * k, hit->h * k, k);
}

static cgdata *hd_load_cg_from_pack(int no, const pack_hit *hit, int k) {
	hd_decode_err err;
	cgdata *cg = hd_decode_pack_cg(hit, k, &err);
	if (!cg)
		hd_decode_warn(no, hit, k, &err);
	return cg;
}

void hd_drawRectangle(int x, int y, int w, int h, int col) {
	for (int i = 0; i < hd_k() && w > 0 && h > 0; i++) {
		ags_drawRectangle(x + i, y + i, w, h, col);
		w -= 2;
		h -= 2;
	}
}

cgdata *hd_pack_cg(int no, bool *replaced_original) {
	*replaced_original = false;
	int k = hd_k();
	pack_hit hit;
	if (k == 1 || !pack_lookup(DRIFILE_CG, no, k, &hit))
		return NULL;
	if (hit.scale == k && hit.meta_valid && hit.depth > 8) {
		cgdata *cg = hd_load_cg_from_pack(no, &hit, k);
		if (cg) {
			pack_count_hd_direct();
			return cg;
		}
	}
	// A language pack that has this CG replaces the Japanese lettering: the
	// -hddir file and the common packs must not cover it.
	*replaced_original = hit.from_lang;
	return NULL;
}
