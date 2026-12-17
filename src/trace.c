/*
 * trace.c  execution trace for differential testing
 *
 * XSYS35_TRACE=<path>  appends a text trace (LF line ends) to <path>:
 *
 *   C <page> <addr> <mnemonic>   a scenario command is about to run. page: SCO page index
 *                                (0-based, the engine's sl_page), addr: hex byte offset of the
 *                                command in the page, no prefix.
 *   V <index> <value>            sysVar[index] (variable memory page 0) changed to <value>
 *                                (decimal, 0..65535) while the preceding command ran.
 *   A <page> <index> <value>     the same for an array page (DC command, page 1..255).
 *   W <kind>                     the engine starts waiting for input. kind: "any" (A command /
 *                                message click wait), "menu" (choice menu), "key" (infinite
 *                                key wait, e.g. IK).
 *
 * V/A lines follow the C line of the command that caused them, in ascending index order. Writes
 * are detected by comparing variable memory with a shadow copy after every command, so only the
 * net change per command is reported (a write of the same value, or two writes where the last
 * restores the old value, produce no line). Memory is initially all zero.
 *
 * Mnemonics (derived from the opcode bytes the way web/ir.py names commands):
 *   !  assignment (0x21 and compound 0x10-0x17)   {  branch      @  jump
 *   ~  function call   ~~  return-value fetch (~ ffff v)   ~r  return (~ 0000 e)
 *   %  page call/return   &  page jump   \  label call/return
 *   <0 for-loop head (< 00 < 01 ...)   <1 for-loop test (< 01, reached by the > jump)   >  loop end
 *   $  choice registration   #  data table pointer
 *   T  inline text run   T0  NUL byte
 *   /msg  AIN message (2F 7C)   /xx  other 2F commands, xx = lowercase hex sub-command
 *   other commands as xsys35dc prints them: A R ] and 1-3 letter names (NB US DF ZZ ...), with
 *   sub-command commands carrying the number: B1 G0 J2 PF0 PT1 PW2 SG5 SX1 UP1 ZT10.
 *
 * XSYS35_TRACE_LIMIT=<n>   exit (status 0) before the (n+1)-th command, after the trace of the
 *                          n-th (V/A lines included) was written.
 * XSYS35_SEED=<n>          seed of the random generator (RND, RandMT).
 * XSYS35_FAKE_CLOCK=<ms>   deterministic time (system.c): sys_get_ticks() is a counter that
 *                          advances by <ms> (may be fractional, e.g. 0.05; the counter is a double
 *                          and the scenario sees its integer part) after every executed command, and
 *                          by the requested time in the sleeps/vsync waits of timed scenario waits
 *                          (ZT20/21, message waits, effects), so those still terminate. Sleeps of
 *                          the busy-wait scheduler (scheduler_yield) do not advance it and no sleep
 *                          really sleeps. The player's virtual clock (msPerStep) does the same, so
 *                          ZT timers read equal values in both engines. Audio (mixer.sdl2mixer.c, bgm.sdlmixer.c)
 *                          follows the same virtual clock: playing / fading state and the BGM play position.
 *
 * XSYS35_INPUT=<file>     scripted input (needs XSYS35_TRACE; read once at start; format v2, the player reads the
 *                          same file, player/src/node/script.ts). Lines (decimal, `#` starts a comment):
 *                          `<n> <x> <y> <buttons> [<keys>]`, ascending n: from the n-th executed command on (1-based,
 *                          the C line number) the scenario sees the mouse at logical (x, y) with SYS35KEY bits <buttons>
 *                          (16 = left, 32 = right) in IM / IK2 / IK6 and the keyboard bits <keys> (1 up, 2 down, 4 left,
 *                          8 right, 16 Enter, 32 Space, 64 Esc, 128 Tab; default 0) in IK3 / IK6, instead of the real
 *                          input. The state is a function of the command count only, so the player (same file, its own
 *                          command count) sees the same input.
 *                          `menu <n> pick <k> | key <k> | cancel | keycancel`: the first selection window (`]`) opened
 *                          at command >= n gets scripted input as a function of the virtual time t (whole ms of
 *                          sys_get_ticks) since it opened, replacing the state above while it is open (a selection
 *                          window waits without executing commands, so no state keyed by the command count could end
 *                          it). pick k: pointer at the centre of item k (1-based), left button down for 100 <= t < 200.
 *                          key k: pointer at (0, 0), Down held for 100 ms every 200 ms (k times), then Enter. cancel:
 *                          pointer (0, 0), right button from t >= 100. keycancel: Space from t >= 100.
 *
 * Not traced: string variables, 64-bit variables, anything outside variable memory.
 * Timed key waits are not reported (their number depends on timing).
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <stdio.h>
#include <stdlib.h>
extern unsigned sys_get_ticks(void) __attribute__((weak)); /* debugging aid (XSYS35_TRACE_TIME); not linked into the unit tests */
#include <string.h>
#include "portab.h"
#include "trace.h"
#include "variable.h"

