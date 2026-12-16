/*
 * autoplay.c  Auto-play toggle backed by a game variable persisted in a save slot
 *
 * The game script keeps the setting in a global variable and persists it with
 * "QP slot, var, 1" / "LP slot, var, 1". We do the same from the engine so
 * that the script picks the value up at the next message wait.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <stdlib.h>

#include "autoplay.h"
#include "profile.h"
#include "savedata.h"
#include "variable.h"

static struct {
	bool enabled;
	int var;
	int slot;  // 1-based
	int on_value;
	int off_value;
} ap;

static bool profile_int(const char *key, int *out) {
	const char *s = get_profile(key);
	if (!s || !*s)
		return false;
	char *end;
	long v = strtol(s, &end, 0);
	if (*end)
		return false;
	*out = (int)v;
	return true;
}

void autoplay_configure(int var, int slot, int on_value, int off_value) {
	ap.enabled = var >= 0 && slot >= 1 && slot <= SAVE_MAXNUMBER;
	ap.var = var;
	ap.slot = slot;
	ap.on_value = on_value;
	ap.off_value = off_value;
}

void autoplay_init(void) {
	int var, slot, on = 1, off = 2;
	if (!profile_int("autoplay_var", &var) || !profile_int("autoplay_slot", &slot)) {
		autoplay_configure(-1, 0, on, off);
		return;
	}
	profile_int("autoplay_on", &on);
	profile_int("autoplay_off", &off);
	autoplay_configure(var, slot, on, off);
}

bool autoplay_available(void) {
	return ap.enabled;
}

// For a plain variable (page 0), v_ref() yields {var, page 0, index var}:
// the index is the variable number itself, as in QP/LP on a plain variable.
static vmvar_t *plain_ref(struct VarRef *ref) {
	return v_ref(ap.var, ref);
}

bool autoplay_get(void) {
	if (!ap.enabled)
		return false;
	struct VarRef ref;
	vmvar_t *var = plain_ref(&ref);
	if (!var)
		return false;
	vmvar_t saved = *var;
	bool on = false;
	if (save_loadPartial(ap.slot - 1, &ref, 1) == SAVE_LOADOK)
		on = (*var & 0xffff) == (ap.on_value & 0xffff);  // slot stores 16 bits
	*var = saved;  // the script reloads the variable itself
	return on;
}

bool autoplay_toggle(void) {
	if (!ap.enabled)
		return false;
	bool cur = autoplay_get();
	struct VarRef ref;
	vmvar_t *var = plain_ref(&ref);
	if (!var)
		return cur;
	vmvar_t saved = *var;
	*var = cur ? ap.off_value : ap.on_value;
	if (save_savePartial(ap.slot - 1, &ref, 1) != SAVE_SAVEOK1) {
		*var = saved;
		return cur;
	}
	return !cur;
}
