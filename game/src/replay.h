/* ASJ - jump replays. The physics is deterministic, so a replay is the
 * jump's setup plus the input of every physics step (buttons, lean, game
 * speed). Pure logic (host-testable); files are big-endian, run-length
 * coded (the gate wait is thousands of identical steps). */
#ifndef _ASJ_REPLAY_H_
#define _ASJ_REPLAY_H_

#include <ace/types.h>
#include "jumper.h"
#include "jump_setup.h"

#define REPLAY_MAX_STEPS 6000   // 2 minutes
#define REPLAY_VERSION 2   // 2: judges' seed
#define REPLAY_LABEL_LEN 24

typedef struct tReplayStep {
	UBYTE ubBtn;    // JUMP_BTN_* pressed this step
	BYTE bLean;     // turn units (input.c caps a step at ~29)
	UBYTE ubSpeed;  // game speed percent this step
} tReplayStep;

typedef struct tReplay {
	// setup, resolved (no "random" left)
	UBYTE ubHill;
	fix16_t fGateS;
	fix16_t fGateLowered;
	tWindParams sWind;
	tJumperMods sMods;
	UWORD pKit[3];
	UBYTE isWindComp;
	char szName[REPLAY_LABEL_LEN];   // jumper
	// result, also the check that playback reproduced the jump
	fix16_t fDistance;
	UBYTE ubLand;          // tLandType
	fix16_t fTotal;        // points
	UWORD uwJudgeSeed;     // scoringCompute seed: playback gives the same notes
	UWORD uwSteps;
	UBYTE isOverflow;      // longer than REPLAY_MAX_STEPS: not saveable
	tReplayStep pSteps[REPLAY_MAX_STEPS];
} tReplay;

// Recording: begin after jumperInit + jumperSetWind (pJ holds the resolved
// wind), one call per physics step with the input given to jumperStep
void replayBegin(tReplay *pR, const tJumpSetup *pSetup, const tJumper *pJ, fix16_t fGateS);
void replayRecord(tReplay *pR, const tJumpInput *pIn, UBYTE ubSpeed);
void replayFinish(tReplay *pR, const tJumper *pJ, fix16_t fTotal, UWORD uwJudgeSeed);

// Playback: fills a setup that reproduces the jump; the input of step i
void replayToSetup(const tReplay *pR, tJumpSetup *pSetup);
UBYTE replayGetStep(const tReplay *pR, UWORD uwStep, tJumpInput *pIn, UBYTE *pSpeed);

// Files. Max size of an encoded replay:
#define REPLAY_FILE_MAX (128 + REPLAY_MAX_STEPS * 4)
ULONG replayEncode(const tReplay *pR, UBYTE *pBuf, ULONG ulMax);
UBYTE replayDecode(tReplay *pR, const UBYTE *pBuf, ULONG ulSize);
// Header only (studio list): fills everything but the steps
UBYTE replayDecodeHeader(tReplay *pR, const UBYTE *pBuf, ULONG ulSize);

#endif // _ASJ_REPLAY_H_
