/* ASJ - menu view and widgets */
#include "ui.h"
#include <ace/managers/blit.h>
#include <ace/managers/copper.h>
#include <ace/managers/key.h>
#include <ace/managers/joy.h>
#include <ace/managers/mouse.h>
#include <ace/managers/system.h>
#include <ace/managers/viewport/simplebuffer.h>
#include <ace/utils/custom.h>
#include <ace/utils/font.h>
#include "game.h"
#include "text.h"
#include "planeblit.h"
#include "sfx.h"

#define GRADIENT_BANDS 32  // 8 lines each

static tView *s_pView;
static tVPort *s_pVPort;
static tSimpleBufferManager *s_pBfr;
static tTextBitMap *s_pTextBm;
static tBitMap *s_pMountains;

static const UWORD s_pPalette[16] = {
	0x112, 0xCDE, 0xF92, 0x678, 0x223, 0x346, 0x457, 0xFFF,
	0xFC2, 0xBBC, 0xC74, 0xD22, 0x3A3, 0x24A, 0x000, 0xFD0,
};

void uiCreate(void) {
	s_pView = viewCreate(0, TAG_VIEW_GLOBAL_PALETTE, 1, TAG_DONE);
	s_pVPort = vPortCreate(0,
		TAG_VPORT_VIEW, s_pView,
		TAG_VPORT_BPP, 4,
		TAG_DONE
	);
	s_pBfr = simpleBufferCreate(0,
		TAG_SIMPLEBUFFER_VPORT, s_pVPort,
		TAG_SIMPLEBUFFER_BITMAP_FLAGS, BMF_CLEAR | BMF_INTERLEAVED,
		TAG_SIMPLEBUFFER_IS_DBLBUF, 0,
		TAG_DONE
	);
	for(UBYTE i = 0; i < 16; ++i) {
		s_pVPort->pPalette[i] = s_pPalette[i];
	}
	// colour 0: night-sky gradient, navy at the top to near black
	tCopList *pCopList = s_pView->pCopList;
	for(UBYTE b = 0; b < GRADIENT_BANDS; ++b) {
		tCopBlock *pBlock = copBlockCreate(pCopList, 1, 0, s_pView->ubPosY + b * 8);
		// 0x235 at the top -> 0x001 at the bottom, every component falling
		// monotonically (a hue step read as a band)
		UBYTE ubR = (UBYTE)((2 * (GRADIENT_BANDS - 1 - b) + GRADIENT_BANDS / 2) / GRADIENT_BANDS);
		UBYTE ubG = (UBYTE)((3 * (GRADIENT_BANDS - 1 - b) + GRADIENT_BANDS / 2) / GRADIENT_BANDS);
		UBYTE ubB = 1 + (UBYTE)((4 * (GRADIENT_BANDS - 1 - b) + GRADIENT_BANDS / 2) / GRADIENT_BANDS);
		copMove(pCopList, pBlock, &g_pCustom->color[0], (ubR << 8) | (ubG << 4) | ubB);
	}
	s_pTextBm = fontCreateTextBitMap(UI_W, UI_BIG_H * 2);
	s_pMountains = bitmapCreateFromPath("data/landscape.bm", 0);
}

void uiDestroy(void) {
	if(s_pMountains) {
		bitmapDestroy(s_pMountains);
		s_pMountains = 0;
	}
	fontDestroyTextBitMap(s_pTextBm);
	viewDestroy(s_pView);
}

void uiLoad(void) {
	systemSetDmaBit(DMAB_SPRITE, 0); // the jump's sprites have no pointers here
	// with the DMA off a sprite keeps showing its last data word on every
	// line (a vertical stripe): clear the data and park the sprites
	for(UBYTE i = 0; i < 8; ++i) {
		g_pCustom->spr[i].ctl = 0;
		g_pCustom->spr[i].dataa = 0;
		g_pCustom->spr[i].datab = 0;
	}
	viewLoad(s_pView);
	uiInputReset();
}

tVPort *uiVPort(void) {
	return s_pVPort;
}

