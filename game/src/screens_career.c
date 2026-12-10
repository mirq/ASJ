/* ASJ - career screens: start / continue, the hub between events, event
 * results, call-up / relegation letters, training, equipment, standings,
 * profile, calendar, season summary and retirement. Logic: career.c. */
#include "screens.h"
#include <ace/managers/timer.h>
#include "lang.h"
#include "text.h"
#include "cfg.h"
#include "sfx.h"
#include "hill.h"
#include "jump.h"
#include "fileio.h"
#include "career.h"
#include "save.h"

static tCareer s_sCareer;
static tCareerEvent s_sEv;
static tCareerResult s_sRes;
static tSeasonSummary s_sSum;
static tEventRes s_sWeekEvt;
static UBYTE s_isLoaded;
static UBYTE s_ubPostStep;      // what follows an event (state machine on resume)
static tUiList s_sList;
static char s_szEffect[64];
static char s_szVenue[32];

enum {
	POST_NONE,
	POST_SHOW_RESULTS,  // event finished: push its results screen
	POST_RESULTS,       // results screen of the event
	POST_INTERVIEW,     // the interview
	POST_LETTER,        // call-up / relegation letter
	POST_WEEK,          // random event between the events
	POST_SEASON,        // season summary
	POST_SEASON_TALK,   // interview after the season
	POST_DONE,
};

//--------------------------------------------------------------------- save

#define SAVE_A "career0.sav"
#define SAVE_B "career1.sav"
static UBYTE s_pSaveBuf[CAREER_SAVE_MAX];

static ULONG s_ulDiskSeq;   // highest valid sequence found on the disk

static UBYTE loadFile(const char *szPath, tCareer *pC) {
	ULONG ulSize = fileioLoadInto(szPath, s_pSaveBuf, sizeof(s_pSaveBuf));
	if(!ulSize) {
		return 0;
	}
	ULONG ulSeq = careerSaveSeq(s_pSaveBuf, ulSize);
	if(ulSeq > s_ulDiskSeq) {
		s_ulDiskSeq = ulSeq;
	}
	return careerLoad(pC, s_pSaveBuf, ulSize);
}

// The newest valid of the two alternating files
static UBYTE careerLoadNewest(void) {
	static tCareer sB;
	s_ulDiskSeq = 0;
	UBYTE isA = loadFile(SAVE_A, &s_sCareer);
	UBYTE isB = loadFile(SAVE_B, &sB);
	if(isB && (!isA || sB.ulSeq > s_sCareer.ulSeq)) {
		s_sCareer = sB;
		isA = 1;
	}
	return isA;
}

// Writes the next sequence number into the slot it selects (the older
// file); the sequence only advances after a verified write, so a failed
// write retries the same slot and never touches the newest good copy
static UBYTE careerSaveNow(void) {
	ULONG ulKeep = s_sCareer.ulSeq;
	s_sCareer.ulSeq = ulKeep + 1;
	ULONG ulSize = careerSave(&s_sCareer, s_pSaveBuf, sizeof(s_pSaveBuf));
	UBYTE isOk = ulSize && fileioSave((s_sCareer.ulSeq & 1) ? SAVE_B : SAVE_A, s_pSaveBuf, ulSize);
	if(!isOk) {
		s_sCareer.ulSeq = ulKeep;
		return 0;
	}
	if(s_sCareer.ulSeq > s_ulDiskSeq) {
		s_ulDiskSeq = s_sCareer.ulSeq;
	}
	return 1;
}

static UBYTE s_isSaveFailMsg;
static UBYTE s_isSaveRetry;   // hub exit: the next failed save leaves anyway

// Autosave between the events: a failure is shown once (write protected
// floppy) instead of silently losing progress
static void autoSave(void) {
	if(!careerSaveNow()) {
		s_isSaveFailMsg = 1;
	}
}

//------------------------------------------------------------------ helpers

static const char *nationCode(UBYTE ubNation) {
	return ubNation < g_ubNationCount ? g_pNations[ubNation].szCode : "???";
}

static char *appendMoney(char *p, LONG lMoney) {
	if(lMoney < 0) {
		*p++ = '-';
		lMoney = -lMoney;
	}
	p = textAppendUInt(p, (ULONG)lMoney);
	return textAppend(p, " EUR");
}

static const char *tierName(UBYTE ubTier) {
	return S(ubTier == TIER_WC ? STR_CAR_TIER_WC : STR_CAR_TIER_CC);
}

static const char *champName(UBYTE ubChamp) {
	switch(ubChamp) {
		case CHAMP_WCH_NH: case CHAMP_WCH_LH: case CHAMP_WCH_TEAM: return S(STR_CAR_WCH);
		case CHAMP_SFWC_IND: case CHAMP_SFWC_TEAM: return S(STR_CAR_SFWC);
		case CHAMP_OLY_NH: case CHAMP_OLY_LH: case CHAMP_OLY_TEAM: return S(STR_CAR_OLY);
		default: return 0;
	}
}

static const char *kindName(UBYTE ubKind) {
	static const tStrId pK[5] = {
		STR_CAR_KIND_NH, STR_CAR_KIND_LH, STR_CAR_KIND_FH, STR_CAR_KIND_TLH, STR_CAR_KIND_TFH
	};
	return S(pK[ubKind < 5 ? ubKind : 0]);
}

static void eventTitle(char *sz, UWORD uwSize, const tCareerEvent *pEv) {
	const char *szChamp = champName(pEv->sCal.ubChamp);
	if(szChamp) {
		textFormat(sz, uwSize, "{0}", szChamp, 0, 0, 0);
	}
	else if(pEv->sCal.ubTour) {
		char szN[4];
		textAppendUInt(szN, pEv->sCal.ubTour);
		langFormat(sz, uwSize, STR_CAR_TOUR_STAGE, szN, 0, 0, 0);
	}
	else {
		textFormat(sz, uwSize, "{0}", tierName(pEv->sCal.ubTier), 0, 0, 0);
	}
}

static void statBar(WORD x, WORD y, const char *szName, UBYTE ubValue, UBYTE ubCol) {
	uiText(x, y, szName, UIC_TEXT);
	uiRect(x + 90, y + 3, 102, 5, UIC_BORDER);
	uiRect(x + 91, y + 4, ubValue, 3, ubCol);
	char sz[6];
	textAppendUInt(sz, ubValue);
	uiTextR(x + 222, y, sz, UIC_WHITE);
}

//-------------------------------------------------------------- the profile

