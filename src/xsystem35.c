/*
 * xsystem35.c  SYSTEM35 デコーダ
 *
 * Copyright (C) 1997-1998 Masaki Chikama (Wren) <chikama@kasumi.ipl.mech.nagoya-u.ac.jp>
 *               1998-                           <masaki-c@is.aist-nara.ac.jp>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
*/
/* $Id: xsystem35.c,v 1.77 2003/11/16 15:29:52 chikama Exp $ */

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <locale.h>
#include <unistd.h>

#ifdef HAVE_SIGACTION
#include <signal.h>
#endif

#include "sdl_compat.h"
#if XSYSTEM35_SDL_VERSION == 3
#include <SDL3/SDL_main.h>
#endif

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "nact.h"
#include "debugger.h"
#include "portab.h"
#include "xsystem35.h"
#include "nact.h"
#include "profile.h"
#include "profile_var.h"
#include "randMT.h"
#include "trace.h"
#include "ags.h"
#include "font.h"
#include "cg.h"
#include "gfx.h"
#include "event.h"
#include "menu.h"
#include "music.h"
#include "music_cdrom.h"
#include "savedata.h"
#include "scenario.h"
#include "variable.h"
#include "ald_manager.h"
#include "gameresource.h"
#include "filecheck.h"
#include "volume.h"
#include "msgskip.h"
#include "autoplay.h"
#include "tendency.h"
#include "easytiming.h"
#include "backlog.h"
#include "texthook.h"
#include "hdtest.h"
#include "hd.h"
#include "pack.h"
#include "preload.h"
#include "lang.h"

static char *gameResourceFile = "xsystem35.gr";
static void    sys35_usage(bool verbose);
static void    sys35_init();
static void    sys35_ParseOption(int *argc, char **argv);

/* overlay packs (-packdir, -lang; profile keys pack_dir, language) */
static const char *pack_dir = "pack";
static const char *pack_lang = "ja";
static const char *cli_lang;      // -lang, overrides <savedir>/language.txt
static int test_lookup_no = -1, test_lookup_scale = 1;
static bool test_preload;
static void    check_profile();

static const char *render_driver = NULL;

enum {
	DEBUGGER_DISABLED,
	DEBUGGER_CUI,
	DEBUGGER_DAP,
} debugger_mode = DEBUGGER_DISABLED;

static int audio_buffer_size = 0;

/* font name from rcfile */
static const char *fontname_tt[FONTTYPEMAX] = {DEFAULT_GOTHIC_TTF, DEFAULT_MINCHO_TTF};
static char fontface[FONTTYPEMAX];

static const char *savedir;
static bool font_noantialias;
static bool integer_scaling = false;
/* fullscreen on from command line */
static bool fs_on;

