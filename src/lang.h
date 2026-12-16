/*
 * lang.h  Runtime language selection (language packs, translation table, fonts)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
*/
#ifndef __LANG_H__
#define __LANG_H__

#include <stdbool.h>

// Chooses the language at startup, highest priority first: `cli_lang` (-lang),
// <savedir>/language.txt, `profile_lang` (profile key "language"), "ja".
// Selects it in the pack layer. Call after the game resources are found.
void lang_init(const char *cli_lang, const char *profile_lang);

// Loads the translation table of the active language. Call after System39.ain
// has been read.
void lang_load_text(void);

// Sets the window title from the game's MT string (Shift_JIS), translated by the
// active language's STR table when it has an entry. Re-applied on language switch.
void lang_set_title(const char *sjis);

// Switches the language: layers, translation table, CG cache, fonts, and
// <savedir>/language.txt. Returns false for an unknown tag.
bool lang_switch(const char *tag);

const char *lang_current(void);

// Language list: index 0 is "ja" (built in), then one per language pack.
int lang_count(void);
bool lang_info(int index, const char **tag, const char **display_name);

#endif /* __LANG_H__ */