bool trace_enabled;

#define SYSVAR_SIZE 65537
#define NPAGE 256

static FILE *fp;
static unsigned lines;
static unsigned long limit, ncommands;
/* XSYS35_MENU_SLACK: a `menu` line also applies to a window that opens up to this many commands early (runs whose command counts drift, as the hd pixel test) */
static unsigned long menu_slack;
bool trace_input_enabled;
static struct input_entry { unsigned long at; int x, y, buttons, keys; } *input;
static int ninput, input_pos;
enum { MENU_PICK, MENU_KEY, MENU_CANCEL, MENU_KEYCANCEL };
static struct menu_entry { unsigned long at; int kind, item; } *menus;
static int nmenus, menu_pos;
static bool menu_active;
static struct menu_entry menu_cur;
static uint32_t menu_t0;
static uint32_t (*menu_now)(void);
static int menu_n, menu_cx[20], menu_cy[20];
static vmvar_t *shadow[NPAGE];
static int shadow_size[NPAGE];

static void input_load(const char *path) {
	free(input);
	input = NULL;
	ninput = input_pos = 0;
	free(menus);
	menus = NULL;
	nmenus = menu_pos = 0;
	menu_active = false;
	trace_input_enabled = false;
	if (!path || !*path)
		return;
	FILE *f = fopen(path, "r");
	if (!f) {
		fprintf(stderr, "XSYS35_INPUT: cannot open %s\n", path);
		return;
	}
	char line[256];
	int cap = 0;
	while (fgets(line, sizeof(line), f)) {
		char *hash = strchr(line, '#');
		if (hash)
			*hash = '\0';
		unsigned long at;
		int x, y, b, k = 0;
		char kind[16];
		int item = 0;
		if (sscanf(line, " menu %lu %15s %d", &at, kind, &item) >= 2) {
			int mk = !strcmp(kind, "pick") ? MENU_PICK : !strcmp(kind, "key") ? MENU_KEY :
			         !strcmp(kind, "cancel") ? MENU_CANCEL : !strcmp(kind, "keycancel") ? MENU_KEYCANCEL : -1;
			if (mk < 0)
				continue;
			menus = realloc(menus, (nmenus + 1) * sizeof(*menus));
			menus[nmenus++] = (struct menu_entry){ at, mk, item };
			continue;
		}
		if (sscanf(line, "%lu %d %d %d %d", &at, &x, &y, &b, &k) < 4)
			continue;
		if (ninput == cap) {
			cap = cap ? cap * 2 : 64;
			input = realloc(input, cap * sizeof(*input));
		}
		input[ninput++] = (struct input_entry){ at, x, y, b, k };
	}
	fclose(f);
	trace_input_enabled = ninput > 0 || nmenus > 0;
	menu_slack = getenv("XSYS35_MENU_SLACK") ? strtoul(getenv("XSYS35_MENU_SLACK"), NULL, 10) : 0;
}

