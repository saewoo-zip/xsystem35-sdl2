/*
 * lang.c  Runtime language selection (language packs, translation table, fonts)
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

#include "portab.h"
#include "system.h"
#include "nact.h"
#include "pack.h"
#include "texttable.h"
#include "cg.h"
#include "xsystem35.h"
#include "lang.h"
#include "menu.h"
#include "ags.h"

static char current[9] = "ja";

static bool tag_known(const char *tag) {
	if (!strcmp(tag, "ja"))
		return true;
	for (int i = 0; i < pack_language_count(); i++) {
		const char *t, *name;
		if (pack_language_info(i, &t, &name) && !strcmp(t, tag))
			return true;
	}
	return false;
}

static char *language_file_path(void) {
	const char *dir = nact->files.save_path ? nact->files.save_path : ".";
	char *path = malloc(strlen(dir) + 20);
	sprintf(path, "%s/language.txt", dir);
	return path;
}

static bool read_language_file(char *tag, size_t size) {
	char *path = language_file_path();
	FILE *fp = fopen(path, "r");
	free(path);
	if (!fp)
		return false;
	bool ok = fgets(tag, size, fp) != NULL;
	fclose(fp);
	if (!ok)
		return false;
	tag[strcspn(tag, " \t\r\n")] = '\0';
	return tag[0] != '\0';
}

static void write_language_file(const char *tag) {
	char *path = language_file_path();
	FILE *fp = fopen(path, "w");
	if (fp) {
		fprintf(fp, "%s\n", tag);
		fclose(fp);
	} else {
		WARNING("cannot write %s", path);
	}
	free(path);
}

void lang_init(const char *cli_lang, const char *profile_lang) {
	char tag[16] = "";
	const char *chosen = NULL;
	if (cli_lang && *cli_lang) {
		chosen = cli_lang;
	} else if (read_language_file(tag, sizeof(tag))) {
		chosen = tag;
	} else if (profile_lang && *profile_lang) {
		chosen = profile_lang;
	}
	if (!chosen)
		chosen = "ja";
	if (!tag_known(chosen)) {
		WARNING("language '%s' has no language pack; using the original", chosen);
	}
	snprintf(current, sizeof(current), "%s", chosen);
	pack_set_language(current);
}

static char *title_sjis;   // the game's own window title (MT), Shift_JIS

// Window title: the STR translation of the MT string in the active language, else the original.
static void apply_title(void) {
	if (!title_sjis)
		return;
	char *t = tt_str(title_sjis);
	ags_setWindowTitle(t ? t : nact->game_title_utf8);
	free(t);
}

void lang_set_title(const char *sjis) {
	free(title_sjis);
	title_sjis = sjis ? strdup(sjis) : NULL;
	apply_title();
}

void lang_load_text(void) {
	if (nact->files.ain)
		tt_set_ain(nact->ain.file_crc32, nact->ain.msgnum);
	tt_reload();
	apply_title();
}

bool lang_switch(const char *tag) {
	if (!tag || !*tag || strlen(tag) > 8 || !tag_known(tag)) {
		WARNING("unknown language '%s'", tag ? tag : "");
		return false;
	}
	snprintf(current, sizeof(current), "%s", tag);
	pack_set_language(current);
	lang_load_text();
	cg_clear_cache();
	sys_apply_language_fonts(current);
	write_language_file(current);
	sys_message(1, "[lang] language: %s\n", current);
	menu_setLanguage(current);
	return true;
}

const char *lang_current(void) {
	return current;
}

// Unique tags of the language packs (several packs may share a tag).
static bool nth_language(int n, const char **tag, const char **name) {
	for (int i = 0; i < pack_language_count(); i++) {
		const char *t, *nm;
		if (!pack_language_info(i, &t, &nm))
			continue;
		bool seen = false;
		for (int j = 0; j < i && !seen; j++) {
			const char *t2, *nm2;
			seen = pack_language_info(j, &t2, &nm2) && !strcmp(t, t2);
		}
		if (seen || !strcmp(t, "ja"))
			continue;
		if (n-- == 0) {
			*tag = t;
			*name = nm;
			return true;
		}
	}
	return false;
}

int lang_count(void) {
	const char *t, *n;
	int count = 1;
	while (nth_language(count - 1, &t, &n))
		count++;
	return count;
}

bool lang_info(int index, const char **tag, const char **display_name) {
	if (index == 0) {
		*tag = "ja";
		*display_name = "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e";  // 日本語
		return true;
	}
	return nth_language(index - 1, tag, display_name);
}
