#include <string.h>

#include "profile_var.h"
#include "tendency.h"
#include "unittest.h"

// Shift_JIS names, as in System39.ain.
static char *names[] = {
	"zero", "globalAutoFlag", "PARA1",
	"\x93\xaf\x8b\x89\x90\xb6\x8e\xf3\x8d\x55",  // 同級生受攻
	"\x95\x6e\x96\x52\x8f\xad\x94\x4e\x8e\xf3\x8d\x55",  // 貧乏少年受攻
};

void profile_var_test(void) {
	S39AIN ain = { .varnum = 5, .var = names };
	int v, out[4];

	ASSERT_EQUAL(ain_var_find(&ain, "globalAutoFlag"), 1);
	ASSERT_EQUAL(ain_var_find(&ain, "PARA1"), 2);
	ASSERT_EQUAL(ain_var_find(&ain, "\xE5\x90\x8C\xE7\xB4\x9A\xE7\x94\x9F\xE5\x8F\x97\xE6\x94\xBB"), 3);  // UTF-8
	ASSERT_EQUAL(ain_var_find(&ain, "nothing"), -1);
	ASSERT_EQUAL(ain_var_find(&ain, ""), -1);
	ASSERT_EQUAL(ain_var_find(NULL, "zero"), -1);

	ASSERT_TRUE(profile_var_parse(&ain, "82", &v));
	ASSERT_EQUAL(v, 82);
	ASSERT_TRUE(profile_var_parse(&ain, " 0x10 ", &v));
	ASSERT_EQUAL(v, 16);
	ASSERT_TRUE(profile_var_parse(&ain, " globalAutoFlag\t", &v));
	ASSERT_EQUAL(v, 1);
	ASSERT_FALSE(profile_var_parse(&ain, "65536", &v));
	ASSERT_FALSE(profile_var_parse(&ain, "-1", &v));
	ASSERT_FALSE(profile_var_parse(&ain, "unknownName", &v));
	ASSERT_FALSE(profile_var_parse(&ain, "", &v));
	ASSERT_FALSE(profile_var_parse(&ain, "  ", &v));
	ASSERT_FALSE(profile_var_parse(NULL, "unknownName", &v));
	ASSERT_TRUE(profile_var_parse(NULL, "7", &v));
	ASSERT_EQUAL(v, 7);

	ASSERT_EQUAL(profile_var_parse_list(&ain, "220,221,222,223", out, 4), 4);
	ASSERT_EQUAL(out[3], 223);
	ASSERT_EQUAL(profile_var_parse_list(&ain, "\xE5\x90\x8C\xE7\xB4\x9A\xE7\x94\x9F\xE5\x8F\x97\xE6\x94\xBB, 5 ,"
	                                    "\xE8\xB2\xA7\xE4\xB9\x8F\xE5\xB0\x91\xE5\xB9\xB4\xE5\x8F\x97\xE6\x94\xBB",
	                                    out, 4), 3);
	ASSERT_EQUAL(out[0], 3);
	ASSERT_EQUAL(out[1], 5);
	ASSERT_EQUAL(out[2], 4);
	ASSERT_EQUAL(profile_var_parse_list(&ain, "1,nope,3", out, 4), 0);
	ASSERT_EQUAL(profile_var_parse_list(&ain, "1,2,", out, 4), 0);
	ASSERT_EQUAL(profile_var_parse_list(&ain, "1,2,3", out, 2), 0);
	ASSERT_EQUAL(profile_var_parse_list(&ain, "", out, 4), 0);

	// tendency_configure goes through the shared parser with the registered AIN.
	profile_var_set_ain(&ain);
	ASSERT_EQUAL(tendency_configure("\xE5\x90\x8C\xE7\xB4\x9A\xE7\x94\x9F\xE5\x8F\x97\xE6\x94\xBB,PARA1", NULL, NULL), 2);
	ASSERT_EQUAL(tendency_var(0), 3);
	ASSERT_EQUAL(tendency_var(1), 2);
	ASSERT_EQUAL(tendency_configure("220,missing", NULL, NULL), 0);
	ASSERT_EQUAL(tendency_day_configure("PARA1", NULL), 1);
	ASSERT_EQUAL(tendency_day_configure("missing", NULL), 0);
	profile_var_set_ain(NULL);
}