// the scripted input of a selection window `t` ms after it opened (the contract is in the header comment above)
void trace_menu_sample(int kind, int item, uint32_t t, const int *cx, const int *cy, int n, int *x, int *y, int *buttons, int *keys) {
	*x = *y = *buttons = *keys = 0;
	switch (kind) {
	case MENU_PICK: {
		int i = (item < n ? item : n) - 1;
		if (i >= 0) {
			*x = cx[i];
			*y = cy[i];
		}
		*buttons = (t >= 100 && t < 200) ? 16 : 0;
		break;
	}
	case MENU_CANCEL:
		*buttons = t >= 100 ? 32 : 0;
		break;
	case MENU_KEYCANCEL:
		*keys = t >= 100 ? 32 : 0;
		break;
	case MENU_KEY:
		if (t >= 100) {
			uint32_t i = (t - 100) / 200, phase = (t - 100) % 200;
			if (phase < 100)
				*keys = i < (uint32_t)item ? 2 : i == (uint32_t)item ? 16 : 0;
		}
		break;
	}
}

static const struct input_entry *script_state(void) {
	while (input_pos + 1 < ninput && input[input_pos + 1].at <= ncommands)
		input_pos++;
	return (input_pos < ninput && input[input_pos].at <= ncommands) ? &input[input_pos] : NULL;
}

bool trace_input_mouse(int *x, int *y, int *buttons) {
	if (!trace_input_enabled)
		return false;
	if (menu_active) {
		int k;
		trace_menu_sample(menu_cur.kind, menu_cur.item, menu_now() - menu_t0, menu_cx, menu_cy, menu_n, x, y, buttons, &k);
		return true;
	}
	const struct input_entry *e = script_state();
	if (!e) {   // before the first entry: idle
		*x = *y = *buttons = 0;
		return true;
	}
	*x = e->x;
	*y = e->y;
	*buttons = e->buttons;
	return true;
}

int trace_input_keys(void) {
	if (!trace_input_enabled)
		return 0;
	if (menu_active) {
		int x, y, b, k;
		trace_menu_sample(menu_cur.kind, menu_cur.item, menu_now() - menu_t0, menu_cx, menu_cy, menu_n, &x, &y, &b, &k);
		return k;
	}
	const struct input_entry *e = script_state();
	return e ? e->keys : 0;
}

bool trace_menu_begin(int n, const int *cx, const int *cy, uint32_t (*now)(void)) {
	if (!trace_input_enabled || menu_pos >= nmenus || menus[menu_pos].at > ncommands + menu_slack)
		return false;
	menu_cur = menus[menu_pos++];
	menu_n = n < 20 ? n : 20;
	for (int i = 0; i < menu_n; i++) {
		menu_cx[i] = cx[i];
		menu_cy[i] = cy[i];
	}
	menu_now = now;
	menu_t0 = now();
	menu_active = true;
	return true;
}

void trace_menu_end(void) {
	if (menu_active && getenv("XSYS35_MENUDBG")) fprintf(stderr, "menu t0 %u elapsed %u kind %d item %d\n", menu_t0, menu_now() - menu_t0, menu_cur.kind, menu_cur.item);
	menu_active = false;
}

bool trace_open(const char *path) {
	trace_close();
	fp = fopen(path, "ab");
	if (!fp)
		return false;
	trace_enabled = true;
	limit = getenv("XSYS35_TRACE_LIMIT") ? strtoul(getenv("XSYS35_TRACE_LIMIT"), NULL, 0) : 0;
	ncommands = 0;
	input_load(getenv("XSYS35_INPUT"));
	// The baseline is all-zero memory (the state at engine start).
	for (int p = 0; p < NPAGE; p++) {
		free(shadow[p]);
		shadow[p] = NULL;
		shadow_size[p] = 0;
	}
	return true;
}

void trace_close(void) {
	trace_enabled = false;
	if (fp) {
		fclose(fp);
		fp = NULL;
	}
	for (int p = 0; p < NPAGE; p++) {
		free(shadow[p]);
		shadow[p] = NULL;
		shadow_size[p] = 0;
	}
}

void trace_init(void) {
	const char *path = getenv("XSYS35_TRACE");
	if (!path || !*path)
		return;
	if (!trace_open(path)) {
		fprintf(stderr, "XSYS35_TRACE: cannot open %s\n", path);
		return;
	}
	atexit(trace_close);
}

static void line_done(void) {
	if ((++lines & 0xfff) == 0)
		fflush(fp);
}

