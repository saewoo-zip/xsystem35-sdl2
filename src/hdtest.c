/*
 * hdtest.c  Automated-test hooks (-test-screenshot, -test-exit)
 *
 * Screenshots are written with save_screenshot(), i.e. the view area of the
 * off-screen DIB at its physical resolution, in BMP format.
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
#include "xsystem35.h"
#include "gfx.h"
#include "nact.h"
#include "hdtest.h"
#include "hd.h"
#include "message.h"
#include "selection.h"

#define MAX_SHOTS 32

static struct {
	uint32_t ms;
	char *path;
	bool done;
} shots[MAX_SHOTS];
static int nr_shots;
static struct {
	int n;
	char *path;
} wait_shots[MAX_SHOTS];
static int nr_wait_shots;
static int exit_on_wait;
static int wait_count;
static bool have_exit;
static uint32_t exit_ms;

#define MAX_TEXT_RECTS 512
static SDL_Rect text_rects[MAX_TEXT_RECTS];
static int nr_text_rects;

static void note_text(const SDL_Rect *r) {
	if (nr_text_rects < MAX_TEXT_RECTS)
		text_rects[nr_text_rects++] = *r;
}

bool hdtest_parse_option(int argc, char **argv, int *i) {
	const char *arg = argv[*i];
	if (0 == strcmp(arg, "-test-screenshot")) {
		hd_text_hook = note_text;
		if (*i + 1 >= argc) {
			fprintf(stderr, "xsystem35: -test-screenshot requires <ms>:<path>\n");
			exit(1);
		}
		const char *spec = argv[++*i];
		char *end;
		long ms = strtol(spec, &end, 10);
		if (end == spec || *end != ':' || end[1] == '\0' || nr_shots >= MAX_SHOTS) {
			fprintf(stderr, "xsystem35: invalid -test-screenshot '%s'\n", spec);
			exit(1);
		}
		shots[nr_shots].ms = ms;
		shots[nr_shots].path = strdup(end + 1);
		nr_shots++;
		return true;
	}
	if (0 == strcmp(arg, "-test-shot-on-wait")) {
		const char *spec = *i + 1 < argc ? argv[++*i] : "";
		char *end;
		long n = strtol(spec, &end, 10);
		if (end == spec || *end != ':' || end[1] == '\0' || nr_wait_shots >= MAX_SHOTS) {
			fprintf(stderr, "xsystem35: invalid -test-shot-on-wait '%s'\n", spec);
			exit(1);
		}
		wait_shots[nr_wait_shots].n = n;
		wait_shots[nr_wait_shots].path = strdup(end + 1);
		nr_wait_shots++;
		hd_text_hook = note_text;
		return true;
	}
	if (0 == strcmp(arg, "-test-exit-on-wait")) {
		if (*i + 1 >= argc) {
			fprintf(stderr, "xsystem35: -test-exit-on-wait requires <n>\n");
			exit(1);
		}
		exit_on_wait = atoi(argv[++*i]);
		return true;
	}
	if (0 == strcmp(arg, "-test-notext")) {
		hd_test_notext = true;
		return true;
	}
	if (0 == strcmp(arg, "-test-exit")) {
		if (*i + 1 >= argc) {
			fprintf(stderr, "xsystem35: -test-exit requires <ms>\n");
			exit(1);
		}
		exit_ms = atoi(argv[++*i]);
		have_exit = true;
		return true;
	}
	return false;
}

static void take_shot(const char *path, uint32_t now) {
	// Report the message/selection window and drawn-string rectangles (logical
	// pixels) so that the comparison script can mask them.
	for (int j = 0; j < nr_text_rects; j++)
		fprintf(stderr, "hdtest: rect text %d %d %d %d\n", text_rects[j].x / hd_k(), text_rects[j].y / hd_k(), (text_rects[j].w + hd_k() - 1) / hd_k() + 1, (text_rects[j].h + hd_k() - 1) / hd_k() + 1);
	if (nact->msg.win)
		fprintf(stderr, "hdtest: rect msg %d %d %d %d\n", hd_down(nact->msg.win->x), hd_down(nact->msg.win->y), hd_down(nact->msg.win->width), hd_down(nact->msg.win->height));
	if (nact->sel.win)
		fprintf(stderr, "hdtest: rect sel %d %d %d %d\n", hd_down(nact->sel.win->x), hd_down(nact->sel.win->y), hd_down(nact->sel.win->width), hd_down(nact->sel.win->height));
	if (save_screenshot(path))
		fprintf(stderr, "hdtest: screenshot %s at %u ms\n", path, (unsigned)now);
	else
		fprintf(stderr, "hdtest: FAILED to save screenshot %s\n", path);
}

void hdtest_poll(void) {
	if (!nr_shots && !have_exit)
		return;
	uint32_t now = SDL_GetTicks();
	for (int i = 0; i < nr_shots; i++) {
		if (shots[i].done || now < shots[i].ms)
			continue;
		shots[i].done = true;
		take_shot(shots[i].path, now);
	}
	if (have_exit && now >= exit_ms) {
		have_exit = false;
		fprintf(stderr, "hdtest: exit at %u ms\n", (unsigned)now);
		nact_quit(false);
	}
}

void hdtest_wait(void) {
	if (!nr_wait_shots && !exit_on_wait)
		return;
	wait_count++;
	uint32_t now = SDL_GetTicks();
	fprintf(stderr, "hdtest: wait #%d\n", wait_count);
	for (int i = 0; i < nr_wait_shots; i++) {
		if (wait_shots[i].n == wait_count)
			take_shot(wait_shots[i].path, now);
	}
	if (exit_on_wait && wait_count >= exit_on_wait) {
		exit_on_wait = 0;
		fprintf(stderr, "hdtest: exit on wait #%d\n", wait_count);
		nact_quit(false);
	}
}
