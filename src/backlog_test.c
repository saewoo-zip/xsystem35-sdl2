#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "backlog.h"
#include "backlog_view.h"
#include "font.h"
#include "variable.h"
#include "unittest.h"

#define V_FLAG 107
#define V_TYPE 106

// Prints a page the way the script does: the name off screen at (0,480), then
// the lines at (21,386), (21,414), ...
static void print_page(const char *name, const char **lines, int n) {
	backlog_locate(0, 480);
	if (name)
		backlog_text(name);
	for (int i = 0; i < n; i++) {
		backlog_locate(21, 386 + 28 * i);  // windowResetTextPos / windowTextNewLine
		backlog_text(lines[i]);
	}
}

static void capture_test(void) {
	backlog_configure(V_FLAG, V_TYPE, 9, 480, 103);
	backlog_clear();
	sysVar[V_FLAG] = 1;
	sysVar[V_TYPE] = 9;

	// A named, two-line, voiced page.
	const char *p1[] = { "「…いちや…いちや。", "　……朝ですよ。起きなさい」" };
	print_page("黒崎 綾子", p1, 2);
	backlog_wav_load(103, 18011);
	backlog_wav_play(103);
	ASSERT_EQUAL(backlog_count(), 1);
	ASSERT_STRCMP(backlog_get(0)->speaker, "黒崎 綾子");
	ASSERT_STRCMP(backlog_get(0)->text, "「…いちや…いちや。\n　……朝ですよ。起きなさい」");
	ASSERT_EQUAL(backlog_get(0)->voice, 18011);

	// Narration: the name strip is printed empty (nothing arrives after T 0,480).
	const char *p2[] = { "　　　　＜ガバッ＞" };
	print_page(NULL, p2, 1);
	ASSERT_EQUAL(backlog_count(), 2);
	ASSERT_STRCMP(backlog_get(1)->speaker, "");
	ASSERT_EQUAL(backlog_get(1)->voice, 0);

	// A one-line page right after a one-line page is still a new page.
	const char *p3[] = { "「…あ………」" };
	print_page("主人公", p3, 1);
	print_page("主人公", p3, 1);
	ASSERT_EQUAL(backlog_count(), 4);
	ASSERT_STRCMP(backlog_get(2)->speaker, "主人公");

	// Pieces of one line (X / H values) are joined.
	backlog_locate(0, 480);
	backlog_text("主人公");
	backlog_locate(21, 386);
	backlog_text("借金は");
	backlog_text("１２３");
	backlog_text("円です");
	ASSERT_EQUAL(backlog_count(), 5);
	ASSERT_STRCMP(backlog_get(4)->text, "借金は１２３円です");

	// A repaint without text in between does not create pages.
	backlog_locate(21, 386);
	backlog_locate(21, 386);
	ASSERT_EQUAL(backlog_count(), 5);

	// Windows that do not show names (type 10) never get a speaker.
	sysVar[V_TYPE] = 10;
	backlog_locate(21, 414);
	backlog_text("ナレーション");
	ASSERT_EQUAL(backlog_count(), 6);
	ASSERT_STRCMP(backlog_get(5)->speaker, "");

	// A change of the window type starts a new page even if the cursor moves down.
	sysVar[V_TYPE] = 9;
	backlog_locate(21, 442);
	backlog_text("別のウィンドウ");
	ASSERT_EQUAL(backlog_count(), 7);

	// No message window: nothing is captured (status screens etc.).
	sysVar[V_FLAG] = 0;
	backlog_locate(100, 100);
	backlog_text("ステータス");
	backlog_locate(100, 120);
	backlog_text("999");
	ASSERT_EQUAL(backlog_count(), 7);
	sysVar[V_FLAG] = 1;
	sysVar[V_TYPE] = 0;
	backlog_locate(100, 100);
	backlog_text("x");
	ASSERT_EQUAL(backlog_count(), 7);
	sysVar[V_TYPE] = 9;

	// Voices on other channels are not page voices; a voice needs a load.
	backlog_wav_load(5, 77);
	backlog_wav_play(5);
	backlog_wav_play(103);
	ASSERT_EQUAL(backlog_get(6)->voice, 0);

	// Clearing.
	backlog_clear();
	ASSERT_EQUAL(backlog_count(), 0);
	ASSERT_NULL(backlog_get(0));

	// The ring buffer keeps the newest BACKLOG_MAX_PAGES pages.
	for (int i = 0; i < BACKLOG_MAX_PAGES + 10; i++) {
		char s[32];
		snprintf(s, sizeof(s), "page %d", i);
		const char *l[] = { s };
		print_page(NULL, l, 1);
	}
	ASSERT_EQUAL(backlog_count(), BACKLOG_MAX_PAGES);
	ASSERT_STRCMP(backlog_get(0)->text, "page 10");
	ASSERT_STRCMP(backlog_get(BACKLOG_MAX_PAGES - 1)->text, "page 309");
	backlog_clear();

	// Without the variables configured, everything is captured.
	backlog_configure(-1, -1, 9, 480, 103);
	sysVar[V_FLAG] = 0;
	backlog_locate(10, 10);
	backlog_text("anything");
	ASSERT_EQUAL(backlog_count(), 1);
	backlog_clear();
	sysVar[V_FLAG] = 0;
	sysVar[V_TYPE] = 0;
}

