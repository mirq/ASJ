/* ASJ - post-jump TV interview and random event screens */
#include "screens.h"
#include "lang.h"
#include "text.h"
#include "sfx.h"

#define INT_PARTS 7      // Q, A1..A3, R1..R3 per situation (tools/lang 30_interviews)
#define EVT_COUNT 18

//---------------------------------------------------------------- interview

static UBYTE s_ubSit;
static char s_szName[24], s_szVenue[24];
static tTalkCb s_cbInterview;
static UBYTE s_ubSel;
static UBYTE s_isAnswered;

static const char *intStr(UBYTE ubPart) {
	return S((tStrId)(STR_INT_WIN_Q + s_ubSit * INT_PARTS + ubPart));
}

static void fmt(char *pDst, UWORD uwSize, const char *szText) {
	textFormat(pDst, uwSize, szText, s_szName, s_szVenue, 0, 0);
}

static void drawMic(void) {
	// a TV microphone: head, foam, handle with the channel badge
	uiRect(20, 54, 10, 12, UIC_DIM);
	uiRect(21, 55, 8, 10, UIC_TEXT);
	uiRect(19, 66, 12, 4, UIC_RED);
	uiRect(23, 70, 4, 24, UIC_BORDER);
}

#define ANS_Y 104
#define ANS_H 30

static void drawAnswerAt(UBYTE i, UBYTE ubRow) {
	WORD wY = ANS_Y + ubRow * ANS_H;
	UBYTE isSel = i == s_ubSel;
	uiRect(40, wY, 268, ANS_H - 3, isSel ? UIC_SEL : UIC_PANEL);
	if(isSel) {
		uiRect(40, wY, 2, ANS_H - 3, UIC_ACCENT);
	}
	char sz[160];
	fmt(sz, sizeof(sz), intStr(1 + i));
	uiTextWrap(48, wY + 1, 252, sz, isSel ? UIC_WHITE : UIC_TEXT);
}

static void drawAnswer(UBYTE i) {
	drawAnswerAt(i, i);
}

static void intEnter(void) {
	uiClear();
	uiTitle(S(STR_TALK_TITLE));
	uiRect(262, 6, 46, 14, UIC_RED);
	uiTextC(285, 6, S(STR_TALK_LIVE), UIC_WHITE, 0);
	drawMic();
	uiPanel(40, 40, 268, 58);
	char sz[200];
	fmt(sz, sizeof(sz), intStr(0));
	uiTextWrap(48, 44, 252, sz, UIC_WHITE);
	for(UBYTE i = 0; i < 3; ++i) {
		drawAnswer(i);
	}
	uiFooter(S(STR_FOOTER_NAV));
	s_isAnswered = 0;
}

static void intLoop(void) {
	tUiEv e = uiPoll();
	if(s_isAnswered) {
		if(e == UI_OK || e == UI_BACK) {
			screenPop();
		}
		return;
	}
	if(e == UI_UP || e == UI_DOWN) {
		UBYTE ubOld = s_ubSel;
		s_ubSel = e == UI_UP ? (s_ubSel + 2) % 3 : (s_ubSel + 1) % 3;
		sfxPlay(SFX_TICK);
		drawAnswer(ubOld);
		drawAnswer(s_ubSel);
	}
	else if(e == UI_OK) {
		sfxPlay(SFX_CONFIRM);
		s_isAnswered = 1;
		const char *szEffect = s_cbInterview ? s_cbInterview(s_ubSel) : 0;
		// the reaction replaces the answers
		uiRect(0, ANS_Y, UI_W, UI_H - ANS_Y - 13, UIC_BG);
		drawAnswerAt(s_ubSel, 0);
		WORD wY = ANS_Y + ANS_H + 4;
		uiPanel(40, wY, 268, 46);
		char sz[200];
		fmt(sz, sizeof(sz), intStr(4 + s_ubSel));
		uiTextWrap(48, wY + 3, 252, sz, UIC_ACCENT);
		if(szEffect && szEffect[0]) {
			uiTextC(UI_W / 2, wY + 54, szEffect, UIC_GREEN, 0);
		}
		uiFooter(S(STR_PRESS_FIRE));
	}
}

static const tScreen s_sScreenInterview = {.cbEnter = intEnter, .cbLoop = intLoop};

static void copyStr(char *pDst, const char *pSrc, UBYTE ubMax) {
	UBYTE i = 0;
	for(; pSrc && pSrc[i] && i < ubMax - 1; ++i) {
		pDst[i] = pSrc[i];
	}
	pDst[i] = '\0';
}

void talkInterview(UBYTE ubSit, const char *szName, const char *szVenue, tTalkCb cbAnswer) {
	s_ubSit = ubSit < TALK_INTERVIEW_COUNT ? ubSit : 0;
	copyStr(s_szName, szName, sizeof(s_szName));
	copyStr(s_szVenue, szVenue, sizeof(s_szVenue));
	s_cbInterview = cbAnswer;
	s_ubSel = 0;
	screenPush(&s_sScreenInterview);
}

//------------------------------------------------------------------- events