static int key_len(const uint8_t *d) {
	int c = d[0], n = d[1];
	switch (c) {
	case 'G': return (n == 'S' || n == 'X') ? 2 : 1;
	case 'N': return n == 'D' ? 3 : 2;
	case 'V': return n == 'I' ? 3 : 2;
	case 'L': return (n == 'H' || n == 'X') ? 3 : 2;
	case 'C': case 'D': case 'E': case 'I': case 'K': case 'M': case 'P':
	case 'Q': case 'S': case 'U': case 'W': case 'Z':
		return 2;
	default:
		return 1;
	}
}

static void mnemonic(const uint8_t *d, char *out, size_t size) {
	int c = d[0];
	if (c == 0x20 || c >= 0x80) { snprintf(out, size, "T"); return; }
	if (c == 0) { snprintf(out, size, "T0"); return; }
	if (c >= 0x10 && c <= 0x17) { snprintf(out, size, "!"); return; }
	switch (c) {
	case '!': case '{': case '@': case '%': case '&': case '\\': case '>': case '$': case '#':
		snprintf(out, size, "%c", c); return;
	case '<':
		snprintf(out, size, d[1] == 0 ? "<0" : "<1"); return;
	case '~': {
		int pg = d[1] | (d[2] << 8);
		snprintf(out, size, pg == 0xffff ? "~~" : pg == 0 ? "~r" : "~"); return;
	}
	case '/':
		if (d[1] == 0x7c) snprintf(out, size, "/msg");
		else snprintf(out, size, "/%02x", d[1]);
		return;
	}
	if (c < 0x21 || c > 0x7e) { snprintf(out, size, "?%02x", c); return; }
	int n = key_len(d);
	char key[4] = {0};
	memcpy(key, d, n);
	if (!strcmp(key, "SX")) {
		snprintf(out, size, "SX%d", d[3]);
	} else if (!strcmp(key, "SR")) {
		snprintf(out, size, "SR");
	} else if (!strcmp(key, "B") || !strcmp(key, "G") || !strcmp(key, "J") || !strcmp(key, "PF") ||
	           !strcmp(key, "PW") || !strcmp(key, "PT") || !strcmp(key, "SG") || !strcmp(key, "UP") ||
	           !strcmp(key, "ZT")) {
		snprintf(out, size, "%s%d", key, d[n]);
	} else {
		snprintf(out, size, "%s", key);
	}
}

void trace_command(const uint8_t *sco, int page, int addr) {
	if (!fp)
		return;
	ncommands++;
	if (limit && ncommands > limit)
		exit(0);
	char mn[16];
	mnemonic(sco + addr, mn, sizeof(mn));
	if (sys_get_ticks && getenv("XSYS35_TRACE_TIME"))
		fprintf(fp, "C %d %x %s @%u\n", page, addr, mn, (unsigned)sys_get_ticks());
	else
		fprintf(fp, "C %d %x %s\n", page, addr, mn);
	line_done();
}

static void diff_page(int page, const vmvar_t *cur, int size) {
	if (shadow_size[page] != size) {
		vmvar_t *n = calloc(size, sizeof(vmvar_t));
		if (!n)
			return;
		if (shadow[page])
			memcpy(n, shadow[page], sizeof(vmvar_t) * (shadow_size[page] < size ? shadow_size[page] : size));
		free(shadow[page]);
		shadow[page] = n;
		shadow_size[page] = size;
	}
	vmvar_t *sh = shadow[page];
	if (!memcmp(sh, cur, sizeof(vmvar_t) * size))
		return;
	for (int i = 0; i < size; i++) {
		if (sh[i] == cur[i])
			continue;
		sh[i] = cur[i];
		if (page == 0)
			fprintf(fp, "V %d %u\n", i, cur[i]);
		else
			fprintf(fp, "A %d %d %u\n", page, i, cur[i]);
		line_done();
	}
}

void trace_after(void) {
	if (!fp)
		return;
	diff_page(0, sysVar, SYSVAR_SIZE);
	for (int p = 1; p < NPAGE; p++) {
		if (varPage[p].value && varPage[p].size > 0)
			diff_page(p, varPage[p].value, varPage[p].size);
	}
}

void trace_wait(const char *kind) {
	if (!fp)
		return;
	fprintf(fp, "W %s\n", kind);
	fflush(fp);
}
