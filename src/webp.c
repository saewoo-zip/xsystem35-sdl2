/*
 * Copyright (C) 2021 kichikuou <KichikuouChrome@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
*/

#include "sdl_compat.h"
#include <webp/decode.h>

#include "system.h"
#include "webp.h"
#include "cg.h"
#include "ags.h"
#include "dri.h"
#include "ald_manager.h"
#include "LittleEndian.h"

bool webp_checkfmt(uint8_t *data) {
	if (data[0] != 'R' || data[1] != 'I' || data[2] != 'F' || data[3] != 'F')
		return false;
	if (data[8] != 'W' || data[9] != 'E' || data[10] != 'B' || data[11] != 'P')
		return false;
	return true;
}

static int get_base_cg(uint8_t *data, size_t size) {
	// Skip 'NULL' chunk if any.
	if (size >= 12 &&
		data[size-12] == 'N' &&
		data[size-11] == 'U' &&
		data[size-10] == 'L' &&
		data[size-9] == 'L' &&
		LittleEndian_getDW(data, size - 8) == 4) {
		size -= 12;
	}

	if (size >= 12 &&
		data[size-12] == 'O' &&
		data[size-11] == 'V' &&
		data[size-10] == 'E' &&
		data[size-9] == 'R' &&
		LittleEndian_getDW(data, size - 8) == 4) {
		return LittleEndian_getDW(data, size - 4);
	}
	return 0;
}

bool webp_has_base(const uint8_t *data, size_t size) {
	return get_base_cg((uint8_t *)data, size) != 0;
}

SDL_Surface *webp_extract(uint8_t *data, size_t size) {
	WebPBitstreamFeatures features;
	if (WebPGetFeatures(data, size, &features) != VP8_STATUS_OK) {
		return NULL;
	}
	SDL_Surface *sf = sdl_CreateSurface(features.width, features.height, features.has_alpha ? SDL_PIXELFORMAT_ARGB8888 : SDL_PIXELFORMAT_XRGB8888);
	if (!WebPDecodeBGRAInto(data, size, sf->pixels, features.height * sf->pitch, sf->pitch)) {
		SDL_DestroySurface(sf);
		return NULL;
	}

	int base_no = get_base_cg(data, size);
	if (!base_no)
		return sf;

	dridata *dfile = ald_getdata(DRIFILE_CG, base_no - 1);
	if (!dfile) {
		WARNING("Cannot load base CG %d", base_no - 1);
		return sf;
	}

	SDL_Surface *base = webp_extract(dfile->data, dfile->size);
	ald_freedata(dfile);
	if (!base) {
		WARNING("Cannot decode base CG %d", base_no - 1);
		return sf;
	}
	if (sf->w != base->w || sf->h != base->h) {
		WARNING("webp base CG dimensions don't match: (%d,%d) / (%d,%d)",
			base->w, base->h, sf->w, sf->h);
		SDL_DestroySurface(base);
		return sf;
	}

	for (int y = 0; y < sf->h; y++) {
		uint8_t *p = sf->pixels + y * sf->pitch;
		uint8_t *bp = base->pixels + y * base->pitch;
		for (int x = 0; x < sf->w; x++) {
			if (p[0] == 255 && p[1] == 0 && p[2] == 255) {
				p[0] = bp[0];
				p[1] = bp[1];
				p[2] = bp[2];
				p[3] = bp[3];
			}
			p += 4;
			bp += 4;
		}
	}
	SDL_DestroySurface(base);
	return sf;
}

// Converts a decoded WebP surface (ARGB8888 or XRGB8888) to a 24-bit cgdata.
static cgdata *cgdata_from_surface(SDL_Surface *sf) {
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
	return cg;
}

cgdata *cgdata_from_webp(uint8_t *data, size_t size) {
	WebPBitstreamFeatures features;
	if (WebPGetFeatures(data, size, &features) != VP8_STATUS_OK)
		return NULL;

	// A WebP with an OVER trailer is a mask over a base CG: use the generic path.
	if (get_base_cg(data, size)) {
		SDL_Surface *sf = webp_extract(data, size);
		if (!sf)
			return NULL;
		cgdata *cg = cgdata_from_surface(sf);
		SDL_DestroySurface(sf);
		return cg;
	}

	int w = features.width, h = features.height;
	size_t npix = (size_t)w * h;
	cgdata *cg = calloc(1, sizeof(cgdata));
	if (!cg)
		return NULL;
	cg->type = ALCG_QNT;
	cg->width = w;
	cg->height = h;
	cg->depth = 24;
	cg->pic = malloc(npix * 3);
	if (!cg->pic)
		goto fail;
	if (!features.has_alpha) {
		if (!WebPDecodeRGBInto(data, size, cg->pic, npix * 3, w * 3))
			goto fail;
		return cg;
	}
	cg->alpha = malloc(npix);
	uint8_t *rgba = malloc(npix * 4);
	if (!cg->alpha || !rgba) {
		free(rgba);
		goto fail;
	}
	if (!WebPDecodeRGBAInto(data, size, rgba, npix * 4, w * 4)) {
		free(rgba);
		goto fail;
	}
	for (size_t i = 0; i < npix; i++) {
		cg->pic[i * 3 + 0] = rgba[i * 4 + 0];
		cg->pic[i * 3 + 1] = rgba[i * 4 + 1];
		cg->pic[i * 3 + 2] = rgba[i * 4 + 2];
		cg->alpha[i] = rgba[i * 4 + 3];
	}
	free(rgba);
	return cg;
fail:
	cgdata_free(cg);
	return NULL;
}