static void profileEnter(void) {
	const tPlayer *pP = &s_sCareer.sP;
	uiClear();
	uiTitle(pP->szName);
	char sz[64], szA[8], szB[8];
	uiFlag(20, 40, nationCode(pP->ubNation));
	textAppendUInt(szA, pP->ubAge);
	langFormat(sz, sizeof(sz), STR_CAR_AGE_TIER, szA, tierName(pP->ubTier), 0, 0);
	uiText(38, 38, sz, UIC_TEXT);
	static const tStrId pStat[STAT_COUNT] = {
		STR_CAR_ST_TAKEOFF, STR_CAR_ST_FLIGHT, STR_CAR_ST_LANDING, STR_CAR_ST_NERVES,
		STR_CAR_ST_FITNESS, STR_CAR_ST_FORM,
	};
	for(UBYTE i = 0; i < STAT_COUNT; ++i) {
		statBar(20, 54 + i * 12, S(pStat[i]), pP->pStat[i], UIC_ACCENT);
	}
	statBar(20, 130, S(STR_CAR_FATIGUE), pP->ubFatigue, UIC_RED);
	statBar(20, 142, S(STR_CAR_MORALE), pP->ubMorale, UIC_GREEN);
	statBar(20, 154, S(STR_CAR_TRUST), pP->ubCoachTrust, UIC_GREEN);
	statBar(20, 166, S(STR_CAR_SPONSOR_MOOD), pP->ubSponsorMood, UIC_GREEN);
	char *p = textAppendMax(sz, S(STR_CAR_MONEY), 40);
	p = textAppend(p, " ");
	appendMoney(p, pP->lMoney);
	uiText(20, 182, sz, UIC_TEXT);
	textAppendUInt(szA, pP->uwFans);
	langFormat(sz, sizeof(sz), STR_CAR_FANS, szA, 0, 0, 0);
	uiText(170, 182, sz, UIC_TEXT);
	// medals + wins
	textAppendUInt(szA, pP->uwWins);
	textAppendUInt(szB, pP->uwPodiums);
	langFormat(sz, sizeof(sz), STR_CAR_WINS_PODIUMS, szA, szB, 0, 0);
	uiText(20, 196, sz, UIC_TEXT);
	for(UBYTE m = 0; m < 3; ++m) {
		uiRect(170 + m * 40, 198, 8, 8, m == 0 ? UIC_GOLD : (m == 1 ? UIC_SILVER : UIC_BRONZE));
		textAppendUInt(szA, pP->pMedals[m]);
		uiText(182 + m * 40, 196, szA, UIC_WHITE);
	}
	// personal bests
	p = textAppendMax(sz, S(STR_CAR_PB), 40);
	for(UBYTE k = 0; k < 3; ++k) {
		p = textAppend(p, "  ");
		p = textAppendFix1(p, fix16_from_int(pP->pBest[k]) / 10, 0);
	}
	uiText(20, 210, sz, UIC_DIM);
	uiFooter(S(STR_PRESS_FIRE));
}

static void anyKeyBack(void) {
	tUiEv e = uiPoll();
	if(e == UI_OK || e == UI_BACK) {
		screenPop();
	}
}

static const tScreen s_sScreenProfile = {.cbEnter = profileEnter, .cbLoop = anyKeyBack};

//------------------------------------------------------------- standings

static tCareerStand s_pStand[CAREER_RIVALS + 1];
static UWORD s_uwStandCount;
static UWORD s_uwStandTop;

static void standDraw(void) {
	uiClear();
	uiTitle(S(STR_CAR_STANDINGS));
	uiTextC(UI_W / 2, 30, tierName(s_sCareer.sP.ubTier), UIC_DIM, 0);
	for(UBYTE i = 0; i < 15 && s_uwStandTop + i < s_uwStandCount; ++i) {
		const tCareerStand *pS = &s_pStand[s_uwStandTop + i];
		WORD wY = 42 + i * 12;
		UBYTE isMe = pS->uwId == COMP_ID_PLAYER;
		uiRect(6, wY, UI_W - 12, 12, isMe ? UIC_SEL : (i & 1 ? UIC_PANEL : UIC_BG));
		char sz[NAME_LEN + 4];
		UBYTE ubNat;
		if(isMe) {
			textAppend(sz, s_sCareer.sP.szName);
			ubNat = s_sCareer.sP.ubNation;
		}
		else {
			careerRivalName(&s_sCareer, pS->uwId, sz);
			ubNat = s_sCareer.pRival[pS->uwId].ubNation;
		}
		UBYTE ubCol = isMe ? UIC_ACCENT : UIC_TEXT;
		char szN[8];
		textAppendUInt(szN, pS->ubRank);
		uiTextR(24, wY + 1, szN, ubCol);
		uiFlag(30, wY + 3, nationCode(ubNat));
		uiText(48, wY + 1, sz, ubCol);
		textAppendUInt(szN, pS->ubWins);
		uiTextR(240, wY + 1, szN, UIC_DIM);
		textAppendUInt(szN, pS->uwPts);
		uiTextR(UI_W - 10, wY + 1, szN, ubCol);
	}
	uiFooter(S(STR_COMP_FOOT_RESULTS));
}

static void standEnter(void) {
	s_uwStandCount = careerStandings(&s_sCareer, s_pStand, CAREER_RIVALS + 1);
	s_uwStandTop = 0;
	// start around the player
	for(UWORD i = 0; i < s_uwStandCount; ++i) {
		if(s_pStand[i].uwId == COMP_ID_PLAYER && i > 7) {
			s_uwStandTop = i - 7;
		}
	}
	standDraw();
}

static void standLoop(void) {
	tUiEv e = uiPoll();
	if(e == UI_UP && s_uwStandTop) {
		--s_uwStandTop;
		standDraw();
	}
	else if(e == UI_DOWN && s_uwStandTop + 15 < s_uwStandCount) {
		++s_uwStandTop;
		standDraw();
	}
	else if(e == UI_OK || e == UI_BACK) {
		screenPop();
	}
}

static const tScreen s_sScreenStand = {.cbEnter = standEnter, .cbLoop = standLoop};

//--------------------------------------------------------------- calendar

static UBYTE s_ubCalTop;

static void calDraw(void) {
	uiClear();
	char sz[48], szN[8];
	textAppendUInt(szN, s_sCareer.ubSeason);
	langFormat(sz, sizeof(sz), STR_CAR_SEASON_N, szN, 0, 0, 0);
	uiTitle(sz);
	const tCareer *pC = &s_sCareer;
	for(UBYTE i = 0; i < 15 && s_ubCalTop + i < pC->ubCalCount; ++i) {
		UBYTE ubIdx = s_ubCalTop + i;
		const tCalEvent *pE = &pC->pCal[ubIdx];
		WORD wY = 40 + i * 12;
		UBYTE isDone = ubIdx < pC->ubEvent;
		UBYTE isNext = ubIdx == pC->ubEvent;
		UBYTE isMine = pE->ubTier == pC->sP.ubTier || pE->ubChamp != CHAMP_NONE;
		uiRect(6, wY, UI_W - 12, 12, isNext ? UIC_SEL : (i & 1 ? UIC_PANEL : UIC_BG));
		UBYTE ubCol = isDone ? UIC_DIM : (isMine ? UIC_TEXT : UIC_BORDER);
		if(pE->ubChamp != CHAMP_NONE) {
			ubCol = isDone ? UIC_DIM : UIC_GOLD;
		}
		textAppendUInt(szN, pE->ubWeek);
		uiTextR(24, wY + 1, szN, UIC_DIM);
		const tVenue *pV = &g_pVenues[pE->ubVenue];
		uiFlag(30, wY + 3, nationCode(pV->ubNation));
		uiText(48, wY + 1, pV->szName, ubCol);
		uiText(176, wY + 1, kindName(pE->ubKind), ubCol);
		const char *szTag = champName(pE->ubChamp);
		uiTextR(UI_W - 10, wY + 1, szTag ? szTag : tierName(pE->ubTier), ubCol);
	}
	uiFooter(S(STR_COMP_FOOT_RESULTS));
}

