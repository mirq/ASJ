/* ASJ - results panel */
#include "results.h"
#include <ace/managers/blit.h>
#include <ace/utils/font.h>
#include "game.h"
#include "render.h"
#include "text.h"
#include "planeblit.h"
#include "lang.h"

#define PANEL_X (GAME_MARGIN + RESULTS_PANEL_X0)  // word aligned (planeFillRows)
#define PANEL_Y 14
#define PANEL_W (RESULTS_PANEL_X1 - RESULTS_PANEL_X0)
#define PANEL_H (RESULTS_PANEL_Y1 - PANEL_Y)
// Only planes P3 and P0 may be written here: P2's memory is also displayed
// as plane 1 (alias), so palette 8..15 ignores P1/P2: 8 = black, 9 = white
// Panel = P3 only (colour 8, dark pine); text adds P1 (colour 10, snow
// white) - the chase view's palette (render.c) has no other free pair
#define COL_TEXT 10
#define COL_DIM 10
#define COL_HI 10
#define COL_BAD 10

static tTextBitMap *s_pTextBm;

void resultsCreate(void) {
	s_pTextBm = fontCreateTextBitMap(PANEL_W, g_pFont->uwHeight + 8);
}

void resultsDestroy(void) {
	if(s_pTextBm) {
		fontDestroyTextBitMap(s_pTextBm);
		s_pTextBm = 0;
	}
}

static void line(tBitMap *pBm, UWORD uwX, UWORD uwRow, char *sz, UBYTE ubColor) {
	textSanitize(sz);
	textClipWidth(sz, PANEL_W - 16);   // s_pTextBm is PANEL_W wide
	if(sz[0]) { // empty string = zero-width blit = memory corruption
		fontDrawStr(g_pFont, pBm, uwX, PANEL_Y + 3 + uwRow * 11, sz, ubColor, FONT_COOKIE, s_pTextBm);
	}
}

void resultsDraw(const tJumper *pJ, const tJumpScore *pScore, UBYTE isFreePlay) {
	char szDist[96], szLand[96], szJudges[48], szStyle[96], szTotal[96], szInfo[96], szClick[96];
	char szA[16], szB[16];
	char *p;

	textAppendFix1(szA, pJ->fDistance, 0);
	langFormat(szDist, sizeof(szDist), STR_RES_DISTANCE, szA, 0, 0, 0);

	textAppendMax(szLand, pJ->eLand == LAND_TELEMARK ? S(STR_RES_TELEMARK) :
		pJ->eLand == LAND_TWO_FOOT ? S(STR_RES_TWOFOOT) : S(STR_RES_FALL), 60);

	p = szJudges;
	for(UBYTE i = 0; i < JUDGE_COUNT; ++i) {
		UBYTE isDropped = (i == pScore->ubDropHi || i == pScore->ubDropLo);
		if(isDropped) {
			*p++ = '(';
		}
		p = textAppendHalf(p, pScore->pJudgeHalf[i]);
		if(isDropped) {
			*p++ = ')';
		}
		*p++ = ' ';
		*p = '\0';
	}

	textAppendHalf(szA, pScore->uwStyleHalf);
	textAppendFix1(szB, pScore->fDistPts, 0);
	langFormat(szStyle, sizeof(szStyle), STR_RES_STYLE, szA, szB, 0, 0);

	textAppendFix1(szA, pScore->fTotal, 0);
	langFormat(szTotal, sizeof(szTotal), STR_RES_TOTAL, szA, 0, 0, 0);

	textAppendFix1(szA, pJ->fTakeoffSpeed, 0);
	textAppendFix1(szB, pJ->fWind, 1);
	langFormat(szInfo, sizeof(szInfo), STR_RES_INFO, szA, szB, 0, 0);
	textAppendMax(szClick, S(isFreePlay ? STR_RES_NEXT : STR_RES_CONTINUE), 40);
	char szComp[96];
	szComp[0] = '\0';
	if(pScore->fWindPts || pScore->fGatePts) {
		textAppendFix1(szA, pScore->fWindPts, 1);
		textAppendFix1(szB, pScore->fGatePts, 1);
		langFormat(szComp, sizeof(szComp), STR_RES_COMP, szA, szB, 0, 0);
	}

	for(UBYTE ubPage = 0; ubPage < RENDER_PAGE_COUNT; ++ubPage) {
		tBitMap *pBm = renderGetPage(ubPage);
		planeFillRows(pBm, 3, PANEL_X / 16, PANEL_W / 16, PANEL_Y, PANEL_H, 1);
		planeFillRows(pBm, 0, PANEL_X / 16, PANEL_W / 16, PANEL_Y, PANEL_H, 0);
		planeFillRows(pBm, 1, PANEL_X / 16, PANEL_W / 16, PANEL_Y, PANEL_H, 0);
		planeFillRows(pBm, 2, PANEL_X / 16, PANEL_W / 16, PANEL_Y, PANEL_H, 0);
		UWORD uwX = PANEL_X + 8;
		line(pBm, uwX, 0, szDist, COL_HI);
		line(pBm, uwX, 1, szLand, pJ->eLand == LAND_FALL ? COL_BAD : COL_TEXT);
		line(pBm, uwX, 2, szJudges, COL_DIM);
		line(pBm, uwX, 3, szStyle, COL_TEXT);
		line(pBm, uwX, 4, szTotal, COL_HI);
		line(pBm, uwX, 5, szInfo, COL_DIM);
		line(pBm, uwX, 6, szComp, COL_DIM);
		line(pBm, uwX, 7, szClick, COL_TEXT);
	}
}
