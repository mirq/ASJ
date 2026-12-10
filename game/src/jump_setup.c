/* ASJ - jump session setup defaults */
#include "jump_setup.h"
#include "hill.h"

const UWORD g_pJumperKitDefault[3] = {0x9E2, 0x36D, 0xD31};

void jumpSetupDefault(tJumpSetup *pSetup) {
	pSetup->ubHill = g_ubHill;
	pSetup->fGateS = 0;
	pSetup->fWind = 0;
	pSetup->isRandomWind = 1;
	pSetup->isFreePlay = 1;
	pSetup->ubAssists = ASSIST_ALL;
	pSetup->eControl = JUMP_CONTROL_PLAYER;
	pSetup->ubBotSkill = 0;
	jumperModsNeutral(&pSetup->sMods);
	for(UBYTE i = 0; i < 3; ++i) {
		pSetup->pKit[i] = g_pJumperKitDefault[i];
	}
	pSetup->szName[0] = '\0';
}