static void calEnter(void) {
	s_ubCalTop = s_sCareer.ubEvent > 5 ? s_sCareer.ubEvent - 5 : 0;
	calDraw();
}

static void calLoop(void) {
	tUiEv e = uiPoll();
	if(e == UI_UP && s_ubCalTop) {
		--s_ubCalTop;
		calDraw();
	}
	else if(e == UI_DOWN && s_ubCalTop + 15 < s_sCareer.ubCalCount) {
		++s_ubCalTop;
		calDraw();
	}
	else if(e == UI_OK || e == UI_BACK) {
		screenPop();
	}
}

static const tScreen s_sScreenCal = {.cbEnter = calEnter, .cbLoop = calLoop};

//---------------------------------------------------------------- training

static const tStrId s_pTrainNames[TRAIN_COUNT] = {
	STR_CAR_ST_TAKEOFF, STR_CAR_ST_FLIGHT, STR_CAR_ST_LANDING, STR_CAR_ST_NERVES,
	STR_CAR_ST_FITNESS, STR_CAR_TRAIN_REST,
};
static char s_pTrainVal[TRAIN_COUNT][8];
static char s_szTrainLeft[48];
static UBYTE s_ubTrainSel;

#define TAG_PRACTICE 200
#define TAG_BACK 201

static void trainEnter(void) {
	const tPlayer *pP = &s_sCareer.sP;
	uiClear();
	uiTitle(S(STR_CAR_TRAINING));
	char szN[6];
	textAppendUInt(szN, pP->ubTrainLeft);
	langFormat(s_szTrainLeft, sizeof(s_szTrainLeft), STR_CAR_TRAIN_LEFT, szN, 0, 0, 0);
	uiTextC(UI_W / 2, 32, s_szTrainLeft, UIC_TEXT, 0);
	uiListInit(&s_sList, 40, 48, 240, TRAIN_COUNT + 2);
	for(UBYTE i = 0; i < TRAIN_COUNT; ++i) {
		UBYTE ubV = i < STAT_COUNT - 1 ? pP->pStat[i] : pP->ubFatigue;
		textAppendUInt(s_pTrainVal[i], ubV);
		uiListAdd(&s_sList, S(s_pTrainNames[i]), s_pTrainVal[i], pP->ubTrainLeft ? 0 : UI_ITEM_DISABLED, i);
	}
	uiListAdd(&s_sList, S(STR_CAR_PRACTICE), 0, UI_ITEM_ACCENT, TAG_PRACTICE);
	uiListAdd(&s_sList, S(STR_BACK), 0, 0, TAG_BACK);
	if(s_ubTrainSel < s_sList.ubCount && !(s_sList.pFlags[s_ubTrainSel] & UI_ITEM_DISABLED)) {
		s_sList.ubSel = s_ubTrainSel;
	}
	uiPanel(36, 44, 248, (TRAIN_COUNT + 2) * UI_ROW_H + 8);
	uiListDraw(&s_sList);
	uiTextWrap(36, 140, 248, S(STR_CAR_TRAIN_HELP), UIC_DIM);
	if(s_szEffect[0]) {
		uiTextC(UI_W / 2, 200, s_szEffect, UIC_GREEN, 0);
	}
	uiFooter(S(STR_FOOTER_NAV));
}

static void trainLoop(void) {
	tUiEv e = uiListInput(&s_sList, uiPoll());
	s_ubTrainSel = s_sList.ubSel;
	if(e == UI_BACK) {
		s_szEffect[0] = '\0';
		screenPop();
		return;
	}
	if(e != UI_OK) {
		return;
	}
	UBYTE ubTag = uiListTag(&s_sList);
	if(ubTag == TAG_BACK) {
		s_szEffect[0] = '\0';
		screenPop();
	}
	else if(ubTag == TAG_PRACTICE) {
		// free training jumps on the next event's hill with the career mods
		tJumpSetup *pS = &g_sJumpSetup;
		jumpSetupDefault(pS);
		pS->ubHill = s_sEv.sCal.ubHill;
		pS->ubAssists = g_sConfig.ubTrainAssists;
		pS->isFreePlay = 1;
		pS->isTraining = 1;
		careerPlayerMods(&s_sCareer, s_sEv.bSnowTemp, &pS->sMods);
		for(UBYTE i = 0; i < 3; ++i) {
			pS->pKit[i] = s_sCareer.sP.pKit[i];
		}
		textAppend(pS->szName, s_sCareer.sP.szName);
		hillSelect(pS->ubHill);
		menuRunJump();
	}
	else {
		BYTE bGain = 0;
		if(careerTrain(&s_sCareer, ubTag, &bGain)) {
			char szG[8];
			char *p = szG;
			if(bGain >= 0) *p++ = '+';
			else { *p++ = '-'; bGain = -bGain; }
			textAppendUInt(p, (UBYTE)bGain);
			langFormat(s_szEffect, sizeof(s_szEffect), STR_CAR_TRAIN_DONE, S(s_pTrainNames[ubTag]), szG, 0, 0);
			sfxPlay(SFX_DING);
			trainEnter();
		}
	}
}

static void trainResume(void) {
	s_szEffect[0] = '\0';
	trainEnter();
}

static const tScreen s_sScreenTrain = {.cbEnter = trainEnter, .cbLoop = trainLoop, .cbResume = trainResume};

//-------------------------------------------------------------- equipment

static const tStrId s_pShopNames[SHOP_COUNT] = {
	STR_CAR_SHOP_SKIS, STR_CAR_SHOP_SUIT, STR_CAR_SHOP_BINDINGS, STR_CAR_SHOP_COACH,
};
static const tStrId s_pWaxNames[4] = {
	STR_CAR_WAX_0, STR_CAR_WAX_1, STR_CAR_WAX_2, STR_CAR_WAX_3,
};
static char s_pShopVal[SHOP_COUNT][32];
static char s_szMoney[40];
static UBYTE s_ubShopSel;
#define TAG_WAX 100
#define TAG_AGGR 101