// per event: title, text, yes, no (0 = no choice), in tools/lang order
static const tStrId s_pEvt[EVT_COUNT][4] = {
	{STR_EVT_DSQ_RIVAL_SUIT_TITLE, STR_EVT_DSQ_RIVAL_SUIT_TEXT, 0, 0},
	{STR_EVT_DSQ_PLAYER_SUIT_TITLE, STR_EVT_DSQ_PLAYER_SUIT_TEXT, 0, 0},
	{STR_EVT_DSQ_PLAYER_SKIS_TITLE, STR_EVT_DSQ_PLAYER_SKIS_TEXT, 0, 0},
	{STR_EVT_GATE_CHANGE_TITLE, STR_EVT_GATE_CHANGE_TEXT, 0, 0},
	{STR_EVT_ROUND_CANCELLED_TITLE, STR_EVT_ROUND_CANCELLED_TEXT, 0, 0},
	{STR_EVT_ILLNESS_TITLE, STR_EVT_ILLNESS_TEXT, 0, 0},
	{STR_EVT_LOST_LUGGAGE_TITLE, STR_EVT_LOST_LUGGAGE_TEXT, 0, 0},
	{STR_EVT_SPONSOR_OFFER_TITLE, STR_EVT_SPONSOR_OFFER_TEXT, STR_EVT_SPONSOR_OFFER_YES, STR_EVT_SPONSOR_OFFER_NO},
	{STR_EVT_NEW_COACH_TITLE, STR_EVT_NEW_COACH_TEXT, STR_EVT_NEW_COACH_YES, STR_EVT_NEW_COACH_NO},
	{STR_EVT_PRESS_RUMOUR_TITLE, STR_EVT_PRESS_RUMOUR_TEXT, 0, 0},
	{STR_EVT_FAN_CLUB_TITLE, STR_EVT_FAN_CLUB_TEXT, 0, 0},
	{STR_EVT_EQUIPMENT_GIFT_TITLE, STR_EVT_EQUIPMENT_GIFT_TEXT, 0, 0},
	{STR_EVT_BAD_WAX_TITLE, STR_EVT_BAD_WAX_TEXT, 0, 0},
	{STR_EVT_MINOR_INJURY_TITLE, STR_EVT_MINOR_INJURY_TEXT, 0, 0},
	{STR_EVT_TV_SHOW_TITLE, STR_EVT_TV_SHOW_TEXT, STR_EVT_TV_SHOW_YES, STR_EVT_TV_SHOW_NO},
	{STR_EVT_TRAINING_CAMP_TITLE, STR_EVT_TRAINING_CAMP_TEXT, STR_EVT_TRAINING_CAMP_YES, STR_EVT_TRAINING_CAMP_NO},
	{STR_EVT_WEATHER_DELAY_TITLE, STR_EVT_WEATHER_DELAY_TEXT, 0, 0},
	{STR_EVT_HOME_CROWD_TITLE, STR_EVT_HOME_CROWD_TEXT, 0, 0},
};

static UBYTE s_ubEvt;
static char s_szArg0[24], s_szArg1[24];
static tTalkCb s_cbEvent;
static tUiList s_sChoice;
static UBYTE s_isEvtDone;

static void evtEnter(void) {
	uiClear();
	uiBackdrop();
	uiTitle(S(STR_EVT_HEADER));
	uiPanel(24, 44, 272, 120);
	char sz[220];
	textFormat(sz, sizeof(sz), S(s_pEvt[s_ubEvt][0]), s_szArg0, s_szArg1, 0, 0);
	uiTextC(UI_W / 2, 50, sz, UIC_ACCENT, 0);
	uiRect(40, 62, 240, 1, UIC_BORDER);
	textFormat(sz, sizeof(sz), S(s_pEvt[s_ubEvt][1]), s_szArg0, s_szArg1, 0, 0);
	uiTextWrap(34, 68, 252, sz, UIC_TEXT);
	s_isEvtDone = 0;
	if(s_pEvt[s_ubEvt][2]) {
		uiListInit(&s_sChoice, 60, 176, 200, 2);
		uiListAdd(&s_sChoice, S(s_pEvt[s_ubEvt][2]), 0, UI_ITEM_ACCENT, 1);
		uiListAdd(&s_sChoice, S(s_pEvt[s_ubEvt][3]), 0, 0, 0);
		uiPanel(56, 172, 208, 2 * UI_ROW_H + 8);
		uiListDraw(&s_sChoice);
		uiFooter(S(STR_FOOTER_NAV));
	}
	else {
		uiFooter(S(STR_PRESS_FIRE));
	}
}

static void evtLoop(void) {
	tUiEv e = uiPoll();
	if(s_isEvtDone) {
		if(e == UI_OK || e == UI_BACK) {
			screenPop();
		}
		return;
	}
	UBYTE ubAnswer = 0;
	if(s_pEvt[s_ubEvt][2]) {
		e = uiListInput(&s_sChoice, e);
		if(e != UI_OK) {
			return;
		}
		ubAnswer = uiListTag(&s_sChoice);
	}
	else if(e != UI_OK && e != UI_BACK) {
		return;
	}
	const char *szEffect = s_cbEvent ? s_cbEvent(ubAnswer) : 0;
	if(szEffect && szEffect[0]) {
		uiRect(0, 170, UI_W, 60, UIC_BG);
		uiTextC(UI_W / 2, 190, szEffect, UIC_GREEN, 0);
		uiFooter(S(STR_PRESS_FIRE));
		s_isEvtDone = 1;
	}
	else {
		screenPop();
	}
}

static const tScreen s_sScreenEvent = {.cbEnter = evtEnter, .cbLoop = evtLoop};

void talkEvent(UBYTE ubEvt, const char *szArg0, const char *szArg1, tTalkCb cbAnswer) {
	s_ubEvt = ubEvt < EVT_COUNT ? ubEvt : 0;
	copyStr(s_szArg0, szArg0, sizeof(s_szArg0));
	copyStr(s_szArg1, szArg1, sizeof(s_szArg1));
	s_cbEvent = cbAnswer;
	screenPush(&s_sScreenEvent);
}
