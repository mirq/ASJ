/* ASJ - HUD viewport. Single buffered: text is redrawn only on change. */
#include "hud.h"
#include <ace/managers/blit.h>
#include <ace/managers/viewport/simplebuffer.h>
#include <ace/utils/font.h>
#include "game.h"
#include "text.h"

#define HUD_TEXT_LEN 96 // copied with a bound: longer texts are cut (lang widths keep them on screen)

typedef struct tHudField {
	UWORD uwX, uwY, uwW;
	UBYTE ubColor;
	char szText[HUD_TEXT_LEN];
} tHudField;

static tVPort *s_pVPort;
static tSimpleBufferManager *s_pBfr;
static tTextBitMap *s_pTextBm;
static fix16_t s_fWindShown;
static tHudMeter s_sMeterShown;
static tHudField s_pFields[HUD_FIELD_COUNT] = {
	[HUD_FIELD_LEFT]  = {.uwX = 4,   .uwY = 0,  .uwW = 80,  .ubColor = HCOL_TEXT},
	[HUD_FIELD_MID]   = {.uwX = 88,  .uwY = 0,  .uwW = 168, .ubColor = HCOL_ACCENT},
	[HUD_FIELD_RIGHT] = {.uwX = 260, .uwY = 0,  .uwW = 60,  .ubColor = HCOL_TEXT},
	[HUD_FIELD_DEBUG] = {.uwX = 4,   .uwY = 14, .uwW = 268, .ubColor = HCOL_DIM},
};

void hudCreate(tView *pView) {
	s_pVPort = vPortCreate(0,
		TAG_VPORT_VIEW, pView,
		TAG_VPORT_BPP, HUD_BPP,
		TAG_VPORT_HEIGHT, HUD_HEIGHT,
		TAG_DONE
	);
	s_pBfr = simpleBufferCreate(0,
		TAG_SIMPLEBUFFER_VPORT, s_pVPort,
		TAG_SIMPLEBUFFER_COPLIST_OFFSET, COP_HUD_SB,
		TAG_SIMPLEBUFFER_BITMAP_FLAGS, BMF_CLEAR | BMF_INTERLEAVED,
		TAG_SIMPLEBUFFER_IS_DBLBUF, 0,
		TAG_DONE
	);
	s_pTextBm = fontCreateTextBitMap(320, g_pFont->uwHeight + 8);
	for(UBYTE i = 0; i < HUD_FIELD_COUNT; ++i) {
		s_pFields[i].szText[0] = '\0';
	}
	s_fWindShown = F16(99);
	s_sMeterShown.ubIsOn = 0;
}

tVPort *hudGetVPort(void) {
	return s_pVPort;
}


#define WIND_X0 248   // arrow area: x 248..318 (text field starts at 260)
#define WIND_CX 300
#define WIND_Y 22

void hudSetWind(fix16_t fWind) {
	if(fWind == s_fWindShown) {
		return;
	}
	s_fWindShown = fWind;
	tBitMap *pBm = s_pBfr->pBack;
	blitRect(pBm, 276, 15, 44, 15, HCOL_BG);
	// length: 4 px per 0.5 m/s, at least a small arrow
	WORD wLen = (WORD)(((fWind < 0 ? -fWind : fWind) * 8) >> 16) + 4;
	if(wLen > 20) {
		wLen = 20;
	}
	// headwind points left (against the jumper), tailwind right
	WORD wDir = fWind >= 0 ? -1 : 1;
	UBYTE ubColor = fWind >= 0 ? HCOL_TEXT : HCOL_ACCENT;
	WORD wTipX = WIND_CX + wDir * wLen;
	WORD wTailX = WIND_CX - wDir * wLen;
	blitLine(pBm, wTailX, WIND_Y, wTipX, WIND_Y, ubColor, 0xFFFF, 0);
	blitLine(pBm, wTailX, WIND_Y + 1, wTipX, WIND_Y + 1, ubColor, 0xFFFF, 0);
	blitLine(pBm, wTipX, WIND_Y, wTipX - wDir * 5, WIND_Y - 5, ubColor, 0xFFFF, 0);
	blitLine(pBm, wTipX, WIND_Y + 1, wTipX - wDir * 5, WIND_Y + 6, ubColor, 0xFFFF, 0);
}

