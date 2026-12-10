/* ASJ - name editor, single competition (one or several hills = a tour)
 * and team competition setup + flow */
#include "screens.h"
#include <ace/managers/key.h>
#include <ace/managers/timer.h>
#include "lang.h"
#include "text.h"
#include "cfg.h"
#include "hill.h"
#include "roster.h"
#include "jump.h"
#include "sfx.h"
#include "interview.h"

//---------------------------------------------------------------- name edit

static char *s_pEdit;
static UBYTE s_ubEditMax;
static tStrId s_eEditTitle;

static void editDraw(void) {
	uiRect(40, 100, 240, 20, UIC_PANEL);
	uiText(48, 104, s_pEdit, UIC_WHITE);
	UWORD uwW = uiTextWidth(s_pEdit, 0);
	uiRect(48 + uwW + 2, 110, 5, 2, UIC_ACCENT);   // cursor
}

static void editEnter(void) {
	uiClear();
	uiTitle(S(s_eEditTitle));
	uiPanel(36, 96, 248, 28);
	editDraw();
	uiFooter(S(STR_EDIT_FOOT));
}

static void editLoop(void) {
	UBYTE ubLen = 0;
	while(s_pEdit[ubLen]) {
		++ubLen;
	}
	for(UBYTE k = 0; k < 0x48; ++k) {
		if(!keyUse(k)) {
			continue;
		}
		char c = (char)g_pToAscii[k];
		if(c == '\r') {
			if(ubLen) {
				sfxPlay(SFX_CONFIRM);
				screenPop();
			}
			return;
		}
		if(c == '\x1B') {
			screenPop();
			return;
		}
		if(c == '\b') {
			if(ubLen) {
				s_pEdit[--ubLen] = '\0';
				editDraw();
			}
			continue;
		}
		if(c >= 'a' && c <= 'z') {
			c -= 'a' - 'A';
		}
		UBYTE isOk = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '.';
		if(isOk && ubLen + 1 < s_ubEditMax && uiTextWidth(s_pEdit, 0) < 180) {
			s_pEdit[ubLen++] = c;
			s_pEdit[ubLen] = '\0';
			sfxPlay(SFX_TICK);
			editDraw();
		}
	}
	// joystick / mouse: fire or right button = done
	tUiEv e = uiPoll();
	if((e == UI_OK || e == UI_BACK) && ubLen) {
		screenPop();
	}
}

static const tScreen s_sScreenEdit = {.cbEnter = editEnter, .cbLoop = editLoop};

void uiEditName(char *szBuf, UBYTE ubMax, tStrId eTitle) {
	s_pEdit = szBuf;
	s_ubEditMax = ubMax;
	s_eEditTitle = eTitle;
	screenPush(&s_sScreenEdit);
}

//------------------------------------------------------------------ shared

#define TOUR_HILLS 4
#define HILL_NONE 0xFF

static tCompEntrant s_pEntrants[COMP_MAX_ENTRANTS];
static tTour s_sTour;
static UBYTE s_pHillSel[TOUR_HILLS] = {3, HILL_NONE, HILL_NONE, HILL_NONE};
static UBYTE s_ubFormat = 0;        // 0 quali + 2 rounds, 1 2 rounds, 2 1 round
static UBYTE s_ubField = 1;         // 0 = 30, 1 = 50
static UBYTE s_ubWatch = 2;         // 0 off, 1 = 3, 2 = 5, 3 = 10
static UBYTE s_ubWindDir = 2, s_ubWindStrength = 2, s_ubWindGusts = 1;
static const UBYTE s_pWatchN[4] = {0, 3, 5, 10};
static UBYTE s_ubStage;             // tour stage being run, 0xFF = idle
static UBYTE s_ubEra;               // 0 = the 2000/01 field, 1 = all-time legends at their peak

// Who takes part and how strong (roster.txt: skill in 2000/01 or at the
// debut, peak = the best years)
static UBYTE rosterIn(UWORD i) {
	return s_ubEra || g_pRoster[i].uwDebut <= 2000;
}

