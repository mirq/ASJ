/* ASJ - the jump state: gate, inrun, takeoff, flight, landing, outrun,
 * results panel, next jump. */
#include "jump.h"
#include <ace/managers/key.h>
#include <ace/managers/game.h>
#include <ace/managers/rand.h>
#include <ace/managers/system.h>
#include <ace/managers/timer.h>
#include "game.h"
#include "hud.h"
#include "render.h"
#include "camera.h"
#include "trig.h"
#include "hill.h"
#include "input.h"
#include "jumper.h"
#include "jumper_bot.h"
#include "jumper_gfx.h"
#include "falls_data.h"
#include "results.h"
#include "scoring.h"
#include "text.h"
#include "lang.h"
#include "sfx.h"
#include "replay.h"
#include "fileio.h"
#include "records.h"
#include <ace/utils/custom.h>

#define MAX_STEPS_PER_FRAME 3
// Locked 25 fps: every loop lasts exactly 2 frames and simulates exactly 2
// physics steps. The full scene (oblique variable-width hill, landscape,
// marks, sprite jumper) does not fit one frame on a chip-RAM-only 68000,
// and a loop alternating between 1, 2 and 3 frames reads as stutter.
#define FRAMES_PER_LOOP 2
#define RESULTS_DELAY 40         // steps after stopping before the panel

tJumpSetup g_sJumpSetup;
tJumpOutcome g_sJumpOutcome;
tReplay g_sReplayRec;    // the jump being / last recorded
tReplay g_sReplayPlay;   // playback source (JUMP_CONTROL_REPLAY)
static UWORD s_uwReplayStep;
static UBYTE s_isPaused;      // replay: P
static UBYTE s_ubStepOnce;    // replay paused: right arrow = one step
static UBYTE s_ubSavedMsg;    // loops showing "saved" / "failed"
static UBYTE s_isSaveOk;
static UBYTE s_isRecord;      // this jump set a hill record
static UBYTE s_isCreated;     // heavy resources exist (first push)
// Start light (competitions): red, then green with START_TIME to go
#define LIGHT_OFF 0
#define LIGHT_RED 1
#define LIGHT_GREEN 2
#define LIGHT_RED_TICKS 60          // steps at the gate before green
#define START_TIME_TICKS 500        // 10 s after green, else DSQ
static UBYTE s_ubLight;
static UBYTE s_ubDsqLoops;         // > 0: disqualified, loops until back
static UBYTE s_ubPrevPhase;
static UBYTE s_isPrevPushed;

static tView *s_pView;
static tRandManager s_sRand;
static tJumper s_sJumper;
static tJumper s_sShown;   // state the current frame shows (hill + sprite)
static tJumpBot s_sBot;
static tJumpScore s_sScore;
static UBYTE s_isBot;
static UBYTE s_isDebug;
static UBYTE s_isResults;
static UBYTE s_isSlow;          // F3: debug slow motion (physics 1/4)
static UBYTE s_ubSlowTick;
static UBYTE s_ubPendingPress;  // buttons pressed in a loop without a physics step
static UWORD s_uwFallStart;     // tick the ragdoll started (0 = none)
static UBYTE s_ubFallVariant;
static UWORD s_uwStoppedTicks;
static UWORD s_uwLastTimer;
static UWORD s_uwWorstLines;
static UWORD s_uwJumpCount;
static UWORD s_uwFrameSteps; // vblanks the last loop took (1 = 50 fps)
static UWORD s_uwLoopLines;  // beam lines from loop start to the frame end
static UBYTE s_ubHudTick;
static UWORD s_uwLoopFrame;  // timer value when the last loop ended
static UWORD s_uwLoopSteps = 1; // frames the last loop took
static UWORD s_uwSwapFrame;     // timerGet() at the last copper swap request
static WORD s_wFlightTilt;      // display tilt in flight (turn units)
#define FLIGHT_LEVEL_ANGLE ANGLE_DEG(-1)
static UWORD s_uwPhysLines, s_uwGfxLines, s_uwHudLines, s_uwBuildLines, s_uwViewLines;

// measured frame rate: loops finished during the last >= 50 vblanks
static UWORD s_uwFpsLoops, s_uwFpsFrames;
static UWORD s_uwFps10;      // fps * 10 of the last finished window
static UWORD s_uwFpsMin10;   // slowest window of this jump (fps * 10)
static UBYTE s_ubExperiment; // F4 render experiment, see gsJumpLoop

// HUD text buffers. The debug line once grew past a 40 byte buffer and
// overwrote g_sCamera (next in BSS) - blank frames, camera thousands of
// metres away. Size generously and check in buildHud.
#define HUD_BFR_LEN 128
#define HUD_STR_MAX 80   // a table string in a HUD line (+ szInfo <= 23 + numbers < 128)
static char s_pHud[HUD_FIELD_COUNT][HUD_BFR_LEN];

static void startJump(void) {
	const tJumpSetup *pSet = &g_sJumpSetup;
	if(g_ubHill != pSet->ubHill) {
		hillSelect(pSet->ubHill);
	}
	tWindParams sWind = pSet->sWind;
	if(pSet->isRandomWind) {
		// mean -max .. +max m/s (+ = headwind), new gusts
		fix16_t fMax = pSet->fRandomWindMax;
		sWind.fMean = fix16_mul((fix16_t)randUwMax(&s_sRand, 2000) * 65 - F16(1.0), fMax);
		sWind.uwSeed = randUw(&s_sRand);
	}
	jumperInitAtGate(&s_sJumper, sWind.fMean, pSet->fGateS ? pSet->fGateS : g_pHillGateS[g_ubHill]);
	jumperSetWind(&s_sJumper, &sWind);
	s_sJumper.sMods = pSet->sMods;
	s_ubLight = pSet->isTraining ? LIGHT_OFF : LIGHT_RED;
	s_uwReplayStep = 0;
	s_isRecord = 0;
	s_isPaused = 0;
	s_ubSavedMsg = 0;
	if(pSet->eControl != JUMP_CONTROL_REPLAY) {
		replayBegin(&g_sReplayRec, pSet, &s_sJumper,
			pSet->fGateS ? pSet->fGateS : g_pHillGateS[g_ubHill]);
	}
	s_ubDsqLoops = 0;
	s_ubPrevPhase = JP_GATE;
	s_isPrevPushed = 0;
	s_sShown = s_sJumper;
	s_wFlightTilt = 0;
	if(pSet->eControl == JUMP_CONTROL_BOT) {
		s_isBot = 1;
	}
	else if(!pSet->isFreePlay) {
		s_isBot = 0;
	}
	// (free play keeps the F2 bot toggle across jumps)
	jumperBotInit(&s_sBot, pSet->eControl == JUMP_CONTROL_BOT ? pSet->ubBotSkill : 0);
	jumperGfxSetKit(pSet->pKit);
	{
		// a stale DSQ / record flag must never reach the next jump
		UBYTE *p = (UBYTE*)&g_sJumpOutcome;
		for(UWORD i = 0; i < sizeof(g_sJumpOutcome); ++i) {
			p[i] = 0;
		}
	}
	s_ubPendingPress = 0;
	s_isResults = 0;
	s_uwStoppedTicks = 0;
	s_ubHudTick = 99; // rebuild the HUD texts right away
	s_uwWorstLines = 0;
	s_uwFallStart = 0;
	s_uwFpsMin10 = 999;
	++s_uwJumpCount;
	// chase camera straight at its framing beside the jumper
	cameraFollow(s_sJumper.fX, s_sJumper.fY, s_sJumper.wSki, 1);
	renderReset();
}

