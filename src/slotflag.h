/*
 * slotflag.h  On/off flag backed by a game variable persisted in a save slot
 *
 * The game script keeps a setting in a global variable and persists it with
 * "QP slot, var, 1" / "LP slot, var, 1". A SlotFlag does the same from the
 * engine. Optionally a "live" variable (e.g. part of the normal save data) is
 * kept in sync and then also serves as the displayed state.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef __SLOTFLAG_H__
#define __SLOTFLAG_H__

#include "portab.h"

struct SlotFlag {
	bool enabled;
	int var;
	int slot;      // 1-based
	int live_var;  // -1 if none
	int on_value;
	int off_value;
};

// slot is 1-based, as in the script's QP/LP. Disabled unless var >= 0 and the slot is valid.
void slotflag_configure(struct SlotFlag *f, int var, int slot, int live_var, int on_value, int off_value);
// Reads "<prefix>_var", "<prefix>_slot", "<prefix>_live_var", "<prefix>_on", "<prefix>_off".
void slotflag_init(struct SlotFlag *f, const char *prefix, int default_on, int default_off);
// State: the live variable if configured, otherwise the save slot (missing = off).
bool slotflag_get(struct SlotFlag *f);
// Flips the state, writing the variable(s) and the save slot. Returns the resulting state.
bool slotflag_toggle(struct SlotFlag *f);

#endif /* __SLOTFLAG_H__ */