static void shopEnter(void) {
	const tPlayer *pP = &s_sCareer.sP;
	uiClear();
	uiTitle(S(STR_CAR_EQUIPMENT));
	char *p = textAppendMax(s_szMoney, S(STR_CAR_MONEY), 40);
	p = textAppend(p, " ");
	appendMoney(p, pP->lMoney);
	uiTextC(UI_W / 2, 32, s_szMoney, UIC_TEXT, 0);
	uiListInit(&s_sList, 20, 48, 280, SHOP_COUNT + 3);
	for(UBYTE i = 0; i < SHOP_COUNT; ++i) {
		LONG lPrice = careerShopPrice(&s_sCareer, i);
		char *q = s_pShopVal[i];
		*q++ = 'L';
		*q++ = 'V';
		q = textAppendUInt(q, pP->pEquip[i]);
		if(lPrice) {
			q = textAppend(q, "  ");
			appendMoney(q, lPrice);
		}
		uiListAdd(&s_sList, S(s_pShopNames[i]), s_pShopVal[i],
			(lPrice && lPrice <= pP->lMoney) ? 0 : UI_ITEM_DISABLED, i);
	}
	uiListAdd(&s_sList, S(STR_CAR_WAX), S(s_pWaxNames[pP->ubWax & 3]), 0, TAG_WAX);
	uiListAdd(&s_sList, S(STR_CAR_AGGRESSIVE), pP->isAggressive ? S(STR_ON) : S(STR_OFF), 0, TAG_AGGR);
	uiListAdd(&s_sList, S(STR_BACK), 0, 0, TAG_BACK);
	if(s_ubShopSel < s_sList.ubCount && !(s_sList.pFlags[s_ubShopSel] & UI_ITEM_DISABLED)) {
		s_sList.ubSel = s_ubShopSel;
	}
	uiPanel(16, 44, 288, (SHOP_COUNT + 3) * UI_ROW_H + 8);
	uiListDraw(&s_sList);
	// wax hint for the next event
	char sz[64], szT[8];
	char *t = szT;
	BYTE bT = s_sEv.bSnowTemp;
	if(bT < 0) { *t++ = '-'; bT = -bT; }
	textAppendUInt(t, (UBYTE)bT);
	langFormat(sz, sizeof(sz), STR_CAR_SNOW_TEMP, szT, 0, 0, 0);
	uiText(20, 140, sz, UIC_DIM);
	uiTextWrap(20, 154, 280, S(STR_CAR_SHOP_HELP), UIC_DIM);
	uiFooter(S(STR_FOOTER_VALUE));
}

static void shopLoop(void) {
	tUiEv e = uiListInput(&s_sList, uiPoll());
	s_ubShopSel = s_sList.ubSel;
	if(e == UI_BACK) {
		screenPop();
		return;
	}
	UBYTE ubTag = uiListTag(&s_sList);
	if(ubTag == TAG_WAX && (e == UI_LEFT || e == UI_RIGHT || e == UI_OK)) {
		careerSetWax(&s_sCareer, (s_sCareer.sP.ubWax + (e == UI_LEFT ? 3 : 1)) & 3);
		shopEnter();
	}
	else if(ubTag == TAG_AGGR && (e == UI_LEFT || e == UI_RIGHT || e == UI_OK)) {
		careerSetAggressive(&s_sCareer, !s_sCareer.sP.isAggressive);
		shopEnter();
	}
	else if(e == UI_OK) {
		if(ubTag == TAG_BACK) {
			screenPop();
		}
		else if(ubTag < SHOP_COUNT && careerShopBuy(&s_sCareer, ubTag)) {
			sfxPlay(SFX_DING);
			shopEnter();
		}
	}
}

static const tScreen s_sScreenShop = {.cbEnter = shopEnter, .cbLoop = shopLoop};

//---------------------------------------------------------- event results

static void resultsEnter(void) {
	const tCareerResult *pR = &s_sRes;
	uiClear();
	uiBackdrop();
	uiTitle(s_szVenue);
	char sz[64], szA[12], szB[12];
	WORD wY = 40;
	if(!pR->isStarted) {
		uiTextC(UI_W / 2, wY, S(STR_CAR_NOT_STARTED), UIC_DIM, 0);
		wY += 14;
	}
	else if(pR->isCancelled) {
		uiTextC(UI_W / 2, wY, S(STR_CAR_CANCELLED), UIC_DIM, 0);
		wY += 14;
	}
	if(pR->isStarted && pR->ubRank) {
		textAppendUInt(szA, pR->ubRank);
		textAppendUInt(szB, pR->ubFieldSize);
		langFormat(sz, sizeof(sz), STR_CAR_RES_RANK, szA, szB, 0, 0);
		UBYTE ubCol = pR->ubRank == 1 ? UIC_GOLD : (pR->ubRank == 2 ? UIC_SILVER :
			(pR->ubRank == 3 ? UIC_BRONZE : UIC_WHITE));
		uiTextC(UI_W / 2, wY, sz, ubCol, 1);
		wY += 24;
	}
	if(pR->ubMedal) {
		static const tStrId pM[3] = {STR_CAR_MEDAL_GOLD, STR_CAR_MEDAL_SILVER, STR_CAR_MEDAL_BRONZE};
		uiTextC(UI_W / 2, wY, S(pM[pR->ubMedal - 1]), pR->ubMedal == 1 ? UIC_GOLD :
			(pR->ubMedal == 2 ? UIC_SILVER : UIC_BRONZE), 1);
		wY += 24;
	}
	if(pR->isStarted) {
		compFormatPts(szA, pR->fTotal);
		textAppendFix1(szB, pR->fBestDist, 0);
		langFormat(sz, sizeof(sz), STR_CAR_RES_POINTS, szA, szB, 0, 0);
		uiTextC(UI_W / 2, wY, sz, UIC_TEXT, 0);
		wY += 12;
		textAppendUInt(szA, pR->ubWcPoints);
		langFormat(sz, sizeof(sz), STR_CAR_RES_CUP_PTS, szA, tierName(s_sCareer.sP.ubTier), 0, 0);
		uiTextC(UI_W / 2, wY, sz, UIC_ACCENT, 0);
		wY += 12;
	}
	if(pR->lPrize || pR->lSponsor) {
		char *p = textAppendMax(sz, S(STR_CAR_RES_PRIZE), 40);
		p = textAppend(p, " ");
		appendMoney(p, pR->lPrize + pR->lSponsor);
		uiTextC(UI_W / 2, wY, sz, UIC_GREEN, 0);
		wY += 12;
	}
	wY += 4;
	struct { UBYTE isOn; tStrId eStr; } pFlags[] = {
		{pR->isHillRecord, STR_REC_NEW}, {pR->isPb, STR_CAR_RES_PB},
		{pR->isFirstWin, STR_CAR_RES_FIRST_WIN}, {pR->isFirstPoints, STR_CAR_RES_FIRST_POINTS},
		{pR->isDsqSuit, STR_CAR_RES_DSQ_SUIT}, {pR->isTourWin, STR_CAR_RES_TOUR_WIN},
		{pR->isTourLead && !pR->isTourWin, STR_CAR_RES_TOUR_LEAD},
	};
	for(UBYTE i = 0; i < sizeof(pFlags) / sizeof(pFlags[0]); ++i) {
		if(pFlags[i].isOn) {
			uiTextC(UI_W / 2, wY, S(pFlags[i].eStr), UIC_YELLOW, 0);
			wY += 12;
		}
	}
	if(pR->uwWinner != COMP_ID_PLAYER && pR->uwWinner != RIVAL_NONE && pR->isStarted) {
		char szW[NAME_LEN];
		careerRivalName(&s_sCareer, pR->uwWinner, szW);
		langFormat(sz, sizeof(sz), STR_CAR_RES_WINNER, szW, 0, 0, 0);
		uiTextC(UI_W / 2, wY + 6, sz, UIC_DIM, 0);
	}
	uiFooter(S(STR_PRESS_FIRE));
	if(pR->ubRank == 1 || pR->ubMedal == 1) {
		sfxPlay(SFX_JINGLE_WIN);
	}
	else if(pR->ubMedal || (pR->ubRank && pR->ubRank <= 3)) {
		sfxPlay(SFX_JINGLE_PODIUM);
	}
}

static const tScreen s_sScreenResults = {.cbEnter = resultsEnter, .cbLoop = anyKeyBack};

//----------------------------------------------------------------- letters