// One-shot sounds on physics events + the wind / ski loops
static void jumpSounds(void) {
	const tJumper *pJ = &s_sJumper;
	if(pJ->isPushed && !s_isPrevPushed) {
		sfxPlay(SFX_TAKEOFF);
	}
	s_isPrevPushed = pJ->isPushed;
	if(pJ->ePhase != s_ubPrevPhase) {
		if(pJ->ePhase == JP_OUTRUN) {
			sfxPlay(pJ->fImpact > F16(5.5) ? SFX_LAND_HARD : SFX_LAND);
			// the crowd: louder the further past K
			fix16_t fRel = pJ->fDistance - g_sHillInfo.fK;
			sfxPlay(fRel >= 0 ? SFX_CHEER_BIG : SFX_CHEER);
		}
		else if(pJ->ePhase == JP_FALL && s_ubPrevPhase == JP_FLIGHT) {
			sfxPlay(SFX_FALL);
			sfxPlay(SFX_GASP);
		}
		s_ubPrevPhase = pJ->ePhase;
	}
}

static void loopSounds(void) {
	const tJumper *pJ = &s_sJumper;
	UBYTE ubSki = 0, ubWind = 6;
	if(pJ->ePhase == JP_INRUN || pJ->ePhase == JP_OUTRUN) {
		WORD wV = (WORD)(pJ->fSpeed >> 16); // m/s
		ubSki = wV > 32 ? 64 : (UBYTE)(wV * 2);
		ubWind = 6 + (UBYTE)(wV > 32 ? 32 : wV);
	}
	else if(pJ->ePhase == JP_FLIGHT || (pJ->ePhase == JP_FALL && pJ->isAirborne)) {
		fix16_t fAx = pJ->fVx < 0 ? -pJ->fVx : pJ->fVx;
		WORD wV = (WORD)(fAx >> 16);
		ubWind = 16 + (UBYTE)(wV > 40 ? 40 : wV);
	}
	else if(pJ->ePhase == JP_FALL) {
		WORD wV = (WORD)(pJ->fSpeed >> 16);
		ubSki = wV > 20 ? 40 : (UBYTE)(wV * 2);
	}
	// gusty days are louder
	fix16_t fW = pJ->fWind < 0 ? -pJ->fWind : pJ->fWind;
	ubWind += (UBYTE)((fW * 4) >> 16);
	sfxSetWind(ubWind > 64 ? 64 : ubWind);
	sfxSetSki(ubSki);
}

static void cameraTrack(void) {
	// chase camera beside the jumper; it follows his (smoothed) direction
	// of travel, so the pitch tracks the flight path and the skis keep a
	// near-steady angle on screen
	cameraFollow(s_sJumper.fX, s_sJumper.fY, s_sJumper.wSki, 0);
}

// MID text, shown whenever the meter is off
static const char *hintText(void) {
	switch(s_sJumper.ePhase) {
		case JP_GATE:
			if(s_ubDsqLoops) {
				return S(STR_HINT_DSQ);
			}
			if(s_ubLight == LIGHT_RED) {
				return S(STR_HINT_WAIT);
			}
			if(s_ubLight == LIGHT_GREEN) {
				static char szGo[32];
				char szN[6];
				UWORD uwLeft = LIGHT_RED_TICKS + START_TIME_TICKS - s_sJumper.uwTick;
				textAppendUInt(szN, (uwLeft + 49) / 50);
				langFormat(szGo, sizeof(szGo), STR_HINT_GO, szN, 0, 0, 0);
				return szGo;
			}
			return g_sJumpSetup.szName[0] ? g_sJumpSetup.szName : g_szHillName;
		case JP_INRUN: return S(STR_HINT_TAKEOFF);
		case JP_FLIGHT:
			return s_sJumper.uwLandPressTick ? S(STR_HINT_LANDING) : S(STR_HINT_BALANCE);
		case JP_OUTRUN:
		case JP_STOPPED:
			if(s_sJumper.eLand == LAND_TELEMARK) return S(STR_HINT_TELEMARK);
			if(s_sJumper.eLand == LAND_TWO_FOOT) return S(STR_HINT_TWOFOOT);
			return s_sJumper.eLand == LAND_FALL ? S(STR_HINT_FALL) : "";
		case JP_FALL: return S(STR_HINT_FALL);
		default: return "";
	}
}

//---------------------------------------------------------------- HUD meter

#define METER_END (HUD_METER_W - 1)
#define METER_PX_PER_S 160           // time meters: 1 s over the bar
#define LAND_CUE_T F16(1.0)          // landing meter from 1 s before touchdown

static fix16_t s_fLandT;             // estimated time to touchdown (s), or -1
static UBYTE s_ubSpeedMsg;           // loops left showing "GAME SPEED n"
static UBYTE s_isGauge;              // flight balance: vertical sprite gauge
static WORD s_wGaugePx;

// Time to touchdown from the height over the terrain and the closing speed
// against its slope; -1 while not closing in
static fix16_t landingTime(const tJumper *pJ) {
	fix16_t fH = jumperHeightAboveGround(pJ);
	fix16_t fSlope = hillYAt(pJ->fX + F16(0.5)) - hillYAt(pJ->fX - F16(0.5));
	fix16_t fClose = fix16_mul(fSlope, pJ->fVx) - pJ->fVy; // m/s towards the snow
	if(fClose < F16(0.5) || fH <= 0) {
		return fH <= 0 ? 0 : -F16(1);
	}
	return fix16_div(fH, fClose);
}

