/*
 * Unit tests for XPK overlay packs: layer rule, CRC check, bad headers.
 * The test writes small packs with a minimal XPK writer.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "pack.h"
#include "unittest.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <process.h>
#define MKDIR(p) _mkdir(p)
#define rmdir _rmdir
#else
#include <sys/stat.h>
#include <unistd.h>
#define MKDIR(p) mkdir(p, 0755)
#endif

#define T_SCO 0
#define T_CG 1
#define T_WAVE 2

typedef struct {
	int type, no, scale;
	const char *payload;
	bool bad_crc;
} tentry;

static void put16(uint8_t *p, unsigned v) { p[0] = v; p[1] = v >> 8; }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }
static void put64(uint8_t *p, uint64_t v) { put32(p, (uint32_t)v); put32(p + 4, (uint32_t)(v >> 32)); }

static int cmp_entry(const void *a, const void *b) {
	const tentry *x = a, *y = b;
	if (x->type != y->type) return x->type - y->type;
	if (x->no != y->no) return x->no - y->no;
	return x->scale - y->scale;
}

// Writes a pack. Layout as in P1a: header, 16-aligned payloads, index, name.
static void write_pack(const char *path, int kind, const char *lang, tentry *e, int n) {
	qsort(e, n, sizeof(tentry), cmp_entry);
	size_t cap = 128 + 4096;
	for (int i = 0; i < n; i++)
		cap += strlen(e[i].payload) + 32;
	uint8_t *buf = calloc(1, cap + n * 40 + 64);
	size_t pos = 128;
	uint8_t *rec = calloc(n ? n : 1, 40);
	for (int i = 0; i < n; i++) {
		size_t len = strlen(e[i].payload);
		memcpy(buf + pos, e[i].payload, len);
		uint8_t *r = rec + i * 40;
		r[0] = e[i].type;
		r[1] = e[i].scale;
		if (e[i].type == T_CG)
			put16(r + 2, 3);   // has_alpha | meta_valid
		put32(r + 4, e[i].no);
		put64(r + 8, pos);
		put32(r + 16, len);
		uint32_t crc = crc32(0, (const uint8_t *)e[i].payload, len);
		put32(r + 20, e[i].bad_crc ? crc ^ 1 : crc);
		if (e[i].type == T_CG) {
			put16(r + 24, 64);
			put16(r + 26, 48);
			put16(r + 28, (uint16_t)-3);
			put16(r + 30, 5);
			r[32] = 7;
			r[33] = 24;
		}
		pos += (len + 15) & ~(size_t)15;
	}
	size_t index_off = pos;
	memcpy(buf + pos, rec, n * 40);
	pos += n * 40;
	memcpy(buf, "XPK1", 4);
	put16(buf + 4, 1);
	put16(buf + 6, 128);
	buf[8] = kind;
	memcpy(buf + 12, lang, strlen(lang));
	put32(buf + 20, n);
	put64(buf + 24, index_off);
	put32(buf + 32, n * 40);
	FILE *f = fopen(path, "wb");
	ASSERT_TRUE(f != NULL);
	ASSERT_EQUAL((int)fwrite(buf, 1, pos, f), (int)pos);
	fclose(f);
	free(buf);
	free(rec);
}

static void write_raw(const char *path, const void *data, size_t n) {
	FILE *f = fopen(path, "wb");
	ASSERT_TRUE(f != NULL);
	fwrite(data, 1, n, f);
	fclose(f);
}

static bool is(const pack_hit *h, const char *payload) {
	return h->size == strlen(payload) && !memcmp(h->data, payload, h->size);
}

static void lookup_cg(int no, int scale, const char *payload, int hit_scale, bool from_lang) {
	pack_hit h;
	ASSERT_TRUE(pack_lookup(T_CG, no, scale, &h));
	ASSERT_TRUE(is(&h, payload));
	ASSERT_EQUAL(h.scale, hit_scale);
	ASSERT_EQUAL(h.from_lang, from_lang);
	ASSERT_TRUE(h.meta_valid);
	ASSERT_EQUAL(h.w, 64);
	ASSERT_EQUAL(h.h, 48);
	ASSERT_EQUAL(h.x, -3);
	ASSERT_EQUAL(h.y, 5);
	ASSERT_EQUAL(h.cgtype, 7);
	ASSERT_EQUAL(h.depth, 24);
}

static void lookup_sco(int no, const char *payload, bool from_lang) {
	pack_hit h;
	ASSERT_TRUE(pack_lookup(T_SCO, no, 1, &h));
	ASSERT_TRUE(is(&h, payload));
	ASSERT_EQUAL(h.from_lang, from_lang);
}

static void absent(int type, int no, int scale) {
	pack_hit h;
	ASSERT_FALSE(pack_lookup(type, no, scale, &h));
}

void pack_test(void) {
	const char *tmp = getenv("TEMP");
	if (!tmp) tmp = getenv("TMPDIR");
	if (!tmp) tmp = "/tmp";
	char dir[512], path[600];
	snprintf(dir, sizeof(dir), "%s/xpk_unittest_%d", tmp, (int)getpid());
	MKDIR(dir);

	tentry ko[] = {
		{T_CG, 10, 1, "KO10"},
		{T_CG, 11, 1, "KO11s1"}, {T_CG, 11, 3, "KO11s3"},
		{T_CG, 12, 1, "KO12bad", true},
		{T_CG, 13, 1, "KO13bad", true},
		{T_SCO, 5, 1, "KOSCO5"},
	};
	tentry fr[] = {
		{T_CG, 10, 1, "FR10"},
		{T_SCO, 5, 1, "FRSCO5"}, {T_SCO, 6, 1, "FRSCO6"},
	};
	tentry ca[] = {
		{T_CG, 10, 3, "A10s3"}, {T_CG, 13, 3, "A13s3"}, {T_CG, 20, 3, "A20s3"}, {T_CG, 30, 1, "A30s1"},
		{T_SCO, 5, 1, "ASCO5"}, {T_SCO, 7, 1, "ASCO7"}, {T_WAVE, 9, 1, "AWAVE9"},
	};
	tentry cb[] = {
		{T_CG, 20, 3, "B20s3"}, {T_CG, 40, 1, "B40s1"}, {T_CG, 40, 3, "B40s3"},
		{T_SCO, 7, 1, "BSCO7"}, {T_SCO, 8, 1, "BSCO8"},
	};
	// Names are listed in byte order: a_ko < b_fr < c_common < d_common < e_garbage...
	snprintf(path, sizeof(path), "%s/a_ko.xpk", dir);
	write_pack(path, 2, "ko", ko, sizeof(ko) / sizeof(ko[0]));
	snprintf(path, sizeof(path), "%s/b_fr.xpk", dir);
	write_pack(path, 2, "fr", fr, sizeof(fr) / sizeof(fr[0]));
	snprintf(path, sizeof(path), "%s/c_common.xpk", dir);
	write_pack(path, 1, "", ca, sizeof(ca) / sizeof(ca[0]));
	snprintf(path, sizeof(path), "%s/d_common.xpk", dir);
	write_pack(path, 1, "", cb, sizeof(cb) / sizeof(cb[0]));
	// Bad packs: garbage, a truncated header, a bad version, an index outside the file.
	snprintf(path, sizeof(path), "%s/e_garbage.xpk", dir);
	write_raw(path, "this is not a pack", 18);
	uint8_t hdr[128];
	memset(hdr, 0, sizeof(hdr));
	memcpy(hdr, "XPK1", 4);
	snprintf(path, sizeof(path), "%s/f_short.xpk", dir);
	write_raw(path, hdr, 100);
	put16(hdr + 4, 2);
	put16(hdr + 6, 128);
	snprintf(path, sizeof(path), "%s/g_version.xpk", dir);
	write_raw(path, hdr, 128);
	put16(hdr + 4, 1);
	hdr[8] = 1;
	put32(hdr + 20, 1000000);
	put64(hdr + 24, 128);
	put32(hdr + 32, 40000000);
	snprintf(path, sizeof(path), "%s/h_index.xpk", dir);
	write_raw(path, hdr, 128);
	snprintf(path, sizeof(path), "%s/z_other.txt", dir);
	write_raw(path, "ignored", 7);

	// No such directory: no packs, no crash.
	pack_init("this/directory/does/not/exist", "ko");
	absent(T_SCO, 5, 1);
	ASSERT_FALSE(pack_has(T_SCO, 5));
	ASSERT_EQUAL(pack_maxno(T_SCO), 0);

	// Active language ko.
	pack_init(dir, "ko");
	ASSERT_EQUAL(pack_language_count(), 2);
	const char *tag, *name;
	ASSERT_TRUE(pack_language_info(0, &tag, &name));
	ASSERT_STRCMP(tag, "ko");
	// non-CG: language packs first, then common packs in name order.
	lookup_sco(5, "KOSCO5", true);
	lookup_sco(7, "ASCO7", false);
	lookup_sco(8, "BSCO8", false);
	absent(T_SCO, 6, 1);          // only in the inactive fr pack
	absent(T_SCO, 99, 1);
	absent(T_WAVE, 5, 1);
	ASSERT_TRUE(pack_has(T_WAVE, 9));
	ASSERT_FALSE(pack_has(T_SCO, 6));
	ASSERT_EQUAL(pack_maxno(T_SCO), 9);
	ASSERT_EQUAL(pack_maxno(T_WAVE), 10);
	ASSERT_EQUAL(pack_maxno(T_CG), 41);
	// CG: the language layer decides when it has the no.
	lookup_cg(10, 3, "KO10", 1, true);        // common has x3, but it must not be used
	lookup_cg(10, 1, "KO10", 1, true);
	lookup_cg(11, 3, "KO11s3", 3, true);
	lookup_cg(11, 1, "KO11s1", 1, true);
	lookup_cg(20, 3, "A20s3", 3, false);      // language lacks it: first common pack wins
	lookup_cg(30, 3, "A30s1", 1, false);      // common has only scale 1
	lookup_cg(40, 3, "B40s3", 3, false);
	lookup_cg(40, 1, "B40s1", 1, false);
	absent(T_CG, 20, 1);                      // no scale-1 entry anywhere
	absent(T_CG, 21, 3);
	// Corrupt payloads are absent and the lookup falls through.
	absent(T_CG, 12, 3);
	ASSERT_FALSE(pack_has(T_CG, 12));
	lookup_cg(13, 3, "A13s3", 3, false);
	lookup_cg(13, 3, "A13s3", 3, false);      // stays absent (cached state)

	// Language fr: its own packs, not ko's.
	pack_set_language("fr");
	lookup_sco(5, "FRSCO5", true);
	lookup_sco(6, "FRSCO6", true);
	lookup_cg(10, 3, "FR10", 1, true);
	absent(T_CG, 11, 3);                      // fr lacks it, no common pack has it

	// Japanese (default): no language layer at all.
	pack_set_language("ja");
	lookup_sco(5, "ASCO5", false);
	lookup_cg(10, 3, "A10s3", 3, false);
	absent(T_CG, 11, 3);
	ASSERT_STRCMP(pack_get_language(), "ja");

	// A language with no pack behaves like ja.
	pack_set_language("xx");
	lookup_cg(10, 3, "A10s3", 3, false);

	pack_close();
	const char *files[] = {"a_ko.xpk", "b_fr.xpk", "c_common.xpk", "d_common.xpk", "e_garbage.xpk",
	                       "f_short.xpk", "g_version.xpk", "h_index.xpk", "z_other.txt"};
	for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
		snprintf(path, sizeof(path), "%s/%s", dir, files[i]);
		remove(path);
	}
	rmdir(dir);
}