static UBYTE rosterSkill(UWORD i) {
	return s_ubEra ? g_pRoster[i].ubPeak : g_pRoster[i].ubSkill;
}
static UBYTE s_isTeam;
static UBYTE s_ubTeamGroup = 3;     // team: which group the player jumps in (0..3)
static UBYTE s_ubTeams = 1;         // 0 = 8 nations, 1 = 10, 2 = 12
static char s_szTitle[40];
static char s_szSub[40];
static UBYTE s_isTourShown;
static UBYTE s_ubLastRank;
static UBYTE s_ubFellOnce;
static UBYTE s_ubPendingTalk = INT_NONE;  // interview after the stage

static const char *playerName(void) {
	return g_sConfig.szName[0] ? g_sConfig.szName : "PLAYER";
}

static void copyName(char *pDst, const char *pSrc, UBYTE ubMax) {
	UBYTE i = 0;
	for(; pSrc[i] && i < ubMax - 1; ++i) {
		pDst[i] = pSrc[i];
	}
	pDst[i] = '\0';
}

// Roster sorted by skill (World Cup jumpers first), the player seeded by
// an assumed skill of 75 (about 25th of 50)
static UBYTE buildIndividual(UBYTE ubField) {
	static UWORD pIdx[256];
	UWORD uwN = 0;
	for(UWORD i = 0; i < g_uwRosterCount && uwN < 256; ++i) {
		if(rosterIn(i)) {
			pIdx[uwN++] = i;
		}
	}
	for(UWORD i = 1; i < uwN; ++i) {
		UWORD v = pIdx[i];
		UWORD j = i;
		while(j && rosterSkill(pIdx[j - 1]) < rosterSkill(v)) {
			pIdx[j] = pIdx[j - 1];
			--j;
		}
		pIdx[j] = v;
	}
	UBYTE ubCount = 0;
	UBYTE isPlaced = 0;
	for(UWORD i = 0; i < uwN && ubCount < ubField; ++i) {
		const tRosterEntry *pR = &g_pRoster[pIdx[i]];
		if(!isPlaced && (rosterSkill(pIdx[i]) < 75 || ubCount + 1 == ubField)) {
			tCompEntrant *pE = &s_pEntrants[ubCount++];
			pE->uwId = COMP_ID_PLAYER;
			pE->ubNation = g_sConfig.ubNation;
			pE->ubSkill = 75;
			pE->bForm = 0;
			pE->isPlayer = 1;
			pE->ubTeam = 0;
			copyName(pE->szName, playerName(), COMP_NAME_LEN);
			isPlaced = 1;
			if(ubCount >= ubField) {
				break;
			}
		}
		tCompEntrant *pE = &s_pEntrants[ubCount++];
		pE->uwId = pIdx[i];
		pE->ubNation = pR->ubNation;
		pE->ubSkill = rosterSkill(pIdx[i]);
		pE->bForm = 0;
		pE->isPlayer = 0;
		pE->ubTeam = 0;
		copyName(pE->szName, pR->szName, COMP_NAME_LEN);
	}
	return ubCount;
}

