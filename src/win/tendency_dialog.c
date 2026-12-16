/*
 * tendency_dialog.c  Win32 dialog for the hidden game values (route tendencies, day)
 *
 * Modal like the number-input dialog: the game does not advance while it is open.
 * Language follows the resource language the menu/dialog were loaded in
 * (IDS_TENDENCY_LANG in resources.rc).
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "sdl_compat.h"
#include "gfx.h"
#include "resources.h"
#include "tendency.h"

static enum tendency_lang dlg_lang;

static void set_text_utf8(HWND hDlg, int id, const char *utf8) {
	wchar_t w[256];
	if (!MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, 256))
		w[0] = 0;
	SetDlgItemTextW(hDlg, id, w);
}

static void show(HWND hDlg, int id, bool visible) {
	ShowWindow(GetDlgItem(hDlg, id), visible ? SW_SHOW : SW_HIDE);
}

static void refresh(HWND hDlg) {
	char buf[128];
	for (int i = 0; i < tendency_count(); i++) {
		int v = tendency_get(i);
		tendency_status_text(v, dlg_lang, buf, sizeof(buf));
		set_text_utf8(hDlg, IDC_TEND_STATUS + i, buf);
		EnableWindow(GetDlgItem(hDlg, IDC_TEND_DOM + i), v != 0);
		EnableWindow(GetDlgItem(hDlg, IDC_TEND_REV + i), v != 0);
	}
	if (tendency_day_available()) {
		int d = tendency_day_get();
		tendency_day_text(dlg_lang, buf, sizeof(buf));
		set_text_utf8(hDlg, IDC_DAY_VALUE, buf);
		EnableWindow(GetDlgItem(hDlg, IDC_DAY_MINUS), d > 1);
		EnableWindow(GetDlgItem(hDlg, IDC_DAY_PLUS), d != 0 && d < tendency_day_max());
	}
}

static INT_PTR CALLBACK tendency_dialog_proc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
	switch (msg) {
	case WM_INITDIALOG: {
		wchar_t lang[8] = L"";
		LoadStringW(GetModuleHandle(NULL), IDS_TENDENCY_LANG, lang, 8);
		dlg_lang = !wcscmp(lang, L"ja") ? TENDENCY_LANG_JA
		         : !wcscmp(lang, L"en") ? TENDENCY_LANG_EN : TENDENCY_LANG_KO;

		char note[256];
		tendency_note_text(dlg_lang, note, sizeof(note));
		set_text_utf8(hDlg, IDC_TEND_NOTE, note);
		show(hDlg, IDC_TEND_NOTE, tendency_count() > 0);
		for (int i = 0; i < TENDENCY_MAX; i++) {
			bool used = i < tendency_count();
			if (used)
				set_text_utf8(hDlg, IDC_TEND_LABEL + i, tendency_label(i));
			show(hDlg, IDC_TEND_LABEL + i, used);
			show(hDlg, IDC_TEND_STATUS + i, used);
			show(hDlg, IDC_TEND_DOM + i, used);
			show(hDlg, IDC_TEND_REV + i, used);
		}
		bool day = tendency_day_available();
		show(hDlg, IDC_DAY_LABEL, day);
		show(hDlg, IDC_DAY_VALUE, day);
		show(hDlg, IDC_DAY_MINUS, day);
		show(hDlg, IDC_DAY_PLUS, day);
		refresh(hDlg);
		return TRUE;
	}

	case WM_CLOSE:
		EndDialog(hDlg, IDCANCEL);
		return TRUE;

	case WM_COMMAND: {
		int id = LOWORD(wParam);
		if (id == IDOK || id == IDCANCEL) {
			EndDialog(hDlg, id);
			return TRUE;
		}
		int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 5 : 1;
		if (id >= IDC_TEND_DOM && id < IDC_TEND_DOM + TENDENCY_MAX)
			tendency_set_route(id - IDC_TEND_DOM, true);
		else if (id >= IDC_TEND_REV && id < IDC_TEND_REV + TENDENCY_MAX)
			tendency_set_route(id - IDC_TEND_REV, false);
		else if (id == IDC_DAY_MINUS)
			tendency_day_adjust(-step);
		else if (id == IDC_DAY_PLUS)
			tendency_day_adjust(step);
		else
			break;
		refresh(hDlg);
		return TRUE;
	}
	}
	return FALSE;
}

void tendency_dialog_open(void) {
	DialogBoxParamW(GetModuleHandle(NULL), MAKEINTRESOURCEW(IDD_TENDENCY),
	                sdl_GetWindowHWND(gfx_getWindow()), tendency_dialog_proc, 0);
}
