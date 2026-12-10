/* ASJ - game state table and generic main wiring */
#include "game.h"

#include <ace/managers/game.h>
#include <ace/managers/key.h>
#include <ace/managers/joy.h>
#include <ace/managers/mouse.h>
#include <ace/managers/system.h>
#include <ace/managers/timer.h>
#include <ace/managers/memory.h>
#include <ace/managers/ptplayer.h>
#include "jump.h"
#include "menu.h"

tStateManager *g_pGameStateManager = 0;
tState g_pGameStates[STATE_COUNT] = {
	[STATE_MENU] = {
		.cbCreate = gsMenuCreate, .cbLoop = gsMenuLoop, .cbDestroy = gsMenuDestroy,
		.cbSuspend = gsMenuSuspend, .cbResume = gsMenuResume
	},
	// pushed over the menu; its heavy resources live until jumpShutdown()
	[STATE_JUMP] = {.cbCreate = gsJumpCreate, .cbLoop = gsJumpLoop, .cbDestroy = gsJumpDestroy},
};

tFont *g_pFont = 0;
tFont *g_pFontBig = 0;
UBYTE g_isLowMem = 0;

#define GENERIC_MAIN_LOOP_CONDITION gameIsRunning() && g_pGameStateManager->pCurrent
#include <ace/generic/main.h>

void genericCreate(void) {
	// fast RAM = all free memory minus the chip part
	g_isLowMem = (memGetFreeSize() - memGetFreeChipSize()) < 256 * 1024UL;
	keyCreate();
	joyOpen();
	mouseCreate(MOUSE_PORT_1);
	timerCreate();
	g_pFont = fontCreateFromPath("data/font.fnt");
	g_pFontBig = fontCreateFromPath("data/font_big.fnt");
	g_pGameStateManager = stateManagerCreate();
	stateChange(g_pGameStateManager, &g_pGameStates[STATE_MENU]);
}

void genericProcess(void) {
	keyProcess();
	joyProcess();
	mouseProcess();
	timerProcess();
	ptplayerProcess();
	stateProcess(g_pGameStateManager);
}

void genericDestroy(void) {
	stateManagerDestroy(g_pGameStateManager);
	jumpShutdown();
	if(g_pFontBig) {
		fontDestroy(g_pFontBig);
		g_pFontBig = 0;
	}
	if(g_pFont) {
		fontDestroy(g_pFont);
		g_pFont = 0;
	}
	timerDestroy();
	mouseDestroy();
	joyClose();
	keyDestroy();
}
