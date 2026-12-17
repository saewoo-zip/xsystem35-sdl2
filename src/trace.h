/*
 * trace.h  execution trace for differential testing (XSYS35_TRACE=<file>)
 *
 * Format and rules: see trace.c.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef __TRACE_H__
#define __TRACE_H__

#include <stdbool.h>
#include <stdint.h>

extern bool trace_enabled;

// Reads XSYS35_TRACE (and XSYS35_TRACE_LIMIT); opens the file (append) if set. XSYS35_SEED and
// XSYS35_FAKE_CLOCK are applied by xsystem35.c / system.c (see trace.c).
void trace_init(void);
bool trace_open(const char *path);
void trace_close(void);

// Called before a command is executed (sco = page data, addr = command offset).
void trace_command(const uint8_t *sco, int page, int addr);
// Called after the command: emits the variable memory changes it caused.
void trace_after(void);
// XSYS35_INPUT: scripted mouse state by command count (trace.c). Returns false if no script is loaded;
// otherwise the logical position and the SYS35KEY button bits the scenario sees now.
extern bool trace_input_enabled;
bool trace_input_mouse(int *x, int *y, int *buttons);
// Called when the engine starts waiting for input. kind: "any", "menu", "key".
void trace_wait(const char *kind);

#define TRACE_CMD(sco, page, addr) do { if (trace_enabled) trace_command(sco, page, addr); } while (0)
#define TRACE_AFTER() do { if (trace_enabled) trace_after(); } while (0)
#define TRACE_WAIT(kind) do { if (trace_enabled) trace_wait(kind); } while (0)

#endif /* __TRACE_H__ */