static UBYTE s_isLetterCallup;

static void letterEnter(void) {
	uiClear();
	uiBackdrop();
	uiTitle(S(s_isLetterCallup ? STR_CAR_LETTER_CALLUP : STR_CAR_LETTER_DROPPED));
	uiPanel(28, 40, 264, 130);
	char sz[260];
	langFormat(sz, sizeof(sz), s_isLetterCallup ? STR_CAR_LETTER_CALLUP_TEXT : STR_CAR_LETTER_DROPPED_TEXT,
		s_sCareer.sP.szName, nationCode(s_sCareer.sP.ubNation), 0, 0);
	uiTextWrap(36, 46, 248, sz, UIC_TEXT);
	uiFooter(S(STR_PRESS_FIRE));
	sfxPlay(s_isLetterCallup ? SFX_JINGLE_PODIUM : SFX_GASP);
}

static const tScreen s_sScreenLetter = {.cbEnter = letterEnter, .cbLoop = anyKeyBack};

//----------------------------------------------------------- season summary

static void seasonEnter(void) {
	const tSeasonSummary *pS = &s_sSum;
	uiClear();
	uiBackdrop();
	char sz[64], szA[12], szB[12];
	textAppendUInt(szA, pS->ubSeason);
	langFormat(sz, sizeof(sz), STR_CAR_SEASON_END, szA, 0, 0, 0);
	uiTitle(sz);
	WORD wY = 40;
	uiTextC(UI_W / 2, wY, tierName(pS->ubTier), UIC_DIM, 0);
	wY += 14;
	if(pS->ubRank) {
		textAppendUInt(szA, pS->ubRank);
		textAppendUInt(szB, pS->uwPts);
		langFormat(sz, sizeof(sz), STR_CAR_SEASON_RANK, szA, szB, 0, 0);
		uiTextC(UI_W / 2, wY, sz, pS->ubRank == 1 ? UIC_GOLD : UIC_WHITE, 1);
		wY += 24;
	}
	textAppendUInt(szA, pS->ubWins);
	textAppendUInt(szB, pS->ubPodiums);
	langFormat(sz, sizeof(sz), STR_CAR_WINS_PODIUMS, szA, szB, 0, 0);
	uiTextC(UI_W / 2, wY, sz, UIC_TEXT, 0);
	wY += 12;
	if(pS->ubTourRank) {
		textAppendUInt(szA, pS->ubTourRank);
		langFormat(sz, sizeof(sz), STR_CAR_SEASON_TOUR, szA, 0, 0, 0);
		uiTextC(UI_W / 2, wY, sz, UIC_TEXT, 0);
		wY += 12;
	}
	for(UBYTE m = 0; m < 3; ++m) {
		if(pS->ubMedals[m]) {
			static const tStrId pM[3] = {STR_CAR_MEDAL_GOLD, STR_CAR_MEDAL_SILVER, STR_CAR_MEDAL_BRONZE};
			uiTextC(UI_W / 2, wY, S(pM[m]), m == 0 ? UIC_GOLD : (m == 1 ? UIC_SILVER : UIC_BRONZE), 0);
			wY += 12;
		}
	}
	struct { UBYTE ubBit; tStrId eStr; } pT[] = {
		{TROPHY_OVERALL, STR_CAR_TROPHY_OVERALL}, {TROPHY_CC, STR_CAR_TROPHY_CC},
		{TROPHY_TOUR, STR_CAR_TROPHY_TOUR}, {TROPHY_WCH, STR_CAR_TROPHY_WCH},
		{TROPHY_SFWC, STR_CAR_TROPHY_SFWC}, {TROPHY_OLY, STR_CAR_TROPHY_OLY},
	};
	for(UBYTE i = 0; i < 6; ++i) {
		if(pS->ubTrophies & pT[i].ubBit) {
			uiTextC(UI_W / 2, wY, S(pT[i].eStr), UIC_YELLOW, 0);
			wY += 12;
		}
	}
	wY += 6;
	// season podium
	uiTextC(UI_W / 2, wY, S(STR_CAR_SEASON_TOP3), UIC_DIM, 0);
	wY += 12;
	for(UBYTE i = 0; i < 3; ++i) {
		char szN[NAME_LEN + 4];
		if(pS->pTop[i] == COMP_ID_PLAYER) {
			textAppend(szN, s_sCareer.sP.szName);
		}
		else {
			careerRivalName(&s_sCareer, pS->pTop[i], szN);
		}
		uiTextC(UI_W / 2, wY, szN, i == 0 ? UIC_GOLD : (i == 1 ? UIC_SILVER : UIC_BRONZE), 0);
		wY += 11;
	}
	if(pS->isCallup) {
		uiTextC(UI_W / 2, wY + 4, S(STR_CAR_RES_CALLUP), UIC_ACCENT, 0);
	}
	else if(pS->isRelegated) {
		uiTextC(UI_W / 2, wY + 4, S(STR_CAR_RES_DROPPED), UIC_RED, 0);
	}
	uiFooter(S(STR_PRESS_FIRE));
	sfxPlay(SFX_JINGLE_PODIUM);
}

static const tScreen s_sScreenSeason = {.cbEnter = seasonEnter, .cbLoop = anyKeyBack};

//------------------------------------------------------------------- retire

static void retireEnter(void) {
	tCareerSummary sS;
	careerSummary(&s_sCareer, &sS);
	uiClear();
	uiBackdrop();
	uiTitle(S(STR_CAR_RETIRE_TITLE));
	char sz[80], szA[12], szB[12], szC[12];
	uiTextC(UI_W / 2, 36, s_sCareer.sP.szName, UIC_WHITE, 1);
	textAppendUInt(szA, sS.ubSeasons);
	textAppendUInt(szB, sS.ubAge);
	langFormat(sz, sizeof(sz), STR_CAR_RETIRE_SEASONS, szA, szB, 0, 0);
	uiTextC(UI_W / 2, 62, sz, UIC_TEXT, 0);
	textAppendUInt(szA, sS.uwWins);
	textAppendUInt(szB, sS.uwPodiums);
	langFormat(sz, sizeof(sz), STR_CAR_WINS_PODIUMS, szA, szB, 0, 0);
	uiTextC(UI_W / 2, 76, sz, UIC_TEXT, 0);
	textAppendUInt(szA, sS.pMedals[0]);
	textAppendUInt(szB, sS.pMedals[1]);
	textAppendUInt(szC, sS.pMedals[2]);
	langFormat(sz, sizeof(sz), STR_CAR_RETIRE_MEDALS, szA, szB, szC, 0);
	uiTextC(UI_W / 2, 90, sz, UIC_GOLD, 0);
	if(sS.ubBestRank) {
		textAppendUInt(szA, sS.ubBestRank);
		langFormat(sz, sizeof(sz), STR_CAR_RETIRE_BEST, szA, tierName(sS.ubBestTier), 0, 0);
		uiTextC(UI_W / 2, 104, sz, UIC_TEXT, 0);
	}
	char *p = textAppendMax(sz, S(STR_CAR_MONEY), 40);
	p = textAppend(p, " ");
	appendMoney(p, sS.lMoney);
	uiTextC(UI_W / 2, 118, sz, UIC_GREEN, 0);
	p = textAppendMax(sz, S(STR_CAR_PB), 40);
	for(UBYTE k = 0; k < 3; ++k) {
		p = textAppend(p, "  ");
		p = textAppendFix1(p, fix16_from_int(sS.pBest[k]) / 10, 0);
	}
	uiTextC(UI_W / 2, 132, sz, UIC_TEXT, 0);
	// trophy cabinet: one line per kind won
	WORD wY = 150;
	struct { UBYTE ubBit; tStrId eStr; } pT[] = {
		{TROPHY_OVERALL, STR_CAR_TROPHY_OVERALL}, {TROPHY_CC, STR_CAR_TROPHY_CC},
		{TROPHY_TOUR, STR_CAR_TROPHY_TOUR}, {TROPHY_WCH, STR_CAR_TROPHY_WCH},
		{TROPHY_SFWC, STR_CAR_TROPHY_SFWC}, {TROPHY_OLY, STR_CAR_TROPHY_OLY},
	};
	for(UBYTE i = 0; i < 6; ++i) {
		if(sS.ubTrophies & pT[i].ubBit) {
			uiTextC(UI_W / 2, wY, S(pT[i].eStr), UIC_YELLOW, 0);
			wY += 12;
		}
	}
	uiFooter(S(STR_PRESS_FIRE));
	sfxPlay(SFX_JINGLE_TITLE);
}

