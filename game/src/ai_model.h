/* ASJ - rival jump model: a skill number becomes tJumperMods (so the SAME
 * physics + perfect bot can play the rival in 3D) and a measured table
 * (tools/make_ai_model.c runs that exact combination for every hill x skill
 * x wind) gives the distance of an instantly simulated jump.
 * Pure logic, host-buildable. */
#ifndef _ASJ_AI_MODEL_H_
#define _ASJ_AI_MODEL_H_

#include "jumper.h"
#include "scoring.h"
#include "rng.h"

#define AI_HILLS 8            // tools/make_ai_model.c checks against g_ubHillCount
#define AI_SKILL_STEPS 11     // skill 0, 10 .. 100
#define AI_WIND_MIN (-3)      // m/s, + = headwind
#define AI_WIND_STEPS 7       // -3 .. +3 in 1 m/s steps

extern const UWORD g_pAiDist[AI_HILLS][AI_SKILL_STEPS][AI_WIND_STEPS];  // decimetres
extern const UWORD g_pAiSpeed[AI_HILLS][AI_SKILL_STEPS][AI_WIND_STEPS]; // 0.1 km/h
extern const fix16_t g_pAiGateSlope[AI_HILLS]; // metres of distance per metre of start LOWERED

// Skill 100 = neutral mods (the perfect bot lands ~HS - 2 at the default
// gate). Lower skill: less lift, push, landing tolerance, more instability.
// Used for rivals watched in 3D (JUMP_CONTROL_BOT, ubBotSkill 0) and, per
// stat, for the player (career.c).
void aiSkillToMods(UBYTE ubSkill, tJumperMods *pMods);
// Same with a separate level (0..100, 100 = neutral) per quantity
void aiPartsToMods(
	UBYTE ubPush, UBYTE ubLift, UBYTE ubLand, UBYTE ubInstab, tJumperMods *pMods
);

typedef struct tAiJump {
	fix16_t fDistance;    // official distance, floored to 0.5 m
	fix16_t fSpeed;       // takeoff speed km/h
	fix16_t fWind;        // average headwind used (m/s)
	UBYTE eLand;          // tLandType
	UBYTE isBotched;      // takeoff mistake
	tJumpScore sScore;    // style notes, distance / wind / gate points, total
} tAiJump;

// ubSkill 0..100, bForm added to the skill (clamped), fWind = average
// headwind of the flight, fGateLowered = metres the start was lowered
// vs the DEFAULT gate of the hill (+ = shorter jump). The points use
// fGateLowered as the gate compensation too; aiJumpEx separates the two
// (fBaseLowered = the round's base gate vs the default gate).
void aiJump(
	UBYTE ubHill, UBYTE ubSkill, BYTE bForm, fix16_t fWind,
	fix16_t fGateLowered, tRng *pRng, tAiJump *pOut
);
void aiJumpEx(
	UBYTE ubHill, UBYTE ubSkill, BYTE bForm, fix16_t fWind,
	fix16_t fGateLowered, fix16_t fBaseLowered, tRng *pRng, tAiJump *pOut
);

// Table lookup without noise (distance in metres, fix16): for the host
// tools and for expected-rank estimates
fix16_t aiExpectedDistance(UBYTE ubHill, UBYTE ubSkill, fix16_t fWind);

#endif // _ASJ_AI_MODEL_H_
