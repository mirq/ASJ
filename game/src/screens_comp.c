/* ASJ - competition runner: walks a tComp jump by jump. Rivals are
 * simulated (a ticker), the player's jumps and watched rivals run in 3D.
 * Shared by single competitions, team events and the career. */
#include "screens.h"
#include "lang.h"
#include "text.h"
#include "sfx.h"
#include "hill.h"
#include "roster.h"
#include "jump.h"

tComp g_sComp;

typedef enum tRunState {
	RUN_NEXT,          // ask compNext
	RUN_PLAYER_READY,  // "your jump" panel
	RUN_WATCH_OFFER,   // a top rival: watch or skip
	RUN_ROUND_END,     // standings after a round
	RUN_DONE,          // final results
} tRunState;

static tCompRun s_sRun;
static UBYTE s_eState;
static UBYTE s_ubEntry;            // jumper due
static UBYTE s_isFast;             // skip rivals until the player / round end
static UBYTE s_ubPace;
static UBYTE s_isWaitJump;         // a 3D jump is running (resume applies it)
static UBYTE s_ubLastEntry = 0xFF; // last jump shown in the ticker
static UBYTE s_ubTop;              // standings scroll
#define PACE_FRAMES 7
#define TABLE_Y 60
#define TABLE_ROWS 13
#define ROW_H 12

//------------------------------------------------------------------ helpers

static const char *nationCode(UBYTE ubNation) {
	return ubNation < g_ubNationCount ? g_pNations[ubNation].szCode : "???";
}

static const char *roundName(void) {
	const tComp *pC = &g_sComp;
	if(pC->sDef.isQuali && pC->ubRound == 0) {
		return S(STR_COMP_QUALI);
	}
	UBYTE ubMain = pC->ubRound - pC->ubFirstMain;
	UBYTE ubMains = pC->ubRoundCount - pC->ubFirstMain;
	if(ubMain + 1 == ubMains && ubMains > 1) {
		return S(STR_COMP_FINAL);
	}
	static char sz[24];
	char szN[4];
	textAppendUInt(szN, ubMain + 1);
	langFormat(sz, sizeof(sz), STR_COMP_ROUND, szN, 0, 0, 0);
	return sz;
}

static UBYTE isFinalRound(void) {
	const tComp *pC = &g_sComp;
	return pC->ubRound + 1 == pC->ubRoundCount;
}

static void header(void) {
	uiRect(0, 0, UI_W, TABLE_Y - 2, UIC_BG);
	uiTextC(UI_W / 2, 2, s_sRun.szTitle, UIC_WHITE, 1);
	char sz[64], szA[12], szB[12];
	const tHill *pH = &g_pHills[g_sComp.sDef.ubHill];
	char *p = textAppend(sz, s_sRun.szSub ? s_sRun.szSub : pH->szName);
	p = textAppend(p, "  K");
	p = textAppendUInt(p, pH->sInfo.fK >> 16);
	p = textAppend(p, " HS");
	textAppendUInt(p, pH->sInfo.fHs >> 16);
	uiTextC(UI_W / 2, 22, sz, UIC_DIM, 0);
	// round, gate, wind of the day
	textAppendUInt(szA, (UWORD)(20 + g_sComp.bGateNow));
	textAppendFix1(szB, g_sComp.sDef.sWind.fMean, 1);
	langFormat(sz, sizeof(sz), STR_COMP_GATE_WIND, szA, szB, 0, 0);
	uiText(8, 34, roundName(), UIC_ACCENT);
	uiTextR(UI_W - 8, 34, sz, UIC_TEXT);
	uiRect(8, 46, UI_W - 16, 1, UIC_BORDER);
	uiText(10, 48, "#", UIC_DIM);
	uiText(48, 48, S(STR_COMP_COL_NAME), UIC_DIM);
	uiTextR(250, 48, S(STR_COMP_COL_DIST), UIC_DIM);
	uiTextR(UI_W - 10, 48, S(STR_COMP_COL_PTS), UIC_DIM);
}

