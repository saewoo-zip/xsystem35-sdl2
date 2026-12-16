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
static int day_var = -1;
static int day_max = 30;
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
	tendency_day_configure(get_profile("gameday_var"), get_profile("gameday_max"));
}

bool tendency_available(void) { return count > 0; }
bool tendency_dialog_available(void) { return count > 0 || day_var >= 0; }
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

bool tendency_set_route(int i, bool dominant) {
	if (i < 0 || i >= count || !tendency_initialised(i))
		return false;
	sysVar[vars[i]] = (vmvar_t)(threshold + (dominant ? -TENDENCY_ROUTE_MARGIN : TENDENCY_ROUTE_MARGIN));
	return true;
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
		snprintf(buf, size, "%s", "主導 = 壱哉が主導して購入成功、逆襲 = 相手が反撃して去る。最終夜イベントにのみ影響。");
		break;
	case TENDENCY_LANG_EN:
		snprintf(buf, size, "%s", "Dominant = Ichiya takes the lead and the purchase succeeds; turns the tables = the other person fights back and leaves. Affects only the final night event.");
		break;
	default:
		snprintf(buf, size, "%s", "주도 = 이치야가 주도해 구입 성공, 역습 = 상대가 반격해 떠남. 최종 밤 이벤트에만 영향.");
		break;
	}
}

void tendency_status_text(int value, enum tendency_lang lang, char *buf, size_t size) {
	if (value == 0)
		snprintf(buf, size, "%s", tendency_route_text(0, lang));
	else
		snprintf(buf, size, "%s \xC2\xB7 %d", tendency_route_text(value, lang), value);
}

int tendency_day_configure(const char *var, const char *max) {
	day_var = -1;
	day_max = 30;
	if (!var || !*var)
		return 0;
	char *end;
	long v = strtol(var, &end, 10);
	if (*end || v < 0 || v >= SYSVAR_COUNT)
		return 0;
	if (max && *max) {
		long m = strtol(max, &end, 10);
		if (!*end && m >= 1 && m < 1000)
			day_max = (int)m;
	}
	day_var = (int)v;
	return 1;
}

bool tendency_day_available(void) { return day_var >= 0; }
int tendency_day_max(void) { return day_max; }

int tendency_day_get(void) {
	return day_var >= 0 ? sysVar[day_var] : 0;
}

bool tendency_day_set(int day) {
	if (day_var < 0 || sysVar[day_var] == 0)
		return false;
	if (day < 1)
		day = 1;
	if (day > day_max)
		day = day_max;
	sysVar[day_var] = (vmvar_t)day;
	return true;
}

bool tendency_day_adjust(int delta) {
	return tendency_day_set(tendency_day_get() + delta);
}

void tendency_day_text(enum tendency_lang lang, char *buf, size_t size) {
	int d = tendency_day_get();
	if (d == 0) {
		snprintf(buf, size, "%s", tendency_route_text(0, lang));
		return;
	}
	int left = day_max - d;
	if (left < 0)
		left = 0;
	switch (lang) {
	case TENDENCY_LANG_JA:
		snprintf(buf, size, "%d日目（残り%d日）", d, left);
		break;
	case TENDENCY_LANG_EN:
		snprintf(buf, size, "Day %d (%d left)", d, left);
		break;
	default:
		snprintf(buf, size, "%d일째 (남은 %d일)", d, left);
		break;
	}
}
