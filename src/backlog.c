/*
 * backlog.c  Message backlog: capture and storage of the displayed messages
 *
 * How the game's messages are recognised (俺の下であがけ, System 3.9):
 *
 * Text. The script has its own message windows (func.adv: windowOpenMessage,
 * windowResetTextPos, windowTextNewLine). Every text piece (literal, X, H/HH
 * value) arrives through dispatch_msg() with the cursor set by the T command:
 *  - windowResetTextPos puts the cursor at the window's first text position
 *    at the start of each page (A/VA -> messageClear -> windowOpenMessage);
 *  - R (windowTextNewLine) moves it to the next line: same x, larger y.
 * So a T that does not move strictly down on the same x (or that follows a
 * change of the window type) starts a new page, and a T that does is a line
 * feed. A page is created when its first text piece arrives.
 * Text is only captured while a message window is open: the script variables
 * messageFlag (non-zero) and messageType (1..11) say so; this keeps status
 * screens, menus etc. out of the log.
 *
 * Speaker. For window type 9 the script prints the name off screen
 * (windowRepaint: "T 0,480" then "X 200") and copies the strip into the
 * window. Text printed at y >= 480 is therefore the name; it is stored for the
 * next page and used as its speaker if the window type shows names.
 *
 * Voice. A voiced page plays its voice after the text is complete
 * (soundPlayVoice: "wavLoad 103, n" + "wavPlay 103, 1"), so the voice is
 * attached to the newest page.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <stdlib.h>
#include <string.h>

#include "backlog.h"
#include "portab.h"
#include "profile.h"
#include "variable.h"

#define NAME_MAX_BYTES 63
#define SYSVAR_LIMIT 65536

static struct {
	int flag_var, type_var, name_type, name_y, voice_ch;
	unsigned skip_types;  // bit t set: window type t is not logged (backlog_skip_types)

	backlog_page pages[BACKLOG_MAX_PAGES];  // ring buffer
	int first, count;

	// Cursor, as set by T.
	int loc_x, loc_y;
	bool in_name;
	char name[NAME_MAX_BYTES + 1];
	int name_len;

	// The newest page is still being written to.
	bool page_open;
	int line_x, line_y;
	int page_type;

	int pending_voice;  // last wavLoad on the voice channel
} bl = { .flag_var = -1, .type_var = -1, .name_type = 9, .name_y = 480, .voice_ch = 103 };

static bool profile_int(const char *key, int *out) {
	const char *s = get_profile(key);
	if (!s || !*s)
		return false;
	char *end;
	long v = strtol(s, &end, 0);
	if (*end)
		return false;
	*out = (int)v;
	return true;
}

void backlog_configure(int flag_var, int type_var, int name_type, int name_y, int voice_ch) {
	bl.flag_var = flag_var;
	bl.type_var = type_var;
	bl.name_type = name_type;
	bl.name_y = name_y;
	bl.voice_ch = voice_ch;
}

void backlog_init(void) {
	int flag_var = -1, type_var = -1, name_type = 9, name_y = 480, voice_ch = 103;
	profile_int("backlog_flag_var", &flag_var);
	profile_int("backlog_type_var", &type_var);
	profile_int("backlog_name_type", &name_type);
	profile_int("backlog_name_y", &name_y);
	profile_int("backlog_voice_ch", &voice_ch);
	backlog_configure(flag_var, type_var, name_type, name_y, voice_ch);
	// e.g. "10" or "10,12": window types that only show system messages
	bl.skip_types = 0;
	const char *s = get_profile("backlog_skip_types");
	while (s && *s) {
		char *end;
		long t = strtol(s, &end, 10);
		if (end == s)
			break;
		if (t >= 0 && t < 32)
			bl.skip_types |= 1u << t;
		s = *end ? end + 1 : end;
	}
}

static void free_page(backlog_page *p) {
	free(p->speaker);
	free(p->text);
	p->speaker = p->text = NULL;
	p->voice = 0;
}

void backlog_clear(void) {
	for (int i = 0; i < bl.count; i++)
		free_page(&bl.pages[(bl.first + i) % BACKLOG_MAX_PAGES]);
	bl.first = bl.count = 0;
	bl.page_open = false;
	bl.in_name = false;
	bl.name_len = 0;
	bl.name[0] = '\0';
	bl.pending_voice = 0;
}

static int var_value(int var) {
	return (var >= 0 && var < SYSVAR_LIMIT) ? sysVar[var] : 0;
}

static int cur_type(void) {
	return bl.type_var >= 0 ? var_value(bl.type_var) : 0;
}

// True while the script has a message window open.
static bool capturing(void) {
	if (bl.flag_var >= 0 && !var_value(bl.flag_var))
		return false;
	if (bl.type_var >= 0) {
		int t = var_value(bl.type_var);
		if (t < 1 || t > 11 || (t < 32 && (bl.skip_types >> t & 1)))
			return false;
	}
	return true;
}

static backlog_page *newest(void) {
	return bl.count ? &bl.pages[(bl.first + bl.count - 1) % BACKLOG_MAX_PAGES] : NULL;
}

static backlog_page *new_page(void) {
	backlog_page *p;
	if (bl.count == BACKLOG_MAX_PAGES) {
		p = &bl.pages[bl.first];
		free_page(p);
		bl.first = (bl.first + 1) % BACKLOG_MAX_PAGES;
	} else {
		p = &bl.pages[(bl.first + bl.count) % BACKLOG_MAX_PAGES];
		bl.count++;
	}
	bool named = bl.type_var < 0 || cur_type() == bl.name_type;
	p->speaker = strdup(named ? bl.name : "");
	p->text = strdup("");
	p->voice = 0;
	return p;
}

static void append(backlog_page *p, const char *s) {
	size_t a = strlen(p->text), b = strlen(s);
	char *t = realloc(p->text, a + b + 1);
	if (!t)
		return;
	memcpy(t + a, s, b + 1);
	p->text = t;
}

void backlog_locate(int x, int y) {
	if (y >= bl.name_y) {
		bl.in_name = true;
		bl.name_len = 0;
		bl.name[0] = '\0';
		return;
	}
	bl.in_name = false;
	bl.loc_x = x;
	bl.loc_y = y;
	if (!bl.page_open)
		return;
	if (x == bl.line_x && y > bl.line_y && cur_type() == bl.page_type) {
		backlog_page *p = newest();
		if (p)
			append(p, "\n");
		bl.line_y = y;
	} else {
		bl.page_open = false;
	}
}

void backlog_newline(void) {
	if (bl.page_open) {
		backlog_page *p = newest();
		if (p)
			append(p, "\n");
	}
}

void backlog_nextpage(void) {
	bl.page_open = false;
}

void backlog_text(const char *s) {
	if (!s || !*s)
		return;
	if (bl.in_name) {
		size_t n = strlen(s);
		if (bl.name_len + n > NAME_MAX_BYTES)
			return;
		memcpy(bl.name + bl.name_len, s, n + 1);
		bl.name_len += (int)n;
		return;
	}
	if (!capturing())
		return;
	if (!bl.page_open) {
		new_page();
		bl.page_open = true;
		bl.line_x = bl.loc_x;
		bl.line_y = bl.loc_y;
		bl.page_type = cur_type();
	}
	append(newest(), s);
}

void backlog_wav_load(int ch, int num) {
	if (ch == bl.voice_ch)
		bl.pending_voice = num;
}

void backlog_wav_play(int ch) {
	if (ch != bl.voice_ch || !bl.pending_voice)
		return;
	backlog_page *p = newest();
	if (p)
		p->voice = bl.pending_voice;
	bl.pending_voice = 0;
}

int backlog_count(void) {
	return bl.count;
}

const backlog_page *backlog_get(int i) {
	if (i < 0 || i >= bl.count)
		return NULL;
	return &bl.pages[(bl.first + i) % BACKLOG_MAX_PAGES];
}

int backlog_voice_channel(void) {
	return bl.voice_ch;
}
