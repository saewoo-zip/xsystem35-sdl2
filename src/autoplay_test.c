#include "autoplay.h"
#include "savedata.h"
#include "variable.h"
#include "unittest.h"

// Stub for the save slot: one 16-bit value per slot, or "missing" (-1).
static int slot_value[SAVE_MAXNUMBER];
static int last_cnt, last_page, last_index;

int save_loadPartial(int no, struct VarRef *vref, int cnt) {
	if (slot_value[no] < 0)
		return SAVE_LOADERR;
	*v_resolveRef(vref) = slot_value[no];
	return SAVE_LOADOK;
}

int save_savePartial(int no, struct VarRef *vref, int cnt) {
	last_cnt = cnt;
	last_page = vref->page;
	last_index = vref->index;
	if (slot_value[no] < 0)
		return SAVE_SAVEERR;
	slot_value[no] = (uint16_t)*v_resolveRef(vref);
	return SAVE_SAVEOK1;
}

void autoplay_test(void) {
	v_init();
	for (int i = 0; i < SAVE_MAXNUMBER; i++)
		slot_value[i] = -1;

	autoplay_configure(-1, 0, 1, 2);
	ASSERT_FALSE(autoplay_available());
	ASSERT_FALSE(autoplay_toggle());

	autoplay_configure(82, 11, 1, 2);
	ASSERT_TRUE(autoplay_available());
	ASSERT_FALSE(autoplay_get());      // missing slot = off
	ASSERT_FALSE(autoplay_toggle());   // write fails: unchanged

	slot_value[10] = 0;
	ASSERT_FALSE(autoplay_get());      // 0 = never set = off
	sysVar[82] = 77;
	ASSERT_TRUE(autoplay_toggle());
	ASSERT_EQUAL(slot_value[10], 1);
	ASSERT_EQUAL(last_cnt, 1);
	ASSERT_EQUAL(last_page, 0);
	ASSERT_EQUAL(last_index, 82);
	ASSERT_TRUE(autoplay_get());
	ASSERT_EQUAL(sysVar[82], 1);       // get() leaves the variable alone
	ASSERT_FALSE(autoplay_toggle());
	ASSERT_EQUAL(slot_value[10], 2);
	ASSERT_FALSE(autoplay_get());
}