void hudDestroy(void) {
	if(s_pTextBm) {
		fontDestroyTextBitMap(s_pTextBm);
		s_pTextBm = 0;
	}
}

#define METER_X 92
#define METER_Y 3
#define METER_H 7

static WORD meterClamp(WORD w) {
	return w < 0 ? 0 : (w > HUD_METER_W - 1 ? HUD_METER_W - 1 : w);
}

static void meterBox(WORD wLo, WORD wHi, UWORD uwY, UWORD uwH, UBYTE ubColor) {
	if(wLo > wHi) {
		return;
	}
	wLo = meterClamp(wLo);
	wHi = meterClamp(wHi);
	blitRect(s_pBfr->pBack, METER_X + wLo, uwY, wHi - wLo + 1, uwH, ubColor);
}

void hudSetMeter(const tHudMeter *pM) {
	tHudMeter *pS = &s_sMeterShown;
	if(!pM->ubIsOn && !pS->ubIsOn) {
		return;
	}
	if(pM->ubIsOn && pS->ubIsOn && pM->wNeedle == pS->wNeedle &&
		pM->wZoneLo == pS->wZoneLo && pM->wZoneHi == pS->wZoneHi &&
		pM->wBestLo == pS->wBestLo && pM->wBestHi == pS->wBestHi
	) {
		return;
	}
	tHudField *pMid = &s_pFields[HUD_FIELD_MID];
	// the meter area covers the MID text field
	// the 9-row font (caps in rows 3..7) and the meter (rows 3..9) overlap
	blitRect(s_pBfr->pBack, pMid->uwX, pMid->uwY, pMid->uwW, METER_Y + METER_H + 1 - pMid->uwY, HCOL_BG);
	pMid->szText[0] = '\0'; // MID text redraws once the meter is off
	*pS = *pM;
	if(!pM->ubIsOn) {
		return;
	}
	meterBox(0, HUD_METER_W - 1, METER_Y + 3, 1, HCOL_DIM);       // base line
	meterBox(0, 0, METER_Y, METER_H, HCOL_DIM);                    // end ticks
	meterBox(HUD_METER_W - 1, HUD_METER_W - 1, METER_Y, METER_H, HCOL_DIM);
	meterBox(pM->wZoneLo, pM->wZoneHi, METER_Y + 1, METER_H - 2, HCOL_DIM);
	meterBox(pM->wBestLo, pM->wBestHi, METER_Y + 1, METER_H - 2, HCOL_ACCENT);
	meterBox(pM->wNeedle - 1, pM->wNeedle + 1, METER_Y, METER_H, HCOL_TEXT);
}

void hudSetText(UBYTE ubField, const char *szText) {
	tHudField *pField = &s_pFields[ubField];
	if(ubField == HUD_FIELD_MID && s_sMeterShown.ubIsOn) {
		return; // the meter owns that area
	}
	// No libc on the Bartman toolchain: compare + copy by hand
	UBYTE i = 0;
	while(i < HUD_TEXT_LEN - 1 && szText[i] && pField->szText[i] == szText[i]) {
		++i;
	}
	if(pField->szText[i] == szText[i] || i == HUD_TEXT_LEN - 1) {
		return;
	}
	for(i = 0; i < HUD_TEXT_LEN - 1 && szText[i]; ++i) {
		pField->szText[i] = szText[i];
	}
	pField->szText[i] = '\0';
	textSanitize(pField->szText);
	// the text bitmap is 320 px wide: never let a string grow past its field
	textClipWidth(pField->szText, pField->uwW);
	blitRect(s_pBfr->pBack, pField->uwX, pField->uwY, pField->uwW, g_pFont->uwHeight, HCOL_BG);
	if(pField->szText[0]) { // empty string = zero-width blit = memory corruption
		fontDrawStr(
			g_pFont, s_pBfr->pBack, pField->uwX, pField->uwY, pField->szText,
			pField->ubColor, FONT_COOKIE, s_pTextBm
		);
	}
}