static void sys35_usage(bool verbose) {
	if (verbose) {
		puts("System35 for X Window System [proj. Rainy Moon]");
		puts("             (C) Masaki Chikama(Wren) 1997-2002");
		puts("                                  Version "VERSION"\n");
	}
	puts("Usage: xsystem35 [OPTIONS]\n");
	puts("OPTIONS");
	puts(" -gamefile file          : set game resource file to 'file'");
	puts(" -game game              : enable game-specific hacks");
	puts(" -savedir dir            : directory to save game state files");
	puts(" -saveformat fmt         : save file format. 'xsystem35', 'system36' or 'system39' (default)");
	puts(" -renderer name          : set rendering driver name to 'name'");
	puts(" -playlist file          : load CD playlist from 'file'");
	puts(" -texthook mode          : text hook mode. 'none' (default), 'print' or 'copy'");
	puts(" -texthook_suppress list : suppress text hook on specified pages");
	puts(" -censor file            : mosaic images listed in 'file'");
	
	puts(" -M?                     : select output midi methos");
#ifdef ENABLE_MIDI_SDLMIXER
	puts(" -Me                     : SDL_mixer midi player");
#endif
#ifdef ENABLE_MIDI_PORTMIDI
	puts(" -Mp?                    : ALSA (via PortMidi) (?:devicenumber)");
#endif
	puts(" -M0                     : Disable MIDI output");
	
	puts(" -devjoy device          : joystick device index (0-)");

	puts(" -ttfont_mincho          : set TrueType font for mincho");
	puts(" -ttfont_gothic          : set TrueType font for mincho");
	
#ifdef DEBUG
	puts(" -debuglv #              : logging level");
	puts("                         :  1: warings");
	puts("                         :  2: unimplemented commands");
	puts("                         :  5: command trace");
	puts("                         :  6: message trace");
#endif
#ifdef ENABLE_DEBUGGER
	puts(" -debug                  : start with debugger");
#endif
	puts(" -noantialias            : never use antialiased string");
	puts(" -fullscreen             : start with fullscreen");
	puts(" -integerscale           : use integer scaling when resizing");
	puts(" -hdscale K              : render internally at K times (1-4) the 640x480 resolution");
	puts(" -hddir dir              : directory of HD CGs (CGnnnn.webp/.qnt), default 'hd'");
	puts(" -packdir dir             : directory of overlay packs (*.xpk), default 'pack'");
	puts(" -lang tag                : active language layer (e.g. ko), default 'ja' (none)");
	puts(" -preload-mb N            : memory budget (MiB) of the background CG preload, 0 = off\n"
	     "                           (default min(4096, RAM/4); env XSYS35_PRELOAD_MB)");
	puts(" -noimagecursor          : disable image cursor");
	puts(" -version                : show version");
	puts(" -test-screenshot ms:path : (test) save a BMP screenshot at ms after start");
	puts(" -test-pack-lookup no:scale : (test) print the CG pack hit (0-based no) and exit");
	puts(" -test-preload             : (test) preload every CG, compare with fresh decodes, exit");
	puts(" -test-notext             : (test) do not draw any string");
	puts(" -test-shot-on-wait n:path : (test) save a BMP screenshot at the n-th input wait");
	puts(" -test-exit-on-wait n      : (test) exit at the n-th input wait");
	puts(" -test-switch-lang-on-wait n:tag : (test) switch the language at the n-th input wait");
	puts(" -test-load-save n:slot  : (test) load save slot (1-based) at the n-th input wait");
	puts(" -test-save-on-wait n:slot : (test) save to slot (1-based) at the n-th input wait");
	puts(" -test-click-on-wait n:x:y[:p] : (test) left click at x,y at the n-th input wait (and every p waits after)");
	puts(" -test-exit ms            : (test) quit after ms");
	puts(" -h                      : show this message");
	puts(" --help                  : show this message");
	exit(1);
}

// Fonts for the language `tag`: ttfont_<type>[_face].<tag> in the profile override
// the plain keys. Re-opens the fonts if they changed.
void sys_apply_language_fonts(const char *tag) {
	static const char *const keys[FONTTYPEMAX] = {"ttfont_gothic", "ttfont_mincho"};
	for (int i = 0; i < FONTTYPEMAX; i++) {
		const char *name = fontname_tt[i];
		int face = fontface[i];
		char key[64];
		const char *p;
		if (tag && strcmp(tag, "ja")) {
			snprintf(key, sizeof(key), "%s.%s", keys[i], tag);
			if ((p = get_profile(key)))
				name = p;
			snprintf(key, sizeof(key), "%s_face.%s", keys[i], tag);
			if ((p = get_profile(key)))
				face = *p - '0';
		}
		font_set_name_and_index(i, name, face);
		// ttfont_ascent[.<tag>]: baseline position in 1/1000 em (see font_set_cell_ascent)
		int ascent = 0;
		if ((p = get_profile("ttfont_ascent")))
			ascent = atoi(p);
		if (tag && strcmp(tag, "ja")) {
			snprintf(key, sizeof(key), "ttfont_ascent.%s", tag);
			if ((p = get_profile(key)))
				ascent = atoi(p);
		}
		font_set_cell_ascent(i, ascent);
	}
}

