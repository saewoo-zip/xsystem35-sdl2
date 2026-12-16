/*
 * backlog_view.h  Message backlog panel: layout, scrolling, hit testing and
 * drawing (as microui commands, rendered by the modal infrastructure)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef __BACKLOG_VIEW_H__
#define __BACKLOG_VIEW_H__

#include <stdbool.h>
#include "font.h"
#include "microui/microui.h"
#include "sdl_compat.h"

typedef struct backlog_view backlog_view;

struct backlog_labels {
	const char *title;  // header, left
	const char *hint;   // header, right
};

// Lays out the current backlog for a view of view_w x view_h pixels, scrolled
// to the newest page. `font` is the message font at the output resolution.
backlog_view *backlog_view_create(int view_w, int view_h, FontSpec font,
				  const struct backlog_labels *labels);
void backlog_view_destroy(backlog_view *v);

// Input. Wheel: positive = up (older). Returns true if the panel should close.
bool backlog_view_wheel(backlog_view *v, int notches);
// Returns true if the panel should close.
bool backlog_view_key(backlog_view *v, SDL_Keycode key);
void backlog_view_motion(backlog_view *v, int x, int y);
// A left click. Returns the voice (link number) of the clicked page, or 0.
int backlog_view_click(backlog_view *v, int x, int y);

// Draws one frame. Call between mu_begin() and mu_end(); the mu_Context must
// have text_width/text_height callbacks that accept &font as mu_Font.
void backlog_view_build(backlog_view *v, mu_Context *ctx);

// The font that backlog_view_build() passes as mu_Font to microui.
const FontSpec *backlog_view_font(const backlog_view *v);

// Introspection for tests.
int backlog_view_entry_lines(const backlog_view *v, int entry);  // body lines
int backlog_view_scroll(const backlog_view *v);
int backlog_view_max_scroll(const backlog_view *v);

#endif /* __BACKLOG_VIEW_H__ */