// Teams: the nations with at least 3 roster jumpers, strongest first; the
// player's nation always takes part, the player in his chosen group
static UBYTE buildTeams(UBYTE ubTeams) {
	UBYTE pNat[64];
	UWORD pStrength[64];
	UBYTE ubNat = 0;
	for(UBYTE n = 0; n < g_ubNationCount && ubNat < 64; ++n) {
		// strength = sum of the best 4 skills
		UBYTE pBest[4] = {0, 0, 0, 0};
		UBYTE ubMembers = 0;
		for(UWORD i = 0; i < g_uwRosterCount; ++i) {
			if(g_pRoster[i].ubNation != n || !rosterIn(i)) {
				continue;
			}
			++ubMembers;
			UBYTE ubS = rosterSkill(i);
			for(UBYTE b = 0; b < 4; ++b) {
				if(ubS > pBest[b]) {
					UBYTE t = pBest[b];
					pBest[b] = ubS;
					ubS = t;
				}
			}
		}
		UBYTE isMine = n == g_sConfig.ubNation;
		if(ubMembers >= 3 || (isMine && ubMembers >= 1)) {
			pNat[ubNat] = n;
			pStrength[ubNat] = pBest[0] + pBest[1] + pBest[2] + pBest[3] + (isMine ? 1000 : 0);
			++ubNat;
		}
	}
	// strongest first (the player's nation forced in by +1000, re-sorted below)
	for(UBYTE i = 1; i < ubNat; ++i) {
		UBYTE v = pNat[i];
		UWORD s = pStrength[i];
		UBYTE j = i;
		while(j && pStrength[j - 1] < s) {
			pNat[j] = pNat[j - 1];
			pStrength[j] = pStrength[j - 1];
			--j;
		}
		pNat[j] = v;
		pStrength[j] = s;
	}
	if(ubNat > ubTeams) {
		ubNat = ubTeams;
	}
	// seed order by real strength
	for(UBYTE i = 0; i < ubNat; ++i) {
		if(pStrength[i] >= 1000) {
			pStrength[i] -= 1000;
		}
	}
	for(UBYTE i = 1; i < ubNat; ++i) {
		UBYTE v = pNat[i];
		UWORD s = pStrength[i];
		UBYTE j = i;
		while(j && pStrength[j - 1] < s) {
			pNat[j] = pNat[j - 1];
			pStrength[j] = pStrength[j - 1];
			--j;
		}
		pNat[j] = v;
		pStrength[j] = s;
	}
	UBYTE ubCount = 0;
	for(UBYTE t = 0; t < ubNat; ++t) {
		UBYTE n = pNat[t];
		UBYTE isMine = n == g_sConfig.ubNation;
		// best 4 (or 3 + the player) of the nation, weakest first: group 1
		// starts with the weaker jumpers, the anchors jump last
		UWORD pPick[4];
		UBYTE ubPick = 0;
		UBYTE ubWant = isMine ? 3 : 4;
		for(UBYTE k = 0; k < ubWant; ++k) {
			WORD wBest = -1;
			for(UWORD i = 0; i < g_uwRosterCount; ++i) {
				if(g_pRoster[i].ubNation != n || !rosterIn(i)) {
					continue;
				}
				UBYTE isTaken = 0;
				for(UBYTE q = 0; q < ubPick; ++q) {
					if(pPick[q] == i) isTaken = 1;
				}
				if(!isTaken && (wBest < 0 || rosterSkill(i) > rosterSkill(wBest))) {
					wBest = i;
				}
			}
			if(wBest >= 0) {
				pPick[ubPick++] = wBest;
			}
		}
		// order: weakest first
		UBYTE ubSlots = isMine ? ubPick + 1 : ubPick;
		UBYTE ubPlayerSlot = isMine ? (s_ubTeamGroup < ubSlots ? s_ubTeamGroup : ubSlots - 1) : 0xFF;
		UBYTE ubNext = ubPick;   // pick list is strongest first: walk backwards
		for(UBYTE slot = 0; slot < ubSlots && ubCount < COMP_MAX_ENTRANTS; ++slot) {
			tCompEntrant *pE = &s_pEntrants[ubCount++];
			pE->ubTeam = t;
			pE->ubNation = n;
			pE->bForm = 0;
			if(slot == ubPlayerSlot) {
				pE->uwId = COMP_ID_PLAYER;
				pE->ubSkill = 75;
				pE->isPlayer = 1;
				copyName(pE->szName, playerName(), COMP_NAME_LEN);
			}
			else {
				UWORD i = pPick[--ubNext];
				pE->uwId = i;
				pE->ubSkill = rosterSkill(i);
				pE->isPlayer = 0;
				copyName(pE->szName, g_pRoster[i].szName, COMP_NAME_LEN);
			}
		}
	}
	return ubCount;
}

static UBYTE stageCount(void) {
	UBYTE n = 0;
	for(UBYTE i = 0; i < TOUR_HILLS; ++i) {
		if(s_pHillSel[i] != HILL_NONE) {
			++n;
		}
	}
	return n;
}

