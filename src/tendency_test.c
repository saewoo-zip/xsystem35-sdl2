#include "tendency.h"
#include "variable.h"
#include "unittest.h"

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
	ASSERT_FALSE(tendency_set(0, 100));
	ASSERT_FALSE(tendency_adjust(0, 1));
	ASSERT_EQUAL(sysVar[220], 0);
	ASSERT_TRUE(!strcmp(tendency_route_text(0, TENDENCY_LANG_KO), "\xE2\x80\x94"));

	sysVar[221] = 98;
	ASSERT_EQUAL(tendency_get(1), 98);
	ASSERT_TRUE(tendency_adjust(1, 1));
	ASSERT_EQUAL(sysVar[221], 99);
	ASSERT_TRUE(tendency_set(1, 100));
	ASSERT_TRUE(tendency_is_dominant(100));
	ASSERT_TRUE(tendency_adjust(1, 1));
	ASSERT_EQUAL(sysVar[221], 101);
	ASSERT_FALSE(tendency_is_dominant(101));
	ASSERT_TRUE(tendency_set(1, 1000));
	ASSERT_EQUAL(sysVar[221], TENDENCY_MAX_VALUE);
	ASSERT_TRUE(tendency_set(1, -5));
	ASSERT_EQUAL(sysVar[221], TENDENCY_MIN_VALUE);
	ASSERT_FALSE(tendency_set(9, 100));

	ASSERT_TRUE(!strcmp(tendency_route_text(100, TENDENCY_LANG_KO), "주도 (구입 성공)"));
	ASSERT_TRUE(!strcmp(tendency_route_text(101, TENDENCY_LANG_KO), "역습 (구입 실패)"));
	ASSERT_TRUE(!strcmp(tendency_route_text(101, TENDENCY_LANG_JA), "逆襲（購入失敗）"));
	ASSERT_TRUE(!strncmp(tendency_route_text(99, TENDENCY_LANG_EN), "Dominant", 8));

	char buf[128];
	tendency_note_text(TENDENCY_LANG_KO, buf, sizeof(buf));
	ASSERT_TRUE(!strcmp(buf, "100 이하 = 주도, 100 초과 = 역습. 장면 선택지마다 ±1."));
	tendency_configure(NULL, NULL, NULL);
}
