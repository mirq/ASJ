/* ASJ - what a jump session gets from the modes (career, competition,
 * training, replay) and what it gives back. Pure data, host-buildable. */
#ifndef _ASJ_JUMP_SETUP_H_
#define _ASJ_JUMP_SETUP_H_

#include <ace/types.h>
#include "jumper.h"
#include "scoring.h"

// Indicators the player may see (competitions: none; training: switchable)
#define ASSIST_TAKEOFF_BAR  0x01  // HUD timing bar on the inrun
#define ASSIST_LANDING_BAR  0x02  // HUD timing bar before touchdown
#define ASSIST_BALANCE      0x04  // sprite balance gauge in flight
#define ASSIST_CUES         0x08  // help texts on HUD line 2
#define ASSIST_ALL          0x0F

typedef enum tJumpControl {
	JUMP_CONTROL_PLAYER,
	JUMP_CONTROL_BOT,     // rival watched in 3D, or demo
	JUMP_CONTROL_REPLAY,  // inputs from a recording (phase 6)
} tJumpControl;

#define JUMP_NAME_LEN 24

typedef struct tJumpSetup {
	UBYTE ubHill;           // index into g_pHills
	fix16_t fGateS;         // start distance from the inrun top; 0 = hill default
	tWindParams sWind;      // dynamic wind (seed re-rolled per jump if isRandomWind)
	UBYTE isRandomWind;     // new mean +-fRandomWindMax and seed per jump
	fix16_t fRandomWindMax; // m/s
	UBYTE isFreePlay;       // right button at the gate = next hill, click = next jump
	UBYTE isTraining;       // no start light, no time limit
	UBYTE isWindComp;       // wind compensation points
	fix16_t fGateLowered;   // metres below the round's base gate (gate points)
	UBYTE ubAssists;        // ASSIST_* bits
	tJumpControl eControl;
	UBYTE ubBotSkill;       // jumperBotInit skill for JUMP_CONTROL_BOT
	tJumperMods sMods;      // stats + equipment
	UWORD pKit[3];          // sprite colours: gear (skis, arms), torso, legs + head
	char szName[JUMP_NAME_LEN]; // shown on the HUD (empty = hill name)
	char szInfo[JUMP_NAME_LEN]; // HUD line 2 at the gate (e.g. "TO BEAT 245.3")
	UBYTE ubRecordMode;     // records.h RECORD_MODE_* for a hill record
} tJumpSetup;

typedef struct tJumpOutcome {
	UBYTE isDone;           // set once the results panel is up
	UBYTE isAborted;        // left with ESC before the end
	UBYTE isDsq;            // did not start within the time (start light)
	UBYTE isHillRecord;
	fix16_t fDistance;
	tLandType eLand;
	fix16_t fWind;
	fix16_t fTakeoffSpeed;  // km/h
	fix16_t fGateS;
	tJumpScore sScore;
} tJumpOutcome;

// Lime gear, blue torso, red legs + head (user 2026-12-10)
extern const UWORD g_pJumperKitDefault[3];

// Free play defaults: current hill, random wind, all assists, player,
// neutral mods, the standard kit
void jumpSetupDefault(tJumpSetup *pSetup);

#endif // _ASJ_JUMP_SETUP_H_
