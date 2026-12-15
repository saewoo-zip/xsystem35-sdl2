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
static bool have_exit;
static uint32_t exit_ms;

bool hdtest_parse_option(int argc, char **argv, int *i) {
	const char *arg = argv[*i];
	if (0 == strcmp(arg, "-test-screenshot")) {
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

void hdtest_poll(void) {
	if (!nr_shots && !have_exit)
		return;
	uint32_t now = SDL_GetTicks();
	for (int i = 0; i < nr_shots; i++) {
		if (shots[i].done || now < shots[i].ms)
			continue;
		shots[i].done = true;
		// Report the message/selection window rectangles (logical pixels) so that the
		// comparison script can mask them.
		if (nact->msg.win)
			fprintf(stderr, "hdtest: rect msg %d %d %d %d\n", hd_down(nact->msg.win->x), hd_down(nact->msg.win->y), hd_down(nact->msg.win->width), hd_down(nact->msg.win->height));
		if (nact->sel.win)
			fprintf(stderr, "hdtest: rect sel %d %d %d %d\n", hd_down(nact->sel.win->x), hd_down(nact->sel.win->y), hd_down(nact->sel.win->width), hd_down(nact->sel.win->height));
		if (save_screenshot(shots[i].path))
			fprintf(stderr, "hdtest: screenshot %s at %u ms\n", shots[i].path, (unsigned)now);
		else
			fprintf(stderr, "hdtest: FAILED to save screenshot %s\n", shots[i].path);
	}
	if (have_exit && now >= exit_ms) {
		have_exit = false;
		fprintf(stderr, "hdtest: exit at %u ms\n", (unsigned)now);
		nact_quit(false);
	}
}