static void tableRowInd(UBYTE ubRow, const tCompStand *pS) {
	const tComp *pC = &g_sComp;
	const tCompEntry *pE = &pC->pEntry[pS->ubEntry];
	WORD wY = TABLE_Y + ubRow * ROW_H;
	UBYTE isMe = pE->sE.isPlayer;
	UBYTE ubCol = isMe ? UIC_ACCENT : UIC_TEXT;
	if(pS->ubRank <= 3 && s_eState == RUN_DONE) {
		ubCol = pS->ubRank == 1 ? UIC_GOLD : (pS->ubRank == 2 ? UIC_SILVER : UIC_BRONZE);
	}
	uiRect(6, wY, UI_W - 12, ROW_H, isMe ? UIC_SEL : (ubRow & 1 ? UIC_PANEL : UIC_BG));
	char sz[16];
	textAppendUInt(sz, pS->ubRank);
	uiTextR(24, wY + 1, sz, ubCol);
	uiFlag(30, wY + 3, nationCode(pE->sE.ubNation));
	uiText(48, wY + 1, pE->sE.szName, ubCol);
	// distance of the last jump in the current (or last) round
	UBYTE ubR = pC->ubRound;
	if(!(pE->pFlags[ubR] & CF_JUMPED) && ubR) {
		--ubR;
	}
	if(pE->pFlags[ubR] & CF_DSQ) {
		uiTextR(250, wY + 1, "DSQ", UIC_RED);
	}
	else if(pE->pFlags[ubR] & CF_JUMPED) {
		textAppendFix1(sz, pE->pDist[ubR], 0);
		uiTextR(250, wY + 1, sz, ubCol);
	}
	compFormatPts(sz, pS->fTotal);
	uiTextR(UI_W - 10, wY + 1, sz, ubCol);
}

static void tableRowTeam(UBYTE ubRow, UBYTE ubTeam) {
	const tComp *pC = &g_sComp;
	const tCompTeam *pT = &pC->pTeam[ubTeam];
	WORD wY = TABLE_Y + ubRow * ROW_H;
	UBYTE isMe = 0;
	for(UBYTE m = 0; m < pT->ubCount; ++m) {
		if(pC->pEntry[pT->pMember[m]].sE.isPlayer) {
			isMe = 1;
		}
	}
	UBYTE ubCol = isMe ? UIC_ACCENT : UIC_TEXT;
	uiRect(6, wY, UI_W - 12, ROW_H, isMe ? UIC_SEL : (ubRow & 1 ? UIC_PANEL : UIC_BG));
	char sz[16];
	textAppendUInt(sz, pT->ubRank);
	uiTextR(24, wY + 1, sz, ubCol);
	uiFlag(30, wY + 3, nationCode(pT->ubNation));
	uiText(48, wY + 1, nationCode(pT->ubNation), ubCol);
	compFormatPts(sz, pT->fTotal);
	uiTextR(UI_W - 10, wY + 1, sz, ubCol);
}

// Qualification: ranked by the qualification jump (the main-round totals
// are still 0); s_pQuali holds stand-like rows
static tCompStand s_pQuali[COMP_MAX_ENTRANTS];
static UBYTE s_ubQualiCount;

static UBYTE isQualiRound(void) {
	return g_sComp.sDef.isQuali && g_sComp.ubRound == 0;
}

static void qualiRank(void) {
	const tComp *pC = &g_sComp;
	s_ubQualiCount = 0;
	for(UBYTE i = 0; i < pC->ubEntryCount; ++i) {
		if(!(pC->pEntry[i].pFlags[0] & CF_JUMPED)) {
			continue;
		}
		tCompStand sS = {.ubEntry = i, .ubRank = 0, .fTotal = pC->pEntry[i].pPts[0]};
		UBYTE j = s_ubQualiCount++;
		while(j && s_pQuali[j - 1].fTotal < sS.fTotal) {
			s_pQuali[j] = s_pQuali[j - 1];
			--j;
		}
		s_pQuali[j] = sS;
	}
	for(UBYTE i = 0; i < s_ubQualiCount; ++i) {
		s_pQuali[i].ubRank = (i && s_pQuali[i].fTotal == s_pQuali[i - 1].fTotal) ?
			s_pQuali[i - 1].ubRank : i + 1;
	}
}

