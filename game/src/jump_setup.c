/* ASJ - jump session setup defaults */
#include "jump_setup.h"
#include "hill.h"

const UWORD g_pJumperKitDefault[3] = {0x9E2, 0x36D, 0xD31};

void jumpSetupDefault(tJumpSetup *pSetup) {
	pSetup->ubHill = g_ubHill;
	pSetup->fGateS = 0;
	pSetup->sWind.fMean = 0;
	pSetup->sWind.fVar = 0;
	pSetup->sWind.fCross = 0;
	pSetup->sWind.uwSeed = 1;
	pSetup->isRandomWind = 1;
	pSetup->fRandomWindMax = F16(2.0);
	pSetup->isFreePlay = 1;
	pSetup->isTraining = 1;
	pSetup->isWindComp = 0;
	pSetup->fGateLowered = 0;
	pSetup->ubAssists = ASSIST_ALL;
	pSetup->eControl = JUMP_CONTROL_PLAYER;
	pSetup->ubBotSkill = 0;
	jumperModsNeutral(&pSetup->sMods);
	for(UBYTE i = 0; i < 3; ++i) {
		pSetup->pKit[i] = g_pJumperKitDefault[i];
	}
	pSetup->szName[0] = '\0';
	pSetup->szInfo[0] = '\0';
	pSetup->ubRecordMode = 0;
}
