/*
 * pack.h  XPK overlay packs (format: README.md, "Overlay packs")
 *
 * Packs are read-only memory-mapped files placed next to the ALDs. They
 * replace or add resources without touching the original archives. A
 * pack hit is returned as a pointer into the mapping, which stays valid for
 * the whole run.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
*/
#ifndef __PACK_H__
#define __PACK_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
	const uint8_t *data;
	size_t size;
	int scale;               // scale of the hit
	bool from_lang;          // hit came from the language layer
	bool meta_valid, has_alpha;
	int w, h, x, y, cgtype, depth;   // original (x1) meta
	const char *pack_name;   // file name of the pack that holds the hit
	uint32_t crc;
} pack_hit;

// Opens every *.xpk in `dir` (NULL or missing directory: no packs) in byte
// order of the file name. `lang` is the active language ("ja" or NULL: no
// language layer).
void pack_init(const char *dir, const char *lang);

// Unmaps and forgets all packs (tests; the game keeps them mapped for the run).
void pack_close(void);

// Changes the active language. The caller must clear its own caches.
void pack_set_language(const char *lang);
const char *pack_get_language(void);

// Language packs found (including inactive ones), for the language menu.
int pack_language_count(void);
bool pack_language_info(int index, const char **tag, const char **display_name);

// Text sections (TXT1 translation tables) of the language packs of the active
// language, in file-name order. Returns the number stored (at most `max`).
int pack_text_sections(const uint8_t **base, size_t *size, int max);

// Layer rule: language packs of the active language, then the common packs.
// type is a DRIFILETYPE (0-based `no`). For non-CG types only scale 1 exists.
bool pack_lookup(int type, int no, int want_scale, pack_hit *out);
// Same, without touching the statistics (the preload scan).
// Same layer rule, but no statistics and no CRC check (the caller verifies
// out->crc; on a mismatch it must go through pack_lookup, which marks the entry).
bool pack_lookup_quiet(int type, int no, int want_scale, pack_hit *out);
bool pack_has(int type, int no);    // any scale, active layers only
int  pack_maxno(int type);          // highest no + 1 among active layers, 0 if none

// Statistics (printed at exit when XSYS35_PACK_STATS=1).
void pack_count_hd_direct(void);
void pack_count_layer_hit(bool from_lang);   // a preloaded CG served (counts as a lookup hit)
void pack_count_orig_decode(void);

// Test hook: `-test-pack-lookup <no>:<scale>`. Prints the CG hit and returns.
void pack_test_print_lookup(int no, int scale);

#endif /* __PACK_H__ */