static WORD timePx(fix16_t fT) {
	return METER_END - (WORD)((fT * METER_PX_PER_S) >> 16);
}

// One meter per moment of the jump: takeoff timing on the inrun, balance in
// the flight (sprite gauge), landing timing near the snow
static void meterCompute(tHudMeter *pM) {
	const tJumper *pJ = &s_sJumper;
	pM->ubIsOn = 0;
	pM->wZoneLo = 1;
	pM->wZoneHi = 0;
	pM->wBestLo = 1;
	pM->wBestHi = 0;
	s_fLandT = -F16(1);
	s_isGauge = 0;
	if(s_isResults) {
		return;
	}
	UBYTE ubAssists = g_sJumpSetup.ubAssists;
	if(
		(ubAssists & ASSIST_TAKEOFF_BAR) &&
		pJ->ePhase == JP_INRUN && pJ->eTakeoffBtns == TAKEOFF_NONE && pJ->fSpeed > F16(1)
	) {
		// needle = time to the edge (1 s over the bar, the edge at the right
		// end); accent = perfect push (<= 1 m before), dim = >= half a push
		fix16_t fToEdge = ((fix16_t)(g_sHillInfo.uwInrunCount - 1) << HILL_STEP_SHIFT) - pJ->fS;
		// px per metre at the REAL-time speed (game speed slows the world)
		fix16_t fVReal = pJ->fSpeed * (WORD)g_uwGameSpeed / 100;
		fix16_t fPxPerM = fix16_div(F16(METER_PX_PER_S), fVReal);
		pM->ubIsOn = 1;
		pM->wNeedle = METER_END - (WORD)(fix16_mul(fToEdge, fPxPerM) >> 16);
		pM->wBestLo = METER_END - (WORD)(fix16_mul(F16(1.0), fPxPerM) >> 16);
		pM->wBestHi = METER_END;
		pM->wZoneLo = METER_END - (WORD)(fix16_mul(F16(3.0), fPxPerM) >> 16);
		pM->wZoneHi = pM->wBestLo - 1;
		if(pM->wNeedle < 0) {
			pM->wNeedle = 0;
		}
		return;
	}
	if(pJ->ePhase != JP_FLIGHT) {
		return;
	}
	if(pJ->uwLandPressTick) {
		return; // landing chosen: no meter
	}
	if(pJ->fX > g_sHillInfo.fKx / 2) {
		s_fLandT = landingTime(pJ);
		if(s_fLandT > 0) {
			s_fLandT = s_fLandT * 100 / (WORD)g_uwGameSpeed; // world -> real s
		}
	}
	if(s_fLandT >= 0 && s_fLandT <= LAND_CUE_T) {
		if(!(ubAssists & ASSIST_LANDING_BAR)) {
			return;
		}
		// landing: needle = time to touchdown (real s), touchdown at the
		// right end. Host check (all hills, perfect flight, one button):
		// 0.25..0.45 s before = full-distance telemark; within the last
		// 0.2 s only a two-footed landing (TELEMARK_PREP_MIN), earlier
		// costs 1-3 m (less lift)
		pM->ubIsOn = 1;
		pM->wNeedle = timePx(s_fLandT);
		pM->wBestLo = timePx(F16(0.45));
		pM->wBestHi = timePx(F16(0.25));
		pM->wZoneLo = timePx(F16(0.8));
		pM->wZoneHi = pM->wBestLo - 1;
		return;
	}
	// balance: the vertical sprite gauge, angle of attack vs the optimum at
	// 2.5 px per degree; nose up (mouse forward / up) = needle up, so the
	// needle follows the hand. The HUD meter is off (MID text shows).
	WORD wErr = jumperFlightAlpha(pJ) - JUMPER_ALPHA_OPT;
	if(wErr > ANGLE_DEG(30)) wErr = ANGLE_DEG(30);
	if(wErr < -ANGLE_DEG(30)) wErr = -ANGLE_DEG(30);
	s_isGauge = (ubAssists & ASSIST_BALANCE) != 0;
	s_wGaugePx = -(WORD)((wErr * 225) >> 10);
}

// Line 2 (when no debug / bot readout): what to do now, then how it went
static void cueText(char *p) {
	const tJumper *pJ = &s_sJumper;
	*p = '\0';
	if(s_ubSpeedMsg) {
		char szN[8];
		textAppendUInt(szN, g_uwGameSpeed);
		langFormat(p, HUD_BFR_LEN, STR_CUE_SPEED, szN, 0, 0, 0);
		return;
	}
	if(!(g_sJumpSetup.ubAssists & ASSIST_CUES)) {
		if(pJ->ePhase == JP_GATE && g_sJumpSetup.szInfo[0]) {
			textAppend(p, g_sJumpSetup.szInfo);
		}
		return;
	}
	switch(pJ->ePhase) {
		case JP_GATE:
			textAppend(p, g_sJumpSetup.isFreePlay ? S(STR_CUE_GATE_FREE) : S(STR_CUE_GATE));
			if(g_sJumpSetup.szInfo[0]) {
				p = textAppend(p, "   ");
				textAppend(p, g_sJumpSetup.szInfo);
			}
			break;
		case JP_INRUN:
			textAppend(p, pJ->eTakeoffBtns == TAKEOFF_NONE ? S(STR_CUE_INRUN) : "");
			break;
		case JP_FLIGHT:
			if(pJ->uwLandPressTick) {
				textAppend(p, pJ->isSplit ? S(STR_CUE_TELEMARK) : S(STR_CUE_TWOFOOT));
			}
			else if(pJ->uwPhaseTick < 75 && pJ->uwPhaseTick > 4) {
				// takeoff verdict for 1.5 s
				if(pJ->eTakeoffBtns == TAKEOFF_NONE) {
					textAppendMax(p, S(STR_CUE_NOPUSH), HUD_STR_MAX);
				}
				else if(pJ->fTakeoffQuality <= 0) {
					textAppend(p, pJ->fTakeoffDist < 0 ? S(STR_CUE_LATE_NOPUSH) : S(STR_CUE_EARLY_NOPUSH));
				}
				else {
					UWORD uwQ = (UWORD)(fix16_mul(pJ->fTakeoffQuality, F16(100)) >> 16);
					if(uwQ >= 95) {
						p = textAppendMax(p, S(STR_CUE_PERFECT), HUD_STR_MAX);
					}
					else {
						char szQ[8];
						textAppendUInt(szQ, uwQ);
						p = langFormat(p, 48, pJ->fTakeoffDist < 0 ? STR_CUE_LATE : STR_CUE_EARLY, szQ, 0, 0, 0);
					}
					if(pJ->eTakeoffBtns == TAKEOFF_ONE) {
						p = textAppend(p, " ");
						textAppendMax(p, S(STR_CUE_ONEBTN), HUD_STR_MAX);
					}
				}
			}
			else if(s_fLandT >= 0 && s_fLandT <= LAND_CUE_T) {
				textAppendMax(p, S(STR_CUE_LAND), HUD_STR_MAX);
			}
			else {
				textAppendMax(p, S(STR_CUE_BALANCE), HUD_STR_MAX);
			}
			break;
		default:
			break;
	}
}

