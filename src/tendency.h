/*
 * tendency.h  Hidden game values (per-character route tendency, day counter), editable from a dialog
 *
 * Profile keys (all required for the feature to be on, except the threshold):
 *   tendency_vars:      comma-separated variable numbers, e.g. 220,221,222,223
 *   tendency_labels:    comma-separated UTF-8 labels, same order
 *   tendency_threshold: value <= threshold is the "dominant" route (default 100)
 *   gameday_var:        variable holding the day counter (1..gameday_max)
 *   gameday_max:        last playable day (default 30)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef __TENDENCY_H__
#define __TENDENCY_H__

#include <stddef.h>
#include "portab.h"

#define TENDENCY_MAX 4
#define TENDENCY_ROUTE_MARGIN 50  // route values are threshold -/+ this

enum tendency_lang { TENDENCY_LANG_KO, TENDENCY_LANG_JA, TENDENCY_LANG_EN };

// Reads the profile keys above. Call after load_profile().
void tendency_init(void);
// Same as tendency_init() with explicit strings (NULL = key missing). Returns the
// number of variables, 0 if the feature is off (missing/invalid configuration).
int tendency_configure(const char *vars, const char *labels, const char *threshold);

// True if the per-character variables are configured.
bool tendency_available(void);
// True if either the tendency variables or the day variable are configured.
bool tendency_dialog_available(void);
int tendency_count(void);
int tendency_threshold(void);
int tendency_var(int i);
// UTF-8 label; "#<var>" if the profile gave fewer labels than variables.
const char *tendency_label(int i);

// Current value, or 0 when the game has not initialised it yet (title screen).
int tendency_get(int i);
bool tendency_initialised(int i);
// Forces the route: dominant sets threshold - 50, otherwise threshold + 50, so that
// later +-1 scene choices cannot flip it. Refused (false) when not initialised.
bool tendency_set_route(int i, bool dominant);

// True when `value` gives the "dominant" route (value <= threshold).
bool tendency_is_dominant(int value);
// UTF-8 text for the route of `value`; "—" when value is 0 (uninitialised).
const char *tendency_route_text(int value, enum tendency_lang lang);
// "<route text> · <value>" for a row; "—" when uninitialised.
void tendency_status_text(int value, enum tendency_lang lang, char *buf, size_t size);

// Day counter. gameday_var < 0 means not configured.
int tendency_day_configure(const char *var, const char *max);
bool tendency_day_available(void);
int tendency_day_max(void);
int tendency_day_get(void);
// Clamps to 1..max and writes. Refused when the variable is 0 (not initialised).
bool tendency_day_set(int day);
bool tendency_day_adjust(int delta);
// "N일째 (남은 M일)" etc.; "—" when the value is 0.
void tendency_day_text(enum tendency_lang lang, char *buf, size_t size);

// Writes the explanatory note line (UTF-8) for the dialog.
void tendency_note_text(enum tendency_lang lang, char *buf, size_t size);

#ifdef _WIN32
// Opens the modal Win32 dialog (the game is paused while it is open).
void tendency_dialog_open(void);
#endif

#endif /* __TENDENCY_H__ */