tView *uiView(void) {
	return s_pView;
}

tBitMap *uiBm(void) {
	return s_pBfr->pBack;
}

void uiFrameEnd(void) {
	viewProcessManagers(s_pView);
	copProcessBlocks();
	vPortWaitForEnd(s_pVPort);
}

//------------------------------------------------------------------ drawing

void uiRect(WORD x, WORD y, WORD w, WORD h, UBYTE ubCol) {
	if(x < 0) { w += x; x = 0; }
	if(y < 0) { h += y; y = 0; }
	if(x + w > UI_W) w = UI_W - x;
	if(y + h > UI_H) h = UI_H - y;
	if(w <= 0 || h <= 0) {
		return; // zero-width blit = memory corruption
	}
	blitRect(s_pBfr->pBack, x, y, w, h, ubCol);
}

void uiClear(void) {
	blitRect(s_pBfr->pBack, 0, 0, UI_W, UI_H, UIC_BG);
}

void uiBackdrop(void) {
	if(!s_pMountains) {
		return;
	}
	// panorama silhouette (data/landscape.bm, 1bpp) in plane 2 = colour 4
	UWORD uwRows = s_pMountains->Rows;
	if(uwRows > 96) {
		uwRows = 96;
	}
	planeCopyRowsShifted(s_pMountains, 160, 0, s_pBfr->pBack, 2, 0, UI_W / 16, UI_H - uwRows, uwRows);
}

void uiPanel(WORD x, WORD y, WORD w, WORD h) {
	uiRect(x, y, w, h, UIC_BORDER);
	uiRect(x + 1, y + 1, w - 2, h - 2, UIC_PANEL);
}

static const tFont *fontOf(UBYTE isBig) {
	return isBig ? g_pFontBig : g_pFont;
}

UWORD uiTextWidth(const char *sz, UBYTE isBig) {
	const tFont *pFont = fontOf(isBig);
	UWORD uwW = 0, uwMax = 0;
	for(const char *p = sz; *p; ++p) {
		UBYTE c = (UBYTE)*p;
		if(c == '\n') {
			uwW = 0;
			continue;
		}
		if(c + 1 < pFont->ubChars) {
			UBYTE ubW = fontGlyphWidth(pFont, (char)c);
			uwW += ubW ? ubW + 1 : (fontGlyphWidth(pFont, ' ') + 1);
		}
		if(uwW > uwMax) {
			uwMax = uwW;
		}
	}
	return uwMax ? uwMax - 1 : 0;
}

static UWORD drawText(WORD x, WORD y, const char *sz, UBYTE ubCol, UBYTE isBig) {
	char szBuf[160];
	UBYTE i = 0;
	while(sz[i] && i < sizeof(szBuf) - 1) {
		szBuf[i] = sz[i];
		++i;
	}
	szBuf[i] = '\0';
	textSanitize(szBuf);
	const tFont *pFont = fontOf(isBig);
	UWORD uwLineH = pFont->uwHeight + (isBig ? 0 : 1);
	// line by line: fontDrawStr's text bitmap holds one line of width UI_W
	char *pLine = szBuf;
	UWORD uwMaxW = 0;
	while(1) {
		char *pEnd = pLine;
		while(*pEnd && *pEnd != '\n') {
			++pEnd;
		}
		char cSave = *pEnd;
		*pEnd = '\0';
		UWORD uwW = uiTextWidth(pLine, isBig);
		// skip empty / blank lines and anything off the screen
		UBYTE isBlank = 1;
		for(char *p = pLine; *p; ++p) {
			if(*p != ' ') {
				isBlank = 0;
			}
		}
		if(!isBlank && x >= 0 && y >= 0 && x + uwW <= UI_W && y + pFont->uwHeight <= UI_H) {
			fontDrawStr(pFont, s_pBfr->pBack, x, y, pLine, ubCol, FONT_COOKIE, s_pTextBm);
		}
		if(uwW > uwMaxW) {
			uwMaxW = uwW;
		}
		if(!cSave) {
			break;
		}
		pLine = pEnd + 1;
		y += uwLineH;
	}
	return uwMaxW;
}