static UBYTE stageHill(UBYTE ubStage) {
	UBYTE n = 0;
	for(UBYTE i = 0; i < TOUR_HILLS; ++i) {
		if(s_pHillSel[i] != HILL_NONE) {
			if(n == ubStage) {
				return s_pHillSel[i];
			}
			++n;
		}
	}
	return 0;
}

static void onPlayerResult(UBYTE ubEntry, const tJumpOutcome *pOut) {
	(void)ubEntry;
	if(pOut->isHillRecord) {
		talkInterview(INT_HILL_RECORD, playerName(), s_szSub, 0);
	}
	else if(pOut->eLand == LAND_FALL && !s_ubFellOnce) {
		s_ubFellOnce = 1;
		talkInterview(INT_FALL, playerName(), s_szSub, 0);
	}
}

static void onCompDone(void) {
	if(!s_isTeam) {
		tourAdd(&s_sTour, &g_sComp);
	}
	// the player's final rank: a winner / podium interview
	s_ubLastRank = 0;
	for(UBYTE i = 0; i < g_sComp.ubEntryCount; ++i) {
		if(g_sComp.pEntry[i].sE.isPlayer) {
			s_ubLastRank = compRankOf(&g_sComp, i);
		}
	}
	if(s_isTeam) {
		for(UBYTE t = 0; t < g_sComp.ubTeamCount; ++t) {
			if(g_sComp.pTeam[t].ubNation == g_sConfig.ubNation) {
				s_ubLastRank = g_sComp.pTeam[t].ubRank;
			}
		}
		if(s_ubLastRank == 1) {
			s_ubPendingTalk = INT_TEAM_WIN;
		}
		else if(s_ubLastRank && s_ubLastRank <= 3) {
			s_ubPendingTalk = INT_TEAM_PODIUM;
		}
	}
	else if(s_ubLastRank == 1) {
		s_ubPendingTalk = INT_WIN;
	}
	else if(s_ubLastRank && s_ubLastRank <= 3) {
		s_ubPendingTalk = INT_PODIUM;
	}
	++s_ubStage;
	// the interview and the next stage start from this screen's resume
}

static void startStage(void) {
	tCompDef sDef;
	UBYTE ubHill = stageHill(s_ubStage);
	hillSelect(ubHill);
	sDef.eType = s_isTeam ? COMP_TEAM : COMP_INDIVIDUAL;
	sDef.ubHill = ubHill;
	sDef.ubRounds = s_isTeam ? 2 : (s_ubFormat == 2 ? 1 : 2);
	sDef.isQuali = !s_isTeam && s_ubFormat == 0;
	sDef.ubPreQual = 10;
	sDef.ubFieldMax = s_ubField ? 50 : 30;
	sDef.ubCut = s_ubField ? 30 : 20;
	sDef.ubTeamFinalists = 8;
	sDef.ubDsqPermille = 4;
	sDef.isWindComp = 1;
	sDef.ubCancelRound = 0;
	sDef.isForceGateChange = 0;
	sDef.ulSeed = ((ULONG)timerGet() << 8) ^ (s_ubStage * 7919);
	tJumpSetup sTmp;
	jumpSetupDefault(&sTmp);
	windSetupApply(s_ubWindDir, s_ubWindStrength, s_ubWindGusts, &sTmp);
	sDef.sWind = sTmp.sWind;
	if(sTmp.isRandomWind) {
		// random: a mean for the day within the strength
		WORD wR = (WORD)(timerGet() % 201) - 100;
		sDef.sWind.fMean = (sTmp.fRandomWindMax / 100) * wR;
	}
	jumperModsNeutral(&sDef.sPlayerMods);
	for(UBYTE i = 0; i < 3; ++i) {
		sDef.pKit[i] = g_pJumperKitDefault[i];
	}
	UBYTE ubCount = s_isTeam ?
		buildTeams((UBYTE)(8 + s_ubTeams * 2)) :
		buildIndividual(sDef.isQuali ? 64 : sDef.ubFieldMax);
	compInit(&g_sComp, &sDef, s_pEntrants, ubCount);
	// title: "STAGE 2/4" for tours
	UBYTE ubStages = stageCount();
	if(ubStages > 1 && !s_isTeam) {
		char szA[4], szB[4];
		textAppendUInt(szA, s_ubStage + 1);
		textAppendUInt(szB, ubStages);
		langFormat(s_szTitle, sizeof(s_szTitle), STR_SC_STAGE, szA, szB, 0, 0);
	}
	else {
		textAppendMax(s_szTitle, S(s_isTeam ? STR_MENU_TEAM : STR_MENU_SINGLE), 40);
	}
	textAppend(s_szSub, g_pHills[ubHill].szName);
	tCompRun sRun = {
		.szTitle = s_szTitle, .szSub = s_szSub, .szPlayerName = playerName(),
		.ubWatchLast = s_pWatchN[s_ubWatch], .ubRecordMode = 1,
		.cbPlayerResult = onPlayerResult, .cbDone = onCompDone,
	};
	compRunStart(&sRun);
}