static UWORD strLen(const char *sz) {
	UWORD uwLen = 0;
	while(sz[uwLen]) {
		++uwLen;
	}
	return uwLen;
}

// HUD wind: at the jumper in the air, else the hill average ("live"),
// rounded to 0.1 m/s so the arrow only redraws when the figure changes
// computed once per loop (five sectors of value noise)
static fix16_t s_fShownWind;
static ULONG s_ulShownWindTick = 0xFFFFFFFF;

static fix16_t shownWind(void) {
	const tJumper *pJ = &s_sJumper;
	if(pJ->ulWorldTick == s_ulShownWindTick && pJ->ePhase != JP_FLIGHT) {
		return s_fShownWind;
	}
	s_ulShownWindTick = pJ->ulWorldTick;
	fix16_t fW = (pJ->ePhase == JP_FLIGHT) ? pJ->fWind :
		windHillAverage(&pJ->sWindP, pJ->ulWorldTick);
	fix16_t fQ = (fW >= 0 ? fW + 3277 : fW - 3277) / 6554;
	s_fShownWind = fQ * 6554;
	return s_fShownWind;
}

static void buildHud(void) {
	const tJumper *pJ = &s_sJumper;
	char *p;
	// left: speed or distance
	p = s_pHud[HUD_FIELD_LEFT];
	if(pJ->fDistance) {
		p = textAppendFix1(p, pJ->fDistance, 0);
		p = textAppend(p, " ");
		textAppendMax(p, S(STR_UNIT_M), HUD_STR_MAX);
	}
	else if(pJ->ePhase == JP_INRUN || pJ->ePhase == JP_FLIGHT) {
		fix16_t fV = pJ->fSpeed;
		if(pJ->ePhase != JP_INRUN) {
			// |v| ~ max + 3/8 min (no fix16_sqrt in the HUD; ~1% error)
			fix16_t fAx = pJ->fVx < 0 ? -pJ->fVx : pJ->fVx;
			fix16_t fAy = pJ->fVy < 0 ? -pJ->fVy : pJ->fVy;
			fV = fAx > fAy ? fAx + ((fAy * 3) >> 3) : fAy + ((fAx * 3) >> 3);
		}
		p = textAppendFix1(p, fix16_mul(fV, F16(3.6)), 0);
		p = textAppend(p, " ");
		textAppendMax(p, S(STR_UNIT_KMH), HUD_STR_MAX);
	}
	else {
		p = textAppend(p, "K");
		p = textAppendUInt(p, g_sHillInfo.fK >> 16);
		p = textAppend(p, " HS");
		textAppendUInt(p, g_sHillInfo.fHs >> 16);
	}
	textAppendMax(s_pHud[HUD_FIELD_MID], hintText(), HUD_STR_MAX);
	textAppendFix1(s_pHud[HUD_FIELD_RIGHT], shownWind(), 1);

	p = s_pHud[HUD_FIELD_DEBUG];
	*p = '\0';
	if(s_isDebug) {
		// most useful first: the line is cut at the HUD width
		p = textAppend(p, "FPS ");
		p = textAppendFix1(p, fix16_from_int(s_uwFps10) / 10, 0);
		p = textAppend(p, " R");
		p = textAppendUInt(p, g_sRenderStats.uwLinesTotal);
		for(UBYTE i = 0; i < 8; ++i) {
			p = textAppend(p, i ? "/" : " Q");
			p = textAppendUInt(p, g_pRenderProf[i]);
		}
		p = textAppend(p, " T");
		p = textAppendUInt(p, s_uwLoopLines);
		p = textAppend(p, " M");
		p = textAppendUInt(p, s_ubExperiment);
		p = textAppend(p, " MIN ");
		p = textAppendFix1(p, fix16_from_int(s_uwFpsMin10 == 999 ? 0 : s_uwFpsMin10) / 10, 0);
	}
	else if(s_ubSavedMsg) {
		textAppendMax(p, S(s_isSaveOk ? STR_SAVED : STR_SAVE_FAILED), HUD_STR_MAX);
	}
	else if(g_sJumpSetup.eControl == JUMP_CONTROL_REPLAY) {
		p = textAppendMax(p, S(s_isPaused ? STR_REPLAY_PAUSED : STR_REPLAY), HUD_STR_MAX);
		p = textAppend(p, "  A");
		p = textAppendFix1(p, fix16_from_int(jumperFlightAlpha(pJ)) * 360 / ANGLE_FULL, 1);
		p = textAppend(p, "  H");
		p = textAppendFix1(p, jumperHeightAboveGround(pJ) > 0 ? jumperHeightAboveGround(pJ) : 0, 0);
		p = textAppend(p, "  T");
		textAppendFix1(p, fix16_from_int(pJ->uwTick) / 50, 0);
	}
	else if(s_isResults) {
		if(s_isRecord) {
			p = textAppendMax(p, S(STR_REC_NEW), HUD_STR_MAX);
			p = textAppend(p, "   ");
		}
		textAppendMax(p, S(STR_RES_SAVE_HINT), HUD_STR_MAX);
	}
	else if(s_isBot) {
		p = textAppend(p, "AUTO A");
		p = textAppendFix1(p, fix16_from_int(jumperFlightAlpha(pJ)) * 360 / ANGLE_FULL, 1);
		p = textAppend(p, " H");
		p = textAppendFix1(p, jumperHeightAboveGround(pJ), 1);
		p = textAppend(p, " Q");
		p = textAppendFix1(p, pJ->fTakeoffQuality, 0);
		p = textAppend(p, " D");
		p = textAppendFix1(p, pJ->fTakeoffDist, 1);
		p = textAppend(p, " B");
		p = textAppendUInt(p, pJ->eTakeoffBtns);
		p = textAppend(p, " S");
		textAppendUInt(p, s_uwFrameSteps);
	}
	else {
		cueText(p);
	}
}