// ---- the panel, rasterized in software ----------------------------------

static int tw_cb(mu_Font font, const char *text, int len) {
	int w;
	font_measure_text(*(const FontSpec *)font, text, len, true, &w, NULL);
	return w;
}

static int th_cb(mu_Font font) {
	int h;
	font_measure_text(*(const FontSpec *)font, "", -1, true, NULL, &h);
	return h;
}

typedef struct {
	int w, h;
	uint8_t *rgb;
} canvas;

static void blend(canvas *c, int x, int y, mu_Rect clip, int r, int g, int b, int a) {
	if (x < clip.x || y < clip.y || x >= clip.x + clip.w || y >= clip.y + clip.h ||
	    x < 0 || y < 0 || x >= c->w || y >= c->h)
		return;
	uint8_t *p = c->rgb + (y * c->w + x) * 3;
	p[0] = (p[0] * (255 - a) + r * a) / 255;
	p[1] = (p[1] * (255 - a) + g * a) / 255;
	p[2] = (p[2] * (255 - a) + b * a) / 255;
}

static void rasterize(canvas *c, mu_Context *ctx) {
	mu_Rect clip = mu_rect(0, 0, c->w, c->h);
	mu_Command *cmd = NULL;
	while (mu_next_command(ctx, &cmd)) {
		switch (cmd->type) {
		case MU_COMMAND_CLIP:
			clip = cmd->clip.rect;
			break;
		case MU_COMMAND_RECT: {
			mu_Rect r = cmd->rect.rect;
			mu_Color k = cmd->rect.color;
			for (int y = r.y; y < r.y + r.h; y++)
				for (int x = r.x; x < r.x + r.w; x++)
					blend(c, x, y, clip, k.r, k.g, k.b, k.a);
			break;
		}
		case MU_COMMAND_TEXT: {
			SDL_Color col = { cmd->text.color.r, cmd->text.color.g, cmd->text.color.b, 255 };
			SDL_Surface *s = font_render_text(*(const FontSpec *)cmd->text.font,
							  cmd->text.str, col, true);
			ASSERT_TRUE(s);
			for (int y = 0; y < s->h; y++) {
				const uint32_t *row = (const uint32_t *)((uint8_t *)s->pixels + y * s->pitch);
				for (int x = 0; x < s->w; x++) {
					uint32_t px = row[x];
					int a = (px >> 24) * cmd->text.color.a / 255;
					blend(c, cmd->text.pos.x + x, cmd->text.pos.y + y, clip,
					      (px >> 16) & 255, (px >> 8) & 255, px & 255, a);
				}
			}
			SDL_DestroySurface(s);
			break;
		}
		default:
			break;
		}
	}
}

// A flat/gradient surface standing in for the game screen.
static void synthetic_screen(canvas *c) {
	for (int y = 0; y < c->h; y++)
		for (int x = 0; x < c->w; x++) {
			uint8_t *p = c->rgb + (y * c->w + x) * 3;
			p[0] = 60 + 120 * x / c->w;
			p[1] = 90 + 80 * y / c->h;
			p[2] = 140;
			if (((x / 60) + (y / 60)) & 1)
				p[2] += 20;
		}
}