//--------------------------------------------------------- tour standings

static UBYTE s_ubTourTop;

static void tourDraw(void) {
	uiClear();
	uiTitle(S(STR_SC_TOUR_RESULTS));
	for(UBYTE i = 0; i < 15 && s_ubTourTop + i < s_sTour.ubCount; ++i) {
		const tTourRow *pR = &s_sTour.pRow[s_ubTourTop + i];
		WORD wY = 40 + i * 12;
		UBYTE ubCol = pR->isPlayer ? UIC_ACCENT :
			(pR->ubRank == 1 ? UIC_GOLD : (pR->ubRank == 2 ? UIC_SILVER : (pR->ubRank == 3 ? UIC_BRONZE : UIC_TEXT)));
		uiRect(6, wY, UI_W - 12, 12, pR->isPlayer ? UIC_SEL : (i & 1 ? UIC_PANEL : UIC_BG));
		char sz[16];
		textAppendUInt(sz, pR->ubRank);
		uiTextR(24, wY + 1, sz, ubCol);
		uiFlag(30, wY + 3, pR->ubNation < g_ubNationCount ? g_pNations[pR->ubNation].szCode : "???");
		uiText(48, wY + 1, pR->szName, ubCol);
		compFormatPts(sz, pR->fTotal);
		uiTextR(UI_W - 10, wY + 1, sz, ubCol);
	}
	uiFooter(S(STR_COMP_FOOT_RESULTS));
}

static void tourLoop(void) {
	tUiEv e = uiPoll();
	if(e == UI_UP && s_ubTourTop) {
		--s_ubTourTop;
		tourDraw();
	}
	else if(e == UI_DOWN && s_ubTourTop + 15 < s_sTour.ubCount) {
		++s_ubTourTop;
		tourDraw();
	}
	else if(e == UI_OK || e == UI_BACK) {
		screenPop();
	}
}

static void tourEnter(void) {
	s_ubTourTop = 0;
	tourDraw();
	sfxPlay(SFX_JINGLE_PODIUM);
}

static const tScreen s_sScreenTour = {.cbEnter = tourEnter, .cbLoop = tourLoop};

//------------------------------------------------------------- setup screen

enum {
	SC_START, SC_NAME, SC_NATION, SC_HILL1, SC_HILL2, SC_HILL3, SC_HILL4,
	SC_FORMAT, SC_FIELD, SC_WIND, SC_STRENGTH, SC_GUSTS, SC_WATCH,
	SC_GROUP, SC_TEAMS, SC_ERA,
};

static tUiList s_sList;
static UBYTE s_ubSel;
static char s_pHillTxt[TOUR_HILLS][28];
static char s_szWindTxt[24], s_szStrTxt[12], s_szGustTxt[24], s_szGroup[8], s_szTeams[8];

