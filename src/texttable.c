/*
 * texttable.c  Translation table (TXT1 section of a language pack)
 *
 * Layout (little endian, all offsets relative to the start of the section):
 *   +0 "TXT1"  +4 u32 version(1)  +8 u32 ain_msg_count  +12 u32 ain_crc32
 *   +16 u32 msg_count  +20 u32 str_count  +24 u64 msg_index_off
 *   +32 u64 str_index_off  +40 u64 blob_off  +48 u32 blob_size  +52 u32 0
 * msg record: {u32 off, u32 len}; off == 0xFFFFFFFF && len == 0: no translation.
 * str record (24 bytes, sorted by hash, then by original):
 *   {u64 fnv1a64(orig), u32 orig_off, u32 orig_len, u32 off, u32 len}
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
*/

#include "config.h"

#include <stdlib.h>
#include <string.h>

#include "portab.h"
#include "system.h"
#include "pack.h"
#include "texttable.h"
#include "utfsjis.h"

#define HEADER_SIZE 56
#define STR_RECORD_SIZE 24
#define MAX_TABLES 16
#define NO_TRANSLATION 0xFFFFFFFFu

typedef struct {
	const uint8_t *base;
	size_t size;
	uint32_t msg_count, str_count;
	uint64_t msg_index, str_index;
} tt_table;

static tt_table tables[MAX_TABLES];
static int nr_tables;
static bool ain_known;
static uint32_t ain_crc, ain_msgs;
static bool force_hash;
static uint64_t forced_hash;
static struct { unsigned msg_tl, msg_orig, str_tl; } stats;

static inline uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline uint64_t rd64(const uint8_t *p) { return rd32(p) | ((uint64_t)rd32(p + 4) << 32); }

uint64_t tt_fnv1a64(const void *data, size_t len) {
	const uint8_t *p = data;
	uint64_t h = 0xcbf29ce484222325ull;
	for (size_t i = 0; i < len; i++) {
		h ^= p[i];
		h *= 0x100000001b3ull;
	}
	return h;
}

static uint64_t key_hash(const void *data, size_t len) {
	return force_hash ? forced_hash : tt_fnv1a64(data, len);
}

void tt_test_force_hash(bool enable, uint64_t hash) {
	force_hash = enable;
	forced_hash = hash;
}

void tt_set_ain(uint32_t file_crc32, uint32_t msg_count) {
	ain_known = true;
	ain_crc = file_crc32;
	ain_msgs = msg_count;
}

void tt_clear(void) {
	nr_tables = 0;
}

int tt_table_count(void) {
	return nr_tables;
}

static bool range_ok(size_t size, uint64_t off, uint64_t len) {
	return off <= size && len <= size - off;
}

bool tt_add_section(const uint8_t *base, size_t size, const char *name) {
	if (nr_tables >= MAX_TABLES) {
		WARNING("%s: too many text tables, ignored", name);
		return false;
	}
	if (size < HEADER_SIZE || memcmp(base, "TXT1", 4) || rd32(base + 4) != 1) {
		WARNING("%s: not a TXT1 text section, ignored", name);
		return false;
	}
	tt_table t = {
		.base = base,
		.size = size,
		.msg_count = rd32(base + 16),
		.str_count = rd32(base + 20),
		.msg_index = rd64(base + 24),
		.str_index = rd64(base + 32),
	};
	uint64_t blob_off = rd64(base + 40);
	uint32_t blob_size = rd32(base + 48);
	if (!ain_known || rd32(base + 12) != ain_crc || rd32(base + 8) != ain_msgs || t.msg_count != ain_msgs) {
		WARNING("%s: text table was built for another System39.ain (crc %08x, %u messages; this game: %08x, %u), ignored",
			name, rd32(base + 12), rd32(base + 8), ain_known ? ain_crc : 0, ain_known ? ain_msgs : 0);
		return false;
	}
	if (!range_ok(size, t.msg_index, (uint64_t)t.msg_count * 8) ||
	    !range_ok(size, t.str_index, (uint64_t)t.str_count * STR_RECORD_SIZE) ||
	    !range_ok(size, blob_off, blob_size)) {
		WARNING("%s: text table index is outside the section, ignored", name);
		return false;
	}
	tables[nr_tables++] = t;
	return true;
}