static void retireLoop(void) {
	tUiEv e = uiPoll();
	if(e == UI_OK || e == UI_BACK) {
		screenPopAll();
	}
}

static const tScreen s_sScreenRetire = {.cbEnter = retireEnter, .cbLoop = retireLoop};

//------------------------------------------------------------- interviews

static UBYTE s_ubTalkSit;               // interview on screen (onAnswer)
static UBYTE s_ubPendingTalk = INT_NONE; // interview to show after the event screen

static const char *onAnswer(UBYTE ubAnswer) {
	tInterviewEffect sE;
	interviewApply(&s_sCareer, s_ubTalkSit, ubAnswer, &sE);
	char *p = s_szEffect;
	*p = '\0';
	struct { BYTE b; tStrId e; } pV[4] = {
		{sE.bMorale, STR_CAR_EFF_MORALE}, {sE.bFans, STR_CAR_EFF_FANS},
		{sE.bSponsor, STR_CAR_EFF_SPONSOR}, {sE.bCoach, STR_CAR_EFF_COACH},
	};
	for(UBYTE i = 0; i < 4; ++i) {
		if(!pV[i].b) {
			continue;
		}
		if(p != s_szEffect) {
			p = textAppend(p, "  ");
		}
		p = textAppendMax(p, S(pV[i].e), 40);
		*p++ = ' ';
		BYTE b = pV[i].b;
		*p++ = b > 0 ? '+' : '-';
		p = textAppendUInt(p, b > 0 ? b : -b);
	}
	return s_szEffect;
}

static UBYTE talk(UBYTE ubSit) {
	if(ubSit == INT_NONE || ubSit >= TALK_INTERVIEW_COUNT) {
		return 0;
	}
	s_ubTalkSit = ubSit;
	talkInterview(ubSit, s_sCareer.sP.szName, s_szVenue, onAnswer);
	return 1;
}

static const char *onEventChoice(UBYTE ubAnswer) {
	if(s_sWeekEvt.hasChoice) {
		eventChoose(&s_sCareer, &s_sWeekEvt, ubAnswer);
		UBYTE ubSit = interviewPickEvent(&s_sCareer, s_sWeekEvt.ubId, ubAnswer);
		if(ubSit != INT_NONE) {
			s_ubPendingTalk = ubSit;   // shown after the event screen (POST_WEEK)
		}
	}
	return 0;
}

static void showWeekEvent(const tEventRes *pE) {
	char szA[NAME_LEN], szB[16];
	szA[0] = '\0';
	szB[0] = '\0';
	if(pE->ubId == EVT_DSQ_RIVAL_SUIT) {
		careerRivalName(&s_sCareer, (UWORD)pE->lArg0, szA);
	}
	else {
		textAppend(szA, s_sCareer.sP.szName);
	}
	// money-like argument for the texts that use {1}
	LONG lAmount = pE->ubId == EVT_SPONSOR_OFFER ? pE->lArg1 :
		(pE->ubId == EVT_FAN_CLUB ? pE->lArg1 : pE->lArg0);
	if(lAmount < 0) {
		lAmount = -lAmount;
	}
	textAppendUInt(szB, (ULONG)lAmount);
	talkEvent(pE->ubId, szA, szB, onEventChoice);
}

//-------------------------------------------------------------------- hub

enum {
	HUB_COMPETE, HUB_SIMULATE, HUB_TRAINING, HUB_SHOP, HUB_STANDINGS,
	HUB_PROFILE, HUB_CALENDAR, HUB_SAVE_QUIT, HUB_SEASON_END,
};
static UBYTE s_ubHubSel;
static char s_szHubTitle[48];

static void startEvent(UBYTE isSimulate);

