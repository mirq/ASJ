/* ASJ - autoplay bot: produces tJumpInput for a jumper (F2 in game, host
 * sim scenarios). Pure logic. */
#ifndef _ASJ_JUMPER_BOT_H_
#define _ASJ_JUMPER_BOT_H_

#include "jumper.h"

typedef struct tJumpBot {
	fix16_t fTakeoffDist;   // press takeoff this far before the edge (< 0: never)
	UBYTE isOneButton;      // takeoff with one button only
	WORD wAlphaTarget;      // flight angle of attack to hold
	UBYTE ubLeanGainDiv;    // P-controller divisor (0 = no balancing)
	fix16_t fLandHeight;    // press the first landing button at this height (< 0: never)
	UBYTE ubLandDelay;      // steps to the second button (0 = both at once)
	// state
	UWORD uwLandTick;
	UBYTE ubLandStage;
} tJumpBot;

void jumperBotInit(tJumpBot *pBot, UBYTE ubSkill); // 0 = perfect, 1 = average
void jumperBotInput(const tJumper *pJ, tJumpBot *pBot, tJumpInput *pIn);

#endif // _ASJ_JUMPER_BOT_H_