UWORD uiText(WORD x, WORD y, const char *sz, UBYTE ubCol) {
	return drawText(x, y, sz, ubCol, 0);
}

UWORD uiTextBig(WORD x, WORD y, const char *sz, UBYTE ubCol) {
	return drawText(x, y, sz, ubCol, 1);
}

void uiTextC(WORD cx, WORD y, const char *sz, UBYTE ubCol, UBYTE isBig) {
	drawText(cx - uiTextWidth(sz, isBig) / 2, y, sz, ubCol, isBig);
}

void uiTextR(WORD rx, WORD y, const char *sz, UBYTE ubCol) {
	drawText(rx - uiTextWidth(sz, 0), y, sz, ubCol, 0);
}

UBYTE uiTextWrap(WORD x, WORD y, WORD w, const char *sz, UBYTE ubCol) {
	// greedy word wrap; explicit '\n' breaks too
	char szLine[96];
	UBYTE ubRows = 0;
	const char *p = sz;
	while(*p) {
		UBYTE ubLen = 0, ubLastSpace = 0;
		const char *pLineStart = p;
		const char *pBreak = 0;
		while(*p && *p != '\n' && ubLen < sizeof(szLine) - 1) {
			szLine[ubLen++] = *p;
			szLine[ubLen] = '\0';
			if(*p == ' ') {
				ubLastSpace = ubLen;
				pBreak = p;
			}
			if(uiTextWidth(szLine, 0) > (UWORD)w && pBreak) {
				szLine[ubLastSpace - 1] = '\0';
				p = pBreak;
				break;
			}
			++p;
		}
		if(p == pLineStart) {
			++p; // never stall
		}
		if(*p == ' ' || *p == '\n') {
			++p;
		}
		uiText(x, y + ubRows * (UI_FONT_H + 1), szLine, ubCol);
		++ubRows;
	}
	return ubRows;
}

void uiTitle(const char *sz) {
	uiTextC(UI_W / 2, 6, sz, UIC_WHITE, 1);
	uiRect(24, 30, UI_W - 48, 1, UIC_ACCENT);
}

void uiFooter(const char *sz) {
	uiRect(0, UI_H - 13, UI_W, 13, UIC_BG);
	uiTextC(UI_W / 2, UI_H - 12, sz, UIC_DIM, 0);
}

//-------------------------------------------------------------------- flags

typedef enum tFlagKind {
	FLAG_H2, FLAG_H3, FLAG_V3, FLAG_NORDIC, FLAG_DOT, FLAG_CROSS, FLAG_CANTON
} tFlagKind;

typedef struct tFlag {
	char szCode[4];
	UBYTE ubKind;
	UBYTE pCol[3];
} tFlag;

#define W UIC_WHITE
#define R UIC_RED
#define B UIC_BLUE
#define K UIC_BLACK
#define G UIC_GREEN
#define Y UIC_YELLOW
#define O UIC_GOLD
static const tFlag s_pFlags[] = {
	{"POL", FLAG_H2, {W, R, 0}},
	{"GER", FLAG_H3, {K, R, O}},
	{"AUT", FLAG_H3, {R, W, R}},
	{"NOR", FLAG_NORDIC, {R, W, B}},
	{"FIN", FLAG_NORDIC, {W, B, B}},
	{"SWE", FLAG_NORDIC, {B, Y, Y}},
	{"SLO", FLAG_H3, {W, B, R}},
	{"JPN", FLAG_DOT, {W, R, 0}},
	{"KOR", FLAG_DOT, {W, R, 0}},
	{"SUI", FLAG_CROSS, {R, W, 0}},
	{"CZE", FLAG_CANTON, {W, R, B}},
	{"ITA", FLAG_V3, {G, W, R}},
	{"FRA", FLAG_V3, {B, W, R}},
	{"ROU", FLAG_V3, {B, Y, R}},
	{"USA", FLAG_CANTON, {W, R, B}},
	{"CAN", FLAG_V3, {R, W, R}},
	{"KAZ", FLAG_DOT, {B, Y, 0}},
	{"BUL", FLAG_H3, {W, G, R}},
	{"EST", FLAG_H3, {B, K, W}},
	{"UKR", FLAG_H2, {B, Y, 0}},
	{"SVK", FLAG_H3, {W, B, R}},
	{"RUS", FLAG_H3, {W, B, R}},
	{"NED", FLAG_H3, {R, W, B}},
	{"TUR", FLAG_DOT, {R, W, 0}},
	{"CHN", FLAG_CANTON, {R, R, Y}},
	{"GBR", FLAG_CROSS, {B, R, 0}},
	{"LAT", FLAG_H3, {R, W, R}},
	{"LTU", FLAG_H3, {Y, G, R}},
	{"GEO", FLAG_CROSS, {W, R, 0}},
	{"ISL", FLAG_NORDIC, {B, W, R}},
	{"DEN", FLAG_NORDIC, {R, W, W}},
	{"BLR", FLAG_H2, {R, G, 0}},
	{"HUN", FLAG_H3, {R, W, G}},
	{"ESP", FLAG_H3, {R, Y, R}},
	{"BEL", FLAG_V3, {K, Y, R}},
};
#undef W
#undef R
#undef B
#undef K
#undef G
#undef Y
#undef O

