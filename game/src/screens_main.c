/* ASJ - language picker, main menu, options, training setup */
#include "menu.h"
#include <ace/managers/game.h>
#include "game.h"
#include "lang.h"
#include "cfg.h"
#include "sfx.h"
#include "text.h"
#include "hill.h"
#include "jump.h"
#include "jumper.h"
#include "screens.h"
#include <ace/managers/memory.h>

static tUiList s_sList;

//----------------------------------------------------------------- language

static void langEnter(void) {
	uiClear();
	uiBackdrop();
	// the same in every language: the player may not read the current one
	uiTextC(UI_W / 2, 40, "J\xCAZYK / LANGUAGE / SPRACHE", UIC_WHITE, 1);
	uiRect(24, 64, UI_W - 48, 1, UIC_ACCENT);
	uiListInit(&s_sList, 100, 90, 120, LANG_COUNT);
	uiListAdd(&s_sList, langName(LANG_PL), 0, 0, LANG_PL);
	uiListAdd(&s_sList, langName(LANG_EN), 0, 0, LANG_EN);
	uiListAdd(&s_sList, langName(LANG_DE), 0, 0, LANG_DE);
	for(UBYTE i = 0; i < s_sList.ubCount; ++i) {
		if(s_sList.pTag[i] == g_eLang) {
			s_sList.ubSel = i;
		}
	}
	uiPanel(96, 86, 128, LANG_COUNT * UI_ROW_H + 8);
	s_sList.wY = 90;
	uiListDraw(&s_sList);
}

static void langLoop(void) {
	tUiEv eEv = uiListInput(&s_sList, uiPoll());
	if(eEv == UI_OK) {
		tLang eLang = (tLang)uiListTag(&s_sList);
		langLoad(eLang);
		g_sConfig.ubLang = g_eLang;
		g_sConfig.isLangChosen = 1;
		cfgSave();
		screenPop();
	}
}

const tScreen g_sScreenLanguage = {.cbEnter = langEnter, .cbLoop = langLoop};

//--------------------------------------------------------------------- main

enum {
	MAIN_CAREER, MAIN_SINGLE, MAIN_TEAM, MAIN_TRAINING, MAIN_REPLAYS,
	MAIN_RECORDS, MAIN_OPTIONS, MAIN_QUIT
};

static UBYTE s_ubMainSel;

static void mainEnter(void) {
	uiClear();
	uiBackdrop();
	uiTextC(UI_W / 2, 14, "ASJ", UIC_WHITE, 1);
	uiTextC(UI_W / 2, 34, S(STR_GAME_SUB), UIC_ACCENT, 1);
	uiRect(60, 56, UI_W - 120, 1, UIC_BORDER);
	uiListInit(&s_sList, 80, 70, 160, 8);
	uiListAdd(&s_sList, S(STR_MENU_CAREER), 0, 0, MAIN_CAREER);
	uiListAdd(&s_sList, S(STR_MENU_SINGLE), 0, 0, MAIN_SINGLE);
	uiListAdd(&s_sList, S(STR_MENU_TEAM), 0, 0, MAIN_TEAM);
	uiListAdd(&s_sList, S(STR_MENU_TRAINING), 0, 0, MAIN_TRAINING);
	uiListAdd(&s_sList, S(STR_MENU_REPLAYS), 0, 0, MAIN_REPLAYS);
	uiListAdd(&s_sList, S(STR_MENU_RECORDS), 0, 0, MAIN_RECORDS);
	uiListAdd(&s_sList, S(STR_MENU_OPTIONS), 0, 0, MAIN_OPTIONS);
	uiListAdd(&s_sList, S(STR_MENU_QUIT), 0, 0, MAIN_QUIT);
	s_sList.ubSel = s_ubMainSel;
	uiPanel(76, 66, 168, 8 * UI_ROW_H + 8);
	uiListDraw(&s_sList);
	uiFooter(S(STR_FOOTER_NAV));
}