static void table(void) {
	const tComp *pC = &g_sComp;
	if(isQualiRound()) {
		qualiRank();
		uiRect(0, TABLE_Y, UI_W, TABLE_ROWS * ROW_H, UIC_BG);
		if(s_ubTop + TABLE_ROWS > s_ubQualiCount) {
			s_ubTop = s_ubQualiCount > TABLE_ROWS ? s_ubQualiCount - TABLE_ROWS : 0;
		}
		for(UBYTE i = 0; i < TABLE_ROWS && s_ubTop + i < s_ubQualiCount; ++i) {
			tableRowInd(i, &s_pQuali[s_ubTop + i]);
		}
		return;
	}
	uiRect(0, TABLE_Y, UI_W, TABLE_ROWS * ROW_H, UIC_BG);
	if(pC->sDef.eType == COMP_TEAM) {
		for(UBYTE i = 0; i < pC->ubTeamCount && i < TABLE_ROWS; ++i) {
			tableRowTeam(i, pC->pTeamStand[i]);
		}
		return;
	}
	if(s_ubTop + TABLE_ROWS > pC->ubStandCount) {
		s_ubTop = pC->ubStandCount > TABLE_ROWS ? pC->ubStandCount - TABLE_ROWS : 0;
	}
	for(UBYTE i = 0; i < TABLE_ROWS && s_ubTop + i < pC->ubStandCount; ++i) {
		tableRowInd(i, &pC->pStand[s_ubTop + i]);
	}
}

// Ticker: the last jump + who is next
static void ticker(void) {
	const tComp *pC = &g_sComp;
	WORD wY = TABLE_Y + TABLE_ROWS * ROW_H + 2;
	uiRect(0, wY, UI_W, UI_H - 13 - wY, UIC_BG);
	char sz[80], szD[12], szP[12], szR[6];
	if(s_ubLastEntry != 0xFF) {
		const tCompEntry *pE = &pC->pEntry[s_ubLastEntry];
		UBYTE ubR = pC->ubRound;
		if(!(pE->pFlags[ubR] & CF_JUMPED) && ubR) {
			--ubR;
		}
		if(pE->pFlags[ubR] & CF_DSQ) {
			langFormat(sz, sizeof(sz), STR_COMP_TICK_DSQ, pE->sE.szName, 0, 0, 0);
		}
		else {
			textAppendFix1(szD, pE->pDist[ubR], 0);
			compFormatPts(szP, pE->pPts[ubR]);
			UBYTE ubRank = compRankOf(pC, s_ubLastEntry);
			if(isQualiRound()) {
				qualiRank();
				for(UBYTE q = 0; q < s_ubQualiCount; ++q) {
					if(s_pQuali[q].ubEntry == s_ubLastEntry) {
						ubRank = s_pQuali[q].ubRank;
					}
				}
			}
			textAppendUInt(szR, ubRank);
			langFormat(sz, sizeof(sz), STR_COMP_TICK, pE->sE.szName, szD, szP, szR);
		}
		uiFlag(8, wY + 3, nationCode(pE->sE.ubNation));
		uiText(24, wY + 1, sz, pE->sE.isPlayer ? UIC_ACCENT : UIC_WHITE);
	}
	if(s_eState == RUN_NEXT || s_eState == RUN_PLAYER_READY || s_eState == RUN_WATCH_OFFER) {
		langFormat(sz, sizeof(sz), STR_COMP_NEXT, pC->pEntry[s_ubEntry].sE.szName, 0, 0, 0);
		uiText(24, wY + 12, sz, UIC_DIM);
	}
}

static void footer(void) {
	switch(s_eState) {
		case RUN_PLAYER_READY: uiFooter(S(STR_COMP_FOOT_PLAYER)); break;
		case RUN_WATCH_OFFER: uiFooter(S(STR_COMP_FOOT_WATCH)); break;
		case RUN_ROUND_END:
		case RUN_DONE: uiFooter(S(STR_COMP_FOOT_RESULTS)); break;
		default: uiFooter(S(STR_COMP_FOOT_RUN)); break;
	}
}

static void drawAll(void) {
	uiClear();
	header();
	table();
	ticker();
	footer();
}

static void panel(tStrId eTitle, const char *szLine) {
	uiPanel(50, 96, 220, 56);
	uiTextC(UI_W / 2, 100, S(eTitle), UIC_ACCENT, 1);
	uiTextC(UI_W / 2, 126, szLine, UIC_WHITE, 0);
	uiTextC(UI_W / 2, 138, S(STR_PRESS_FIRE), UIC_DIM, 0);
}