static void sys35_init() {
	int i;
	
	sl_init();

	nact_init();

	v_init();
	
	ags_init(render_driver);

	sys_apply_language_fonts(lang_current());
	
	gfx_setFullscreen(fs_on);
	nact->ags.noantialias = font_noantialias;
	ags_setAntialiasedStringMode(!font_noantialias);

	sgenrand(getpid());
	// XSYS35_SEED: deterministic RND / RandMT (one generator serves both)
	if (getenv("XSYS35_SEED"))
		sgenrand(strtoul(getenv("XSYS35_SEED"), NULL, 0));
	sys_fake_clock_init();
	trace_init();

	if (nact->files.ain)
		s39ain_init(nact->files.ain, &nact->ain);
	// Profile keys naming game variables (autoplay_var, tendency_vars, ...) look names up here.
	profile_var_set_ain(&nact->ain);
	lang_load_text();
	msgskip_init(nact->files.msgskip);
}

void sys35_remove(void) {
	preload_shutdown();
	dbg_quit();
	mus_exit();
	ags_remove();
}

static void sys_reset(void) {
	nact_reset();
	ags_reset();
	mus_reset();
	s39ain_reset(&nact->ain);
}

static bool set_texthook_mode(const char *mode) {
	if (!strcasecmp(mode, "none")) {
		texthook_set_mode(TEXTHOOK_NONE);
	} else if (!strcasecmp(mode, "print")) {
		texthook_set_mode(TEXTHOOK_PRINT);
	} else if (!strcasecmp(mode, "copy")) {
		texthook_set_mode(TEXTHOOK_COPY);
	} else {
		return false;
	}
	return true;
}

