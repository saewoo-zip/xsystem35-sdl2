/*
 * autoplay.h  Auto-play toggle backed by a game variable persisted in a save slot
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef __AUTOPLAY_H__
#define __AUTOPLAY_H__

#include "portab.h"

// Reads autoplay_var / autoplay_slot / autoplay_on / autoplay_off from the profile.
void autoplay_init(void);
// Same as autoplay_init() with explicit values (slot is 1-based, as in the script's QP/LP).
void autoplay_configure(int var, int slot, int on_value, int off_value);
// True if the feature is configured.
bool autoplay_available(void);
// Current state, read from the save slot. A missing slot or any other value is "off".
bool autoplay_get(void);
// Flips the state and stores it in the save slot. Returns the resulting state.
bool autoplay_toggle(void);

#endif /* __AUTOPLAY_H__ */
