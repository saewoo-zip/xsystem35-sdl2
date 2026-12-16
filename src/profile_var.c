/*
 * profile_var.c  Profile values that name a game variable (number or AIN name)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <stdlib.h>
#include <string.h>

#include "profile_var.h"
#include "portab.h"
#include "profile.h"
#include "system.h"
#include "utfsjis.h"

static const S39AIN *cur_ain;

void profile_var_set_ain(const S39AIN *ain) {
	cur_ain = ain;
}

int ain_var_find(const S39AIN *ain, const char *utf8_name) {
	if (!ain || !ain->var || !utf8_name || !*utf8_name)
		return -1;
	uint8_t *sjis = utf2sjis((const uint8_t *)utf8_name);
	int found = -1;
	for (int i = 0; i < ain->varnum && found < 0; i++) {
		if (!ain->var[i])
			continue;
		if ((sjis && !strcmp(ain->var[i], (const char *)sjis)) || !strcmp(ain->var[i], utf8_name))
			found = i;
	}
	free(sjis);
	return found;
}

// Token = s[0..len) with blanks trimmed.
static bool parse_token(const S39AIN *ain, const char *s, size_t len, int *out) {
	while (len && (*s == ' ' || *s == '\t')) {
		s++;
		len--;
	}
	while (len && (s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\r' || s[len - 1] == '\n'))
		len--;
	if (!len)
		return false;
	char buf[256];
	if (len >= sizeof(buf))
		return false;
	memcpy(buf, s, len);
	buf[len] = '\0';

	char *end;
	long v = strtol(buf, &end, 0);
	if (!*end) {
		if (v < 0 || v >= PROFILE_VAR_COUNT)
			return false;
		*out = (int)v;
		return true;
	}
	int idx = ain_var_find(ain, buf);
	if (idx < 0 || idx >= PROFILE_VAR_COUNT)
		return false;
	*out = idx;
	return true;
}

bool profile_var_parse(const S39AIN *ain, const char *s, int *out) {
	return s && parse_token(ain, s, strlen(s), out);
}

int profile_var_parse_list(const S39AIN *ain, const char *s, int *out, int max) {
	if (!s || !*s)
		return 0;
	int n = 0;
	while (1) {
		const char *end = strchr(s, ',');
		size_t len = end ? (size_t)(end - s) : strlen(s);
		if (n >= max || !parse_token(ain, s, len, &out[n]))
			return 0;
		n++;
		if (!end)
			return n;
		s = end + 1;
	}
}

bool profile_var_value(const char *what, const char *s, int *out) {
	if (!profile_var_parse(cur_ain, s, out)) {
		WARNING("%s: '%s' is not a variable number or an AIN variable name", what, s ? s : "");
		return false;
	}
	return true;
}

int profile_var_values(const char *what, const char *s, int *out, int max) {
	int n = profile_var_parse_list(cur_ain, s, out, max);
	if (!n && s && *s)
		WARNING("%s: '%s' is not a list of variable numbers / AIN variable names", what, s);
	return n;
}

int profile_var_index(const char *key, int def) {
	const char *s = get_profile(key);
	if (!s || !*s)
		return def;
	int v;
	return profile_var_value(key, s, &v) ? v : -1;
}

int profile_var_list(const char *key, int *out, int max) {
	return profile_var_values(key, get_profile(key), out, max);
}
