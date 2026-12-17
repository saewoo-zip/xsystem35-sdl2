/*
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <stdio.h>
#include "unittest.h"
#include "trace.h"
#include "variable.h"

static void read_all(const char *path, char *buf, size_t size) {
	FILE *fp = fopen(path, "rb");
	ASSERT_TRUE(fp != NULL);
	size_t n = fread(buf, 1, size - 1, fp);
	buf[n] = '\0';
	fclose(fp);
}

void trace_test(void) {
	const char *path = "trace_test.out";
	remove(path);
	ASSERT_TRUE(trace_open(path));
	ASSERT_TRUE(trace_enabled);

	v_init();
	v_reset();
	ASSERT_TRUE(v_allocatePage(1, 4, false));

	// '!' (assign), 'ZT' sub 10, '2F 7C' (msg), '~' call, '<' loop head, 'SX' dev 1 sub 2
	static const uint8_t code[] = {
		'!', 0x40, 0x7f,
		'Z', 'T', 10,
		0x2f, 0x7c,
		'~', 0x01, 0x00,
		'<', 0x00, '<', 0x01,
		'S', 'X', 1, 2,
		'L', 'H', 'D', 3,
		'T',
	};
	trace_command(code, 3, 0);
	sysVar[5] = 7;
	trace_after();
	trace_command(code, 3, 3);
	trace_after();            // no change: no V line
	trace_command(code, 3, 6);
	sysVar[5] = 0;
	sysVar[65536] = 65535;
	varPage[1].value[2] = 9;
	trace_after();
	trace_command(code, 3, 8);
	trace_command(code, 3, 11);
	trace_command(code, 3, 15);
	trace_command(code, 3, 19);
	trace_wait("menu");
	trace_close();
	ASSERT_FALSE(trace_enabled);

	char buf[1024];
	read_all(path, buf, sizeof(buf));
	ASSERT_STRCMP(buf,
		"C 3 0 !\n"
		"V 5 7\n"
		"C 3 3 ZT10\n"
		"C 3 6 /msg\n"
		"V 5 0\n"
		"V 65536 65535\n"
		"A 1 2 9\n"
		"C 3 8 ~\n"
		"C 3 b <0\n"
		"C 3 f SX2\n"
		"C 3 13 LHD\n"
		"W menu\n");
	remove(path);
}
