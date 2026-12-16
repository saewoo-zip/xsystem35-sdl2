/*
 * tendency.c  Hidden per-character "tendency" variables, viewable/editable from a dialog
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tendency.h"
#include "profile.h"
#include "variable.h"

#define SYSVAR_COUNT 65536
#define LABEL_SIZE 64

static int count;
static int threshold = 100;
static int vars[TENDENCY_MAX];
static char labels[TENDENCY_MAX][LABEL_SIZE];

static const char *skip_space(const char *s) {
	while (*s == ' ' || *s == '\t')
		s++;
	return s;
}

// Parses a comma-separated list of variable numbers. Returns the count, or 0 on any error.
static int parse_vars(const char *s, int *out) {
	int n = 0;
	while (1) {
		s = skip_space(s);
		char *end;
		long v = strtol(s, &end, 10);
		if (end == s || v < 0 || v >= SYSVAR_COUNT || n >= TENDENCY_MAX)
			return 0;
		out[n++] = (int)v;
		s = skip_space(end);
		if (!*s)
			return n;
		if (*s != ',')
			return 0;
		s++;
	}
}

int tendency_configure(const char *vars_str, const char *labels_str, const char *threshold_str) {
	count = 0;
	threshold = 100;
	if (!vars_str || !*vars_str)
		return 0;
	int parsed[TENDENCY_MAX];
	int n = parse_vars(vars_str, parsed);
	if (!n)
		return 0;

	for (int i = 0; i < n; i++) {
		vars[i] = parsed[i];
		snprintf(labels[i], LABEL_SIZE, "#%d", parsed[i]);
	}
	// Labels: split at commas, trim blanks; extra labels are ignored.
	const char *p = labels_str ? labels_str : "";
	for (int i = 0; i < n && *p; i++) {
		const char *end = strchr(p, ',');
		size_t len = end ? (size_t)(end - p) : strlen(p);
		const char *start = skip_space(p);
		const char *stop = p + len;
		while (stop > start && (stop[-1] == ' ' || stop[-1] == '\t'))
			stop--;
		size_t l = stop - start;
		if (l >= LABEL_SIZE) {
			l = LABEL_SIZE - 1;
			while (l > 0 && ((unsigned char)start[l] & 0xC0) == 0x80)  // don't cut a UTF-8 sequence
				l--;
		}
		if (l > 0) {
			memcpy(labels[i], start, l);
			labels[i][l] = '\0';
		}
		p = end ? end + 1 : p + len;
	}
	if (threshold_str && *threshold_str) {
		char *end;
		long t = strtol(threshold_str, &end, 10);
		if (!*end)
			threshold = (int)t;
	}
	count = n;
	return n;
}

void tendency_init(void) {
	tendency_configure(get_profile("tendency_vars"), get_profile("tendency_labels"),
	                   get_profile("tendency_threshold"));
}

bool tendency_available(void) { return count > 0; }
int tendency_count(void) { return count; }
int tendency_threshold(void) { return threshold; }

int tendency_var(int i) {
	return i >= 0 && i < count ? vars[i] : -1;
}

const char *tendency_label(int i) {
	return i >= 0 && i < count ? labels[i] : "";
}

int tendency_get(int i) {
	if (i < 0 || i >= count)
		return 0;
	return sysVar[vars[i]];
}

bool tendency_initialised(int i) {
	return tendency_get(i) != 0;
}

bool tendency_set(int i, int value) {
	if (i < 0 || i >= count || !tendency_initialised(i))
		return false;
	if (value < TENDENCY_MIN_VALUE)
		value = TENDENCY_MIN_VALUE;
	if (value > TENDENCY_MAX_VALUE)
		value = TENDENCY_MAX_VALUE;
	sysVar[vars[i]] = (vmvar_t)value;
	return true;
}

bool tendency_adjust(int i, int delta) {
	if (i < 0 || i >= count)
		return false;
	return tendency_set(i, tendency_get(i) + delta);
}

bool tendency_is_dominant(int value) {
	return value <= threshold;
}

const char *tendency_route_text(int value, enum tendency_lang lang) {
	if (value == 0)
		return "\xE2\x80\x94";  // em dash
	bool dom = tendency_is_dominant(value);
	switch (lang) {
	case TENDENCY_LANG_JA:
		return dom ? "主導（購入成功）" : "逆襲（購入失敗）";
	case TENDENCY_LANG_EN:
		return dom ? "Dominant (purchase succeeds)" : "Turns the tables (purchase fails)";
	default:
		return dom ? "주도 (구입 성공)" : "역습 (구입 실패)";
	}
}

void tendency_note_text(enum tendency_lang lang, char *buf, size_t size) {
	switch (lang) {
	case TENDENCY_LANG_JA:
		snprintf(buf, size, "%d以下 = 主導、%d超 = 逆襲。場面の選択肢ごとに±1。", threshold, threshold);
		break;
	case TENDENCY_LANG_EN:
		snprintf(buf, size, "%d or less = dominant, over %d = turns the tables. Each scene choice moves it by 1.", threshold, threshold);
		break;
	default:
		snprintf(buf, size, "%d 이하 = 주도, %d 초과 = 역습. 장면 선택지마다 ±1.", threshold, threshold);
		break;
	}
}