void uiFlag(WORD x, WORD y, const char *szNation) {
	const tFlag *pF = 0;
	for(UBYTE i = 0; i < sizeof(s_pFlags) / sizeof(s_pFlags[0]); ++i) {
		if(
			s_pFlags[i].szCode[0] == szNation[0] && s_pFlags[i].szCode[1] == szNation[1] &&
			s_pFlags[i].szCode[2] == szNation[2]
		) {
			pF = &s_pFlags[i];
			break;
		}
	}
	if(!pF) {
		uiRect(x, y, 12, 8, UIC_DIM);
		return;
	}
	const UBYTE *c = pF->pCol;
	switch(pF->ubKind) {
		case FLAG_H2:
			uiRect(x, y, 12, 4, c[0]);
			uiRect(x, y + 4, 12, 4, c[1]);
			break;
		case FLAG_H3:
			uiRect(x, y, 12, 3, c[0]);
			uiRect(x, y + 3, 12, 2, c[1]);
			uiRect(x, y + 5, 12, 3, c[2]);
			break;
		case FLAG_V3:
			uiRect(x, y, 4, 8, c[0]);
			uiRect(x + 4, y, 4, 8, c[1]);
			uiRect(x + 8, y, 4, 8, c[2]);
			break;
		case FLAG_NORDIC:
			uiRect(x, y, 12, 8, c[0]);
			uiRect(x + 3, y, 3, 8, c[1]);
			uiRect(x, y + 3, 12, 2, c[1]);
			uiRect(x + 4, y, 1, 8, c[2]);
			uiRect(x, y + 3, 12, 1, c[2]);
			break;
		case FLAG_DOT:
			uiRect(x, y, 12, 8, c[0]);
			uiRect(x + 5, y + 2, 3, 4, c[1]);
			uiRect(x + 4, y + 3, 5, 2, c[1]);
			break;
		case FLAG_CROSS:
			uiRect(x, y, 12, 8, c[0]);
			uiRect(x + 5, y + 1, 2, 6, c[1]);
			uiRect(x + 3, y + 3, 6, 2, c[1]);
			break;
		case FLAG_CANTON:
			uiRect(x, y, 12, 4, c[0]);
			uiRect(x, y + 4, 12, 4, c[1]);
			uiRect(x, y, 5, 4, c[2]);
			break;
	}
}

//-------------------------------------------------------------------- input

#define REPEAT_DELAY 16
#define REPEAT_RATE 4
#define MOUSE_STEP 14     // mouse counts per list step
#define MOUSE_CX 160
#define MOUSE_CY 128

static tUiEv s_eHeld;
static UBYTE s_ubHeldFrames;
static WORD s_wMouseX, s_wMouseY;