static void render(backlog_view *v, canvas *c, mu_Context *ctx, const char *label) {
	mu_begin(ctx);
	backlog_view_build(v, ctx);
	mu_end(ctx);
	synthetic_screen(c);
	rasterize(c, ctx);
	const char *dir = getenv("BACKLOG_TEST_OUT");
	if (dir && *dir) {
		char path[512];
		snprintf(path, sizeof(path), "%s/backlog_%s.ppm", dir, label);
		FILE *f = fopen(path, "wb");
		if (f) {
			fprintf(f, "P6\n%d %d\n255\n", c->w, c->h);
			fwrite(c->rgb, 3, (size_t)c->w * c->h, f);
			fclose(f);
		}
	}
}

static void view_test(void) {
	font_init();
	const char *font_path = getenv("BACKLOG_TEST_FONT");
	if (font_path && *font_path) {
		font_set_name_and_index(FONT_GOTHIC, font_path, 0);
		font_set_name_and_index(FONT_MINCHO, font_path, 0);
	} else {
		font_set_name_and_index(FONT_GOTHIC, TEST_FONT_DIR "/MTLc3m.ttf", 0);
		font_set_name_and_index(FONT_MINCHO, TEST_FONT_DIR "/mincho.ttf", 0);
	}
	font_set_antialias(true);

	backlog_configure(V_FLAG, V_TYPE, 9, 480, 103);
	backlog_clear();
	sysVar[V_FLAG] = 1;
	sysVar[V_TYPE] = 9;

	// Narrow view: forces wrapping.
	const char *long_line =
		"「…다녀왔습니다. 오늘은 정말 긴 하루였어요. 빚을 갚으려면 아직 한참 남았지만, "
		"그래도 조금씩 나아지고 있다고 믿고 싶어요」";
	for (int i = 0; i < 40; i++) {
		char name[32], l1[200];
		snprintf(name, sizeof(name), "%s", i % 3 == 0 ? "" : i % 3 == 1 ? "구로사키 아야코" : "나");
		snprintf(l1, sizeof(l1), "%d: %s", i, i % 4 == 0 ? "…… 조용하다." : long_line);
		const char *ls[] = { l1, "　둘째 줄입니다." };
		print_page(name, ls, i % 5 == 0 ? 2 : 1);
		if (i % 2 == 1) {
			backlog_wav_load(103, 8000 + i);
			backlog_wav_play(103);
		}
	}
	ASSERT_EQUAL(backlog_count(), 40);

	const int W = 1920, H = 1440;  // HD x3
	FontSpec font = { FONT_MINCHO, FONT_WEIGHT_NORMAL, 60 };
	struct backlog_labels labels = { "지난 대사", "클릭: 음성 재생   우클릭/Esc: 닫기" };
	backlog_view *v = backlog_view_create(W, H, font, &labels);
	ASSERT_TRUE(backlog_view_max_scroll(v) > 0);
	ASSERT_EQUAL(backlog_view_scroll(v), backlog_view_max_scroll(v));  // opens at the newest
	ASSERT_TRUE(backlog_view_entry_lines(v, 1) > 1);  // the long line wrapped

	mu_Context *ctx = calloc(1, sizeof(*ctx));
	mu_init(ctx);
	ctx->text_width = tw_cb;
	ctx->text_height = th_cb;
	canvas c = { W, H, malloc((size_t)W * H * 3) };

	render(v, &c, ctx, "bottom");
	// The panel is dark and translucent over the screen.
	uint8_t *mid = c.rgb + ((H / 2) * W + W / 20 + 12) * 3;  // panel padding
	ASSERT_TRUE(mid[0] < 40 && mid[1] < 60 && mid[2] < 80);

	// Scrolling.
	int max = backlog_view_max_scroll(v);
	ASSERT_FALSE(backlog_view_wheel(v, 1));
	ASSERT_TRUE(backlog_view_scroll(v) < max);
	ASSERT_FALSE(backlog_view_wheel(v, -1));
	ASSERT_EQUAL(backlog_view_scroll(v), max);
	ASSERT_TRUE(backlog_view_wheel(v, -1));  // down past the bottom closes
	ASSERT_FALSE(backlog_view_key(v, SDLK_HOME));
	ASSERT_EQUAL(backlog_view_scroll(v), 0);
	ASSERT_FALSE(backlog_view_wheel(v, 5));  // up at the top: stays
	ASSERT_EQUAL(backlog_view_scroll(v), 0);
	ASSERT_FALSE(backlog_view_key(v, SDLK_PAGEDOWN));
	ASSERT_TRUE(backlog_view_scroll(v) > 0);
	ASSERT_TRUE(backlog_view_key(v, SDLK_ESCAPE));
	backlog_view_key(v, SDLK_END);
	ASSERT_EQUAL(backlog_view_scroll(v), max);
	backlog_view_key(v, SDLK_UP);
	ASSERT_TRUE(backlog_view_scroll(v) < max);

	// Hit testing: scan the viewport for voiced entries.
	backlog_view_key(v, SDLK_END);
	int voiced = 0, silent = 0;
	for (int y = 0; y < H; y += 7) {
		int voice = backlog_view_click(v, W / 2, y);
		if (voice) {
			ASSERT_TRUE(voice >= 8000 && voice < 8040);
			voiced++;
		} else {
			silent++;
		}
	}
	ASSERT_TRUE(voiced > 0 && silent > 0);
	ASSERT_EQUAL(backlog_view_click(v, 2, 2), 0);  // outside the panel

	backlog_view_motion(v, W / 2, H - 150);
	render(v, &c, ctx, "bottom_hover");
	backlog_view_key(v, SDLK_PAGEUP);
	render(v, &c, ctx, "scrolled");
	backlog_view_destroy(v);

	// Short logs hug the bottom and cannot scroll.
	backlog_clear();
	const char *one[] = { "한 줄" };
	print_page("나", one, 1);
	v = backlog_view_create(W, H, font, &labels);
	ASSERT_EQUAL(backlog_view_max_scroll(v), 0);
	ASSERT_TRUE(backlog_view_wheel(v, -1));
	render(v, &c, ctx, "short");
	backlog_view_destroy(v);

	free(c.rgb);
	free(ctx);
	backlog_clear();
	sysVar[V_FLAG] = 0;
	sysVar[V_TYPE] = 0;
}