static void mainLoop(void) {
	tUiEv eEv = uiListInput(&s_sList, uiPoll());
	s_ubMainSel = s_sList.ubSel;
	if(eEv != UI_OK) {
		return;
	}
	switch(uiListTag(&s_sList)) {
		case MAIN_CAREER: screenPush(&g_sScreenCareerStart); break;
		case MAIN_SINGLE: screenPush(&g_sScreenCompSetup); break;
		case MAIN_TEAM: screenPush(&g_sScreenTeamSetup); break;
		case MAIN_TRAINING: screenPush(&g_sScreenTraining); break;
		case MAIN_REPLAYS: screenPush(&g_sScreenReplays); break;
		case MAIN_RECORDS: screenPush(&g_sScreenRecords); break;
		case MAIN_OPTIONS: screenPush(&g_sScreenOptions); break;
		case MAIN_QUIT: gameExit(); break;
	}
}

const tScreen g_sScreenMain = {.cbEnter = mainEnter, .cbLoop = mainLoop};

//------------------------------------------------------------------ options

enum {OPT_LANG, OPT_SPEED, OPT_SFX, OPT_CONTROLS, OPT_BACK};
static char s_szSpeed[8], s_szSfx[8];
static UBYTE s_ubOptSel;

static void optValues(void) {
	char *p = textAppendUInt(s_szSpeed, g_sConfig.ubGameSpeed);
	textAppend(p, "%");
	p = textAppendUInt(s_szSfx, g_sConfig.ubSfx * 10);
	textAppend(p, "%");
}

static void optEnter(void) {
	uiClear();
	uiTitle(S(STR_OPT_TITLE));
	optValues();
	uiListInit(&s_sList, 50, 50, 220, 5);
	uiListAdd(&s_sList, S(STR_OPT_LANGUAGE), langName(g_eLang), 0, OPT_LANG);
	uiListAdd(&s_sList, S(STR_OPT_SPEED), s_szSpeed, 0, OPT_SPEED);
	uiListAdd(&s_sList, S(STR_OPT_SFX), s_szSfx, 0, OPT_SFX);
	uiListAdd(&s_sList, S(STR_OPT_CONTROLS), 0, 0, OPT_CONTROLS);
	uiListAdd(&s_sList, S(STR_BACK), 0, 0, OPT_BACK);
	s_sList.ubSel = s_ubOptSel;
	uiPanel(46, 46, 228, 5 * UI_ROW_H + 8);
	uiListDraw(&s_sList);
	// memory readout (diagnostics for chip-only machines)
	{
		char sz[48];
		ULONG ulChip = memGetFreeChipSize();
		ULONG ulAll = memGetFreeSize();
		char *p = textAppend(sz, "CHIP ");
		p = textAppendUInt(p, ulChip >> 10);
		p = textAppend(p, "K  FAST ");
		p = textAppendUInt(p, (ulAll - ulChip) >> 10);
		textAppend(p, g_isLowMem ? "K  LOW" : "K");
		uiTextC(UI_W / 2, 200, sz, UIC_DIM, 0);
	}
	uiFooter(S(STR_FOOTER_VALUE));
}

static void optChange(BYTE bDir) {
	switch(uiListTag(&s_sList)) {
		case OPT_LANG: {
			tLang eNew = (tLang)((g_eLang + LANG_COUNT + bDir) % LANG_COUNT);
			if(langLoad(eNew)) {
				g_sConfig.ubLang = eNew;
				optEnter(); // every text changes
				return;
			}
		} break;
		case OPT_SPEED: {
			WORD wS = g_sConfig.ubGameSpeed + bDir * 10;
			if(wS >= GAME_SPEED_MIN && wS <= GAME_SPEED_MAX) {
				g_sConfig.ubGameSpeed = (UBYTE)wS;
				g_uwGameSpeed = wS;
			}
		} break;
		case OPT_SFX: {
			WORD wV = g_sConfig.ubSfx + bDir;
			if(wV >= 0 && wV <= 10) {
				g_sConfig.ubSfx = (UBYTE)wV;
				sfxSetMaster(wV);
				sfxPlay(SFX_DING);
			}
		} break;
		default:
			return;
	}
	optValues();
	uiListDrawRow(&s_sList, s_sList.ubSel);
}

