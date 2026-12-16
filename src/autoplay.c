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
#include "autoplay.h"
#include "slotflag.h"
#include "savedata.h"

static struct SlotFlag ap;

void autoplay_configure(int var, int slot, int on_value, int off_value) {
	slotflag_configure(&ap, var, slot, -1, on_value, off_value);
}

void autoplay_init(void) {
	slotflag_init(&ap, "autoplay", 1, 2);
}

bool autoplay_available(void) {
	return ap.enabled;
}

bool autoplay_get(void) {
	return slotflag_get(&ap);
}

bool autoplay_toggle(void) {
	return slotflag_toggle(&ap);
}