static void sys35_ParseOption(int *argc, char **argv) {
	int i;
	FILE *fp;
	for (i = 1; i < *argc; i++) {
		if (!strcmp(argv[i], "-h")) {
			sys35_usage(true);
		}
		if (!strcmp(argv[i], "--help")) {
			sys35_usage(true);
		}
	}
	for (i = 1; i < *argc; i++) {
		if (hdtest_parse_option(*argc, argv, &i))
			continue;
		if (0 == strcmp(argv[i], "-savedir")) {
			if (i == *argc - 1) {
				fprintf(stderr, "xsystem35: The -savedir option requires directory name\n\n");
				sys35_usage(false);
			}
			savedir = argv[++i];
		}
		if (0 == strcmp(argv[i], "-gamefile")) {
			if (i == *argc - 1) {
				fprintf(stderr, "xsystem35: The -gamefile option requires file value\n\n");
				sys35_usage(false);
			}
			if (NULL == (fp = fopen(argv[i + 1],"r"))) {
				fprintf(stderr, "xsystem35: gamefile '%s' not found\n\n", argv[i + 1]);
				sys35_usage(false);
			}
			fclose(fp);
			gameResourceFile = argv[i + 1];
		} else if (0 == strcmp(argv[i], "-debug")) {
			debugger_mode = DEBUGGER_CUI;
		} else if (0 == strcmp(argv[i], "-debug_dap")) {
			debugger_mode = DEBUGGER_DAP;
		} else if (0 == strcmp(argv[i], "-renderer")) {
			render_driver = argv[i + 1];
		} else if (0 == strcmp(argv[i], "-playlist") || 0 == strcmp(argv[i], "-devcd")) {
			if (argv[i + 1] != NULL) {
				muscd_set_playlist(argv[i + 1]);
			}
		} else if (0 == strcmp(argv[i], "-texthook")) {
			if (argv[i + 1] != NULL) {
				if (!set_texthook_mode(argv[i + 1])) {
					fprintf(stderr, "xsystem35: Invalid texthook mode '%s'\n\n", argv[i + 1]);
					sys35_usage(false);
				}
			}
		} else if (0 == strcmp(argv[i], "-texthook_suppress")) {
			if (argv[i + 1] != NULL) {
				texthook_set_suppression_list(argv[i + 1]);
			}
		} else if (0 == strcmp(argv[i], "-censor")) {
			if (argv[i + 1] != NULL) {
				load_censor_list(argv[i + 1]);
			}
		} else if (0 == strncmp(argv[i], "-M", 2)) {
			int device = -1;
			if (argv[i][2] != '\0' && argv[i][3] != '\0') {
				device = atoi(&argv[i][3]);
			}
			midi_set_output_device(argv[i][2], device);
		} else if (0 == strcmp(argv[i], "-devjoy")) {
			if (argv[i + 1] != NULL) {
				event_set_joy_device_index(atoi(argv[i + 1]));
			}
		} else if (0 == strcmp(argv[i], "-fullscreen")) {
			fs_on = true;
		} else if (0 == strcmp(argv[i], "-noantialias")) {
			font_noantialias = true;
		} else if (0 == strcmp(argv[i], "-ttfont_gothic")) {
			if (argv[i + 1] != NULL) {
				fontname_tt[FONT_GOTHIC] = argv[i + 1];
			}
		} else if (0 == strcmp(argv[i], "-ttfont_mincho")) {
			if (argv[i + 1] != NULL) {
				fontname_tt[FONT_MINCHO] = argv[i + 1];
			}
		} else if (0 == strcmp(argv[i], "-noimagecursor")) {
			nact->ags.noimagecursor = true;
		} else if (0 == strcmp(argv[i], "-debuglv")) {
			if (argv[i + 1] != NULL) {
				sys_set_debug_level(argv[i + 1][0] - '0');
			}
		} else if (0 == strcmp(argv[i], "-version")) {
			puts(VERSION);
			exit(0);
		} else if (0 == strcmp(argv[i], "-integerscale")) {
			integer_scaling = true;
		} else if (0 == strcmp(argv[i], "-hdscale")) {
			if (i == *argc - 1 || !hd_set_scale(atoi(argv[i + 1]))) {
				fprintf(stderr, "xsystem35: -hdscale requires an integer 1-%d\n\n", HD_MAX_SCALE);
				sys35_usage(false);
			}
			i++;
		} else if (0 == strcmp(argv[i], "-hddir")) {
			if (i == *argc - 1) {
				fprintf(stderr, "xsystem35: -hddir requires a directory name\n\n");
				sys35_usage(false);
			}
			hd_set_dir(argv[++i]);
		} else if (0 == strcmp(argv[i], "-packdir")) {
			if (i == *argc - 1) {
				fprintf(stderr, "xsystem35: -packdir requires a directory name\n\n");
				sys35_usage(false);
			}
			pack_dir = argv[++i];
		} else if (0 == strcmp(argv[i], "-lang")) {
			if (i == *argc - 1) {
				fprintf(stderr, "xsystem35: -lang requires a language tag\n\n");
				sys35_usage(false);
			}
			pack_lang = cli_lang = argv[++i];
		} else if (0 == strcmp(argv[i], "-preload-mb")) {
			if (i == *argc - 1) {
				fprintf(stderr, "xsystem35: -preload-mb requires a size in MiB\n\n");
				sys35_usage(false);
			}
			preload_set_budget_mb(atoi(argv[++i]));
		} else if (0 == strcmp(argv[i], "-test-preload")) {
			test_preload = true;
		} else if (0 == strcmp(argv[i], "-test-pack-lookup")) {
			if (i == *argc - 1 || sscanf(argv[++i], "%d:%d", &test_lookup_no, &test_lookup_scale) != 2) {
				fprintf(stderr, "xsystem35: -test-pack-lookup requires no:scale\n\n");
				sys35_usage(false);
			}
		} else if (0 == strcmp(argv[i], "-mute_on_unfocus")) {
			volume_set_mute_on_unfocus(true);
		} else if (0 == strcmp(argv[i], "-game")) {
			if (argv[i + 1] != NULL) {
				enable_hack_by_gameid(argv[i + 1]);
			}
		} else if (0 == strcmp(argv[i], "-saveformat")) {
			if (argv[i + 1] != NULL) {
				save_setFormat(argv[i + 1]);
			}
		}
	}
}

