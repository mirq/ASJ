/* ASJ - game state table and generic main wiring */
#include "game.h"

#include <ace/managers/game.h>
#include <ace/managers/key.h>
#include <ace/managers/joy.h>
#include <ace/managers/mouse.h>
#include <ace/managers/system.h>
#include <ace/managers/timer.h>
#include "jump.h"

tStateManager *g_pGameStateManager = 0;
tState g_pGameStates[STATE_COUNT] = {
	[STATE_JUMP] = {.cbCreate = gsJumpCreate, .cbLoop = gsJumpLoop, .cbDestroy = gsJumpDestroy},
};

tFont *g_pFont = 0;

#define GENERIC_MAIN_LOOP_CONDITION gameIsRunning() && g_pGameStateManager->pCurrent
#include <ace/generic/main.h>

void genericCreate(void) {
	keyCreate();
	joyOpen();
	mouseCreate(MOUSE_PORT_1);
	timerCreate();
	g_pFont = fontCreateFromPath("data/silkscreen.fnt");
	g_pGameStateManager = stateManagerCreate();
	stateChange(g_pGameStateManager, &g_pGameStates[STATE_JUMP]);
}

void genericProcess(void) {
	keyProcess();
	joyProcess();
	mouseProcess();
	timerProcess();
	stateProcess(g_pGameStateManager);
}

void genericDestroy(void) {
	stateManagerDestroy(g_pGameStateManager);
	if(g_pFont) {
		fontDestroy(g_pFont);
		g_pFont = 0;
	}
	timerDestroy();
	mouseDestroy();
	joyClose();
	keyDestroy();
}
