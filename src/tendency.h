/*
 * tendency.h  Hidden per-character "tendency" variables, viewable/editable from a dialog
 *
 * Profile keys (all required for the feature to be on, except the threshold):
 *   tendency_vars:      comma-separated variable numbers, e.g. 220,221,222,223
 *   tendency_labels:    comma-separated UTF-8 labels, same order
 *   tendency_threshold: value <= threshold is the "dominant" route (default 100)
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
#define TENDENCY_MIN_VALUE 50
#define TENDENCY_MAX_VALUE 150

enum tendency_lang { TENDENCY_LANG_KO, TENDENCY_LANG_JA, TENDENCY_LANG_EN };

// Reads the profile keys above. Call after load_profile().
void tendency_init(void);
// Same as tendency_init() with explicit strings (NULL = key missing). Returns the
// number of variables, 0 if the feature is off (missing/invalid configuration).
int tendency_configure(const char *vars, const char *labels, const char *threshold);

bool tendency_available(void);
int tendency_count(void);
int tendency_threshold(void);
int tendency_var(int i);
// UTF-8 label; "#<var>" if the profile gave fewer labels than variables.
const char *tendency_label(int i);

// Current value, or 0 when the game has not initialised it yet (title screen).
int tendency_get(int i);
bool tendency_initialised(int i);
// Clamps to [TENDENCY_MIN_VALUE, TENDENCY_MAX_VALUE] and writes the variable.
// Refused (false) when out of range or the variable is not initialised.
bool tendency_set(int i, int value);
// Adds delta to the current value, with the same rules as tendency_set().
bool tendency_adjust(int i, int delta);

// True when `value` gives the "dominant" route (value <= threshold).
bool tendency_is_dominant(int value);
// UTF-8 text for the route of `value`; "—" when value is 0 (uninitialised).
const char *tendency_route_text(int value, enum tendency_lang lang);
// Writes the explanatory note line (UTF-8) for the dialog.
void tendency_note_text(enum tendency_lang lang, char *buf, size_t size);

#ifdef _WIN32
// Opens the modal Win32 dialog (the game is paused while it is open).
void tendency_dialog_open(void);
#endif

#endif /* __TENDENCY_H__ */
