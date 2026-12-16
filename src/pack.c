/*
 * pack.c  XPK overlay packs (layout: work/docs/specs/P1a-xpk-tool.md)
 *
 * Every pack is mapped for the whole run. Index records are 40 bytes, sorted
 * by (type, no, scale), and are read with byte accessors (no alignment
 * assumptions).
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
#include <zlib.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "portab.h"
#include "system.h"
#include "pack.h"
#include "texttable.h"

#define HEADER_SIZE 128
#define RECORD_SIZE 40
#define KIND_COMMON 1
#define KIND_LANG 2
#define TYPE_CG 1
#define MAX_TYPE 6

// Logged at the default debug level (one line per pack at startup).
#define PACKLOG(fmt, ...) sys_message(1, "[pack] " fmt "\n", ##__VA_ARGS__)

enum { CRC_UNCHECKED = 0, CRC_OK = 1, CRC_BAD = 2 };

typedef struct {
	char *name;                 // file name (UTF-8), no directory
	const uint8_t *base;
	size_t size;
	int kind;
	int scale;                  // header scale
	char lang[9];
	char *display_name;         // UTF-8 name of the language, or NULL
	const uint8_t *index;
	uint32_t count;
	uint8_t *crc_state;         // per entry
	const uint8_t *text;        // text section (TXT1), or NULL
	size_t text_size;
} pack_file;

static pack_file *packs;
static int nr_packs;
static char active_lang[9];
// Active layers in lookup order: language packs first, then common packs.
static pack_file **layers;
static int nr_layers, nr_lang_layers;

static struct {
	unsigned lookups, hits_lang, hits_common, hd_direct, orig_cg_decodes, crc_fail;
} stats;

static inline uint16_t rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static inline uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline uint64_t rd64(const uint8_t *p) { return rd32(p) | ((uint64_t)rd32(p + 4) << 32); }

static inline const uint8_t *rec(const pack_file *p, uint32_t i) { return p->index + (size_t)i * RECORD_SIZE; }
static inline uint64_t make_key(unsigned type, uint32_t no, unsigned scale) {
	return ((uint64_t)type << 40) | ((uint64_t)no << 8) | scale;
}
static inline uint64_t rec_key(const uint8_t *r) { return make_key(r[0], rd32(r + 4), r[1]); }

// ---------------------------------------------------------------------------
// File mapping and directory listing

#ifdef _WIN32
static wchar_t *utf8_to_wide(const char *s) {
	int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
	if (n <= 0)
		return NULL;
	wchar_t *w = malloc(n * sizeof(wchar_t));
	if (w && !MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n)) {
		free(w);
		return NULL;
	}
	return w;
}

static char *wide_to_utf8(const wchar_t *w) {
	int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
	if (n <= 0)
		return NULL;
	char *s = malloc(n);
	if (s && !WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL)) {
		free(s);
		return NULL;
	}
	return s;
}

static const uint8_t *map_file(const char *path, size_t *size) {
	wchar_t *w = utf8_to_wide(path);
	if (!w)
		return NULL;
	HANDLE f = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	free(w);
	if (f == INVALID_HANDLE_VALUE)
		return NULL;
	LARGE_INTEGER sz;
	const uint8_t *view = NULL;
	if (GetFileSizeEx(f, &sz) && sz.QuadPart > 0 && (uint64_t)sz.QuadPart <= (size_t)-1) {
		HANDLE m = CreateFileMappingW(f, NULL, PAGE_READONLY, 0, 0, NULL);
		if (m) {
			view = MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0);
			CloseHandle(m);
			*size = (size_t)sz.QuadPart;
		}
	}
	CloseHandle(f);
	return view;
}

static void unmap_file(const uint8_t *base, size_t size) {
	(void)size;
	UnmapViewOfFile(base);
}

// Returns the names of *.xpk files (malloc'd UTF-8), unsorted.
static char **list_packs(const char *dir, int *n) {
	char *pat = malloc(strlen(dir) + 8);
	sprintf(pat, "%s/*.xpk", dir);
	wchar_t *w = utf8_to_wide(pat);
	free(pat);
	*n = 0;
	if (!w)
		return NULL;
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW(w, &fd);
	free(w);
	if (h == INVALID_HANDLE_VALUE)
		return NULL;
	char **names = NULL;
	int cap = 0;
	do {
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			continue;
		char *name = wide_to_utf8(fd.cFileName);
		if (!name)
			continue;
		if (*n == cap) {
			cap = cap ? cap * 2 : 8;
			names = realloc(names, cap * sizeof(char *));
		}
		names[(*n)++] = name;
	} while (FindNextFileW(h, &fd));
	FindClose(h);
	return names;
}
#else
static const uint8_t *map_file(const char *path, size_t *size) {
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return NULL;
	struct stat st;
	void *view = MAP_FAILED;
	if (fstat(fd, &st) == 0 && st.st_size > 0) {
		view = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
		*size = st.st_size;
	}
	close(fd);
	return view == MAP_FAILED ? NULL : view;
}

static void unmap_file(const uint8_t *base, size_t size) {
	munmap((void *)base, size);
}

static char **list_packs(const char *dir, int *n) {
	*n = 0;
	DIR *d = opendir(dir);
	if (!d)
		return NULL;
	char **names = NULL;
	int cap = 0;
	struct dirent *e;
	while ((e = readdir(d))) {
		size_t len = strlen(e->d_name);
		if (len < 5 || strcmp(e->d_name + len - 4, ".xpk"))
			continue;
		if (*n == cap) {
			cap = cap ? cap * 2 : 8;
			names = realloc(names, cap * sizeof(char *));
		}
		names[(*n)++] = strdup(e->d_name);
	}
	closedir(d);
	return names;
}
#endif

static int cmp_names(const void *a, const void *b) {
	return strcmp(*(char *const *)a, *(char *const *)b);
}

// ---------------------------------------------------------------------------
// Pack opening

// Returns true and fills `p` if the pack is valid.
static bool parse_pack(pack_file *p, const char *name) {
	const uint8_t *h = p->base;
	if (p->size < HEADER_SIZE || memcmp(h, "XPK1", 4)) {
		WARNING("%s: not an XPK file, skipped", name);
		return false;
	}
	if (rd16(h + 4) != 1 || rd16(h + 6) != HEADER_SIZE) {
		WARNING("%s: unsupported version %u / header size %u, skipped", name, rd16(h + 4), rd16(h + 6));
		return false;
	}
	p->kind = h[8];
	p->scale = h[9];
	if (p->kind != KIND_COMMON && p->kind != KIND_LANG) {
		WARNING("%s: unknown kind %d, skipped", name, p->kind);
		return false;
	}
	memcpy(p->lang, h + 12, 8);
	p->lang[8] = '\0';
	p->count = rd32(h + 20);
	uint64_t index_off = rd64(h + 24);
	uint32_t index_size = rd32(h + 32);
	if ((uint64_t)p->count * RECORD_SIZE != index_size || index_off < HEADER_SIZE ||
	    index_off > p->size || index_size > p->size - index_off) {
		WARNING("%s: bad index (count %u, off %llu, size %u), skipped", name, p->count,
			(unsigned long long)index_off, index_size);
		return false;
	}
	p->index = h + index_off;
	for (uint32_t i = 1; i < p->count; i++) {
		if (rec_key(rec(p, i - 1)) >= rec_key(rec(p, i))) {
			WARNING("%s: index is not sorted, skipped", name);
			return false;
		}
	}
	uint64_t name_off = rd64(h + 48);
	uint32_t name_size = rd32(h + 56);
	if (name_off && name_size && name_off <= p->size && name_size <= p->size - name_off) {
		p->display_name = malloc(name_size + 1);
		memcpy(p->display_name, h + name_off, name_size);
		p->display_name[name_size] = '\0';
	}
	uint32_t text_size = rd32(h + 36);
	uint64_t text_off = rd64(h + 40);
	if (text_size) {
		if (text_off >= HEADER_SIZE && text_off <= p->size && text_size <= p->size - text_off) {
			p->text = h + text_off;
			p->text_size = text_size;
		} else {
			WARNING("%s: text section is outside the file, ignored", name);
		}
	}
	p->crc_state = calloc(p->count ? p->count : 1, 1);
	return true;
}

static int lower_bound(const pack_file *p, uint64_t key) {
	uint32_t lo = 0, hi = p->count;
	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2;
		if (rec_key(rec(p, mid)) < key)
			lo = mid + 1;
		else
			hi = mid;
	}
	return lo;
}

// Index of the entry (type, no, scale) that has not failed its CRC, or -1.
static int find_entry(const pack_file *p, int type, int no, int scale) {
	if (no < 0)
		return -1;
	uint64_t key = make_key(type, no, scale);
	uint32_t i = lower_bound(p, key);
	if (i < p->count && rec_key(rec(p, i)) == key && p->crc_state[i] != CRC_BAD)
		return i;
	return -1;
}

static bool has_any_entry(const pack_file *p, int type, int no) {
	if (no < 0)
		return false;
	for (uint32_t i = lower_bound(p, make_key(type, no, 0)); i < p->count; i++) {
		const uint8_t *r = rec(p, i);
		if (r[0] != type || (int)rd32(r + 4) != no)
			break;
		if (p->crc_state[i] != CRC_BAD)
			return true;
	}
	return false;
}

static void rebuild_layers(void) {
	free(layers);
	layers = malloc((nr_packs + 1) * sizeof(*layers));
	nr_layers = nr_lang_layers = 0;
	bool use_lang = active_lang[0] && strcmp(active_lang, "ja");
	if (use_lang) {
		for (int i = 0; i < nr_packs; i++) {
			if (packs[i].kind == KIND_LANG && !strcmp(packs[i].lang, active_lang))
				layers[nr_layers++] = &packs[i];
		}
	}
	nr_lang_layers = nr_layers;
	for (int i = 0; i < nr_packs; i++) {
		if (packs[i].kind == KIND_COMMON)
			layers[nr_layers++] = &packs[i];
	}
}

static void log_duplicates(void) {
	for (int i = 1; i < nr_packs; i++) {
		if (packs[i].kind != KIND_COMMON)
			continue;
		for (int j = 0; j < i; j++) {
			if (packs[j].kind != KIND_COMMON)
				continue;
			unsigned dup = 0;
			for (uint32_t e = 0; e < packs[i].count; e++) {
				uint64_t key = rec_key(rec(&packs[i], e));
				uint32_t k = lower_bound(&packs[j], key);
				if (k < packs[j].count && rec_key(rec(&packs[j], k)) == key)
					dup++;
			}
			if (dup)
				PACKLOG("%u entries of %s are also in %s (the first in file-name order wins)",
				       dup, packs[i].name, packs[j].name);
		}
	}
}

static void print_stats(void) {
	unsigned msg_tl, msg_orig, str_tl;
	tt_get_stats(&msg_tl, &msg_orig, &str_tl);
	printf("pack-stats: lookups=%u hits_lang=%u hits_common=%u hd_direct=%u orig_cg_decodes=%u crc_fail=%u msg_tl=%u msg_orig=%u str_tl=%u\n",
	       stats.lookups, stats.hits_lang, stats.hits_common, stats.hd_direct,
	       stats.orig_cg_decodes, stats.crc_fail, msg_tl, msg_orig, str_tl);
	fflush(stdout);
}

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
// The browser build never exits, so atexit(print_stats) never runs: let the page ask.
EMSCRIPTEN_KEEPALIVE void pack_print_stats(void) { print_stats(); }
#endif

void pack_close(void) {
	for (int i = 0; i < nr_packs; i++) {
		unmap_file(packs[i].base, packs[i].size);
		free(packs[i].name);
		free(packs[i].display_name);
		free(packs[i].crc_state);
	}
	free(packs);
	free(layers);
	packs = NULL;
	layers = NULL;
	nr_packs = nr_layers = nr_lang_layers = 0;
}

void pack_init(const char *dir, const char *lang) {
	pack_close();
	const char *env = getenv("XSYS35_PACK_STATS");
	if (env && !strcmp(env, "1"))
		atexit(print_stats);

	snprintf(active_lang, sizeof(active_lang), "%s", lang && *lang ? lang : "ja");
	if (!dir || !*dir)
		return;
	int n;
	char **names = list_packs(dir, &n);
	if (!names)
		return;
	qsort(names, n, sizeof(char *), cmp_names);
	packs = calloc(n, sizeof(pack_file));
	for (int i = 0; i < n; i++) {
		char *path = malloc(strlen(dir) + strlen(names[i]) + 2);
		sprintf(path, "%s/%s", dir, names[i]);
		pack_file *p = &packs[nr_packs];
		memset(p, 0, sizeof(*p));
		p->base = map_file(path, &p->size);
		free(path);
		if (!p->base) {
			WARNING("%s: cannot open, skipped", names[i]);
		} else if (parse_pack(p, names[i])) {
			p->name = names[i];
			PACKLOG("%s kind=%s lang=%s scale=%d entries=%u", p->name,
			       p->kind == KIND_LANG ? "lang" : "common", p->lang[0] ? p->lang : "-", p->scale, p->count);
			nr_packs++;
			continue;
		}
		if (p->base)
			unmap_file(p->base, p->size);
		free(p->display_name);
		free(names[i]);
	}
	free(names);
	rebuild_layers();
	log_duplicates();
}

void pack_set_language(const char *lang) {
	snprintf(active_lang, sizeof(active_lang), "%s", lang && *lang ? lang : "ja");
	rebuild_layers();
}

const char *pack_get_language(void) {
	return active_lang;
}

int pack_language_count(void) {
	int n = 0;
	for (int i = 0; i < nr_packs; i++)
		n += packs[i].kind == KIND_LANG;
	return n;
}

bool pack_language_info(int index, const char **tag, const char **display_name) {
	for (int i = 0; i < nr_packs; i++) {
		if (packs[i].kind == KIND_LANG && index-- == 0) {
			*tag = packs[i].lang;
			*display_name = packs[i].display_name ? packs[i].display_name : packs[i].lang;
			return true;
		}
	}
	return false;
}

int pack_text_sections(const uint8_t **base, size_t *size, int max) {
	int n = 0;
	for (int l = 0; l < nr_lang_layers && n < max; l++) {
		if (layers[l]->text) {
			base[n] = layers[l]->text;
			size[n] = layers[l]->text_size;
			n++;
		}
	}
	return n;
}

// ---------------------------------------------------------------------------
// Lookup

// Verifies the payload once. Returns false (and marks the entry absent) on a
// range or CRC error.
static bool entry_ok(pack_file *p, uint32_t i) {
	if (p->crc_state[i] != CRC_UNCHECKED)
		return p->crc_state[i] == CRC_OK;
	const uint8_t *r = rec(p, i);
	uint64_t off = rd64(r + 8);
	uint32_t size = rd32(r + 16);
	bool ok = off <= p->size && size <= p->size - off &&
		(uint32_t)crc32(0, p->base + off, size) == rd32(r + 20);
	p->crc_state[i] = ok ? CRC_OK : CRC_BAD;
	if (!ok) {
		stats.crc_fail++;
		WARNING("%s: entry type=%d no=%u scale=%d is corrupt, ignored", p->name, r[0], rd32(r + 4), r[1]);
	}
	return ok;
}

static void fill_hit(pack_file *p, uint32_t i, bool from_lang, pack_hit *out) {
	const uint8_t *r = rec(p, i);
	out->data = p->base + rd64(r + 8);
	out->size = rd32(r + 16);
	out->crc = rd32(r + 20);
	out->scale = r[1];
	out->from_lang = from_lang;
	out->has_alpha = rd16(r + 2) & 1;
	out->meta_valid = (rd16(r + 2) >> 1) & 1;
	out->w = rd16(r + 24);
	out->h = rd16(r + 26);
	out->x = (int16_t)rd16(r + 28);
	out->y = (int16_t)rd16(r + 30);
	out->cgtype = r[32];
	out->depth = r[33];
	out->pack_name = p->name;
}

// One selection pass over the layers. Returns false when nothing applies.
// *idx is the entry index inside *pk.
static bool select_entry(int type, int no, int want, pack_file **pk, int *idx, bool *from_lang) {
	for (int l = 0; l < nr_layers; l++) {
		pack_file *p = layers[l];
		bool lang = l < nr_lang_layers;
		int i;
		if (type != TYPE_CG) {
			if ((i = find_entry(p, type, no, 1)) >= 0) {
				*pk = p; *idx = i; *from_lang = lang;
				return true;
			}
			continue;
		}
		if (lang) {
			if (!has_any_entry(p, type, no))
				continue;
			// The language layer decides for this no; it never falls through.
			i = find_entry(p, type, no, want);
			if (i < 0)
				i = find_entry(p, type, no, 1);
			if (i < 0)
				return false;
			*pk = p; *idx = i; *from_lang = true;
			return true;
		}
		i = find_entry(p, type, no, want);
		if (i < 0)
			i = find_entry(p, type, no, 1);
		if (i >= 0) {
			*pk = p; *idx = i; *from_lang = false;
			return true;
		}
	}
	return false;
}

static bool lookup_impl(int type, int no, int want_scale, pack_hit *out, bool count) {
	if (count)
		stats.lookups++;
	if (!nr_layers || type < 0 || type > MAX_TYPE)
		return false;
	for (;;) {
		pack_file *p;
		int i;
		bool lang;
		if (!select_entry(type, no, want_scale, &p, &i, &lang))
			return false;
		// The quiet lookup (preload) leaves the CRC to the caller: an entry
		// already found corrupt is skipped, an unchecked one is returned as is.
		if (count ? !entry_ok(p, i) : p->crc_state[i] == CRC_BAD)
			continue;   // marked absent now; select again
		fill_hit(p, i, lang, out);
		if (!count)
			return true;
		if (lang)
			stats.hits_lang++;
		else
			stats.hits_common++;
		return true;
	}
}

bool pack_lookup(int type, int no, int want_scale, pack_hit *out) {
	return lookup_impl(type, no, want_scale, out, true);
}

bool pack_lookup_quiet(int type, int no, int want_scale, pack_hit *out) {
	return lookup_impl(type, no, want_scale, out, false);
}

bool pack_has(int type, int no) {
	if (type < 0 || type > MAX_TYPE)
		return false;
	for (int l = 0; l < nr_layers; l++) {
		if (has_any_entry(layers[l], type, no))
			return true;
	}
	return false;
}

int pack_maxno(int type) {
	int max = 0;
	if (type < 0 || type > MAX_TYPE)
		return 0;
	for (int l = 0; l < nr_layers; l++) {
		const pack_file *p = layers[l];
		// last entry of this type = entry before the first of type + 1
		uint32_t end = lower_bound(p, make_key(type + 1, 0, 0));
		if (end > 0 && rec(p, end - 1)[0] == type) {
			uint32_t no = rd32(rec(p, end - 1) + 4);
			if ((int)no + 1 > max)
				max = no + 1;
		}
	}
	return max;
}

void pack_count_layer_hit(bool from_lang) {
	stats.lookups++;
	if (from_lang)
		stats.hits_lang++;
	else
		stats.hits_common++;
}

void pack_count_hd_direct(void) { stats.hd_direct++; }
void pack_count_orig_decode(void) { stats.orig_cg_decodes++; }

void pack_test_print_lookup(int no, int scale) {
	pack_hit h;
	if (pack_lookup(TYPE_CG, no, scale, &h))
		printf("pack-lookup: no=%d want=%d layer=%s pack=%s scale=%d size=%zu crc=%08x meta=%dx%d+%d+%d type=%d depth=%d\n",
		       no, scale, h.from_lang ? "lang" : "common", h.pack_name, h.scale, h.size, (unsigned)h.crc,
		       h.w, h.h, h.x, h.y, h.cgtype, h.depth);
	else
		printf("pack-lookup: no=%d want=%d layer=none\n", no, scale);
	fflush(stdout);
}