static void optLoop(void) {
	tUiEv eEv = uiListInput(&s_sList, uiPoll());
	s_ubOptSel = s_sList.ubSel;
	if(eEv == UI_LEFT || eEv == UI_RIGHT) {
		optChange(eEv == UI_LEFT ? -1 : 1);
	}
	else if(eEv == UI_OK) {
		UBYTE ubTag = uiListTag(&s_sList);
		if(ubTag == OPT_CONTROLS) {
			uiPanel(16, 40, 288, 150);
			uiTextWrap(24, 46, 272, S(STR_OPT_CONTROLS_TEXT), UIC_TEXT);
			uiTextC(UI_W / 2, 176, S(STR_PRESS_FIRE), UIC_DIM, 0);
			while(1) {
				uiFrameEnd();
				tUiEv e = uiPoll();
				if(e == UI_OK || e == UI_BACK) {
					break;
				}
			}
			optEnter();
		}
		else if(ubTag == OPT_BACK) {
			cfgSave();
			screenPop();
		}
		else {
			optChange(1);
		}
	}
	else if(eEv == UI_BACK) {
		cfgSave();
		screenPop();
	}
}

const tScreen g_sScreenOptions = {.cbEnter = optEnter, .cbLoop = optLoop};

//----------------------------------------------------------------- training

enum {
	TR_START, TR_HILL, TR_WIND, TR_STRENGTH, TR_GUSTS, TR_GATE, TR_A_TAKEOFF,
	TR_A_LANDING, TR_A_BALANCE, TR_A_CUES
};
#define TR_ROWS 10
static char s_szHill[32], s_szWind[24], s_szStrength[12], s_szGusts[24], s_szGate[12];
static BYTE s_bGateOffs;   // gate steps of 1 m vs the hill default
static UBYTE s_ubTrSel;

static void trValues(void) {
	const tHill *pH = &g_pHills[g_sConfig.ubTrainHill];
	char *p = textAppend(s_szHill, pH->szName);
	p = textAppend(p, " K");
	textAppendUInt(p, pH->sInfo.fK >> 16);
	textAppendMax(s_szWind, windDirName(g_sConfig.ubTrainWind), 23);
	windStrengthText(s_szStrength, g_sConfig.ubTrainStrength);
	textAppendMax(s_szGusts, windGustName(g_sConfig.ubTrainGusts), 23);
	p = s_szGate;
	if(s_bGateOffs > 0) {
		*p++ = '+';
	}
	if(s_bGateOffs < 0) {
		*p++ = '-';
	}
	textAppendUInt(p, s_bGateOffs < 0 ? -s_bGateOffs : s_bGateOffs);
}

static const char *onOff(UBYTE ubBit) {
	return (g_sConfig.ubTrainAssists & ubBit) ? S(STR_ON) : S(STR_OFF);
}

static void trEnter(void) {
	uiClear();
	uiTitle(S(STR_TRAIN_TITLE));
	trValues();
	uiListInit(&s_sList, 30, 44, 260, TR_ROWS);
	uiListAdd(&s_sList, S(STR_TRAIN_START), 0, UI_ITEM_ACCENT, TR_START);
	uiListAdd(&s_sList, S(STR_TRAIN_HILL), s_szHill, 0, TR_HILL);
	uiListAdd(&s_sList, S(STR_TRAIN_WIND), s_szWind, 0, TR_WIND);
	uiListAdd(&s_sList, S(STR_WIND_STRENGTH), s_szStrength, 0, TR_STRENGTH);
	uiListAdd(&s_sList, S(STR_WIND_GUSTS), s_szGusts, 0, TR_GUSTS);
	uiListAdd(&s_sList, S(STR_TRAIN_GATE), s_szGate, 0, TR_GATE);
	uiListAdd(&s_sList, S(STR_TRAIN_ASSIST_TAKEOFF), onOff(ASSIST_TAKEOFF_BAR), 0, TR_A_TAKEOFF);
	uiListAdd(&s_sList, S(STR_TRAIN_ASSIST_LANDING), onOff(ASSIST_LANDING_BAR), 0, TR_A_LANDING);
	uiListAdd(&s_sList, S(STR_TRAIN_ASSIST_BALANCE), onOff(ASSIST_BALANCE), 0, TR_A_BALANCE);
	uiListAdd(&s_sList, S(STR_TRAIN_ASSIST_CUES), onOff(ASSIST_CUES), 0, TR_A_CUES);
	s_sList.ubSel = s_ubTrSel;
	uiPanel(26, 40, 268, TR_ROWS * UI_ROW_H + 8);
	uiListDraw(&s_sList);
	uiFooter(S(STR_FOOTER_VALUE));
}

