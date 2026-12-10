/* ASJ - replay studio: play / save the last jump, list, play and delete
 * saved replays (replays/RNNN.RPL) */
#include "screens.h"
#include "lang.h"
#include "text.h"
#include "hill.h"
#include "jump.h"
#include "fileio.h"
#include "sfx.h"

#define LIST_MAX 40
#define TAG_LAST 250
#define TAG_SAVE_LAST 251
#define TAG_BACK 252

static tUiList s_sList;
static char s_pFiles[LIST_MAX][16];
#define ROW_LEN 64
static char s_pRows[LIST_MAX][ROW_LEN];
static UBYTE s_ubFiles;
static UBYTE s_ubSel;
#define s_pBuf g_pReplayFile
static UBYTE s_isAsk;        // action panel open for a saved replay
static tUiList s_sAsk;

static void rowText(char *sz, const tReplay *pR, const char *szFile) {
	char *p = sz;
	// "R001 NAME HILL 123.5 M"
	for(UBYTE i = 0; i < 4 && szFile[i]; ++i) {
		*p++ = szFile[i];
	}
	*p++ = ' ';
	*p = '\0';
	const char *szHill = pR->ubHill < g_ubHillCount ? g_pHills[pR->ubHill].szName : "?";
	for(UBYTE i = 0; i < 15 && szHill[i]; ++i) {
		*p++ = szHill[i];
	}
	*p = '\0';
	p = textAppend(p, "  ");
	p = textAppendFix1(p, pR->fDistance, 0);
	p = textAppend(p, " ");
	p = textAppendMax(p, S(STR_UNIT_M), 40);
	if(pR->szName[0]) {
		// "R001 " 5 + hill <= 15 + 2 + "123.5 M" 8 + 2 + name <= 12 + NUL < ROW_LEN
		p = textAppend(p, "  ");
		for(UBYTE i = 0; i < 12 && pR->szName[i]; ++i) {
			*p++ = pR->szName[i];
		}
		*p = '\0';
	}
}

static void scan(void) {
	s_ubFiles = fileioListDir(REPLAY_DIR, s_pFiles, LIST_MAX);
	for(UBYTE i = 0; i < s_ubFiles; ++i) {
		char szPath[40];
		char *p = textAppend(szPath, REPLAY_DIR "/");
		textAppend(p, s_pFiles[i]);
		ULONG ulSize = fileioLoadInto(szPath, s_pBuf, REPLAY_FILE_MAX);
		// the playback buffer doubles as the header scratch (18 KB saved)
		if(replayDecodeHeader(&g_sReplayPlay, s_pBuf, ulSize)) {
			rowText(s_pRows[i], &g_sReplayPlay, s_pFiles[i]);
		}
		else {
			textAppend(textAppend(s_pRows[i], s_pFiles[i]), " ?");
		}
	}
}

static void draw(void) {
	uiClear();
	uiTitle(S(STR_RPL_TITLE));
	uiListInit(&s_sList, 16, 44, 288, 14);
	UBYTE isLast = g_sReplayRec.uwSteps && !g_sReplayRec.isOverflow && g_sReplayRec.fDistance;
	uiListAdd(&s_sList, S(STR_RPL_PLAY_LAST), 0, isLast ? UI_ITEM_ACCENT : UI_ITEM_DISABLED, TAG_LAST);
	uiListAdd(&s_sList, S(STR_RPL_SAVE_LAST), 0, isLast ? 0 : UI_ITEM_DISABLED, TAG_SAVE_LAST);
	for(UBYTE i = 0; i < s_ubFiles; ++i) {
		uiListAdd(&s_sList, s_pRows[i], 0, 0, i);
	}
	uiListAdd(&s_sList, S(STR_BACK), 0, 0, TAG_BACK);
	if(s_ubSel < s_sList.ubCount && !(s_sList.pFlags[s_ubSel] & UI_ITEM_DISABLED)) {
		s_sList.ubSel = s_ubSel;
		if(s_ubSel >= s_sList.ubVisible) {
			s_sList.ubTop = s_ubSel - s_sList.ubVisible + 1;
		}
	}
	uiPanel(12, 40, 296, 14 * UI_ROW_H + 8);
	uiListDraw(&s_sList);
	if(!s_ubFiles) {
		uiTextC(UI_W / 2, 210, S(STR_RPL_NONE), UIC_DIM, 0);
	}
	uiText(16, 224, S(STR_RPL_KEYS), UIC_DIM);
	uiFooter(S(STR_FOOTER_NAV));
}

static void enter(void) {
	s_isAsk = 0;
	scan();
	draw();
}

static void play(const tReplay *pR) {
	if(pR != &g_sReplayPlay) {
		// copy (the recorder would overwrite the source)
		g_sReplayPlay = *pR;
	}
	replayToSetup(&g_sReplayPlay, &g_sJumpSetup);
	menuRunJump();
}

static void openAsk(void) {
	s_isAsk = 1;
	uiPanel(90, 90, 140, 3 * UI_ROW_H + 8);
	uiListInit(&s_sAsk, 94, 94, 132, 3);
	uiListAdd(&s_sAsk, S(STR_RPL_PLAY), 0, UI_ITEM_ACCENT, 0);
	uiListAdd(&s_sAsk, S(STR_RPL_DELETE), 0, 0, 1);
	uiListAdd(&s_sAsk, S(STR_BACK), 0, 0, 2);
	uiListDraw(&s_sAsk);
}

static void loop(void) {
	if(s_isAsk) {
		tUiEv e = uiListInput(&s_sAsk, uiPoll());
		if(e == UI_BACK || (e == UI_OK && uiListTag(&s_sAsk) == 2)) {
			draw();
			s_isAsk = 0;
		}
		else if(e == UI_OK) {
			UBYTE ubFile = uiListTag(&s_sList);
			char szPath[40];
			textAppend(textAppend(szPath, REPLAY_DIR "/"), s_pFiles[ubFile]);
			if(uiListTag(&s_sAsk) == 0) {
				ULONG ulSize = fileioLoadInto(szPath, s_pBuf, REPLAY_FILE_MAX);
				if(replayDecode(&g_sReplayPlay, s_pBuf, ulSize)) {
					play(&g_sReplayPlay);
				}
				else {
					menuMessage(S(STR_RPL_TITLE), S(STR_RPL_BROKEN));
				}
			}
			else {
				fileioDelete(szPath);
				enter();
			}
		}
		return;
	}
	tUiEv e = uiListInput(&s_sList, uiPoll());
	s_ubSel = s_sList.ubSel;
	if(e == UI_BACK) {
		screenPop();
		return;
	}
	if(e != UI_OK) {
		return;
	}
	UBYTE ubTag = uiListTag(&s_sList);
	if(ubTag == TAG_BACK) {
		screenPop();
	}
	else if(ubTag == TAG_LAST) {
		play(&g_sReplayRec);
	}
	else if(ubTag == TAG_SAVE_LAST) {
		UBYTE isOk = jumpSaveReplay(&g_sReplayRec);
		scan();
		draw();
		menuMessage(S(STR_RPL_TITLE), S(isOk ? STR_SAVED : STR_SAVE_FAILED));
	}
	else {
		openAsk();
	}
}

const tScreen g_sScreenReplays = {.cbEnter = enter, .cbLoop = loop, .cbResume = enter};