static void showPlayerReady(void) {
	char sz[48], szR[6], szP[12];
	const tComp *pC = &g_sComp;
	UBYTE ubLeader = compLeader(pC);
	sz[0] = '\0';
	fix16_t fLead = 0;
	if(isQualiRound()) {
		qualiRank();
		ubLeader = s_ubQualiCount ? s_pQuali[0].ubEntry : 0xFF;
		fLead = s_ubQualiCount ? s_pQuali[0].fTotal : 0;
	}
	else if(pC->ubStandCount) {
		fLead = pC->pStand[0].fTotal;
	}
	if(ubLeader != 0xFF && fLead > 0) {
		textAppendUInt(szR, compRankOf(pC, s_ubEntry));
		compFormatPts(szP, fLead);
		langFormat(sz, sizeof(sz), STR_COMP_LEADER, pC->pEntry[ubLeader].sE.szName, szP, 0, 0);
	}
	panel(STR_COMP_YOUR_JUMP, sz);
}

//--------------------------------------------------------------------- flow

static void runJump(UBYTE isWatch) {
	compPrepareJump(&g_sComp, s_ubEntry, &g_sJumpSetup);
	g_sJumpSetup.ubRecordMode = s_sRun.ubRecordMode;
	if(!isWatch && s_sRun.szPlayerName) {
		// player name on the HUD at the gate
		UBYTE i = 0;
		for(; i < JUMP_NAME_LEN - 1 && s_sRun.szPlayerName[i]; ++i) {
			g_sJumpSetup.szName[i] = s_sRun.szPlayerName[i];
		}
		g_sJumpSetup.szName[i] = '\0';
	}
	s_isWaitJump = 1;
	s_isFast = 0;
	menuRunJump();
}

static void runJump(UBYTE isWatch);

// One step of the competition. isWatch: the player asked to watch the next
// rival - a round end / the end is still handled normally (compNext reports
// them once only)
static void advanceEx(UBYTE isWatch) {
	UBYTE ubE = 0;
	UBYTE ubRoundBefore = g_sComp.ubRound;
	tCompNext eN = compNext(&g_sComp, &ubE);
	if(g_sComp.ubRound != ubRoundBefore) {
		header(); // a new round started
	}
	if(eN == COMP_NEXT_JUMP) {
		s_ubEntry = ubE;
		if(compIsPlayer(&g_sComp, ubE)) {
			s_eState = RUN_PLAYER_READY;
			sfxPlay(SFX_BEEP);
			ticker();
			footer();
			showPlayerReady();
			return;
		}
		if(isWatch) {
			runJump(1);
			return;
		}
		// the last N jumpers of the final round: offer to watch them
		UBYTE ubLeft = g_sComp.ubOrderCount - g_sComp.ubPos;
		if(
			s_sRun.ubWatchLast && !s_isFast && isFinalRound() &&
			g_sComp.sDef.eType == COMP_INDIVIDUAL && ubLeft <= s_sRun.ubWatchLast
		) {
			s_eState = RUN_WATCH_OFFER;
			ticker();
			footer();
			char sz[48];
			langFormat(sz, sizeof(sz), STR_COMP_WATCH_WHO, g_sComp.pEntry[ubE].sE.szName, 0, 0, 0);
			panel(STR_COMP_WATCH, sz);
			return;
		}
		s_eState = RUN_NEXT;
		compSimJump(&g_sComp, ubE);
		s_ubLastEntry = ubE;
		if(!s_isFast) {
			table();
			ticker();
		}
	}
	else if(eN == COMP_NEXT_ROUND_DONE) {
		s_eState = RUN_ROUND_END;
		s_isFast = 0;
		s_ubTop = 0;
		drawAll();
		sfxPlay(SFX_DING);
	}
	else {
		s_eState = RUN_DONE;
		s_isFast = 0;
		s_ubTop = 0;
		drawAll();
		sfxPlay(compRankOf(&g_sComp, s_sRun.ubPlayerEntry) == 1 ? SFX_JINGLE_WIN : SFX_DING);
	}
}

static void advance(void) {
	advanceEx(0);
}

static void enter(void) {
	s_eState = RUN_NEXT;
	s_isFast = 0;
	s_ubPace = 0;
	s_isWaitJump = 0;
	s_ubLastEntry = 0xFF;
	s_ubTop = 0;
	compUpdateStandings(&g_sComp);
	drawAll();
}