static void check_profile() {
	const char *param;
	
	param = get_profile("savedir");
	if (param) {
		savedir = param;
	}
	/* ゴシックフォント(TT)の設定 */
	param = get_profile("ttfont_gothic");
	if (param) {
		fontname_tt[FONT_GOTHIC] = param;
	}
	/* 明朝フォント(TT)の設定 */
	param = get_profile("ttfont_mincho");
	if (param) {
		fontname_tt[FONT_MINCHO] = param;
	}
	/* ゴシックフォント(TT)のフェイス指定 */
	param = get_profile("ttfont_gothic_face");
	if (param) {
		fontface[FONT_GOTHIC] = *param - '0';
	}
	/* 明朝フォント(TT)のフェイス指定 */
	param = get_profile("ttfont_mincho_face");
	if (param) {
		fontface[FONT_MINCHO] = *param - '0';
	}
	/* Font antialiasing */
	bool antialias;
	if (get_boolean_profile("antialias", &antialias)) {
		font_noantialias = !antialias;
	}

	/* Audio buffer size */
	param = get_profile("audio_buffer_size");
	if (param) {
		audio_buffer_size = atoi(param);
	}

	/* Rendering driver */
	param = get_profile("render_driver");
	if (param) {
		render_driver = param;
	}

	/* CD-ROM playlist */
	param = get_profile("playlist");
	if (!param)
		param = get_profile("cdrom_device");  // For backwards compatibility
	if (param) {
		muscd_set_playlist(param);
	}

	/* joystick device name の設定 */
	param = get_profile("joy_device");
	if (param) {
		event_set_joy_device_index(atoi(param));
	}
	/* MIDI output device の設定 */
	param = get_profile("midi_output_device");
	if (param) {
		int device = -1;
		if (param[0] != '\0' && param[1] != '\0') {
			device = atoi(param + 1);
		}
		midi_set_output_device(*param, device);
	}
	/* disable image cursor */
	get_boolean_profile("no_imagecursor", &nact->ags.noimagecursor);

	/* enable integer scaling */
	get_boolean_profile("integerscale", &integer_scaling);

	/* HD rendering */
	param = get_profile("hd_scale");
	if (param && !hd_set_scale(atoi(param)))
		sys_error("Invalid hd_scale '%s' (must be an integer 1-%d)", param, HD_MAX_SCALE);
	param = get_profile("hd_dir");
	if (param)
		hd_set_dir(param);

	/* overlay packs */
	param = get_profile("pack_dir");
	if (param)
		pack_dir = param;
	param = get_profile("language");
	if (param)
		pack_lang = param;

	/* mute audio while the window is unfocused */
	bool mute_on_unfocus;
	if (get_boolean_profile("mute_on_unfocus", &mute_on_unfocus)) {
		volume_set_mute_on_unfocus(mute_on_unfocus);
	}

	/* enable game-specific hacks */
	param = get_profile("game");
	if (param) {
		enable_hack_by_gameid(param);
	}
	/* Save file format */
	param = get_profile("saveformat");
	if (param) {
		save_setFormat(param);
	}

	/* text hook */
	param = get_profile("texthook");
	if (param) {
		if (!set_texthook_mode(param)) {
			sys_error("Invalid texthook mode '%s'", param);
		}
	}
	param = get_profile("texthook_suppress");
	if (param) {
		texthook_set_suppression_list(param);
	}

	/* Censor list for streamer mode */
	param = get_profile("censor");
	if (param) {
		load_censor_list(param);
	}
}

#ifdef HAVE_SIGACTION
static void signal_handler(int sig_num) {
	sys35_remove();
	exit(1);
}

static void signal_handler_segv(int sig_num) {
	fprintf(stderr, "PID(%d), sigsegv caught @ %03d, %05x\n", (int)getpid(), sl_getPage(), sl_getIndex());
	sys35_remove();
	exit(1);
}

void sys_set_signalhandler(int SIG, void (*handler)(int)) {
	struct sigaction act;
	sigset_t smask;
	
	sigemptyset(&smask);
	sigaddset(&smask, SIG);
	
	act.sa_handler = handler;
	act.sa_mask = smask;
	act.sa_flags = 0;
	
	sigaction(SIG, &act, NULL);
}

