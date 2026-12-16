#include "tendency.h"
#include "variable.h"
#include "unittest.h"

static void day_test(void) {
	char buf[64];
	ASSERT_EQUAL(tendency_day_configure(NULL, NULL), 0);
	ASSERT_FALSE(tendency_day_available());
	ASSERT_FALSE(tendency_dialog_available());
	ASSERT_EQUAL(tendency_day_configure("abc", NULL), 0);
	ASSERT_EQUAL(tendency_day_configure("70000", NULL), 0);
	ASSERT_FALSE(tendency_day_set(5));

	ASSERT_EQUAL(tendency_day_configure("174", NULL), 1);
	ASSERT_TRUE(tendency_day_available());
	ASSERT_TRUE(tendency_dialog_available());
	ASSERT_FALSE(tendency_available());
	ASSERT_EQUAL(tendency_day_max(), 30);

	sysVar[174] = 0;  // not initialised
	ASSERT_FALSE(tendency_day_set(5));
	ASSERT_FALSE(tendency_day_adjust(1));
	ASSERT_EQUAL(sysVar[174], 0);
	tendency_day_text(TENDENCY_LANG_KO, buf, sizeof(buf));
	ASSERT_TRUE(!strcmp(buf, "\xE2\x80\x94"));

	sysVar[174] = 12;
	ASSERT_EQUAL(tendency_day_get(), 12);
	tendency_day_text(TENDENCY_LANG_KO, buf, sizeof(buf));
	ASSERT_TRUE(!strcmp(buf, "12일째 (남은 18일)"));
	tendency_day_text(TENDENCY_LANG_JA, buf, sizeof(buf));
	ASSERT_TRUE(!strcmp(buf, "12日目（残り18日）"));
	tendency_day_text(TENDENCY_LANG_EN, buf, sizeof(buf));
	ASSERT_TRUE(!strcmp(buf, "Day 12 (18 left)"));
	ASSERT_TRUE(tendency_day_adjust(5));
	ASSERT_EQUAL(sysVar[174], 17);
	ASSERT_TRUE(tendency_day_adjust(-100));
	ASSERT_EQUAL(sysVar[174], 1);
	ASSERT_TRUE(tendency_day_set(500));
	ASSERT_EQUAL(sysVar[174], 30);

	ASSERT_EQUAL(tendency_day_configure("174", "20"), 1);
	ASSERT_EQUAL(tendency_day_max(), 20);
	ASSERT_TRUE(tendency_day_set(30));
	ASSERT_EQUAL(sysVar[174], 20);
	ASSERT_EQUAL(tendency_day_configure("174", "0"), 1);
	ASSERT_EQUAL(tendency_day_max(), 30);

	tendency_day_configure(NULL, NULL);
}

void tendency_test(void) {
	v_init();

	ASSERT_EQUAL(tendency_configure(NULL, NULL, NULL), 0);
	ASSERT_FALSE(tendency_available());
	ASSERT_EQUAL(tendency_configure("220,x", "a,b", NULL), 0);
	ASSERT_EQUAL(tendency_configure("220,221,222,223,224", "a", NULL), 0);
	ASSERT_EQUAL(tendency_configure("70000", "a", NULL), 0);
	ASSERT_FALSE(tendency_available());

	ASSERT_EQUAL(tendency_configure("220, 221,222 ,223", "히구치, 아라타,야마구치 ,요시오카", NULL), 4);
	ASSERT_TRUE(tendency_available());
	ASSERT_EQUAL(tendency_count(), 4);
	ASSERT_EQUAL(tendency_threshold(), 100);
	ASSERT_EQUAL(tendency_var(3), 223);
	ASSERT_TRUE(!strcmp(tendency_label(0), "히구치"));
	ASSERT_TRUE(!strcmp(tendency_label(1), "아라타"));
	ASSERT_TRUE(!strcmp(tendency_label(2), "야마구치"));
	ASSERT_TRUE(!strcmp(tendency_label(3), "요시오카"));

	// Fewer labels than variables: fall back to "#<var>". Threshold override.
	ASSERT_EQUAL(tendency_configure("220,221", "A", "90"), 2);
	ASSERT_TRUE(!strcmp(tendency_label(1), "#221"));
	ASSERT_EQUAL(tendency_threshold(), 90);
	ASSERT_EQUAL(tendency_configure("220,221", "A", "zz"), 2);
	ASSERT_EQUAL(tendency_threshold(), 100);

	tendency_configure("220,221,222,223", "a,b,c,d", "100");
	// Uninitialised (0): shown as "—", cannot be edited.
	sysVar[220] = 0;
	ASSERT_FALSE(tendency_initialised(0));
	ASSERT_FALSE(tendency_set_route(0, true));
	ASSERT_FALSE(tendency_set_route(0, false));
	ASSERT_EQUAL(sysVar[220], 0);
	ASSERT_TRUE(!strcmp(tendency_route_text(0, TENDENCY_LANG_KO), "\xE2\x80\x94"));

	sysVar[221] = 98;
	ASSERT_EQUAL(tendency_get(1), 98);
	ASSERT_TRUE(tendency_is_dominant(100));
	ASSERT_FALSE(tendency_is_dominant(101));
	ASSERT_TRUE(tendency_set_route(1, false));
	ASSERT_EQUAL(sysVar[221], 150);
	ASSERT_FALSE(tendency_is_dominant(tendency_get(1)));
	ASSERT_TRUE(tendency_set_route(1, true));
	ASSERT_EQUAL(sysVar[221], 50);
	ASSERT_TRUE(tendency_is_dominant(tendency_get(1)));
	ASSERT_FALSE(tendency_set_route(9, true));

	// The margin follows the threshold.
	tendency_configure("220,221", "a,b", "90");
	ASSERT_TRUE(tendency_set_route(1, false));
	ASSERT_EQUAL(sysVar[221], 140);
	tendency_configure("220,221,222,223", "a,b,c,d", "100");

	ASSERT_TRUE(!strcmp(tendency_route_text(100, TENDENCY_LANG_KO), "주도 (구입 성공)"));
	ASSERT_TRUE(!strcmp(tendency_route_text(101, TENDENCY_LANG_KO), "역습 (구입 실패)"));
	ASSERT_TRUE(!strcmp(tendency_route_text(101, TENDENCY_LANG_JA), "逆襲（購入失敗）"));
	ASSERT_TRUE(!strncmp(tendency_route_text(99, TENDENCY_LANG_EN), "Dominant", 8));

	char buf[256];
	tendency_status_text(50, TENDENCY_LANG_KO, buf, sizeof(buf));
	ASSERT_TRUE(!strcmp(buf, "주도 (구입 성공) \xC2\xB7 50"));
	tendency_status_text(150, TENDENCY_LANG_KO, buf, sizeof(buf));
	ASSERT_TRUE(!strcmp(buf, "역습 (구입 실패) \xC2\xB7 150"));
	tendency_status_text(0, TENDENCY_LANG_KO, buf, sizeof(buf));
	ASSERT_TRUE(!strcmp(buf, "\xE2\x80\x94"));
	tendency_note_text(TENDENCY_LANG_KO, buf, sizeof(buf));
	ASSERT_TRUE(!strcmp(buf, "주도 = 이치야가 주도해 구입 성공, 역습 = 상대가 반격해 떠남. 최종 밤 이벤트에만 영향."));
	tendency_configure(NULL, NULL, NULL);

	day_test();
}
