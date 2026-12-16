/*
 * Copyright (C) 2020 <KichikuouChrome@gmail.com>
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
#include <windows.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include "sdl_compat.h"
#if XSYSTEM35_SDL_VERSION == 2
#include <SDL_syswm.h>
#endif
#include "system.h"
#include "event.h"
#include "menu.h"
#include "nact.h"
#include "gfx.h"
#include "resources.h"
#include "msgskip.h"
#include "autoplay.h"
#include "easytiming.h"
#include "backlog_ui.h"
#include "texthook.h"
#include "volume.h"
#include "tendency.h"
#include "lang.h"

static HMENU hmenu;
static HMENU lang_menu;
#define ID_LANG_BASE 40100

static HWND get_hwnd(SDL_Window *window) {
	return sdl_GetWindowHWND(window);
}

static void saveScreenshot(void) {
	char pathbuf[MAX_PATH];
	time_t t = time(NULL);
	struct tm *lt = localtime(&t);
	strftime(pathbuf, sizeof(pathbuf), "xsystem35-%Y%m%d-%H%M%S.bmp", lt);

	OPENFILENAME ofn = {
		.lStructSize = sizeof(OPENFILENAME),
		.hwndOwner = get_hwnd(gfx_getWindow()),
		.lpstrFilter = "Bitmap files (*.bmp)\0*.bmp\0All files (*.*)\0*.*\0",
		.lpstrFile = pathbuf,
		.nMaxFile = MAX_PATH,
		.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR,
	};
	if (!GetSaveFileName(&ofn))
		return;
	if (!save_screenshot(pathbuf)) {
		sys_show_message_box(MESSAGEBOX_ERROR, "xsystem35", SDL_GetError());
		SDL_ClearError();
	}
}

static wchar_t *utf8_to_wide(const char *s) {
	int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
	wchar_t *w = malloc((n > 0 ? n : 1) * sizeof(wchar_t));
	if (n <= 0 || !MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n))
		w[0] = 0;
	return w;
}

// "Language / 言語" submenu: one radio item per language.
static void build_language_menu(void) {
	lang_menu = CreatePopupMenu();
	for (int i = 0; i < lang_count(); i++) {
		const char *tag, *name;
		if (!lang_info(i, &tag, &name))
			continue;
		wchar_t *w = utf8_to_wide(name);
		AppendMenuW(lang_menu, MF_STRING, ID_LANG_BASE + i, w);
		free(w);
	}
	AppendMenuW(hmenu, MF_POPUP, (UINT_PTR)lang_menu, L"Language / \u8a00\u8a9e");
	menu_setLanguage(lang_current());
}

void menu_setLanguage(const char *tag) {
	if (!lang_menu)
		return;
	int n = lang_count();
	for (int i = 0; i < n; i++) {
		const char *t, *name;
		if (lang_info(i, &t, &name) && !strcmp(t, tag)) {
			CheckMenuRadioItem(lang_menu, 0, n - 1, i, MF_BYPOSITION);
			break;
		}
	}
	DrawMenuBar(get_hwnd(gfx_getWindow()));
}

static bool toggle_menu_item(UINT id, bool *checked_out) {
	MENUITEMINFO menuitem = {
		.cbSize = sizeof(MENUITEMINFO),
		.fMask = MIIM_STATE,
	};
	if (!GetMenuItemInfo(hmenu, id, false, &menuitem))
		return false;

	if (menuitem.fState & MFS_CHECKED) {
		CheckMenuItem(hmenu, id, MF_BYCOMMAND | MFS_UNCHECKED);
		*checked_out = false;
	} else {
		CheckMenuItem(hmenu, id, MF_BYCOMMAND | MFS_CHECKED);
		*checked_out = true;
	}
	return true;
}

#if XSYSTEM35_SDL_VERSION == 2
// SDL queues WM_* messages as SDL_SYSWMEVENT, which are only delivered after the
// menu closes. WM_INITMENU must be handled synchronously to refresh labels
// before the menu is shown, so use the direct message hook.
static void SDLCALL init_menu_hook(void *userdata, void *hWnd, unsigned int message, Uint64 wParam, Sint64 lParam) {
	if (message == WM_INITMENU)
		win_menu_onInitMenu();
}
#endif

#if XSYSTEM35_SDL_VERSION == 3
// SDL calls this from SDL_PumpEvents(). The command can open a modal dialog
// that pumps events, so it is handled later as an SDL event.
static bool SDLCALL message_hook(void *userdata, MSG *msg) {
	if (msg->message == WM_COMMAND)
		event_post_win_menu_command(msg->wParam);
	else if (msg->message == WM_INITMENU)
		win_menu_onInitMenu();
	return true;
}
#endif

void menu_init(void) {
	SDL_Window *window = gfx_getWindow();
	HINSTANCE hinst = (HINSTANCE)GetModuleHandle(NULL);
	hmenu = LoadMenu(hinst, MAKEINTRESOURCE(IDR_MENU1));
	build_language_menu();
	SetMenu(get_hwnd(window), hmenu);
#if XSYSTEM35_SDL_VERSION == 2
	SDL_SetEventEnabled(SDL_SYSWMEVENT, true);
	SDL_SetWindowsMessageHook(init_menu_hook, NULL);
#else
	SDL_SetWindowsMessageHook(message_hook, NULL);
#endif
	// Let SDL recalc the window size, taking menu height into account.
	gfx_fitWindowToView();
	CheckMenuItem(hmenu, ID_OPTION_MOUSE_MOVE, MF_BYCOMMAND | MFS_CHECKED);
	if (!tendency_dialog_available())
		DeleteMenu(hmenu, ID_OPTION_TENDENCY, MF_BYCOMMAND);
	if (!autoplay_available())
		DeleteMenu(hmenu, ID_AUTOPLAY, MF_BYCOMMAND);
	if (!easytiming_available())
		DeleteMenu(hmenu, ID_EASYTIMING, MF_BYCOMMAND);
}

// The middle-click popup menu is unused on Windows.
void menu_open(void) {
}

#if XSYSTEM35_SDL_VERSION == 2
void win_menu_onSysWMEvent(SDL_SysWMmsg* msg) {
	if (msg->msg.win.msg == WM_COMMAND)
		win_menu_onCommand(msg->msg.win.wParam);
}
#endif

void win_menu_onCommand(uintptr_t wparam) {
	bool checked;
	switch (wparam) {
	case ID_SCREENSHOT:
		saveScreenshot();
		break;
	case ID_RESTART:
		menu_resetmenu_open();
		break;
	case ID_EXIT:
		menu_quitmenu_open();
		break;
	case ID_SCREEN_WINDOW:
		gfx_setFullscreen(false);
		SetMenu(get_hwnd(gfx_getWindow()), hmenu);
		break;
	case ID_SCREEN_FULL:
		gfx_setFullscreen(true);
		SetMenu(get_hwnd(gfx_getWindow()), NULL);
		break;
	case ID_SCREEN_INTEGER_SCALING:
		if (toggle_menu_item(ID_SCREEN_INTEGER_SCALING, &checked))
			gfx_setIntegerScaling(checked);
		break;
	case ID_OPTION_MOUSE_MOVE:
		if (toggle_menu_item(ID_OPTION_MOUSE_MOVE, &checked))
			nact->ags.mouse_warp_enabled = checked;
		break;
	case ID_OPTION_AUTO_COPY:
		if (toggle_menu_item(ID_OPTION_AUTO_COPY, &checked))
			texthook_set_mode(checked ? TEXTHOOK_COPY : TEXTHOOK_NONE);
		break;
	case ID_OPTION_TENDENCY:
		if (tendency_dialog_available())
			tendency_dialog_open();
		break;
	case ID_OPTION_SOUND:
		volume_dialog_open();
		break;
	case ID_AUTOPLAY:
		if (autoplay_available())
			menu_setAutoState(true, autoplay_toggle());
		break;
	case ID_EASYTIMING:
		if (easytiming_available())
			menu_setEasyTimingState(true, easytiming_toggle());
		break;
	case ID_BACKLOG:
		backlog_open();
		break;
	case ID_MSGSKIP:
		msgskip_activate(!msgskip_isActivated());
		break;
	default:
		if (wparam >= ID_LANG_BASE && wparam < ID_LANG_BASE + 64) {
			const char *tag, *name;
			if (lang_info(wparam - ID_LANG_BASE, &tag, &name))
				lang_switch(tag);
		}
		break;
	}
}

void win_menu_onMouseMotion(int x, int y) {
	if (!gfx_isFullscreen())
		return;
	SetMenu(get_hwnd(gfx_getWindow()), y > 0 ? NULL : hmenu);
}

// Replaces the "[...]" suffix of a menu item label with an on/off marker.
// The marker language follows the label as loaded from the menu resource:
// "[끔]"/"[켬]" for the Korean menu, "[off]"/"[on]" otherwise.
static void set_state_label(UINT id, bool on) {
	wchar_t buf[40];
	MENUITEMINFOW menuitem = {
		.cbSize = sizeof(MENUITEMINFOW),
		.fMask = MIIM_STRING,
		.dwTypeData = buf,
		.cch = sizeof(buf) / sizeof(wchar_t),
	};
	if (!GetMenuItemInfoW(hmenu, id, false, &menuitem))
		return;
	wchar_t *p = wcsrchr(buf, L'[');
	if (!p)
		return;
	bool korean = p[1] >= 0x80;  // anything non-ASCII right after '['
	if (korean)
		wcscpy(p, on ? L"[\uCF2C]" : L"[\uB054]");
	else
		wcscpy(p, on ? L"[on]" : L"[off]");
	menuitem.cch = (UINT)wcslen(buf);
	SetMenuItemInfoW(hmenu, id, false, &menuitem);
}

void menu_setSkipState(bool enabled, bool activated) {
	EnableMenuItem(hmenu, ID_MSGSKIP, enabled ? MF_ENABLED : MF_GRAYED);
	set_state_label(ID_MSGSKIP, activated);
	DrawMenuBar(get_hwnd(gfx_getWindow()));
}

void menu_setAutoState(bool available, bool on) {
	if (!available)
		return;
	set_state_label(ID_AUTOPLAY, on);
	DrawMenuBar(get_hwnd(gfx_getWindow()));
}

void menu_setEasyTimingState(bool available, bool on) {
	if (!available)
		return;
	set_state_label(ID_EASYTIMING, on);
	DrawMenuBar(get_hwnd(gfx_getWindow()));
}

// The title screen etc. can change the stored value behind our back.
void win_menu_onInitMenu(void) {
	EnableMenuItem(hmenu, ID_BACKLOG, backlog_available() ? MF_ENABLED : MF_GRAYED);
	if (autoplay_available())
		menu_setAutoState(true, autoplay_get());
	if (easytiming_available())
		menu_setEasyTimingState(true, easytiming_get());
}