void uiInputReset(void) {
	s_eHeld = UI_NONE;
	s_ubHeldFrames = 0;
	s_wMouseX = 0;
	s_wMouseY = 0;
	mouseSetBounds(MOUSE_PORT_1, 0, 0, 319, 255);
	mouseSetPosition(MOUSE_PORT_1, MOUSE_CX, MOUSE_CY);
	// swallow presses that brought us here
	mouseUse(MOUSE_PORT_1, MOUSE_LMB);
	mouseUse(MOUSE_PORT_1, MOUSE_RMB);
	keyUse(KEY_RETURN);
	keyUse(KEY_SPACE);
	keyUse(KEY_ESCAPE);
	joyUse(JOY1_FIRE);
}

static tUiEv heldDirection(void) {
	if(keyCheck(KEY_UP) || joyCheck(JOY1_UP)) return UI_UP;
	if(keyCheck(KEY_DOWN) || joyCheck(JOY1_DOWN)) return UI_DOWN;
	if(keyCheck(KEY_LEFT) || joyCheck(JOY1_LEFT)) return UI_LEFT;
	if(keyCheck(KEY_RIGHT) || joyCheck(JOY1_RIGHT)) return UI_RIGHT;
	return UI_NONE;
}

tUiEv uiPoll(void) {
	if(
		keyUse(KEY_RETURN) || keyUse(KEY_SPACE) || keyUse(KEY_NUMENTER) ||
		joyUse(JOY1_FIRE) || mouseUse(MOUSE_PORT_1, MOUSE_LMB)
	) {
		return UI_OK;
	}
	if(keyUse(KEY_ESCAPE) || keyUse(KEY_BACKSPACE) || mouseUse(MOUSE_PORT_1, MOUSE_RMB)) {
		return UI_BACK;
	}
	tUiEv eDir = heldDirection();
	if(eDir != UI_NONE) {
		if(eDir != s_eHeld) {
			s_eHeld = eDir;
			s_ubHeldFrames = 0;
			return eDir;
		}
		if(++s_ubHeldFrames >= REPEAT_DELAY) {
			s_ubHeldFrames = REPEAT_DELAY - REPEAT_RATE;
			return eDir;
		}
		return UI_NONE;
	}
	s_eHeld = UI_NONE;
	// mouse: relative motion in steps
	s_wMouseX += (WORD)mouseGetX(MOUSE_PORT_1) - MOUSE_CX;
	s_wMouseY += (WORD)mouseGetY(MOUSE_PORT_1) - MOUSE_CY;
	mouseSetPosition(MOUSE_PORT_1, MOUSE_CX, MOUSE_CY);
	if(s_wMouseY <= -MOUSE_STEP) { s_wMouseY += MOUSE_STEP; s_wMouseX = 0; return UI_UP; }
	if(s_wMouseY >= MOUSE_STEP) { s_wMouseY -= MOUSE_STEP; s_wMouseX = 0; return UI_DOWN; }
	if(s_wMouseX <= -2 * MOUSE_STEP) { s_wMouseX = 0; s_wMouseY = 0; return UI_LEFT; }
	if(s_wMouseX >= 2 * MOUSE_STEP) { s_wMouseX = 0; s_wMouseY = 0; return UI_RIGHT; }
	return UI_NONE;
}

//--------------------------------------------------------------------- list

void uiListInit(tUiList *pL, WORD wX, WORD wY, WORD wW, UBYTE ubVisible) {
	pL->ubCount = 0;
	pL->ubSel = 0;
	pL->ubTop = 0;
	pL->ubVisible = ubVisible;
	pL->wX = wX;
	pL->wY = wY;
	pL->wW = wW;
}

UBYTE uiListAdd(tUiList *pL, const char *szText, const char *szValue, UBYTE ubFlags, UBYTE ubTag) {
	if(pL->ubCount >= UI_LIST_MAX) {
		return pL->ubCount - 1;
	}
	UBYTE i = pL->ubCount++;
	pL->pText[i] = szText;
	pL->pValue[i] = szValue;
	pL->pFlags[i] = ubFlags;
	pL->pTag[i] = ubTag;
	if(pL->ubSel == i && (ubFlags & UI_ITEM_DISABLED) && i + 1 < UI_LIST_MAX) {
		pL->ubSel = i + 1; // the first enabled row starts selected
	}
	return i;
}

