/*
 * easytiming.c  "Easy timing" (ズル) toggle, see easytiming.h
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "easytiming.h"
#include "slotflag.h"
#include "savedata.h"

static struct SlotFlag et;

void easytiming_configure(int var, int slot, int live_var, int on_value, int off_value) {
	slotflag_configure(&et, var, slot, live_var, on_value, off_value);
}

void easytiming_init(void) {
	slotflag_init(&et, "easytiming", 1, 0);
}

bool easytiming_available(void) {
	return et.enabled;
}

bool easytiming_get(void) {
	return slotflag_get(&et);
}

bool easytiming_toggle(void) {
	return slotflag_toggle(&et);
}
