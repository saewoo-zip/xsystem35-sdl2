/*
 * backlog_ui.c  Message backlog: the modal panel
 *
 * Wheel up / PageUp / the "Backlog" menu item open it. While it is open the
 * game is paused (modal_run). Wheel, Up/Down, PageUp/PageDown, Home/End
 * scroll; wheel down past the bottom, right click or Esc close it. A left
 * click on an entry marked with the speaker icon replays its voice on the
 * channel the script uses for voices.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "config.h"

#include <string.h>
#include "sdl_compat.h"

#include "backlog.h"
#include "backlog_ui.h"
#include "backlog_view.h"
#include "gfx.h"
#include "hd.h"
#include "lang.h"
#include "modal.h"
#include "music.h"
#include "nact.h"

struct backlog_modal {
	modal base;
	backlog_view *view;
	bool replayed;
};

static void replay_voice(struct backlog_modal *m, int voice) {
	int ch = backlog_voice_channel();
	mus_wav_stop(ch);
	mus_wav_unload(ch);
	if (mus_wav_load(ch, voice) && mus_wav_play(ch, 1))
		m->replayed = true;
}

static bool handler(const SDL_Event *e, modal *base) {
	struct backlog_modal *m = (struct backlog_modal *)base;
	switch (e->type) {
	case SDL_EVENT_MOUSE_WHEEL: {
		int y = sdl_MouseWheelEventY(&e->wheel) *
			(e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1);
		if (y && backlog_view_wheel(m->view, y))
			base->cancelled = true;
		return true;
	}
	case SDL_EVENT_KEY_DOWN:
		if (backlog_view_key(m->view, sdl_KeyboardEventKey(&e->key)))
			base->cancelled = true;
		return true;
	case SDL_EVENT_KEY_UP:
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
		return true;
	case SDL_EVENT_MOUSE_BUTTON_UP:
		if (e->button.button == SDL_BUTTON_RIGHT) {
			base->cancelled = true;
		} else if (e->button.button == SDL_BUTTON_LEFT) {
			int voice = backlog_view_click(m->view, e->button.x, e->button.y);
			if (voice)
				replay_voice(m, voice);
		}
		return true;
	case SDL_EVENT_MOUSE_MOTION:
		backlog_view_motion(m->view, e->motion.x, e->motion.y);
		return true;
	default:
		return modal_default_handler(e, base);
	}
}

static bool build(mu_Context *ctx, modal *base) {
	struct backlog_modal *m = (struct backlog_modal *)base;
	backlog_view_build(m->view, ctx);
	return !base->cancelled;
}

static struct backlog_labels labels(void) {
	const char *lang = lang_current();
	if (lang && !strcmp(lang, "ko"))
		return (struct backlog_labels){ "지난 대사", "클릭: 음성 재생   우클릭/Esc: 닫기" };
	if (lang && !strcmp(lang, "ja"))
		return (struct backlog_labels){ "バックログ", "クリック: 音声再生   右クリック/Esc: 閉じる" };
	return (struct backlog_labels){ "Backlog", "Click: replay voice   Right-click/Esc: close" };
}

bool backlog_available(void) {
	return backlog_count() > 0;
}

void backlog_open(void) {
	if (!backlog_available())
		return;
	int w, h;
	gfx_getViewSize(&w, &h);
	FontSpec font = { nact->ags.font_type, nact->ags.font_weight, hd_up(20) };
	struct backlog_labels l = labels();

	struct backlog_modal m = {
		.base = { .build = build, .handler = handler, .no_dim = true },
		.view = backlog_view_create(w, h, font, &l),
	};
	modal_run(&m.base);
	backlog_view_destroy(m.view);
	if (m.replayed) {
		int ch = backlog_voice_channel();
		mus_wav_stop(ch);
		mus_wav_unload(ch);
	}
}
