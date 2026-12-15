/*
 * hdtest.h  Automated-test hooks (-test-screenshot, -test-exit)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
*/
#ifndef __HDTEST_H__
#define __HDTEST_H__

#include <stdbool.h>

// Parses "-test-screenshot <ms>:<path>" / "-test-exit <ms>". Returns true if
// argv[*i] was consumed (and advances *i past the option argument).
bool hdtest_parse_option(int argc, char **argv, int *i);

// Called periodically from the sleep/vsync paths. Takes the pending
// screenshots and exits when their times have come.
void hdtest_poll(void);

// Called when the script blocks waiting for input (message wait, selection,
// IK key wait). Takes the screenshots / exits registered with
// -test-shot-on-wait n:path and -test-exit-on-wait n (n counts from 1).
void hdtest_wait(void);

#endif /* __HDTEST_H__ */
