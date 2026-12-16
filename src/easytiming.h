/*
 * easytiming.h  "Easy timing" (ズル) toggle backed by game variables
 *
 * Profile keys: easytiming_var, easytiming_slot (1-based), easytiming_live_var,
 * easytiming_on (default 1), easytiming_off (default 0). The state shown is the
 * live variable; toggling writes it and the persistent variable (and save slot).
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef __EASYTIMING_H__
#define __EASYTIMING_H__

#include "portab.h"

void easytiming_init(void);
void easytiming_configure(int var, int slot, int live_var, int on_value, int off_value);
bool easytiming_available(void);
bool easytiming_get(void);
bool easytiming_toggle(void);

#endif /* __EASYTIMING_H__ */