static const char *hillText(UBYTE ubSlot) {
	UBYTE h = s_pHillSel[ubSlot];
	if(h == HILL_NONE) {
		return "-";
	}
	char *p = textAppend(s_pHillTxt[ubSlot], g_pHills[h].szName);
	p = textAppend(p, " K");
	textAppendUInt(p, g_pHills[h].sInfo.fK >> 16);
	return s_pHillTxt[ubSlot];
}

static void setupBuild(void) {
	uiClear();
	uiTitle(S(s_isTeam ? STR_MENU_TEAM : STR_MENU_SINGLE));
	textAppendMax(s_szWindTxt, windDirName(s_ubWindDir), 23);
	windStrengthText(s_szStrTxt, s_ubWindStrength);
	textAppendMax(s_szGustTxt, windGustName(s_ubWindGusts), 23);
	textAppendUInt(s_szGroup, s_ubTeamGroup + 1);
	textAppendUInt(s_szTeams, 8 + s_ubTeams * 2);
	static const tStrId pFormat[3] = {STR_SC_FMT_QUALI, STR_SC_FMT_2, STR_SC_FMT_1};
	static const tStrId pWatch[4] = {STR_OFF, STR_SC_WATCH_3, STR_SC_WATCH_5, STR_SC_WATCH_10};
	uiListInit(&s_sList, 24, 38, 272, 15);
	uiListAdd(&s_sList, S(STR_TRAIN_START), 0, UI_ITEM_ACCENT, SC_START);
	uiListAdd(&s_sList, S(STR_SC_NAME), playerName(), 0, SC_NAME);
	uiListAdd(&s_sList, S(STR_SC_NATION),
		g_sConfig.ubNation < g_ubNationCount ? g_pNations[g_sConfig.ubNation].szCode : "?", 0, SC_NATION);
	uiListAdd(&s_sList, S(STR_SC_ERA), S(s_ubEra ? STR_SC_ERA_LEGENDS : STR_SC_ERA_2000), 0, SC_ERA);
	uiListAdd(&s_sList, S(STR_SC_HILL1), hillText(0), 0, SC_HILL1);
	if(!s_isTeam) {
		uiListAdd(&s_sList, S(STR_SC_HILL2), hillText(1), 0, SC_HILL2);
		uiListAdd(&s_sList, S(STR_SC_HILL3), hillText(2), 0, SC_HILL3);
		uiListAdd(&s_sList, S(STR_SC_HILL4), hillText(3), 0, SC_HILL4);
		uiListAdd(&s_sList, S(STR_SC_FORMAT), S(pFormat[s_ubFormat]), 0, SC_FORMAT);
		uiListAdd(&s_sList, S(STR_SC_FIELD), s_ubField ? "50" : "30", 0, SC_FIELD);
	}
	else {
		uiListAdd(&s_sList, S(STR_SC_GROUP), s_szGroup, 0, SC_GROUP);
		uiListAdd(&s_sList, S(STR_SC_TEAMS), s_szTeams, 0, SC_TEAMS);
	}
	uiListAdd(&s_sList, S(STR_TRAIN_WIND), s_szWindTxt, 0, SC_WIND);
	uiListAdd(&s_sList, S(STR_WIND_STRENGTH), s_szStrTxt, 0, SC_STRENGTH);
	uiListAdd(&s_sList, S(STR_WIND_GUSTS), s_szGustTxt, 0, SC_GUSTS);
	if(!s_isTeam) {
		uiListAdd(&s_sList, S(STR_SC_WATCH), S(pWatch[s_ubWatch]), 0, SC_WATCH);
	}
	s_sList.ubSel = s_ubSel < s_sList.ubCount ? s_ubSel : 0;
	uiPanel(20, 34, 280, s_sList.ubCount * UI_ROW_H + 8);
	s_sList.ubVisible = s_sList.ubCount;
	uiListDraw(&s_sList);
	uiFooter(S(STR_FOOTER_VALUE));
}

static UBYTE cycle(UBYTE v, UBYTE n, BYTE d) {
	return (UBYTE)((v + n + d) % n);
}

