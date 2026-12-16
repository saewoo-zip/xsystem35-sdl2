/*
 * texttable.h  Translation table (TXT1 section of a language pack)
 *
 * Maps AIN message indices and display-time Shift_JIS strings to UTF-8
 * translations. Layout: work/docs/specs/P2-text-table.md section 1.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
*/
#ifndef __TEXTTABLE_H__
#define __TEXTTABLE_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Identity of the loaded System39.ain. Tables built for another AIN are ignored.
void tt_set_ain(uint32_t file_crc32, uint32_t msg_count);

// (Re)loads the tables from the text sections of the active language packs.
// Call after pack_set_language(), or with no active language to unload.
void tt_reload(void);

// Parses one text section and adds it as the lowest-priority table (tests).
// Returns false (with a WARNING) if it is invalid or built for another AIN.
bool tt_add_section(const uint8_t *base, size_t size, const char *name);
void tt_clear(void);
int tt_table_count(void);

// Both return a malloc'd NUL-terminated UTF-8 string, or NULL when there is no
// translation (the caller then shows the original).
char *tt_msg(uint32_t index);
// `orig` is the raw Shift_JIS string as seen by sys_addMsg. Trailing full-width
// spaces that are not part of a key are re-appended to the translation.
char *tt_str(const char *orig);

uint64_t tt_fnv1a64(const void *data, size_t len);

void tt_count_msg_orig(void);
void tt_get_stats(unsigned *msg_tl, unsigned *msg_orig, unsigned *str_tl);

// Test hook: every key hashes to `hash` (to exercise collisions).
void tt_test_force_hash(bool enable, uint64_t hash);

#endif /* __TEXTTABLE_H__ */
