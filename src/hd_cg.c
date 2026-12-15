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

#ifdef HAVE_WEBP
// Converts a decoded WebP (ARGB8888 or XRGB8888) to a 24-bit cgdata.
static cgdata *cgdata_from_webp(uint8_t *data, size_t size) {
	SDL_Surface *sf = webp_extract(data, size);
	if (!sf)
		return NULL;
	cgdata *cg = calloc(1, sizeof(cgdata));
	cg->type = ALCG_QNT;
	cg->width = sf->w;
	cg->height = sf->h;
	cg->depth = 24;
	cg->pic = malloc((size_t)sf->w * sf->h * 3);

	SDL_Surface *dst = sdl_CreateSurfaceFrom(sf->w, sf->h, SDL_PIXELFORMAT_RGB24, cg->pic, sf->w * 3);
	SDL_SetSurfaceBlendMode(sf, SDL_BLENDMODE_NONE);
	SDL_BlitSurface(sf, NULL, dst, NULL);
	SDL_DestroySurface(dst);

	if (SDL_ISPIXELFORMAT_ALPHA(sdl_SurfaceFormat(sf))) {
		cg->alpha = malloc((size_t)sf->w * sf->h);
		for (int y = 0; y < sf->h; y++) {
			uint8_t *sp = ALPHA_AT(sf, 0, y);
			uint8_t *dp = cg->alpha + (size_t)y * sf->w;
			for (int x = 0; x < sf->w; x++, sp += 4)
				dp[x] = *sp;
		}
	}
	SDL_DestroySurface(sf);
	return cg;
}
#endif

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
cgdata *hd_load_cg(int no, cgdata *orig) {
	int k = hd_k();
	if (k == 1 || !orig)
		return orig;

	// Only true-color CGs can be replaced; 8-bit ones are palette images or
	// alpha maps whose semantics a color image could not keep.
	if (orig->depth > 8) {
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

void hd_drawRectangle(int x, int y, int w, int h, int col) {
	for (int i = 0; i < hd_k() && w > 0 && h > 0; i++) {
		ags_drawRectangle(x + i, y + i, w, h, col);
		w -= 2;
		h -= 2;
	}
}