static void hubEnter(void) {
	const tCareer *pC = &s_sCareer;
	const tPlayer *pP = &pC->sP;
	uiClear();
	uiBackdrop();
	char sz[80], szA[12], szB[12];
	// top line: name, flag, age, season / year
	uiFlag(10, 6, nationCode(pP->ubNation));
	uiText(26, 4, pP->szName, UIC_WHITE);
	textAppendUInt(szA, pC->ubSeason);
	{
		// "2000/01"
		UWORD uwY = CAREER_START_YEAR + pC->ubSeason - 1;
		char *q = textAppendUInt(szB, uwY);
		*q++ = '/';
		UWORD uwN = (uwY + 1) % 100;
		*q++ = '0' + uwN / 10;
		*q++ = '0' + uwN % 10;
		*q = '\0';
	}
	langFormat(sz, sizeof(sz), STR_CAR_HUB_SEASON, szA, szB, 0, 0);
	uiTextR(UI_W - 8, 4, sz, UIC_TEXT);
	textAppendUInt(szA, pP->ubAge);
	langFormat(sz, sizeof(sz), STR_CAR_AGE_TIER, szA, tierName(pP->ubTier), 0, 0);
	uiText(26, 15, sz, UIC_DIM);
	char *p = appendMoney(sz, pP->lMoney);
	*p = '\0';
	uiTextR(UI_W - 8, 15, sz, UIC_GREEN);
	uiRect(8, 27, UI_W - 16, 1, UIC_ACCENT);
	UBYTE isEvent = pC->eState == CST_EVENT && careerEventInfo(pC, &s_sEv);
	if(isEvent) {
		// next event card
		uiPanel(8, 32, UI_W - 16, 50);
		eventTitle(s_szHubTitle, sizeof(s_szHubTitle), &s_sEv);
		uiText(14, 34, s_szHubTitle, UIC_ACCENT);
		textAppendUInt(szA, s_sEv.ubNo);
		textAppendUInt(szB, s_sEv.ubTotal);
		langFormat(sz, sizeof(sz), STR_CAR_HUB_EVENT_N, szA, szB, 0, 0);
		uiTextR(UI_W - 14, 34, sz, UIC_DIM);
		uiFlag(14, 48, nationCode(s_sEv.ubVenueNation));
		uiTextBig(30, 44, s_sEv.szVenue, UIC_WHITE);
		const tHill *pH = &g_pHills[s_sEv.sCal.ubHill];
		p = textAppend(sz, kindName(s_sEv.sCal.ubKind));
		p = textAppend(p, "  K");
		p = textAppendUInt(p, pH->sInfo.fK >> 16);
		p = textAppend(p, " HS");
		textAppendUInt(p, pH->sInfo.fHs >> 16);
		uiText(14, 68, sz, UIC_TEXT);
		if(!s_sEv.isPlayerStarting) {
			uiTextR(UI_W - 14, 68, S(STR_CAR_NOT_SELECTED), UIC_RED);
		}
		else if(s_sEv.isHome) {
			uiTextR(UI_W - 14, 68, S(STR_CAR_HOME), UIC_YELLOW);
		}
		textAppendMax(s_szVenue, s_sEv.szVenue, 31);
	}
	uiListInit(&s_sList, 60, 92, 200, 8);
	if(isEvent) {
		uiListAdd(&s_sList, S(s_sEv.isPlayerStarting ? STR_CAR_COMPETE : STR_CAR_WATCH_EVENT), 0, UI_ITEM_ACCENT, HUB_COMPETE);
		uiListAdd(&s_sList, S(STR_CAR_SIMULATE), 0, 0, HUB_SIMULATE);
	}
	else {
		uiListAdd(&s_sList, S(STR_CAR_SEASON_CLOSE), 0, UI_ITEM_ACCENT, HUB_SEASON_END);
	}
	uiListAdd(&s_sList, S(STR_CAR_TRAINING), 0, 0, HUB_TRAINING);
	uiListAdd(&s_sList, S(STR_CAR_EQUIPMENT), 0, 0, HUB_SHOP);
	uiListAdd(&s_sList, S(STR_CAR_STANDINGS), 0, 0, HUB_STANDINGS);
	uiListAdd(&s_sList, S(STR_CAR_PROFILE), 0, 0, HUB_PROFILE);
	uiListAdd(&s_sList, S(STR_CAR_CALENDAR), 0, 0, HUB_CALENDAR);
	uiListAdd(&s_sList, S(STR_CAR_SAVE_QUIT), 0, 0, HUB_SAVE_QUIT);
	s_sList.ubSel = s_ubHubSel < s_sList.ubCount ? s_ubHubSel : 0;
	uiPanel(56, 88, 208, s_sList.ubCount * UI_ROW_H + 8);
	uiListDraw(&s_sList);
	// standing line
	tCareerStand sTop[1];
	(void)sTop;
	textAppendUInt(szA, pP->uwPts);
	textAppendUInt(szB, pP->ubWins);
	langFormat(sz, sizeof(sz), STR_CAR_HUB_POINTS, szA, szB, 0, 0);
	uiTextC(UI_W / 2, 194, sz, UIC_TEXT, 0);
	uiFooter(S(STR_FOOTER_NAV));
}

static void hubLoop(void) {
	tUiEv e = uiListInput(&s_sList, uiPoll());
	s_ubHubSel = s_sList.ubSel;
	if(e == UI_BACK) {
		// a second failed attempt leaves anyway (write-protected disk):
		// the player has seen the warning once
		if(careerSaveNow() || s_isSaveRetry) {
			s_isSaveRetry = 0;
			screenPop();
		}
		else {
			s_isSaveRetry = 1;
			menuMessage(S(STR_MENU_CAREER), S(STR_SAVE_FAILED));
		}
		return;
	}
	if(e != UI_OK) {
		return;
	}
	switch(uiListTag(&s_sList)) {
		case HUB_COMPETE: startEvent(0); break;
		case HUB_SIMULATE: startEvent(1); break;
		case HUB_TRAINING: s_szEffect[0] = '\0'; screenPush(&s_sScreenTrain); break;
		case HUB_SHOP: screenPush(&s_sScreenShop); break;
		case HUB_STANDINGS: screenPush(&s_sScreenStand); break;
		case HUB_PROFILE: screenPush(&s_sScreenProfile); break;
		case HUB_CALENDAR: screenPush(&s_sScreenCal); break;
		case HUB_SAVE_QUIT:
			if(careerSaveNow() || s_isSaveRetry) {
				s_isSaveRetry = 0;
				screenPop();
			}
			else {
				s_isSaveRetry = 1;
				menuMessage(S(STR_MENU_CAREER), S(STR_SAVE_FAILED));
			}
			break;
		case HUB_SEASON_END:
			careerEndSeason(&s_sCareer, &s_sSum);
			s_ubPostStep = POST_SEASON;
			screenPush(&s_sScreenSeason);
			break;
	}
}

// After each step of the post-event chain the hub resumes and pushes the
// next one: results -> interview -> letter -> random event -> save
static void hubResume(void) {
	switch(s_ubPostStep) {
		case POST_SHOW_RESULTS:
			s_ubPostStep = POST_RESULTS;
			screenPush(&s_sScreenResults);
			return;
		case POST_RESULTS:
			s_ubPostStep = POST_INTERVIEW;
			if(talk(interviewPick(&s_sCareer, &s_sRes))) {
				return;
			}
			// fall through
		case POST_INTERVIEW:
			s_ubPostStep = POST_LETTER;
			if(s_sRes.isCallup || s_sRes.isDropped) {
				s_isLetterCallup = s_sRes.isCallup;
				screenPush(&s_sScreenLetter);
				return;
			}
			// fall through
		case POST_LETTER:
			s_ubPostStep = POST_WEEK;
			s_ubPendingTalk = INT_NONE;
			if(s_sCareer.eState == CST_EVENT) {
				eventsRollWeek(&s_sCareer, &s_sWeekEvt);
				if(s_sWeekEvt.ubId != EVT_NONE) {
					showWeekEvent(&s_sWeekEvt);
					return;
				}
			}
			// fall through
		case POST_WEEK:
			s_ubPostStep = POST_DONE;
			if(s_ubPendingTalk != INT_NONE) {
				UBYTE ubSit = s_ubPendingTalk;
				s_ubPendingTalk = INT_NONE;
				if(talk(ubSit)) {
					return;
				}
			}
			// fall through
		case POST_DONE:
			s_ubPostStep = POST_NONE;
			autoSave();
			break;
		case POST_SEASON:
			s_ubPostStep = POST_SEASON_TALK;
			if(talk(interviewPickSeason(&s_sCareer, &s_sSum))) {
				return;
			}
			// fall through
		case POST_SEASON_TALK:
			s_ubPostStep = POST_NONE;
			autoSave();
			if(s_sCareer.eState == CST_RETIRED) {
				screenReplace(&s_sScreenRetire);
				return;
			}
			break;
		default:
			break;
	}
	hubEnter();
	if(s_isSaveFailMsg) {
		s_isSaveFailMsg = 0;
		menuMessage(S(STR_MENU_CAREER), S(STR_SAVE_FAILED));
	}
}

static const tScreen s_sScreenHub = {.cbEnter = hubEnter, .cbLoop = hubLoop, .cbResume = hubResume};

//---------------------------------------------------------- run an event

static void onPlayerResult(UBYTE ubEntry, const tJumpOutcome *pOut) {
	(void)ubEntry;
	(void)pOut;
}