static void trToggle(UBYTE ubBit) {
	g_sConfig.ubTrainAssists ^= ubBit;
	UBYTE i = s_sList.ubSel;
	s_sList.pValue[i] = onOff(ubBit);
}

static void trChange(BYTE bDir) {
	switch(uiListTag(&s_sList)) {
		case TR_HILL:
			g_sConfig.ubTrainHill = (g_sConfig.ubTrainHill + g_ubHillCount + bDir) % g_ubHillCount;
			s_bGateOffs = 0;
			trValues();
			uiListDrawRow(&s_sList, TR_GATE);
			break;
		case TR_WIND:
			g_sConfig.ubTrainWind = (g_sConfig.ubTrainWind + WIND_DIR_COUNT + bDir) % WIND_DIR_COUNT;
			break;
		case TR_STRENGTH:
			if((bDir > 0 && g_sConfig.ubTrainStrength < WIND_STRENGTH_MAX) || (bDir < 0 && g_sConfig.ubTrainStrength)) {
				g_sConfig.ubTrainStrength += bDir;
			}
			break;
		case TR_GUSTS:
			g_sConfig.ubTrainGusts = (g_sConfig.ubTrainGusts + WIND_GUST_COUNT + bDir) % WIND_GUST_COUNT;
			break;
		case TR_GATE:
			if((bDir > 0 && s_bGateOffs < 10) || (bDir < 0 && s_bGateOffs > -10)) {
				s_bGateOffs += bDir;
			}
			break;
		case TR_A_TAKEOFF: trToggle(ASSIST_TAKEOFF_BAR); break;
		case TR_A_LANDING: trToggle(ASSIST_LANDING_BAR); break;
		case TR_A_BALANCE: trToggle(ASSIST_BALANCE); break;
		case TR_A_CUES: trToggle(ASSIST_CUES); break;
		default: return;
	}
	trValues();
	uiListDrawRow(&s_sList, s_sList.ubSel);
}

static void trStart(void) {
	tJumpSetup *pS = &g_sJumpSetup;
	jumpSetupDefault(pS);
	pS->ubHill = g_sConfig.ubTrainHill;
	pS->ubAssists = g_sConfig.ubTrainAssists;
	pS->isFreePlay = 1;
	pS->isTraining = 1;
	windSetupApply(g_sConfig.ubTrainWind, g_sConfig.ubTrainStrength, g_sConfig.ubTrainGusts, pS);
	hillSelect(pS->ubHill);
	pS->fGateS = hillGateOffsetS(s_bGateOffs);
	cfgSave();
	menuRunJump();
}

static void trLoop(void) {
	tUiEv eEv = uiListInput(&s_sList, uiPoll());
	s_ubTrSel = s_sList.ubSel;
	if(eEv == UI_LEFT || eEv == UI_RIGHT) {
		trChange(eEv == UI_LEFT ? -1 : 1);
	}
	else if(eEv == UI_OK) {
		if(uiListTag(&s_sList) == TR_START) {
			trStart();
		}
		else {
			trChange(1);
		}
	}
	else if(eEv == UI_BACK) {
		cfgSave();
		screenPop();
	}
}

const tScreen g_sScreenTraining = {.cbEnter = trEnter, .cbLoop = trLoop};