void tt_reload(void) {
	tt_clear();
	const uint8_t *base[MAX_TABLES];
	size_t size[MAX_TABLES];
	int n = pack_text_sections(base, size, MAX_TABLES);
	for (int i = 0; i < n; i++)
		tt_add_section(base[i], size[i], "text section");
}

static char *dup_utf8(const tt_table *t, uint32_t off, uint32_t len, const char *suffix) {
	if (!range_ok(t->size, off, len))
		return NULL;
	size_t slen = suffix ? strlen(suffix) : 0;
	char *s = malloc(len + slen + 1);
	memcpy(s, t->base + off, len);
	if (slen)
		memcpy(s + len, suffix, slen);
	s[len + slen] = '\0';
	return s;
}

char *tt_msg(uint32_t index) {
	for (int i = 0; i < nr_tables; i++) {
		const tt_table *t = &tables[i];
		if (index >= t->msg_count)
			continue;
		const uint8_t *r = t->base + t->msg_index + (size_t)index * 8;
		uint32_t off = rd32(r), len = rd32(r + 4);
		if (off == NO_TRANSLATION && len == 0)
			continue;
		char *s = dup_utf8(t, off, len, NULL);
		if (s) {
			stats.msg_tl++;
			return s;
		}
	}
	return NULL;
}

static char *str_lookup(const char *orig, size_t len, const char *suffix) {
	uint64_t hash = key_hash(orig, len);
	for (int i = 0; i < nr_tables; i++) {
		const tt_table *t = &tables[i];
		// lower bound by hash, then scan the run of equal hashes
		uint32_t lo = 0, hi = t->str_count;
		while (lo < hi) {
			uint32_t mid = lo + (hi - lo) / 2;
			if (rd64(t->base + t->str_index + (size_t)mid * STR_RECORD_SIZE) < hash)
				lo = mid + 1;
			else
				hi = mid;
		}
		for (; lo < t->str_count; lo++) {
			const uint8_t *r = t->base + t->str_index + (size_t)lo * STR_RECORD_SIZE;
			if (rd64(r) != hash)
				break;
			uint32_t olen = rd32(r + 12);
			if (olen != len || !range_ok(t->size, rd32(r + 8), olen) ||
			    memcmp(t->base + rd32(r + 8), orig, len))
				continue;
			char *s = dup_utf8(t, rd32(r + 16), rd32(r + 20), suffix);
			if (s)
				return s;
		}
	}
	return NULL;
}

char *tt_str(const char *orig) {
	if (!nr_tables || !*orig)
		return NULL;
	size_t len = strlen(orig);
	char *s = str_lookup(orig, len, NULL);
	if (!s) {
		// Trailing full-width spaces (81 40), counted on character boundaries.
		size_t keep = 0, i = 0;
		unsigned pad = 0, run = 0;
		while (i < len) {
			const uint8_t *c = (const uint8_t *)orig + i;
			if (CHECKSJIS1BYTE(c[0]) && c[1]) {
				if (c[0] == 0x81 && c[1] == 0x40) {
					run++;
				} else {
					run = 0;
					keep = i + 2;
				}
				i += 2;
			} else {
				run = 0;
				keep = ++i;
			}
		}
		pad = run;
		if (pad && keep) {
			char *suffix = malloc(pad * 3 + 1);
			for (unsigned k = 0; k < pad; k++)
				memcpy(suffix + k * 3, "\xe3\x80\x80", 3);
			suffix[pad * 3] = '\0';
			s = str_lookup(orig, keep, suffix);
			free(suffix);
		}
	}
	if (s)
		stats.str_tl++;
	return s;
}

void tt_count_msg_orig(void) {
	stats.msg_orig++;
}

void tt_get_stats(unsigned *msg_tl, unsigned *msg_orig, unsigned *str_tl) {
	*msg_tl = stats.msg_tl;
	*msg_orig = stats.msg_orig;
	*str_tl = stats.str_tl;
}
