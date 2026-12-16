/*
 * cmdh.c  SYSTEM35 H command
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
/* $Id: cmdh.c,v 1.5 2000/09/10 10:39:48 chikama Exp $ */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "portab.h"
#include "xsystem35.h"
#include "scenario.h"
#include "utfsjis.h"
#include "hankaku.h"
#include "lang.h"

void commandH() {
	int fig = sl_getc();
	int num = getCaliValue();
	char buf[512];

	char *s = fromSJIS(format_number_zenkaku(num, fig, buf));
	sys_addMsg(s);
	free(s);

	TRACE("H %d,%d:",fig,num);
}

void commandHH(void) {
	int fig = sl_getc();
	int num = getCaliValue();
	char buf[256];
	const char *s = format_number(num, fig, buf);

	// The original fonts have half-width spaces as wide as digits, so the
	// games right-align numbers with this padding. A translation language uses
	// proportional fonts: pad with FIGURE SPACE (U+2007, digit width) instead.
	const char *lang = lang_current();
	// The padding is UTF-8 and goes straight to the window; the digits take the
	// normal path (s is in the scenario encoding).
	if (lang && strcmp(lang, "ja") && *s == ' ') {
		char pad[256 * 3 + 1];
		char *d = pad;
		for (; *s == ' '; s++) {
			memcpy(d, "\xe2\x80\x87", 3);
			d += 3;
		}
		*d = '\0';
		sys_addMsgUTF8(pad);
		if (*s)
			sys_addMsg(s);
	} else {
		sys_addMsg(s);
	}

	TRACE("HH %d,%d:",fig,num);
}