static void init_signalhandler() {
	sys_set_signalhandler(SIGINT, signal_handler);
	sys_set_signalhandler(SIGTERM, signal_handler);
	sys_set_signalhandler(SIGPIPE, SIG_IGN);
	sys_set_signalhandler(SIGABRT, signal_handler);
	sys_set_signalhandler(SIGSEGV, signal_handler_segv);
}
#endif

static void registerGameFiles(void) {
	if (nact->files.cnt[DRIFILE_SCO] == 0)
		SYSERROR("No Scenario data available");
	for (int type = 0; type < DRIFILETYPEMAX; type++) {
		bool use_mmap = true;
		if (debugger_mode != DEBUGGER_DISABLED && type == DRIFILE_SCO) {
			// Do not mmap scenario files so that BREAKPOINT instructions can be inserted.
			use_mmap = false;
		}
		ald_init(type, nact->files.game_fname[type], nact->files.cnt[type], use_mmap);
	}
	if (nact->files.save_path)
		fc_init(nact->files.save_path);
}

int main(int argc, char **argv) {
#ifdef HAVE_SIGACTION
	sys_set_signalhandler(SIGINT, SIG_IGN);
#endif
	
#ifdef __ANDROID__
	// Handle -gamedir option here so that .xsys35rc is loaded from that directory.
	if (strcmp(argv[1], "-gamedir") == 0)
		chdir(argv[2]);
#endif
	
	load_profile();
	check_profile();
	sys35_ParseOption(&argc, argv);

	/* Open the overlay packs before anything reads a resource. */
	pack_init(pack_dir, pack_lang);
	if (test_lookup_no >= 0) {
		pack_test_print_lookup(test_lookup_no, test_lookup_scale);
		exit(0);
	}
	
	if (!initGameResource(&nact->files, gameResourceFile, savedir)) {
#ifdef _WIN32
		sys_show_message_box(MESSAGEBOX_ERROR, "xsystem35", "Cannot find scenario file (*SA.ALD)");
		exit(1);
#else
		sys35_usage(true);
#endif
	}
	/* Language: -lang > <savedir>/language.txt > profile > ja */
	lang_init(cli_lang, pack_lang);
	registerGameFiles();
	
#ifdef HAVE_SIGACTION
	init_signalhandler();
#endif

	mus_init(audio_buffer_size);

#ifdef HAVE_LIBINTL
	setlocale(LC_ALL, "");
	// Keep numeric formatting locale-independent (use '.' as the decimal
	// point) so only message translation follows the user's locale.
	setlocale(LC_NUMERIC, "C");
	bindtextdomain (PACKAGE, LOCALEDIR);
	textdomain(PACKAGE);
#else
	builtin_nls_init();
#endif

	sys35_init();
	/* Decode the HD CGs of the packs in the background. */
	preload_start();
	if (test_preload)
		exit(preload_selftest() ? 1 : 0);
	if (integer_scaling)
		gfx_setIntegerScaling(true);

	volume_init();
	autoplay_init();
	tendency_init();
	easytiming_init();
	backlog_init();
	backlog_resolve_voice_funcs(&nact->ain);
	menu_init();
	menu_setAutoState(autoplay_available(), autoplay_get());
	menu_setEasyTimingState(easytiming_available(), easytiming_get());
	
	if (debugger_mode != DEBUGGER_DISABLED) {
#ifdef ENABLE_DEBUGGER
		char symbols_path[500];
		snprintf(symbols_path, sizeof(symbols_path), "%s.symbols", nact->files.game_fname[DRIFILE_SCO][0]);
		dbg_init(symbols_path, debugger_mode == DEBUGGER_DAP);
#else
		sys_error("Debugging is not supported in this build.");
#endif
	}

	for (;;) {
		nact_main();
#ifndef __EMSCRIPTEN__
		if (!nact->restart)
			break;
#endif
		sys_reset();
	}

	sys35_remove();
	
	return 0;
}

#ifdef __EMSCRIPTEN__

EMSCRIPTEN_KEEPALIVE
void sys_restart(void) {
	nact_quit(true);
}

#endif
