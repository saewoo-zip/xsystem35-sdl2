/*
 * backlog.h  Message backlog: capture and storage of the displayed messages
 *
 * Captures the text that the script prints into its message windows, split
 * into pages (one page = what is shown until the script clears the window),
 * together with the speaker name and the voice that was started for the page.
 * See backlog.c for how pages, names and voices are recognised.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef __BACKLOG_H__
#define __BACKLOG_H__

#include <stdbool.h>

#define BACKLOG_MAX_PAGES 300

typedef struct {
	char *speaker;  // UTF-8, "" if none
	char *text;     // UTF-8; lines are separated by '\n'
	int voice;      // link number of the voice started for this page, 0 if none
} backlog_page;

// Reads the profile keys (all optional):
//   backlog_flag_var   variable that is non-zero while a message window is open
//   backlog_type_var   variable holding the message window type (1..11)
//   backlog_name_type  window type that shows a speaker name (default 9)
//   backlog_name_y     text y at or below which text is the name strip (default 480)
//   backlog_voice_ch   wav channel the script plays voices on (default 103)
// Without backlog_flag_var every printed message is captured.
void backlog_init(void);
// Same as backlog_init() with explicit values; -1 for a variable disables it.
void backlog_configure(int flag_var, int type_var, int name_type, int name_y, int voice_ch);

// Drops all pages.
void backlog_clear(void);

// Hooks (logical coordinates for backlog_locate).
void backlog_locate(int x, int y);  // the T command
void backlog_newline(void);         // engine-level line feed
void backlog_nextpage(void);        // engine-level page clear
void backlog_text(const char *utf8);
void backlog_wav_load(int ch, int num);  // after a successful wavLoad
void backlog_wav_play(int ch);           // wavPlay

int backlog_count(void);
const backlog_page *backlog_get(int i);  // 0 = oldest
int backlog_voice_channel(void);

#endif /* __BACKLOG_H__ */