static void viewShow(void) {
	viewLoad(s_pView);
	// display window exactly between the copper's colour 0 switches
	// (game.h COP_EDGE_*): colour 0 turns sky 3 px in from the left and
	// back to border ~5 px before the right edge, and wherever the sky
	// reached a side those pixels showed as dark notches
	// (write-only registers: the same values as ACE's viewLoad, x trimmed)
	g_pCustom->diwstrt = (s_pView->ubPosY << 8) | (UBYTE)(s_pView->ubPosX + DIW_TRIM_L);
	g_pCustom->diwstop = (((s_pView->ubPosY + s_pView->uwHeight) & 0xFF) << 8) |
		(UBYTE)(s_pView->ubPosX + s_pView->uwWidth - 256 - DIW_TRIM_R);
	// sprites in front of the playfield
	g_pCustom->bplcon2 = 0x24;
	systemSetDmaBit(DMAB_SPRITE, 1);
}

void gsJumpCreate(void) {
	// the menu always fills g_sJumpSetup before pushing this state
	if(!s_isCreated) {
		// first push: the menu runs with the OS off, the loads need it
		systemUse();
		s_pView = viewCreate(0,
			TAG_VIEW_COPLIST_MODE, VIEW_COPLIST_MODE_RAW,
			TAG_VIEW_COPLIST_RAW_COUNT, COP_COUNT,
			TAG_DONE
		);
		renderCreate(s_pView);
		hudCreate(s_pView);
		jumperGfxCreate(s_pView, renderGetVPort()->pPalette);
		randInit(&s_sRand, 2184 + timerGet(), 1911);
		s_isDebug = 0; // F1: beam-line readout (costs ~30 lines when on)
		systemUnuse();
		// blitter-heavy: only once ACE owns the blitter (OS off)
		jumperGfxPrewarm();
		s_isCreated = 1;
	}
	inputCreate();
	s_isBot = 0;
	s_uwJumpCount = 0;
	for(UBYTE i = 0; i < HUD_FIELD_COUNT; ++i) {
		s_pHud[i][0] = '\0';
	}
	startJump();
	viewShow();
	keyUse(KEY_ESCAPE);
	s_uwLastTimer = timerGet();
	s_uwLoopFrame = timerGet();
	s_uwSwapFrame = (UWORD)(timerGet() - 1); // no swap pending
}

