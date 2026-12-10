/* ASJ - jumper physics and phase machine (pure logic: builds on the host
 * for tools/host_sim.c - no ACE graphics in here).
 * World: fix16 metres / seconds, x right, y up, origin at the takeoff edge.
 * One step = 1/50 s. */
#ifndef _ASJ_JUMPER_H_
#define _ASJ_JUMPER_H_

#include "fastfix.h"
#include <ace/types.h>
#include "trig.h"
#include "wind.h"

#define JUMP_BTN_L 1
#define JUMP_BTN_R 2

typedef struct tJumpInput {
	UBYTE ubPressed;  // JUMP_BTN_* pressed this step (edges)
	WORD wLean;       // + = lean back (nose up), - = lean forward; turn units / step
} tJumpInput;

typedef enum tJumpPhase {
	JP_GATE,      // waiting for the start
	JP_INRUN,
	JP_FLIGHT,
	JP_OUTRUN,    // landed, riding out
	JP_FALL,      // crashed, sliding to a stop
	JP_STOPPED,
} tJumpPhase;

typedef enum tLandType {
	LAND_NONE,
	LAND_TELEMARK,
	LAND_TWO_FOOT,
	LAND_FALL,
} tLandType;

typedef enum tTakeoffBtns {
	TAKEOFF_NONE,
	TAKEOFF_ONE,   // only one button: weaker push
	TAKEOFF_BOTH,
} tTakeoffBtns;

// Stat / equipment modifiers (career, rivals). fix16 multipliers, all
// fix16_one = the tuned physics bit for bit (host_sim regression); a
// multiplier equal to fix16_one is skipped, not multiplied.
typedef struct tJumperMods {
	fix16_t fInrunFric;   // inrun friction + crouch drag (skis, wax, crouch)
	fix16_t fPush;        // takeoff push strength
	fix16_t fLift;        // flight lift (suit, technique)
	fix16_t fDrag;        // flight drag (suit, technique)
	fix16_t fInstab;      // pitch instability + gusts (bindings, nerves)
	fix16_t fLandTol;     // landing tolerance: impact + ski angle limits
} tJumperMods;

void jumperModsNeutral(tJumperMods *pMods);

typedef struct tJumper {
	tJumpPhase ePhase;
	tJumperMods sMods;     // set to neutral by jumperInit*, override after
	UWORD uwRand;          // gust LCG state (per jumper: rivals / replays)
	UWORD uwTick;          // steps since the start of the jump
	UWORD uwPhaseTick;     // steps in the current phase
	// position / motion
	fix16_t fS;            // inrun: track distance from the gate
	fix16_t fX, fY;        // binding point
	fix16_t fVx, fVy;
	fix16_t fSpeed;        // along the track (inrun / outrun)
	WORD wSki;             // ski / body world angle (turn units, y up)
	WORD wDrift;           // pitch instability rate (turn units / step, x16)
	WORD wDriftAcc;        // instability carried over, 1/16 turn units
	fix16_t fWind;         // m/s, + = headwind, at the jumper NOW
	tWindParams sWindP;    // dynamic wind (jumperSetWind); var 0 = constant
	ULONG ulWorldTick;     // world time (steps x game speed) for the wind
	UBYTE ubWorldFrac;
	fix16_t fWindSum;      // sum of fWind over the flight steps
	fix16_t fWindAvg;      // average headwind in the flight (compensation)
	UBYTE isAirborne;      // left the table, not yet touched down
	// takeoff
	tTakeoffBtns eTakeoffBtns;
	UWORD uwTakeoffPressTick;  // tick of the first takeoff button
	UBYTE ubTakeoffBtn;        // which button came first
	fix16_t fTakeoffDist;      // distance to the edge at the first press (- = after)
	fix16_t fTakeoffQuality;   // 0..1 applied push factor
	fix16_t fTakeoffSpeed;     // km/h at the edge
	UBYTE isPushPending;       // pressed early: push applied at the edge
	UBYTE isPushed;
	// flight
	fix16_t fBalanceErr;   // sum of |alpha - optimum| over the flight (degrees)
	UWORD uwFlightTicks;
	UWORD uwMaxHeight;     // decimetres above ground, for stats
	// landing
	UBYTE ubLandBtn;            // first landing button (JUMP_BTN_*): telemark lead leg
	UWORD uwLandPressTick;
	tLandType eLand;
	fix16_t fDistance;          // official distance (floored to 0.5 m)
	fix16_t fImpact;            // normal impact speed at touchdown (m/s)
	UBYTE ubPrepEarly;          // landing prepared way too early
	// gfx hints
	UBYTE ubPose;          // tJumperPoseId
	UBYTE ubPoseBlend;     // 0..16 towards ubPose from ubPosePrev
	UBYTE ubPosePrev;
	UBYTE ubPoseRate;      // blend step per physics step (16 = instant)
	UBYTE isSplit;         // telemark split legs
} tJumper;

// fWind: m/s (+ headwind). Places the jumper at the gate.
void jumperInit(tJumper *pJ, fix16_t fWind);
// Same at an explicit start gate (distance from the inrun top); host tuning
void jumperInitAtGate(tJumper *pJ, fix16_t fWind, fix16_t fGateS);

// Dynamic wind (call after jumperInit*): replaces the constant wind
void jumperSetWind(tJumper *pJ, const tWindParams *pWind);

// One 1/50 s step
void jumperStep(tJumper *pJ, const tJumpInput *pIn);

// Flight helpers (also used by the autoplay bot)
WORD jumperFlightAlpha(const tJumper *pJ);  // angle of attack (turn units)
fix16_t jumperHeightAboveGround(const tJumper *pJ);

#define JUMPER_ALPHA_OPT ANGLE_DEG(30)

// Game speed in percent of real time (user 2026-12-09: the jump was too
// fast to play). One physics step is still 1/50 s of REAL time, but it
// advances the world by only GAME_SPEED % of that: the motion slows down
// smoothly, while everything counted in steps (pose blends, the late
// takeoff window, the landing posture, lean per step) keeps its real-time
// length. Change the default here, or in game with F5 / F6.
#define GAME_SPEED_DEFAULT 70
#define GAME_SPEED_MIN 30
#define GAME_SPEED_MAX 100
extern UWORD g_uwGameSpeed;   // percent
fix16_t jumperStepDt(void);   // world seconds per physics step

#endif // _ASJ_JUMPER_H_
