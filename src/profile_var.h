/*
 * profile_var.h  Profile values that name a game variable
 *
 * Keys such as autoplay_var or tendency_vars accept either a variable number
 * or a variable name from the AIN VARI table (e.g. "globalAutoFlag"). The
 * profile is UTF-8; the AIN holds Shift_JIS names, so names are converted.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef __PROFILE_VAR_H__
#define __PROFILE_VAR_H__

#include <stdbool.h>
#include "s39ain.h"

#define PROFILE_VAR_COUNT 65536

// The AIN that names are looked up in (NULL = numbers only). Call after the AIN is loaded.
void profile_var_set_ain(const S39AIN *ain);

// Index of the variable called `utf8_name` in the AIN, or -1.
int ain_var_find(const S39AIN *ain, const char *utf8_name);

// Parses one number or name (surrounding blanks ignored). No messages.
bool profile_var_parse(const S39AIN *ain, const char *s, int *out);
// Parses a comma-separated list of numbers/names. Returns the count, or 0 if empty or
// any element is invalid / there are more than `max`.
int profile_var_parse_list(const S39AIN *ain, const char *s, int *out, int max);

// Same, with the AIN given to profile_var_set_ain() and a WARNING for a bad value.
// `what` is the profile key shown in the message.
bool profile_var_value(const char *what, const char *s, int *out);
int profile_var_values(const char *what, const char *s, int *out, int max);

// Reads profile key `key`. Missing key -> `def` (no message); invalid value -> -1 + WARNING.
int profile_var_index(const char *key, int def);
// Reads a comma list from profile key `key`. Returns the count (0 if missing or invalid).
int profile_var_list(const char *key, int *out, int max);

#endif /* __PROFILE_VAR_H__ */