void gsJumpLoop(void) {
	UWORD uwLoopStart = getRayPos().bfPosY;
	UWORD uwLoopStartFrame = timerGet();
	if(keyUse(KEY_ESCAPE)) {
		// back to the menu; the outcome says why
		if(!g_sJumpOutcome.isDone) {
			g_sJumpOutcome.isAborted = 1;
		}
		statePop(g_pGameStateManager);
		return;
	}
	// The HUD is single buffered: touch it only here, right after the
	// previous loop's wait for the end of the HUD viewport (vertical blank)
	ULONG uwT = beamNow();
	for(UBYTE i = 0; i < HUD_FIELD_COUNT; ++i) {
		hudSetText(i, s_pHud[i]);
	}
	hudSetWind(shownWind());
	tHudMeter sMeter;
	meterCompute(&sMeter);
	hudSetMeter(&sMeter);
	s_uwHudLines = beamSince(uwT);
	if(s_isResults == 1) {
		// draw the panel once on both pages, now, in vertical blank
		resultsDraw(&s_sJumper, &s_sScore, g_sJumpSetup.isFreePlay);
		s_isResults = 2;
	}

	if(keyUse(KEY_F1)) {
		s_isDebug = !s_isDebug;
	}
	// F2 autoplay: training / free play, or with the F1 debug readout on
	// (it must not jump for the player in a competition)
	if(
		keyUse(KEY_F2) && g_sJumpSetup.eControl != JUMP_CONTROL_REPLAY &&
		(g_sJumpSetup.isFreePlay || s_isDebug)
	) {
		s_isBot = !s_isBot;
	}
	if(keyUse(KEY_F3)) {
		s_isSlow = !s_isSlow;
	}
	// game speed (jumper.h GAME_SPEED_*): F5 slower, F6 faster, 10 % steps
	if(keyUse(KEY_F5) && g_uwGameSpeed > GAME_SPEED_MIN) {
		g_uwGameSpeed -= 10;
		s_ubSpeedMsg = 50;
		s_ubHudTick = 99;
	}
	if(keyUse(KEY_F6) && g_uwGameSpeed < GAME_SPEED_MAX) {
		g_uwGameSpeed += 10;
		s_ubSpeedMsg = 50;
		s_ubHudTick = 99;
	}
	if(s_ubSpeedMsg && !--s_ubSpeedMsg) {
		s_ubHudTick = 99;
	}
	if(keyUse(KEY_F4)) {
		// experiment: 0 full scene locked 25 fps, 1 full uncapped,
		// 2 ribbon + jumper + panorama, 3 ribbon + jumper (both uncapped)
		s_ubExperiment = (s_ubExperiment + 1) & 3;
		g_ubRenderBare = s_ubExperiment >= 2 ? s_ubExperiment - 1 : 0;
		renderReset();
		s_uwFpsMin10 = 999;
		s_uwFpsLoops = 0;
		s_uwFpsFrames = 0;
	}

	if(g_sJumpSetup.eControl == JUMP_CONTROL_REPLAY) {
		// replay controls: P pause, right arrow one step (paused), R restart
		if(keyUse(KEY_P)) {
			s_isPaused = !s_isPaused;
			s_ubHudTick = 99;
		}
		if(s_isPaused && keyUse(KEY_RIGHT)) {
			s_ubStepOnce = 1;
		}
		if(keyUse(KEY_R)) {
			startJump();
		}
	}
	else if(s_isResults && keyUse(KEY_S) && !s_ubSavedMsg) {
		// S on the results: save the jump to replays/
		s_isSaveOk = jumpSaveReplay(&g_sReplayRec);
		s_ubSavedMsg = 1;   // shown until the next jump
		s_ubHudTick = 99;
	}
	tJumpInput sIn;
	inputPoll(&sIn);
	if(s_isResults) {
		if(inputAnyPressed(&sIn)) {
			if(g_sJumpSetup.isFreePlay) {
				startJump();
			}
			else {
				statePop(g_pGameStateManager); // the mode reads g_sJumpOutcome
				return;
			}
		}
	}
	else {
		if(g_sJumpSetup.isFreePlay && s_sJumper.ePhase == JP_GATE && (sIn.ubPressed & JUMP_BTN_R)) {
			// right button at the gate: next hill
			g_sJumpSetup.ubHill = (g_ubHill + 1) % g_ubHillCount;
			startJump();
			sIn.ubPressed = 0;
		}
		// Pipelined frame: the hill for the CURRENT state is drawn first; the
		// physics to the next state runs on the CPU while the blitter fills
		// it. The jumper sprite uses the snapshot taken with the camera, so
		// hill and jumper always show the same moment.
		cameraTrack();
		s_sShown = s_sJumper;
		renderSetShadow(
			s_sShown.ePhase != JP_GATE, s_sShown.fX, s_sShown.fY, s_sShown.wSki,
			s_sShown.isAirborne, s_sShown.isAirborne && s_sShown.ePhase == JP_FLIGHT &&
				s_sShown.ubPose == POSE_FLIGHT
		);
		renderFrameBegin();

		if(s_isBot) {
			jumperBotInput(&s_sJumper, &s_sBot, &sIn);
		}
		// one physics step per frame since the previous loop ended - sampled
		// at the same point every loop, so the step count never jitters
		UWORD uwSteps = s_uwLoopSteps;
		s_uwFrameSteps = uwSteps;
		if(uwSteps > MAX_STEPS_PER_FRAME) {
			uwSteps = MAX_STEPS_PER_FRAME;
		}
		if(s_isSlow) {
			uwSteps = (++s_ubSlowTick & 3) ? 0 : 1; // look at the animation
		}
		// a button press in a loop without a physics step (F3 slow motion)
		// waits for the next step instead of being lost
		sIn.ubPressed |= s_ubPendingPress;
		s_ubPendingPress = uwSteps ? 0 : sIn.ubPressed;
		// start light (competitions): no start on red; DSQ after the time
		if(s_sJumper.ePhase == JP_GATE && s_ubLight != LIGHT_OFF) {
			if(s_ubLight == LIGHT_RED) {
				sIn.ubPressed = 0;
				if(s_sJumper.uwTick >= LIGHT_RED_TICKS) {
					s_ubLight = LIGHT_GREEN;
					sfxPlay(SFX_GO);
					s_ubHudTick = 99;
				}
			}
			else if(!s_ubDsqLoops && s_sJumper.uwTick >= LIGHT_RED_TICKS + START_TIME_TICKS) {
				s_ubDsqLoops = 1;
				sIn.ubPressed = 0;
				sfxPlay(SFX_GASP);
				s_ubHudTick = 99;
			}
			if(s_ubDsqLoops) {
				sIn.ubPressed = 0;
				if(++s_ubDsqLoops >= 100) {
					g_sJumpOutcome.isDsq = 1;
					g_sJumpOutcome.isDone = 1;
					g_sJumpOutcome.fDistance = 0;
					statePop(g_pGameStateManager);
					return;
				}
			}
		}
		if(s_sJumper.ePhase == JP_GATE && (s_ubLight == LIGHT_RED || s_ubDsqLoops)) {
			s_ubPendingPress = 0;
		}
		uwT = beamNow();
		UBYTE isReplay = g_sJumpSetup.eControl == JUMP_CONTROL_REPLAY;
		if(isReplay) {
			if(s_isPaused) {
				uwSteps = s_ubStepOnce;
				s_ubStepOnce = 0;
			}
		}
		for(UWORD i = 0; i < uwSteps; ++i) {
			if(isReplay) {
				UBYTE ubSpeed = (UBYTE)g_uwGameSpeed;
				if(!replayGetStep(&g_sReplayPlay, s_uwReplayStep, &sIn, &ubSpeed)) {
					break;   // end of the recording (results follow)
				}
				++s_uwReplayStep;
				g_uwGameSpeed = ubSpeed;
			}
			else if(!s_isBot) {
				// smoothed balance: a share of the mouse pool every step;
				// outside the flight the pool is dropped (no stored jerk)
				if(s_sJumper.ePhase == JP_FLIGHT) {
					sIn.wLean = inputLeanStep();
				}
				else {
					inputLeanReset();
					sIn.wLean = 0;
				}
			}
			// the start light rule per STEP (the bot makes a new press for
			// every step, a queued press arrives after the frame check)
			if(
				!isReplay && s_sJumper.ePhase == JP_GATE &&
				(s_ubLight == LIGHT_RED || s_ubDsqLoops)
			) {
				sIn.ubPressed = 0;
			}
			if(!isReplay) {
				replayRecord(&g_sReplayRec, &sIn, (UBYTE)g_uwGameSpeed);
			}
			jumperStep(&s_sJumper, &sIn);
			jumpSounds();
			// button edges apply once per frame
			sIn.ubPressed = 0;
			sIn.wLean = 0;
			if(s_isBot && i + 1 < uwSteps) {
				jumperBotInput(&s_sJumper, &s_sBot, &sIn);
			}
		}
		s_uwPhysLines = beamSince(uwT);
		loopSounds();
		UBYTE isReplayEnd = isReplay && s_uwReplayStep >= g_sReplayPlay.uwSteps &&
			s_sJumper.ePhase != JP_GATE;
		if(
			(s_sJumper.ePhase == JP_STOPPED && ++s_uwStoppedTicks >= RESULTS_DELAY / 2) ||
			(isReplayEnd && !s_isResults)
		) {
			// judges: a replay uses the recorded seed (same notes)
			UWORD uwJudgeSeed = g_sJumpSetup.eControl == JUMP_CONTROL_REPLAY ?
				g_sReplayPlay.uwJudgeSeed : randUw(&s_sRand);
			scoringCompute(
				&s_sJumper, uwJudgeSeed, g_sJumpSetup.fGateLowered,
				g_sJumpSetup.isWindComp, &s_sScore
			);
			sfxPlay(SFX_DING);
			if(g_sJumpSetup.eControl != JUMP_CONTROL_REPLAY) {
				replayFinish(&g_sReplayRec, &s_sJumper, s_sScore.fTotal, uwJudgeSeed);
				// hill record: landed jumps of the player (not bots / replays)
				if(
					g_sJumpSetup.eControl == JUMP_CONTROL_PLAYER && !s_isBot &&
					s_sJumper.eLand != LAND_FALL &&
					recordsCheck(g_ubHill, s_sJumper.fDistance,
						g_sJumpSetup.szName[0] ? g_sJumpSetup.szName : S(STR_REC_YOU),
						g_sJumpSetup.ubRecordMode)
				) {
					s_isRecord = 1;
					recordsSave();
					sfxPlay(SFX_CHEER_BIG);
				}
			}
			g_sJumpOutcome.isHillRecord = s_isRecord;
			s_isResults = 1;
			tJumpOutcome *pOut = &g_sJumpOutcome;
			pOut->fDistance = s_sJumper.fDistance;
			pOut->eLand = s_sJumper.eLand;
			pOut->fWind = s_sJumper.fWindAvg;
			pOut->fTakeoffSpeed = s_sJumper.fTakeoffSpeed;
			pOut->fGateS = g_sJumpSetup.fGateS ? g_sJumpSetup.fGateS : g_pHillGateS[g_ubHill];
			pOut->sScore = s_sScore;
			pOut->isDone = 1;
		}

		renderFrameEnd();
		if(g_sRenderStats.uwLinesTotal > s_uwWorstLines) {
			s_uwWorstLines = g_sRenderStats.uwLinesTotal;
		}
	}

	// jumper sprites (also while the results panel shows - behind it)
	const tJumper *pJ = s_isResults ? &s_sJumper : &s_sShown;
	if(s_isResults) {
		jumperGfxSetPanelClip(RESULTS_PANEL_X0, RESULTS_PANEL_X1, RESULTS_PANEL_Y1);
	}
	else {
		jumperGfxSetPanelClip(0, 0, -1);
	}
	tJumperPose sPose;
	// one halfway figure per pose change (each live render ~180 lines)
	// pose blends in 4 steps (each new step = one live render ~180 lines)
	// 8 blend frames per pose change (was 4: the landing looked choppy)
	UBYTE ubBlend = pJ->ubPoseBlend >= 16 ? 16 : (pJ->ubPoseBlend & ~1);
	jumperPoseBlend(
		&g_pJumperPoses[pJ->ubPosePrev], &g_pJumperPoses[pJ->ubPose],
		ubBlend, &sPose
	);
	// flight balance: the skis hold the flight path + optimal attack, the
	// body leans over them by the attack error (up = nose too high)
	WORD wSkiShown = pJ->wSki;
	BYTE bLean = 0;
	WORD wSkiPart = 0;
	UBYTE isFlightSettled = pJ->ePhase == JP_FLIGHT && pJ->ubPose == POSE_FLIGHT && ubBlend >= 16;
	if(isFlightSettled) {
		WORD wErr = trigWrap(jumperFlightAlpha(pJ) - JUMPER_ALPHA_OPT);
		WORD wQ = (wErr >= 0 ? wErr + LEAN_STEP / 2 : wErr - LEAN_STEP / 2) / LEAN_STEP;
		bLean = (BYTE)(wQ > LEAN_LEVELS ? LEAN_LEVELS : (wQ < -LEAN_LEVELS ? -LEAN_LEVELS : wQ));
		// the body shows the error up to +-LEAN_LEVELS steps (+-18 deg); the
		// rest turns the skis (the physics allows +-28): the figure never
		// freezes while the player keeps leaning
		WORD wShownMax = LEAN_LEVELS * LEAN_STEP;
		wSkiPart = wErr > wShownMax ? wErr - wShownMax :
			(wErr < -wShownMax ? wErr + wShownMax : 0);
		wSkiShown = pJ->wSki - wErr + wSkiPart;
	}
	uwT = beamNow();
	// screen position + screen angle of the skis: project the binding and
	// a point 1 m along the skis
	WORD wSx = 0, wSy = 0, wTx = 0, wTy = 0;
	UBYTE isVisible = cameraWorldToScreen(pJ->fX, pJ->fY, 0, &wSx, &wSy) &&
		cameraWorldToScreen(
			pJ->fX + trigCos(wSkiShown), pJ->fY + trigSin(wSkiShown), 0, &wTx, &wTy
		);
	WORD wScreenAngle = isVisible ?
		trigAtan2(fix16_from_int(wSy - wTy), fix16_from_int(wTx - wSx)) : wSkiShown;
	// Flight: the optimal position shows LEVEL with the horizon (user
	// 2026-12-10) - a display-only tilt, eased in once the flight pose is
	// settled and out again for the landing (physics and shadow untouched).
	// FLIGHT_LEVEL_ANGLE: ski screen angle at which the flight figure's
	// feet-to-head line is level (tools/proto_jumper.py).
	{
		WORD wTarget = isFlightSettled ?
			trigWrap(FLIGHT_LEVEL_ANGLE + wSkiPart - wScreenAngle) : 0;
		WORD wD = trigWrap(wTarget - s_wFlightTilt);
		WORD wStep = wD / 4;
		if(!wStep && wD) {
			wStep = wD > 0 ? 1 : -1;
		}
		s_wFlightTilt = trigWrap(s_wFlightTilt + wStep);
		wScreenAngle = trigWrap(wScreenAngle + s_wFlightTilt);
	}
	if(pJ->ePhase == JP_FALL && !pJ->isAirborne) {
		// fallen on the snow: precomputed ragdoll (tools/make_falls.py)
		// over the physics' sliding position, rotated with the slope
		fix16_t fY0 = hillYAt(pJ->fX), fY1 = hillYAt(pJ->fX + F16(1));
		WORD wSlope = trigAtan2(fY1 - fY0, F16(1));
		if(!s_uwFallStart) {
			s_uwFallStart = pJ->uwTick ? pJ->uwTick : 1;
			WORD wRel = trigWrap(pJ->wSki - wSlope);
			s_ubFallVariant = pJ->fImpact > F16(4.5) ? FALL_SLIDE :
				(wRel < -ANGLE_DEG(6) ? FALL_FORWARD : (wRel > ANGLE_DEG(6) ? FALL_BACKWARD : FALL_SLIDE));
		}
		WORD wGx = 0, wGy = 0, wG2x = 0, wG2y = 0;
		UBYTE isOn = cameraWorldToScreen(pJ->fX, fY0, 0, &wGx, &wGy) &&
			cameraWorldToScreen(pJ->fX + F16(1), fY1, 0, &wG2x, &wG2y);
		WORD wScreenSlope = isOn ?
			trigAtan2(fix16_from_int(wGy - wG2y), fix16_from_int(wG2x - wGx)) : 0;
		jumperGfxDrawFall(wGx, wGy, wScreenSlope, s_ubFallVariant,
			(pJ->uwTick - s_uwFallStart) >> 1, isOn);
	}
	else {
		jumperGfxDraw(
			wSx, wSy, wScreenAngle, &sPose,
			ubBlend >= 16 ? pJ->ubPose : JGFX_NO_CACHE,
			pJ->isSplit ? (pJ->ubLandBtn == JUMP_BTN_L ? JGFX_SPLIT_LEFT : JGFX_SPLIT_RIGHT) : 0,
			bLean, isVisible
		);
	}
	jumperGfxSetGauge(s_isGauge, s_wGaugePx);
	{
		// snow: the world streams left past the locked camera with the
		// jumper's speed, the wind pushes it (headwind = towards the jumper)
		fix16_t fVx = (pJ->ePhase == JP_INRUN || pJ->ePhase == JP_OUTRUN) ?
			fix16_mul(pJ->fSpeed, F16(0.8)) : pJ->fVx;
		if(pJ->ePhase == JP_GATE || pJ->ePhase == JP_STOPPED) {
			fVx = 0;
		}
		WORD wFlow = -(WORD)((fVx * (WORD)g_uwGameSpeed / 100) >> 14) -
			(WORD)(shownWind() >> 13);
		jumperGfxSetSnow(1, wFlow, s_isResults ? RESULTS_PANEL_Y1 : -1);
	}
	jumperGfxSetPlank(g_sPlank.isOn, g_sPlank.pX, g_sPlank.pY);
	jumperGfxSetAdBoard(g_sAdSprite.isOn, g_sAdSprite.ubWord, g_sAdSprite.wX, g_sAdSprite.wY, g_sAdSprite.wH, g_sAdSprite.wSlope);
	s_uwGfxLines = beamSince(uwT);
	// fontDrawStr is slow: changing HUD texts are rebuilt 10x per second
	if(++s_ubHudTick >= 3 || s_ubHudTick > 90) {
		s_ubHudTick = 0;
		ULONG uwB = beamNow();
		buildHud();
		for(UBYTE i = 0; i < HUD_FIELD_COUNT; ++i) {
			if(strLen(s_pHud[i]) >= HUD_BFR_LEN - 16) {
				s_pHud[i][HUD_BFR_LEN - 16] = '\0'; // never reached with the
			}                                       // current texts
		}
		s_uwBuildLines = beamSince(uwB);
	}
	UWORD uwLoopEnd = getRayPos().bfPosY;
	// beam lines incl. whole frames passed (the beam position alone wraps)
	s_uwLoopLines = (UWORD)(timerGet() - uwLoopStartFrame) * 313 + uwLoopEnd - uwLoopStart;

	ULONG uwV = beamNow();
	// Triple buffering (render.c): the back copper list may only be written
	// once the last swap happened (a vblank since copProcessBlocks). Then
	// the frame is queued and the next one starts at once, in the third
	// page - no wait for the vblank (it cost up to 230 beam lines a loop).
	while((UWORD)timerGet() == s_uwSwapFrame) {
		vPortWaitForEnd(hudGetVPort());
	}
	renderPresent();
	viewProcessManagers(s_pView);
	renderCopperUpdate();
	copProcessBlocks();
	s_uwSwapFrame = (UWORD)timerGet();
	s_uwViewLines = beamSince(uwV);
	// cap: loops start at least FRAMES_PER_LOOP frames apart (25 fps)
	// bare-scene experiment (F4): uncapped, shows what the hill + jumper reach
	UWORD uwMinFrames = s_ubExperiment ? 1 : FRAMES_PER_LOOP;
	while((UWORD)(timerGet() - s_uwLoopFrame) < uwMinFrames) {
		vPortWaitForEnd(hudGetVPort());
	}
	UWORD uwNow = timerGet();
	s_uwLoopSteps = uwNow - s_uwLoopFrame;
	s_uwLoopFrame = uwNow;
	// fps over windows of >= 50 vblanks (PAL: 1 s), only while jumping
	if(!s_isResults && s_sJumper.ePhase != JP_GATE) {
		++s_uwFpsLoops;
		s_uwFpsFrames += s_uwLoopSteps;
		if(s_uwFpsFrames >= 50) {
			s_uwFps10 = fixDivU16(s_uwFpsLoops * 500, s_uwFpsFrames);
			if(s_uwFps10 < s_uwFpsMin10) {
				s_uwFpsMin10 = s_uwFps10;
			}
			s_uwFpsLoops = 0;
			s_uwFpsFrames = 0;
		}
	}
}

