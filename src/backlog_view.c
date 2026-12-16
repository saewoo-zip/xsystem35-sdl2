/*
 * backlog_view.c  Message backlog panel: layout, scrolling, hit testing and
 * drawing (as microui commands, rendered by the modal infrastructure)
 *
 * The panel is laid out in view pixels (the output resolution, i.e. hd_scale
 * times the game's 640x480), so the message font is rendered crisply. Entries
 * are stacked oldest first; the view starts scrolled to the newest.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <stdlib.h>
#include <string.h>

#include "backlog.h"
#include "backlog_view.h"

typedef struct {
	const char *p;
	int len;
} line_t;

typedef struct {
	const backlog_page *page;
	line_t *lines;
	int nlines;
	bool has_speaker;
	int y, h;  // in content coordinates
} entry_t;

struct backlog_view {
	FontSpec font;
	struct backlog_labels labels;
	int w, h;
	int unit;       // view pixels per game pixel
	int lh;         // line pitch
	mu_Rect panel;
	mu_Rect vp;     // scrolling viewport
	int gutter;     // width reserved for the voice icon
	int body_x, body_w;

	entry_t *entries;
	int nentries;
	int content_h;
	int scroll;
	int mx, my;
};

static const mu_Color COL_DIM       = { 0,   0,   0,   105 };
static const mu_Color COL_PANEL     = { 10,  12,  20,  214 };
static const mu_Color COL_BORDER    = { 255, 255, 255, 60  };
static const mu_Color COL_TITLE     = { 255, 255, 255, 255 };
static const mu_Color COL_HINT      = { 170, 176, 190, 255 };
static const mu_Color COL_SPEAKER   = { 255, 208, 128, 255 };
static const mu_Color COL_BODY      = { 236, 238, 244, 255 };
static const mu_Color COL_NARRATION = { 190, 196, 210, 255 };
static const mu_Color COL_DIVIDER   = { 255, 255, 255, 26  };
static const mu_Color COL_HOVER     = { 255, 255, 255, 22  };
static const mu_Color COL_ICON      = { 120, 190, 255, 255 };
static const mu_Color COL_ICON_HOT  = { 190, 225, 255, 255 };
static const mu_Color COL_THUMB     = { 255, 255, 255, 90  };

// ---- text wrapping ----------------------------------------------------

static int char_len(const char *s) {
	unsigned char c = (unsigned char)*s;
	int n = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
	for (int i = 1; i < n; i++)
		if (!s[i])
			return i;
	return n;
}

static int text_w(FontSpec f, const char *s, int len) {
	int w = 0;
	font_measure_text(f, s, len, true, &w, NULL);
	return w;
}

// Characters that must not start a line.
static bool no_line_start(const char *s, int len) {
	static const char *const set[] = {
		"、", "。", "，", "．", "・", "：", "；", "？", "！", "ー", "」", "』", "）",
		"］", "｝", "〕", "〉", "》", "…", "‥", "ぁ", "ぃ", "ぅ", "ぇ", "ぉ", "っ",
		"ゃ", "ゅ", "ょ", "ァ", "ィ", "ゥ", "ェ", "ォ", "ッ", "ャ", "ュ", "ョ",
		NULL
	};
	if (len == 1)
		return strchr(",.:;?!)]}~", *s) != NULL;
	for (int i = 0; set[i]; i++)
		if ((int)strlen(set[i]) == len && !memcmp(set[i], s, len))
			return true;
	return false;
}

static bool is_space(const char *s, int len) {
	return (len == 1 && *s == ' ') || (len == 3 && !memcmp(s, "\xe3\x80\x80", 3));
}

static void add_line(line_t **lines, int *n, int *cap, const char *p, int len) {
	if (*n == *cap) {
		*cap = *cap ? *cap * 2 : 8;
		*lines = realloc(*lines, *cap * sizeof(line_t));
	}
	(*lines)[(*n)++] = (line_t){ p, len };
}

// Wraps one hard line (no '\n') to max_w pixels.
static void wrap_line(FontSpec f, const char *s, int len, int max_w,
		      line_t **lines, int *n, int *cap) {
	const char *end = s + len;
	const char *start = s;
	while (start < end) {
		int w = 0;
		const char *p = start;
		const char *last_space_end = NULL;  // just after the last space
		const char *last_space = NULL;
		const char *brk = NULL;
		while (p < end) {
			int cl = char_len(p);
			int cw = text_w(f, p, cl);
			if (w + cw > max_w && p > start) {
				brk = p;
				break;
			}
			w += cw;
			if (is_space(p, cl)) {
				last_space = p;
				last_space_end = p + cl;
			}
			p += cl;
		}
		if (!brk) {
			add_line(lines, n, cap, start, (int)(end - start));
			break;
		}
		const char *line_end = brk;
		const char *next = brk;
		if (last_space && last_space_end > start && !is_space(brk, char_len(brk))) {
			line_end = last_space;
			next = last_space_end;
		} else {
			// Kinsoku: do not start the next line with closing punctuation.
			while (line_end > start && no_line_start(line_end, char_len(line_end))) {
				const char *q = line_end - 1;
				while (q > start && ((unsigned char)*q & 0xc0) == 0x80)
					q--;
				if (q == start)
					break;
				line_end = next = q;
			}
		}
		while (next < end && is_space(next, char_len(next)))
			next += char_len(next);
		add_line(lines, n, cap, start, (int)(line_end - start));
		start = next;
	}
}

static void wrap_text(FontSpec f, const char *text, int max_w, line_t **lines, int *n) {
	int cap = 0;
	*lines = NULL;
	*n = 0;
	const char *p = text;
	bool first = true;
	for (;;) {
		const char *nl = strchr(p, '\n');
		const char *e = nl ? nl : p + strlen(p);
		if (!first) {
			// Continuation lines of the game's own layout are indented with
			// full-width spaces; the panel uses a hanging layout instead.
			while (p < e && is_space(p, char_len(p)))
				p += char_len(p);
		}
		if (e > p)
			wrap_line(f, p, (int)(e - p), max_w, lines, n, &cap);
		if (!nl)
			break;
		p = nl + 1;
		first = false;
	}
}

// ---- view ---------------------------------------------------------------

backlog_view *backlog_view_create(int view_w, int view_h, FontSpec font,
				  const struct backlog_labels *labels) {
	backlog_view *v = calloc(1, sizeof(*v));
	v->font = font;
	v->labels = *labels;
	v->w = view_w;
	v->h = view_h;
	v->unit = view_h / 480 > 0 ? view_h / 480 : 1;
	v->mx = v->my = -1;

	int th = 0;
	font_measure_text(font, "", -1, true, NULL, &th);
	int u = v->unit;
	v->lh = th + 3 * u;

	int px = view_w / 20, py = view_h / 25;
	v->panel = mu_rect(px, py, view_w - 2 * px, view_h - 2 * py);
	int header_h = v->lh + 16 * u;
	v->vp = mu_rect(v->panel.x + 12 * u, v->panel.y + header_h + 4 * u,
			v->panel.w - 24 * u, v->panel.h - header_h - 10 * u);
	v->gutter = v->lh * 3 / 2;
	v->body_x = v->vp.x + v->gutter;
	v->body_w = (v->vp.w - v->gutter - 12 * u) * 98 / 100;

	int n = backlog_count();
	v->entries = calloc(n ? n : 1, sizeof(entry_t));
	int y = 0;
	for (int i = 0; i < n; i++) {
		const backlog_page *pg = backlog_get(i);
		entry_t *e = &v->entries[v->nentries];
		if (!*pg->text && !*pg->speaker)
			continue;
		e->page = pg;
		e->has_speaker = *pg->speaker != '\0';
		e->lines = NULL;
		wrap_text(font, pg->text, v->body_w, &e->lines, &e->nlines);
		e->y = y;
		e->h = 12 * u + (e->has_speaker ? v->lh : 0) + e->nlines * v->lh;
		y += e->h;
		v->nentries++;
	}
	v->content_h = y;
	v->scroll = backlog_view_max_scroll(v);
	return v;
}

void backlog_view_destroy(backlog_view *v) {
	if (!v)
		return;
	for (int i = 0; i < v->nentries; i++)
		free(v->entries[i].lines);
	free(v->entries);
	free(v);
}

const FontSpec *backlog_view_font(const backlog_view *v) {
	return &v->font;
}

int backlog_view_entry_lines(const backlog_view *v, int entry) {
	return entry >= 0 && entry < v->nentries ? v->entries[entry].nlines : 0;
}

int backlog_view_scroll(const backlog_view *v) {
	return v->scroll;
}

int backlog_view_max_scroll(const backlog_view *v) {
	int m = v->content_h - v->vp.h;
	return m > 0 ? m : 0;
}

static void scroll_by(backlog_view *v, int dy) {
	v->scroll += dy;
	int m = backlog_view_max_scroll(v);
	if (v->scroll > m)
		v->scroll = m;
	if (v->scroll < 0)
		v->scroll = 0;
}

bool backlog_view_wheel(backlog_view *v, int notches) {
	if (notches < 0 && v->scroll >= backlog_view_max_scroll(v))
		return true;  // wheel down past the bottom
	scroll_by(v, -notches * v->lh * 3);
	return false;
}

bool backlog_view_key(backlog_view *v, SDL_Keycode key) {
	switch (key) {
	case SDLK_ESCAPE:   return true;
	case SDLK_UP:       scroll_by(v, -v->lh); break;
	case SDLK_DOWN:     scroll_by(v, v->lh); break;
	case SDLK_PAGEUP:   scroll_by(v, -(v->vp.h - v->lh)); break;
	case SDLK_PAGEDOWN: scroll_by(v, v->vp.h - v->lh); break;
	case SDLK_HOME:     v->scroll = 0; break;
	case SDLK_END:      v->scroll = backlog_view_max_scroll(v); break;
	}
	return false;
}

void backlog_view_motion(backlog_view *v, int x, int y) {
	v->mx = x;
	v->my = y;
}

// Offset of the content's top edge inside the viewport (short logs hug the bottom).
static int top_offset(const backlog_view *v) {
	return v->content_h < v->vp.h ? v->vp.h - v->content_h : 0;
}

static int entry_at(const backlog_view *v, int x, int y) {
	if (x < v->vp.x || x >= v->vp.x + v->vp.w || y < v->vp.y || y >= v->vp.y + v->vp.h)
		return -1;
	int cy = y - v->vp.y - top_offset(v) + v->scroll;
	for (int i = 0; i < v->nentries; i++)
		if (cy >= v->entries[i].y && cy < v->entries[i].y + v->entries[i].h)
			return i;
	return -1;
}

int backlog_view_click(backlog_view *v, int x, int y) {
	int i = entry_at(v, x, y);
	return i < 0 ? 0 : v->entries[i].page->voice;
}

// A speaker icon: a box and a cone with one sound wave, `s` pixels high.
static void draw_voice_icon(mu_Context *ctx, int x, int y, int s, int unit, mu_Color c) {
	int mid = y + s / 2;
	int box_w = s * 3 / 10, total = s * 8 / 10;
	int h0 = s * 18 / 100, h1 = s / 2;
	for (int cx = 0; cx < total; cx += unit) {
		int hh = cx < box_w ? h0 : h0 + (h1 - h0) * (cx - box_w) / (total - box_w);
		mu_draw_rect(ctx, mu_rect(x + cx, mid - hh, unit, 2 * hh), c);
	}
	int wx = x + s * 9 / 10;
	mu_draw_rect(ctx, mu_rect(wx, mid - s * 22 / 100, unit, s * 44 / 100), c);
}

void backlog_view_build(backlog_view *v, mu_Context *ctx) {
	mu_Rect full = mu_rect(0, 0, v->w, v->h);
	if (!mu_begin_window_ex(ctx, "backlog", full,
			MU_OPT_NOTITLE | MU_OPT_NORESIZE | MU_OPT_NOCLOSE |
			MU_OPT_NOSCROLL | MU_OPT_NOFRAME))
		return;
	mu_Font font = (mu_Font)&v->font;
	int u = v->unit;

	mu_draw_rect(ctx, full, COL_DIM);
	mu_draw_rect(ctx, v->panel, COL_PANEL);
	mu_Rect p = v->panel;
	mu_draw_rect(ctx, mu_rect(p.x, p.y, p.w, u), COL_BORDER);
	mu_draw_rect(ctx, mu_rect(p.x, p.y + p.h - u, p.w, u), COL_BORDER);
	mu_draw_rect(ctx, mu_rect(p.x, p.y, u, p.h), COL_BORDER);
	mu_draw_rect(ctx, mu_rect(p.x + p.w - u, p.y, u, p.h), COL_BORDER);

	// Header.
	int hy = p.y + 8 * u;
	mu_draw_text(ctx, font, v->labels.title, -1, mu_vec2(p.x + 16 * u, hy), COL_TITLE);
	if (v->labels.hint && *v->labels.hint) {
		int hw = text_w(v->font, v->labels.hint, -1);
		mu_draw_text(ctx, font, v->labels.hint, -1,
			     mu_vec2(p.x + p.w - 16 * u - hw, hy), COL_HINT);
	}
	mu_draw_rect(ctx, mu_rect(p.x + 8 * u, v->vp.y - 2 * u, p.w - 16 * u, u), COL_BORDER);

	// Entries.
	int hover = entry_at(v, v->mx, v->my);
	mu_push_clip_rect(ctx, v->vp);
	int base = v->vp.y + top_offset(v) - v->scroll;
	for (int i = 0; i < v->nentries; i++) {
		entry_t *e = &v->entries[i];
		int ey = base + e->y;
		if (ey + e->h <= v->vp.y || ey >= v->vp.y + v->vp.h)
			continue;
		bool voiced = e->page->voice != 0;
		if (i > 0)
			mu_draw_rect(ctx, mu_rect(v->vp.x, ey, v->vp.w, u), COL_DIVIDER);
		if (voiced && i == hover)
			mu_draw_rect(ctx, mu_rect(v->vp.x, ey, v->vp.w, e->h), COL_HOVER);
		int ty = ey + 6 * u;
		if (voiced)
			draw_voice_icon(ctx, v->vp.x + v->gutter / 6, ty + (v->lh - v->lh * 3 / 4) / 2,
					v->lh * 3 / 4, u, i == hover ? COL_ICON_HOT : COL_ICON);
		if (e->has_speaker) {
			mu_draw_text(ctx, font, e->page->speaker, -1, mu_vec2(v->body_x, ty), COL_SPEAKER);
			ty += v->lh;
		}
		mu_Color col = e->has_speaker ? COL_BODY : COL_NARRATION;
		for (int l = 0; l < e->nlines; l++, ty += v->lh) {
			if (ty + v->lh <= v->vp.y || ty >= v->vp.y + v->vp.h)
				continue;
			mu_draw_text(ctx, font, e->lines[l].p, e->lines[l].len, mu_vec2(v->body_x, ty), col);
		}
	}
	mu_pop_clip_rect(ctx);

	// Scroll bar.
	int max = backlog_view_max_scroll(v);
	if (max > 0) {
		int th = v->vp.h * v->vp.h / v->content_h;
		if (th < 16 * u)
			th = 16 * u;
		int ty = v->vp.y + (v->vp.h - th) * v->scroll / max;
		mu_draw_rect(ctx, mu_rect(v->vp.x + v->vp.w - 4 * u, ty, 3 * u, th), COL_THUMB);
	}
	mu_end_window(ctx);
}