void uiListDrawRow(const tUiList *pL, UBYTE ubIdx) {
	if(ubIdx < pL->ubTop || ubIdx >= pL->ubTop + pL->ubVisible) {
		return;
	}
	WORD wY = pL->wY + (ubIdx - pL->ubTop) * UI_ROW_H;
	UBYTE isSel = ubIdx == pL->ubSel;
	uiRect(pL->wX, wY, pL->wW, UI_ROW_H, isSel ? UIC_SEL : UIC_PANEL);
	if(ubIdx >= pL->ubCount) {
		return;
	}
	if(isSel) {
		uiRect(pL->wX, wY, 2, UI_ROW_H, UIC_ACCENT);
	}
	UBYTE ubFlags = pL->pFlags[ubIdx];
	UBYTE ubCol = (ubFlags & UI_ITEM_DISABLED) ? UIC_DIM :
		((ubFlags & UI_ITEM_ACCENT) ? UIC_ACCENT : (isSel ? UIC_WHITE : UIC_TEXT));
	uiText(pL->wX + 6, wY - 1, pL->pText[ubIdx], ubCol);
	if(pL->pValue[ubIdx] && pL->pValue[ubIdx][0]) {
		uiTextR(pL->wX + pL->wW - 6, wY - 1, pL->pValue[ubIdx], isSel ? UIC_ACCENT : UIC_TEXT);
	}
}

void uiListDraw(const tUiList *pL) {
	for(UBYTE i = pL->ubTop; i < pL->ubTop + pL->ubVisible; ++i) {
		uiListDrawRow(pL, i);
	}
	// scroll marks
	WORD wRight = pL->wX + pL->wW + 2;
	uiRect(wRight, pL->wY, 3, pL->ubVisible * UI_ROW_H, UIC_BG);
	if(pL->ubCount > pL->ubVisible) {
		WORD wH = pL->ubVisible * UI_ROW_H;
		WORD wBar = (wH * pL->ubVisible) / pL->ubCount;
		WORD wPos = (wH * pL->ubTop) / pL->ubCount;
		uiRect(wRight, pL->wY, 3, wH, UIC_PANEL);
		uiRect(wRight, pL->wY + wPos, 3, wBar > 2 ? wBar : 2, UIC_DIM);
	}
}

tUiEv uiListInput(tUiList *pL, tUiEv eEv) {
	if(!pL->ubCount) {
		return eEv == UI_OK ? UI_NONE : eEv;
	}
	if(eEv == UI_UP || eEv == UI_DOWN) {
		UBYTE ubOld = pL->ubSel;
		UBYTE ubNew = ubOld;
		for(UBYTE n = 0; n < pL->ubCount; ++n) {
			ubNew = eEv == UI_UP ?
				(ubNew ? ubNew - 1 : pL->ubCount - 1) :
				(ubNew + 1 < pL->ubCount ? ubNew + 1 : 0);
			if(!(pL->pFlags[ubNew] & UI_ITEM_DISABLED)) {
				break;
			}
		}
		if(ubNew != ubOld) {
			pL->ubSel = ubNew;
			sfxPlay(SFX_TICK);
			if(ubNew < pL->ubTop) {
				pL->ubTop = ubNew;
				uiListDraw(pL);
			}
			else if(ubNew >= pL->ubTop + pL->ubVisible) {
				pL->ubTop = ubNew - pL->ubVisible + 1;
				uiListDraw(pL);
			}
			else {
				uiListDrawRow(pL, ubOld);
				uiListDrawRow(pL, ubNew);
			}
		}
		return UI_NONE;
	}
	if(eEv == UI_OK) {
		if(pL->pFlags[pL->ubSel] & UI_ITEM_DISABLED) {
			return UI_NONE;
		}
		sfxPlay(SFX_CONFIRM);
	}
	return eEv;
}
