/*
 * tendency_dialog.c  Win32 dialog for the hidden "tendency" variables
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

static void refresh(HWND hDlg) {
	for (int i = 0; i < tendency_count(); i++) {
		int v = tendency_get(i);
		bool ok = v != 0;
		if (ok)
			SetDlgItemInt(hDlg, IDC_TEND_VALUE + i, v, FALSE);
		else
			set_text_utf8(hDlg, IDC_TEND_VALUE + i, tendency_route_text(0, dlg_lang));
		set_text_utf8(hDlg, IDC_TEND_STATUS + i, ok ? tendency_route_text(v, dlg_lang) : "");
		EnableWindow(GetDlgItem(hDlg, IDC_TEND_MINUS + i), ok && v > TENDENCY_MIN_VALUE);
		EnableWindow(GetDlgItem(hDlg, IDC_TEND_PLUS + i), ok && v < TENDENCY_MAX_VALUE);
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
		for (int i = 0; i < TENDENCY_MAX; i++) {
			bool used = i < tendency_count();
			if (used)
				set_text_utf8(hDlg, IDC_TEND_LABEL + i, tendency_label(i));
			int ids[] = { IDC_TEND_LABEL, IDC_TEND_VALUE, IDC_TEND_MINUS, IDC_TEND_PLUS, IDC_TEND_STATUS };
			for (int k = 0; k < 5; k++)
				ShowWindow(GetDlgItem(hDlg, ids[k] + i), used ? SW_SHOW : SW_HIDE);
		}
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
		int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
		if (id >= IDC_TEND_MINUS && id < IDC_TEND_MINUS + TENDENCY_MAX) {
			tendency_adjust(id - IDC_TEND_MINUS, -step);
			refresh(hDlg);
			return TRUE;
		}
		if (id >= IDC_TEND_PLUS && id < IDC_TEND_PLUS + TENDENCY_MAX) {
			tendency_adjust(id - IDC_TEND_PLUS, step);
			refresh(hDlg);
			return TRUE;
		}
		break;
	}
	}
	return FALSE;
}

void tendency_dialog_open(void) {
	DialogBoxParamW(GetModuleHandle(NULL), MAKEINTRESOURCEW(IDD_TENDENCY),
	                sdl_GetWindowHWND(gfx_getWindow()), tendency_dialog_proc, 0);
}
