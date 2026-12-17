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

static uint32_t test_clock(void) { return 0; }

// XSYS35_INPUT v2: state rows with a keys column, menu lines, and the time-based input of a selection window
static void trace_input_test(void) {
	const char *spath = "trace_test.in", *tpath = "trace_test2.out";
	FILE *f = fopen(spath, "wb");
	ASSERT_TRUE(f != NULL);
	fputs("# comment\n3 10 20 16\n5 11 21 0 2\nmenu 4 pick 2\nmenu 6 key 1\nmenu 9 cancel\n", f);
	fclose(f);
	remove(tpath);
	putenv("XSYS35_INPUT=trace_test.in");
	ASSERT_TRUE(trace_open(tpath));
	ASSERT_TRUE(trace_input_enabled);
	static const uint8_t code[] = { 0x21, 0, 0 };
	int x, y, b;
	ASSERT_TRUE(trace_input_mouse(&x, &y, &b));
	ASSERT_EQUAL(b, 0);   // before the first entry: idle
	trace_command(code, 0, 0);
	trace_command(code, 0, 0);
	trace_command(code, 0, 0);   // command 3
	ASSERT_TRUE(trace_input_mouse(&x, &y, &b));
	ASSERT_EQUAL(x, 10);
	ASSERT_EQUAL(y, 20);
	ASSERT_EQUAL(b, 16);
	ASSERT_EQUAL(trace_input_keys(), 0);
	int cx[2] = { 100, 100 }, cy[2] = { 50, 70 };
	ASSERT_FALSE(trace_menu_begin(2, cx, cy, test_clock));   // command 3 < 4: not yet; command 4 takes "pick 2"
	trace_command(code, 0, 0);   // command 4
	ASSERT_TRUE(trace_menu_begin(2, cx, cy, test_clock));
	ASSERT_TRUE(trace_input_mouse(&x, &y, &b));
	ASSERT_EQUAL(x, 100);
	ASSERT_EQUAL(y, 70);
	trace_menu_end();
	ASSERT_FALSE(trace_menu_begin(2, cx, cy, test_clock));   // consumed; the next line is for command >= 6
	trace_command(code, 0, 0);   // command 5
	ASSERT_EQUAL(trace_input_keys(), 2);
	trace_close();
	remove(spath);
	remove(tpath);
	putenv("XSYS35_INPUT=");

	// selection window input by time
	int k;
	trace_menu_sample(0, 2, 99, cx, cy, 2, &x, &y, &b, &k);
	ASSERT_EQUAL(b, 0);
	ASSERT_EQUAL(y, 70);
	trace_menu_sample(0, 2, 100, cx, cy, 2, &x, &y, &b, &k);
	ASSERT_EQUAL(b, 16);
	trace_menu_sample(0, 2, 200, cx, cy, 2, &x, &y, &b, &k);
	ASSERT_EQUAL(b, 0);
	trace_menu_sample(1, 2, 100, cx, cy, 2, &x, &y, &b, &k);   // key 2: Down, Down, Enter at 100, 300, 500
	ASSERT_EQUAL(k, 2);
	trace_menu_sample(1, 2, 250, cx, cy, 2, &x, &y, &b, &k);
	ASSERT_EQUAL(k, 0);
	trace_menu_sample(1, 2, 300, cx, cy, 2, &x, &y, &b, &k);
	ASSERT_EQUAL(k, 2);
	trace_menu_sample(1, 2, 500, cx, cy, 2, &x, &y, &b, &k);
	ASSERT_EQUAL(k, 16);
	trace_menu_sample(1, 2, 700, cx, cy, 2, &x, &y, &b, &k);
	ASSERT_EQUAL(k, 0);
	trace_menu_sample(2, 0, 150, cx, cy, 2, &x, &y, &b, &k);
	ASSERT_EQUAL(b, 32);
	trace_menu_sample(3, 0, 150, cx, cy, 2, &x, &y, &b, &k);
	ASSERT_EQUAL(k, 32);
}

void trace_test(void) {
	trace_input_test();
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