static void onCompDone(void) {
	careerFinishEvent(&s_sCareer, &g_sComp, &s_sRes);
	s_ubPostStep = POST_SHOW_RESULTS;   // hubResume pushes the results
}

static void startEvent(UBYTE isSimulate) {
	careerEventInfo(&s_sCareer, &s_sEv);
	textAppendMax(s_szVenue, s_sEv.szVenue, 31);
	if(isSimulate) {
		careerSimulateEvent(&s_sCareer, 0, &s_sRes);
		s_ubPostStep = POST_RESULTS;
		screenPush(&s_sScreenResults);
		return;
	}
	careerBuildComp(&s_sCareer, &g_sComp);
	hillSelect(g_sComp.sDef.ubHill);
	tCompRun sRun = {
		.szTitle = s_szHubTitle, .szSub = s_sEv.szVenue, .szPlayerName = s_sCareer.sP.szName,
		.ubWatchLast = 3, .ubRecordMode = 2,
		.cbPlayerResult = onPlayerResult, .cbDone = onCompDone,
	};
	compRunStart(&sRun);
}

//----------------------------------------------------------- start screen

enum {CS_CONTINUE, CS_NEW, CS_NAME, CS_NATION, CS_KIT, CS_LENGTH, CS_START, CS_BACK};

#define KIT_COUNT 6
static const UWORD s_pKits[KIT_COUNT][3] = {
	{0x9E2, 0x36D, 0xD31},   // lime / blue / red (default)
	{0xEEE, 0xD22, 0xD22},   // white / red
	{0xFC2, 0x222, 0xD22},   // gold / black / red
	{0xFD0, 0x24A, 0x24A},   // yellow / blue
	{0xD22, 0xEEE, 0x24A},   // red / white / blue
	{0xF80, 0x222, 0x2A4},   // orange / black / green
};
static const UBYTE s_pKitUi[KIT_COUNT][3] = {
	{UIC_GREEN, UIC_BLUE, UIC_RED}, {UIC_WHITE, UIC_RED, UIC_RED},
	{UIC_GOLD, UIC_BLACK, UIC_RED}, {UIC_YELLOW, UIC_BLUE, UIC_BLUE},
	{UIC_RED, UIC_WHITE, UIC_BLUE}, {UIC_ACCENT, UIC_BLACK, UIC_GREEN},
};
static UBYTE s_ubKit;
static UBYTE s_isShort;
static UBYTE s_ubStartSel;
static char s_szKitTxt[8];

static void startDraw(void) {
	uiClear();
	uiBackdrop();
	uiTitle(S(STR_MENU_CAREER));
	uiListInit(&s_sList, 40, 44, 240, 8);
	uiListAdd(&s_sList, S(STR_CAR_CONTINUE), 0, s_isLoaded ? UI_ITEM_ACCENT : UI_ITEM_DISABLED, CS_CONTINUE);
	uiListAdd(&s_sList, S(STR_SC_NAME), g_sConfig.szName, 0, CS_NAME);
	uiListAdd(&s_sList, S(STR_SC_NATION),
		g_sConfig.ubNation < g_ubNationCount ? g_pNations[g_sConfig.ubNation].szCode : "?", 0, CS_NATION);
	textAppendUInt(s_szKitTxt, s_ubKit + 1);
	uiListAdd(&s_sList, S(STR_CAR_KIT), s_szKitTxt, 0, CS_KIT);
	uiListAdd(&s_sList, S(STR_CAR_LENGTH), S(s_isShort ? STR_CAR_SHORT : STR_CAR_FULL), 0, CS_LENGTH);
	uiListAdd(&s_sList, S(STR_CAR_NEW), 0, s_isLoaded ? 0 : UI_ITEM_ACCENT, CS_START);
	uiListAdd(&s_sList, S(STR_BACK), 0, 0, CS_BACK);
	s_sList.ubSel = s_ubStartSel < s_sList.ubCount ? s_ubStartSel : 0;
	if(s_sList.pFlags[s_sList.ubSel] & UI_ITEM_DISABLED) {
		s_sList.ubSel = 1;
	}
	uiPanel(36, 40, 248, s_sList.ubCount * UI_ROW_H + 8);
	uiListDraw(&s_sList);
	// kit preview: three colour bars
	for(UBYTE i = 0; i < 3; ++i) {
		uiRect(120 + i * 30, 130, 26, 10, s_pKitUi[s_ubKit][i]);
	}
	uiTextWrap(36, 150, 248, S(STR_CAR_INTRO), UIC_DIM);
	uiFooter(S(STR_FOOTER_VALUE));
}

static void startEnter(void) {
	s_isLoaded = careerLoadNewest() && s_sCareer.eState != CST_RETIRED;
	s_ubStartSel = 0;
	startDraw();
}

static void startLoop(void) {
	tUiEv e = uiListInput(&s_sList, uiPoll());
	s_ubStartSel = s_sList.ubSel;
	UBYTE ubTag = uiListTag(&s_sList);
	if(e == UI_BACK) {
		screenPop();
		return;
	}
	if(e == UI_LEFT || e == UI_RIGHT) {
		BYTE d = e == UI_LEFT ? -1 : 1;
		if(ubTag == CS_NATION) {
			g_sConfig.ubNation = (g_sConfig.ubNation + g_ubNationCount + d) % g_ubNationCount;
		}
		else if(ubTag == CS_KIT) {
			s_ubKit = (s_ubKit + KIT_COUNT + d) % KIT_COUNT;
		}
		else if(ubTag == CS_LENGTH) {
			s_isShort = !s_isShort;
		}
		else {
			return;
		}
		startDraw();
		return;
	}
	if(e != UI_OK) {
		return;
	}
	switch(ubTag) {
		case CS_CONTINUE:
			s_ubPostStep = POST_NONE;
			screenReplace(&s_sScreenHub);
			break;
		case CS_NAME:
			uiEditName(g_sConfig.szName, CFG_NAME_LEN, STR_SC_NAME);
			break;
		case CS_NATION:
			g_sConfig.ubNation = (g_sConfig.ubNation + 1) % g_ubNationCount;
			startDraw();
			break;
		case CS_KIT:
			s_ubKit = (s_ubKit + 1) % KIT_COUNT;
			startDraw();
			break;
		case CS_LENGTH:
			s_isShort = !s_isShort;
			startDraw();
			break;
		case CS_START:
			cfgSave();
			careerNew(&s_sCareer, ((ULONG)timerGet() << 16) ^ 0x41534A, g_sConfig.szName,
				g_sConfig.ubNation, s_pKits[s_ubKit], s_isShort);
			// above any career already on the disk: an older save with a
			// higher number must never win the next load
			s_sCareer.ulSeq = s_ulDiskSeq;
			autoSave();
			s_ubPostStep = POST_NONE;
			screenReplace(&s_sScreenHub);
			if(s_isSaveFailMsg) {
				s_isSaveFailMsg = 0;
				menuMessage(S(STR_MENU_CAREER), S(STR_SAVE_FAILED));
			}
			break;
		case CS_BACK:
			screenPop();
			break;
	}
}

const tScreen g_sScreenCareerStart = {.cbEnter = startEnter, .cbLoop = startLoop, .cbResume = startDraw};
