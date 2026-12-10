/* ASJ - records screen: the hill record of every hill */
#include "screens.h"
#include "lang.h"
#include "text.h"
#include "hill.h"
#include "records.h"

static void enter(void) {
	uiClear();
	uiBackdrop();
	uiTitle(S(STR_REC_TITLE));
	uiPanel(12, 40, 296, (g_ubHillCount + 1) * 14 + 8);
	uiText(20, 42, S(STR_REC_HILL), UIC_DIM);
	uiTextR(200, 42, S(STR_REC_DIST), UIC_DIM);
	uiText(210, 42, S(STR_REC_HOLDER), UIC_DIM);
	for(UBYTE h = 0; h < g_ubHillCount && h < RECORDS_HILLS; ++h) {
		WORD wY = 42 + (h + 1) * 14;
		char sz[40];
		char *p = textAppend(sz, g_pHills[h].szName);
		p = textAppend(p, " K");
		textAppendUInt(p, g_pHills[h].sInfo.fK >> 16);
		uiText(20, wY, sz, UIC_TEXT);
		const tRecordEntry *pR = &g_pRecords[h];
		if(pR->fDistance) {
			p = textAppendFix1(sz, pR->fDistance, 0);
			p = textAppend(p, " ");
			textAppendMax(p, S(STR_UNIT_M), 40);
			uiTextR(200, wY, sz, UIC_ACCENT);
			uiText(210, wY, pR->szName[0] ? pR->szName : "-", UIC_WHITE);
		}
		else {
			uiTextR(200, wY, "-", UIC_DIM);
		}
	}
	uiFooter(S(STR_FOOTER_NAV));
}

static void loop(void) {
	tUiEv e = uiPoll();
	if(e == UI_OK || e == UI_BACK) {
		screenPop();
	}
}

const tScreen g_sScreenRecords = {.cbEnter = enter, .cbLoop = loop};
