/* ASJ - menu state and screen stack */
#include "menu.h"
#include <ace/managers/state.h>
#include <ace/managers/system.h>
#include <ace/managers/key.h>
#include "game.h"
#include "jump.h"
#include "lang.h"
#include "cfg.h"
#include "sfx.h"
#include "jumper.h"
#include "records.h"

#define SCREEN_STACK 12

static const tScreen *s_pStack[SCREEN_STACK];
static UBYTE s_ubDepth;
static UBYTE s_isMessage;

static void enterTop(void) {
	uiInputReset();
	s_pStack[s_ubDepth - 1]->cbEnter();
}

static void resumeTop(void) {
	uiInputReset();
	const tScreen *pS = s_pStack[s_ubDepth - 1];
	(pS->cbResume ? pS->cbResume : pS->cbEnter)();
}

static void leaveTop(void) {
	const tScreen *pS = s_pStack[s_ubDepth - 1];
	if(pS->cbLeave) {
		pS->cbLeave();
	}
}

void screenPush(const tScreen *pScreen) {
	if(s_ubDepth >= SCREEN_STACK) {
		return;
	}
	s_pStack[s_ubDepth++] = pScreen;
	enterTop();
}

void screenPop(void) {
	if(s_ubDepth <= 1) {
		return;
	}
	leaveTop();
	--s_ubDepth;
	sfxPlay(SFX_BACK);
	resumeTop();
}

void screenReplace(const tScreen *pScreen) {
	if(!s_ubDepth) {
		screenPush(pScreen);
		return;
	}
	leaveTop();
	s_pStack[s_ubDepth - 1] = pScreen;
	enterTop();
}

void screenPopAll(void) {
	while(s_ubDepth > 1) {
		leaveTop();
		--s_ubDepth;
	}
	resumeTop();
}

void menuRunJump(void) {
	g_uwGameSpeed = g_sConfig.ubGameSpeed;
	statePush(g_pGameStateManager, &g_pGameStates[STATE_JUMP]);
}

void menuMessage(const char *szTitle, const char *szText) {
	uiPanel(40, 70, 240, 110);
	uiTextC(UI_W / 2, 74, szTitle, UIC_ACCENT, 1);
	uiTextWrap(50, 98, 220, szText, UIC_TEXT);
	uiTextC(UI_W / 2, 166, S(STR_PRESS_FIRE), UIC_DIM, 0);
	s_isMessage = 1;
	uiInputReset();
}

void gsMenuCreate(void) {
	uiCreate();
	sfxCreate();
	cfgLoad();
	sfxSetMaster(g_sConfig.ubSfx);
	g_uwGameSpeed = g_sConfig.ubGameSpeed;
	if(!langLoad((tLang)g_sConfig.ubLang)) {
		langLoad(LANG_EN);
	}
	uiLoad();
	systemUnuse();
	recordsLoad();
	s_ubDepth = 0;
	s_isMessage = 0;
	screenPush(&g_sScreenMain);
	if(!g_sConfig.isLangChosen) {
		screenPush(&g_sScreenLanguage);
	}
	sfxPlay(SFX_JINGLE_TITLE);
}

void gsMenuLoop(void) {
	if(s_isMessage) {
		tUiEv eEv = uiPoll();
		if(eEv == UI_OK || eEv == UI_BACK) {
			s_isMessage = 0;
			resumeTop();
		}
	}
	else if(s_ubDepth) {
		s_pStack[s_ubDepth - 1]->cbLoop();
	}
	uiFrameEnd();
}

void gsMenuSuspend(void) {
}

void gsMenuResume(void) {
	uiLoad();
	sfxLoopsOff();
	if(s_ubDepth) {
		resumeTop();
	}
}

void gsMenuDestroy(void) {
	systemUse();
	sfxDestroy();
	langFree();
	uiDestroy();
}
