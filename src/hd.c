/*
 * hd.c  HD rendering support (integer scale K): state and pure helpers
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
#include "hd.h"

int hd_scale = 1;
void (*hd_text_hook)(const SDL_Rect *r);
bool hd_test_notext;
static const char *hd_dir_name = "hd";

bool hd_set_scale(int k) {
	if (k < 1 || k > HD_MAX_SCALE)
		return false;
	hd_scale = k;
	return true;
}

void hd_set_dir(const char *dir) {
	hd_dir_name = dir;
}

const char *hd_get_dir(void) {
	return hd_dir_name;
}

#define MAX_WARNED 256
static const char *warned[MAX_WARNED];
static int nr_warned;

void hd_warn_unaudited(const char *name) {
	for (int i = 0; i < nr_warned; i++) {
		if (!strcmp(warned[i], name))
			return;
	}
	if (nr_warned < MAX_WARNED)
		warned[nr_warned++] = name;  // `name` is a string literal.
	WARNING("HD: unaudited command %s", name);
}

// Copies each pixel (`bpp` bytes) of a w*h image to a k*k block of the
// destination, whose rows are `dst_pitch` bytes apart.
static void scale_plane(const uint8_t *src, int src_pitch, int w, int h, int bpp,
			uint8_t *dst, int dst_pitch, int k) {
	for (int y = 0; y < h; y++) {
		const uint8_t *sp = src + (size_t)y * src_pitch;
		uint8_t *drow = dst + (size_t)y * k * dst_pitch;
		uint8_t *dp = drow;
		switch (bpp) {
		case 1:
			for (int x = 0; x < w; x++) {
				memset(dp, sp[x], k);
				dp += k;
			}
			break;
		case 2:
			for (int x = 0; x < w; x++) {
				for (int i = 0; i < k; i++) {
					memcpy(dp, sp + x * 2, 2);
					dp += 2;
				}
			}
			break;
		case 3:
			for (int x = 0; x < w; x++) {
				for (int i = 0; i < k; i++) {
					memcpy(dp, sp + x * 3, 3);
					dp += 3;
				}
			}
			break;
		default:
			for (int x = 0; x < w; x++) {
				for (int i = 0; i < k; i++) {
					memcpy(dp, sp + (size_t)x * bpp, bpp);
					dp += bpp;
				}
			}
			break;
		}
		for (int i = 1; i < k; i++)
			memcpy(drow + (size_t)i * dst_pitch, drow, (size_t)w * k * bpp);
	}
}

bool sf_scale_nearest(surface_t *sf, int k) {
	if (!sf || k < 1)
		return false;
	if (k == 1)
		return true;
	int nw = sf->width * k;
	int nh = sf->height * k;

	SDL_Surface *nsf = NULL;
	if (sf->sdl_surface) {
		SDL_Surface *s = sf->sdl_surface;
		nsf = sdl_CreateSurface(nw, nh, sdl_SurfaceFormat(s));
		if (!nsf)
			return false;
		if (SDL_GetSurfacePalette(s))
			SDL_SetSurfacePalette(nsf, SDL_GetSurfacePalette(s));
		scale_plane(s->pixels, s->pitch, sf->width, sf->height, sdl_SurfaceBytesPerPixel(s),
			    nsf->pixels, nsf->pitch, k);
	}
	uint8_t *nalpha = NULL;
	if (sf->alpha) {
		// Gpx surfaces keep one extra (zeroed) row after the alpha plane.
		nalpha = calloc((size_t)nw * (nh + 1), 1);
		if (!nalpha) {
			if (nsf)
				SDL_DestroySurface(nsf);
			return false;
		}
		scale_plane(sf->alpha, sf->width, sf->width, sf->height, 1, nalpha, nw, k);
	}

	if (sf->sdl_surface) {
		SDL_DestroySurface(sf->sdl_surface);
		sf->sdl_surface = nsf;
	}
	if (sf->alpha) {
		free(sf->alpha);
		sf->alpha = nalpha;
	}
	sf->width = nw;
	sf->height = nh;
	return true;
}

bool cgdata_scale_nearest(cgdata *cg, int k) {
	if (!cg || k < 1)
		return false;
	if (k == 1)
		return true;
	int w = cg->width, h = cg->height;
	int bpp = cg->depth / 8;
	size_t nw = (size_t)w * k, nh = (size_t)h * k;

	uint8_t *npic = NULL, *nalpha = NULL;
	if (cg->pic) {
		npic = malloc(nw * nh * bpp);
		if (!npic)
			return false;
		scale_plane(cg->pic, w * bpp, w, h, bpp, npic, nw * bpp, k);
	}
	if (cg->alpha) {
		nalpha = malloc(nw * nh);
		if (!nalpha) {
			free(npic);
			return false;
		}
		scale_plane(cg->alpha, w, w, h, 1, nalpha, nw, k);
	}
	if (cg->pic) {
		free(cg->pic);
		cg->pic = npic;
	}
	if (cg->alpha) {
		free(cg->alpha);
		cg->alpha = nalpha;
	}
	cg->width = nw;
	cg->height = nh;
	cg->x *= k;
	cg->y *= k;
	return true;
}