static void setupChange(BYTE d) {
	switch(uiListTag(&s_sList)) {
		case SC_NATION: g_sConfig.ubNation = cycle(g_sConfig.ubNation, g_ubNationCount, d); break;
		case SC_HILL1: s_pHillSel[0] = cycle(s_pHillSel[0], g_ubHillCount, d); break;
		case SC_HILL2: case SC_HILL3: case SC_HILL4: {
			UBYTE ubSlot = uiListTag(&s_sList) - SC_HILL1;
			// values: none, hill 0..n-1
			UBYTE v = s_pHillSel[ubSlot] == HILL_NONE ? 0 : s_pHillSel[ubSlot] + 1;
			v = cycle(v, g_ubHillCount + 1, d);
			s_pHillSel[ubSlot] = v ? v - 1 : HILL_NONE;
		} break;
		case SC_FORMAT: s_ubFormat = cycle(s_ubFormat, 3, d); break;
		case SC_FIELD: s_ubField ^= 1; break;
		case SC_WIND: s_ubWindDir = cycle(s_ubWindDir, WIND_DIR_COUNT, d); break;
		case SC_STRENGTH: s_ubWindStrength = cycle(s_ubWindStrength, WIND_STRENGTH_MAX + 1, d); break;
		case SC_GUSTS: s_ubWindGusts = cycle(s_ubWindGusts, WIND_GUST_COUNT, d); break;
		case SC_WATCH: s_ubWatch = cycle(s_ubWatch, 4, d); break;
		case SC_GROUP: s_ubTeamGroup = cycle(s_ubTeamGroup, 4, d); break;
		case SC_TEAMS: s_ubTeams = cycle(s_ubTeams, 3, d); break;
		case SC_ERA: s_ubEra ^= 1; break;
		default: return;
	}
	setupBuild();
}

static void setupEnter(void) {
	s_ubStage = 0xFF;
	setupBuild();
}

static void setupResume(void) {
	if(s_ubPendingTalk != INT_NONE) {
		UBYTE ubSit = s_ubPendingTalk;
		s_ubPendingTalk = INT_NONE;
		talkInterview(ubSit, playerName(), s_szSub, 0);
		return;
	}
	if(s_ubStage != 0xFF) {
		// between the stages of a tour (or after the last one)
		UBYTE ubStages = s_isTeam ? 1 : stageCount();
		if(s_ubStage < ubStages) {
			startStage();
			return;
		}
		s_ubStage = 0xFF;
		if(ubStages > 1 && !s_isTourShown) {
			s_isTourShown = 1;
			tourRank(&s_sTour);
			screenPush(&s_sScreenTour);
			return;
		}
	}
	setupBuild();
}

static void setupLoop(void) {
	tUiEv e = uiListInput(&s_sList, uiPoll());
	s_ubSel = s_sList.ubSel;
	if(e == UI_LEFT || e == UI_RIGHT) {
		setupChange(e == UI_LEFT ? -1 : 1);
	}
	else if(e == UI_OK) {
		UBYTE ubTag = uiListTag(&s_sList);
		if(ubTag == SC_START) {
			cfgSave();
			tourInit(&s_sTour);
			s_ubStage = 0;
			s_isTourShown = 0;
			s_ubFellOnce = 0;
			s_ubPendingTalk = INT_NONE;
			startStage();
		}
		else if(ubTag == SC_NAME) {
			uiEditName(g_sConfig.szName, CFG_NAME_LEN, STR_SC_NAME);
		}
		else {
			setupChange(1);
		}
	}
	else if(e == UI_BACK) {
		cfgSave();
		screenPop();
	}
}

static void singleEnter(void) {
	s_isTeam = 0;
	setupEnter();
}

static void teamEnter(void) {
	s_isTeam = 1;
	setupEnter();
}

const tScreen g_sScreenCompSetup = {.cbEnter = singleEnter, .cbLoop = setupLoop, .cbResume = setupResume};
const tScreen g_sScreenTeamSetup = {.cbEnter = teamEnter, .cbLoop = setupLoop, .cbResume = setupResume};
