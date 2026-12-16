/*
 * backlog_ui.h  Message backlog: the modal panel
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef __BACKLOG_UI_H__
#define __BACKLOG_UI_H__

#include <stdbool.h>

// True if there is something to show.
bool backlog_available(void);
// Opens the backlog panel and returns when it is closed. The game is paused
// meanwhile. Does nothing if the backlog is empty.
void backlog_open(void);

#endif /* __BACKLOG_UI_H__ */
