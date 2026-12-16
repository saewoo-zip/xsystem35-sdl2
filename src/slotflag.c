/*
 * slotflag.c  On/off flag backed by a game variable persisted in a save slot
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <stdio.h>
#include <stdlib.h>

#include "slotflag.h"
#include "profile.h"
#include "profile_var.h"
#include "savedata.h"
#include "variable.h"

static bool profile_int(const char *prefix, const char *suffix, int *out) {
	char key[64];
	snprintf(key, sizeof(key), "%s_%s", prefix, suffix);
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

void slotflag_configure(struct SlotFlag *f, int var, int slot, int live_var, int on_value, int off_value) {
	f->enabled = var >= 0 && slot >= 1 && slot <= SAVE_MAXNUMBER;
	f->var = var;
	f->slot = slot;
	f->live_var = live_var;
	f->on_value = on_value;
	f->off_value = off_value;
}

void slotflag_init(struct SlotFlag *f, const char *prefix, int on, int off) {
	char key[64];
	int slot, live = -1;
	snprintf(key, sizeof(key), "%s_var", prefix);
	int var = profile_var_index(key, -1);  // number or AIN variable name
	if (var < 0 || !profile_int(prefix, "slot", &slot)) {
		slotflag_configure(f, -1, 0, -1, on, off);
		return;
	}
	snprintf(key, sizeof(key), "%s_live_var", prefix);
	live = profile_var_index(key, -1);
	profile_int(prefix, "on", &on);
	profile_int(prefix, "off", &off);
	slotflag_configure(f, var, slot, live, on, off);
}

// For a plain variable (page 0), v_ref() yields {var, page 0, index var}:
// the index is the variable number itself, as in QP/LP on a plain variable.
static bool state_from_slot(const struct SlotFlag *f) {
	struct VarRef ref;
	vmvar_t *var = v_ref(f->var, &ref);
	if (!var)
		return false;
	vmvar_t saved = *var;
	bool on = false;
	if (save_loadPartial(f->slot - 1, &ref, 1) == SAVE_LOADOK)
		on = (*var & 0xffff) == (f->on_value & 0xffff);  // slot stores 16 bits
	*var = saved;  // the script reloads the variable itself
	return on;
}

bool slotflag_get(struct SlotFlag *f) {
	if (!f->enabled)
		return false;
	if (f->live_var >= 0) {
		struct VarRef ref;
		vmvar_t *live = v_ref(f->live_var, &ref);
		return live && (*live & 0xffff) == (f->on_value & 0xffff);
	}
	return state_from_slot(f);
}

bool slotflag_toggle(struct SlotFlag *f) {
	if (!f->enabled)
		return false;
	bool cur = slotflag_get(f);
	struct VarRef ref, live_ref;
	vmvar_t *var = v_ref(f->var, &ref);
	if (!var)
		return cur;
	vmvar_t *live = f->live_var >= 0 ? v_ref(f->live_var, &live_ref) : NULL;
	vmvar_t saved = *var;
	vmvar_t saved_live = live ? *live : 0;
	vmvar_t value = cur ? f->off_value : f->on_value;
	*var = value;
	if (live)
		*live = value;
	if (save_savePartial(f->slot - 1, &ref, 1) != SAVE_SAVEOK1) {
		*var = saved;
		if (live)
			*live = saved_live;
		return cur;
	}
	return !cur;
}
