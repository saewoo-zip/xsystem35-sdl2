/*
 * Unit tests for HD rendering helpers (integer scale K).
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "hd.h"
#include "unittest.h"
#include <stdlib.h>
#include <string.h>

// T4: a physical mouse position is delivered to scripts as floor(x / K), and a
// script position is converted back with * K.
static void mouse_conversion_test(void) {
	static const int xs[] = {0, 1, 2, 3, 5, 6, 639, 640, 1279, 1919, 2559};
	for (int k = 1; k <= HD_MAX_SCALE; k++) {
		ASSERT_TRUE(hd_set_scale(k));
		ASSERT_EQUAL(hd_k(), k);
		for (size_t i = 0; i < sizeof(xs) / sizeof(xs[0]); i++) {
			int x = xs[i];
			ASSERT_EQUAL(hd_down(x), x / k);       // x >= 0: floor == truncation
			ASSERT_EQUAL(hd_up(hd_down(x)), (x / k) * k);
			ASSERT_TRUE(hd_up(hd_down(x)) <= x && x < hd_up(hd_down(x)) + k);
		}
		ASSERT_EQUAL(hd_down(-1), -1);              // floor, not truncation
		ASSERT_EQUAL(hd_down(-k), -1);
		ASSERT_EQUAL(hd_down(-k - 1), -2);
		ASSERT_EQUAL(hd_up(-3), -3 * k);
	}
	// Spot values used in the report: K=3, physical (959, 719) -> script (319, 239).
	hd_set_scale(3);
	ASSERT_EQUAL(hd_down(959), 319);
	ASSERT_EQUAL(hd_down(719), 239);
	ASSERT_EQUAL(hd_down(960), 320);
	hd_set_scale(1);
}

static void scale_range_test(void) {
	ASSERT_TRUE(!hd_set_scale(0));
	ASSERT_TRUE(!hd_set_scale(HD_MAX_SCALE + 1));
	ASSERT_TRUE(!hd_set_scale(-2));
	ASSERT_EQUAL(hd_k(), 1);
}

static void cgdata_scale_test(void) {
	cgdata cg;
	memset(&cg, 0, sizeof(cg));
	cg.width = 2; cg.height = 2; cg.depth = 24; cg.x = 3; cg.y = 5;
	cg.pic = malloc(2 * 2 * 3);
	cg.alpha = malloc(2 * 2);
	for (int i = 0; i < 12; i++) cg.pic[i] = i + 1;
	for (int i = 0; i < 4; i++) cg.alpha[i] = 10 * (i + 1);

	ASSERT_TRUE(cgdata_scale_nearest(&cg, 3));
	ASSERT_EQUAL(cg.width, 6);
	ASSERT_EQUAL(cg.height, 6);
	ASSERT_EQUAL(cg.x, 9);
	ASSERT_EQUAL(cg.y, 15);
	for (int y = 0; y < 6; y++) {
		for (int x = 0; x < 6; x++) {
			int sx = x / 3, sy = y / 3;
			for (int c = 0; c < 3; c++)
				ASSERT_EQUAL(cg.pic[(y * 6 + x) * 3 + c], (sy * 2 + sx) * 3 + c + 1);
			ASSERT_EQUAL(cg.alpha[y * 6 + x], 10 * (sy * 2 + sx + 1));
		}
	}
	free(cg.pic);
	free(cg.alpha);

	// 8-bit and 16-bit depths
	cg.pic = malloc(2); cg.alpha = NULL; cg.pal = NULL;
	cg.width = 2; cg.height = 1; cg.depth = 8; cg.x = cg.y = 0;
	cg.pic[0] = 7; cg.pic[1] = 9;
	ASSERT_TRUE(cgdata_scale_nearest(&cg, 2));
	ASSERT_EQUAL(cg.width, 4);
	ASSERT_EQUAL(cg.height, 2);
	static const uint8_t expect8[8] = {7, 7, 9, 9, 7, 7, 9, 9};
	ASSERT_TRUE(!memcmp(cg.pic, expect8, 8));
	free(cg.pic);
}

void hd_test(void) {
	scale_range_test();
	mouse_conversion_test();
	cgdata_scale_test();
}