// "~VA n:" attaches the voice at the call, with no wavLoad/wavPlay.
static void voice_func_test(void) {
	backlog_configure(V_FLAG, V_TYPE, 9, 480, 103);
	backlog_clear();
	sysVar[V_FLAG] = 1;
	sysVar[V_TYPE] = 9;
	const int pages[] = { 21, 21 }, addrs[] = { 3934, 3973 };
	backlog_set_voice_funcs(pages, addrs, 2, 51);

	const char *p[] = { "「…あ………」" };
	print_page("主人公", p, 1);
	sysVar[51] = 0;
	ASSERT_EQUAL(backlog_voice_func_arg(21, 3934), 0);
	sysVar[51] = 8123;
	ASSERT_EQUAL(backlog_voice_func_arg(21, 3934), 8123);
	ASSERT_EQUAL(backlog_voice_func_arg(21, 3973), 8123);
	ASSERT_EQUAL(backlog_voice_func_arg(21, 3935), 0);  // another function
	ASSERT_EQUAL(backlog_voice_func_arg(22, 3934), 0);
	backlog_attach_voice(0);
	ASSERT_EQUAL(backlog_get(0)->voice, 0);
	backlog_attach_voice(8123);
	ASSERT_EQUAL(backlog_get(0)->voice, 8123);
	backlog_attach_voice(9000);  // never replaces an attached voice
	ASSERT_EQUAL(backlog_get(0)->voice, 8123);
	// The script's own wavLoad/wavPlay of the same voice afterwards is harmless.
	backlog_wav_load(103, 8123);
	backlog_wav_play(103);
	ASSERT_EQUAL(backlog_get(0)->voice, 8123);

	backlog_set_voice_funcs(NULL, NULL, 0, 51);
	ASSERT_EQUAL(backlog_voice_func_arg(21, 3934), 0);
	backlog_clear();
	sysVar[V_FLAG] = 0;
	sysVar[V_TYPE] = 0;
	sysVar[51] = 0;
}

void backlog_test(void) {
	capture_test();
	voice_func_test();
	view_test();
}