static void resume(void) {
	if(s_isWaitJump) {
		s_isWaitJump = 0;
		tJumpOutcome sOut = g_sJumpOutcome;
		UBYTE isPlayer = compIsPlayer(&g_sComp, s_ubEntry);
		UBYTE isApplied = 0;
		if(!sOut.isDone || sOut.isAborted) {
			if(isPlayer) {
				// the player left the jump (Esc): did not start = DSQ
				UBYTE *p = (UBYTE*)&sOut;
				for(UWORD i = 0; i < sizeof(sOut); ++i) {
					p[i] = 0;
				}
				sOut.isDone = 1;
				sOut.isDsq = 1;
				sOut.eLand = LAND_NONE;
			}
			else {
				// stopped watching a rival: his jump is simulated
				compSimJump(&g_sComp, s_ubEntry);
				isApplied = 1;
			}
		}
		if(!isApplied && !compApplyOutcome(&g_sComp, s_ubEntry, &sOut)) {
			// not the jumper due (should not happen): keep the event going
			compSimJump(&g_sComp, s_ubEntry);
		}
		s_ubLastEntry = s_ubEntry;
		s_eState = RUN_NEXT;
		drawAll();
		if(isPlayer && s_sRun.cbPlayerResult) {
			s_sRun.cbPlayerResult(s_ubEntry, &sOut); // may push an interview
		}
		return;
	}
	drawAll();
	if(s_eState == RUN_PLAYER_READY) {
		showPlayerReady();
	}
}

static void loop(void) {
	tUiEv e = uiPoll();
	switch(s_eState) {
		case RUN_NEXT:
			if(e == UI_OK) {
				s_isFast = 1;   // the rest of the rivals at once
			}
			else if(e == UI_RIGHT && g_sComp.eState != CS_DONE) {
				// watch the next rival in 3D (or the round end / the
				// player's turn, whichever comes next)
				advanceEx(1);
				return;
			}
			if(s_isFast) {
				// until the player, a watch offer or the round end
				for(UBYTE i = 0; i < 80 && s_isFast && s_eState == RUN_NEXT; ++i) {
					advance();
				}
				if(s_eState == RUN_NEXT) {
					table();
					ticker();
				}
			}
			else if(++s_ubPace >= PACE_FRAMES) {
				s_ubPace = 0;
				advance();
			}
			break;
		case RUN_PLAYER_READY:
			if(e == UI_OK) {
				runJump(0);
			}
			break;
		case RUN_WATCH_OFFER:
			if(e == UI_OK) {
				runJump(1);
			}
			else if(e == UI_BACK || e == UI_RIGHT || e == UI_LEFT) {
				compSimJump(&g_sComp, s_ubEntry);
				s_ubLastEntry = s_ubEntry;
				s_eState = RUN_NEXT;
				drawAll();
			}
			break;
		case RUN_ROUND_END:
		case RUN_DONE:
			if(e == UI_UP && s_ubTop) {
				--s_ubTop;
				table();
			}
			else if(e == UI_DOWN && s_ubTop + TABLE_ROWS < (isQualiRound() ? s_ubQualiCount : g_sComp.ubStandCount)) {
				++s_ubTop;
				table();
			}
			else if(e == UI_OK) {
				if(s_eState == RUN_DONE) {
					// the owner consumes g_sComp BEFORE its screen resumes
					// (its resume may build the next competition); cbDone
					// must not push screens - the owner's resume does that
					if(s_sRun.cbDone) {
						s_sRun.cbDone();
					}
					screenPop();
					return;
				}
				s_eState = RUN_NEXT;
				drawAll();
			}
			break;
	}
}

static const tScreen s_sScreenRun = {.cbEnter = enter, .cbLoop = loop, .cbResume = resume};

void compRunStart(const tCompRun *pRun) {
	s_sRun = *pRun;
	s_sRun.ubPlayerEntry = 0xFF;
	for(UBYTE i = 0; i < g_sComp.ubEntryCount; ++i) {
		if(g_sComp.pEntry[i].sE.isPlayer) {
			s_sRun.ubPlayerEntry = i;
		}
	}
	screenPush(&s_sScreenRun);
}