// replays/rNNN.rpl, the first free number (1..999)
UBYTE g_pReplayFile[REPLAY_FILE_MAX];

UBYTE jumpSaveReplay(const tReplay *pR) {
	UBYTE *s_pBuf = g_pReplayFile;
	ULONG ulSize = replayEncode(pR, s_pBuf, REPLAY_FILE_MAX);
	if(!ulSize || !fileioMakeDir(REPLAY_DIR)) {
		return 0;
	}
	char szPath[32];
	for(UWORD n = 1; n < 1000; ++n) {
		jumpReplayPath(szPath, n);
		if(!fileioExists(szPath)) {
			return fileioSave(szPath, s_pBuf, ulSize);
		}
	}
	return 0;
}

void jumpReplayPath(char *szPath, UWORD uwNum) {
	char *p = textAppend(szPath, REPLAY_DIR "/R");
	*p++ = '0' + uwNum / 100;
	*p++ = '0' + (uwNum / 10) % 10;
	*p++ = '0' + uwNum % 10;
	textAppend(p, ".RPL");
}

void jumpRestart(void) {
	startJump();
}

void gsJumpDestroy(void) {
	// popped back to the menu: keep everything for the next jump
	sfxLoopsOff();
	inputDestroy();
	systemSetDmaBit(DMAB_SPRITE, 0);
}

void jumpShutdown(void) {
	if(!s_isCreated) {
		return;
	}
	s_isCreated = 0;
	jumperGfxDestroy();
	hudDestroy();
	renderDestroy();
	viewDestroy(s_pView);
}
