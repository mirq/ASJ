/* ASJ - jumper physics and phase machine.
 * Inrun: 1D along the track table. Flight: point mass with lift and drag
 * from the angle of attack, plus an unstable pitch the player balances.
 * Outrun: 1D along the terrain. All fix16, no floats. */
#include "jumper.h"
#include "hill.h"
#include "trig.h"
#include "jumper_pose.h"

#define G F16(9.81)
#define DT jumperStepDt()   // world seconds per step (game speed)

UWORD g_uwGameSpeed = GAME_SPEED_DEFAULT;

fix16_t jumperStepDt(void) {
	// 0.02 s (1310.72 in fix16) scaled by the game speed
	return (fix16_t)(((ULONG)1311 * g_uwGameSpeed) / 100);
}

// Inrun
#define INRUN_MU F16(0.026)         // ski on the ice track
#define INRUN_KD F16(0.0021)        // crouch drag per mass (1/m)
#define START_SPEED F16(1.5)        // push-off from the bar
// Takeoff
#define PUSH_MAX F16(2.4)           // m/s perpendicular to the table
#define PUSH_ONE_BTN F16(0.6)       // one button only
#define PUSH_PERFECT_DIST F16(1.0)  // pressed 0..1 m before the edge = perfect
#define PUSH_FADE_DIST 4            // quality falls to 0 over 4 more metres
#define PUSH_LATE_TICKS 8           // late press: quality falls to 0 over 8 steps
#define BOTH_WINDOW 4               // second button within 4 steps = both
// Flight aerodynamics, per mass (1/m): lift = KL * sin(2a), drag = KD0 + KD1 sin^2(a)
#define FLIGHT_KL F16(0.0070)
#define FLIGHT_KD0 F16(0.0027)
#define FLIGHT_KD1 F16(0.0100)
#define PREP_KL_FACTOR F16(0.55)    // landing posture: less lift ...
#define PREP_KD_ADD F16(0.0016)     // ... more drag
#define WIND_LIFT F16(0.022)        // lift factor per m/s of headwind
#define ALPHA_EQ ANGLE_DEG(30)      // pitch equilibrium (unstable around it)
// 2026-12-09 (user): no way to fail in the middle of the flight, and the
// body must not start spinning on its own. Instability 2.5x weaker (was
// /40: falls within ~1.5 s untouched) and the angle of attack is held in
// ALPHA_MIN..ALPHA_MAX - a bad balance costs distance (lift / drag) and
// style, only the landing can fall.
#define INST_DIV 50                 // pitch rate = (alpha - eq) / INST_DIV per step
// (user 2026-12-09: start the flight in the perfect position, but make it
// harder to hold - was 100, gusts were half as strong)
#define GUST_16 16                  // gust per step, 1/16 turn units per jitter unit
#define TAKEOFF_SETTLE 16           // steps the body eases into the flight position
#define TAKEOFF_SNAP ANGLE_DEG(3)   // at most per step (6 deg/step looked like a jerk)
#define TELEMARK_PREP_MIN 10        // steps between the landing button and the touchdown
                                    // for a telemark (0.2 s); later with one button = fall
#define ALPHA_MIN ANGLE_DEG(2)
#define ALPHA_MAX ANGLE_DEG(58)
// Landing
// One landing button = telemark with that leg in front; both together
// (the second within BOTH_WINDOW steps) = two-footed (user 2026-12-09:
// no second press needed for the telemark)
#define PREP_EARLY_TICKS 75         // prepared > 1.5 s before touchdown
#define IMPACT_FALL F16(7.5)        // normal speed (m/s) that breaks the landing
#define LAND_ANGLE_FALL ANGLE_DEG(20) // skis vs slope at touchdown
#define LAND_ROTATE ANGLE_DEG(4)      // ski rotation per step once prepared (was 2: a badly balanced flight could not land)
// Outrun
#define OUTRUN_MU F16(0.03)
#define OUTRUN_KD F16(0.0025)
#define OUTRUN_BRAKE F16(4.2)       // m/s^2 once the slope is gentle (snowplough)
#define FALL_MU F16(0.45)

static inline fix16_t modMul(fix16_t fV, fix16_t fMod) {
	return fMod == fix16_one ? fV : fix16_mul(fV, fMod);
}

void jumperModsNeutral(tJumperMods *pMods) {
	pMods->fInrunFric = fix16_one;
	pMods->fPush = fix16_one;
	pMods->fLift = fix16_one;
	pMods->fDrag = fix16_one;
	pMods->fInstab = fix16_one;
	pMods->fLandTol = fix16_one;
}

// |v| from v^2 (m^2/s^2, fix16): fix16_sqrt costs thousands of cycles per
// call on a 68000; a 65-entry table of sqrt(k * 32) with linear
// interpolation is accurate to ~0.1 m/s over 0..2048 (v up to ~45 m/s)
static fix16_t s_pSqrt[66];
static UBYTE s_isSqrtReady;

static fix16_t fastSpeed(fix16_t fV2) {
	if(!s_isSqrtReady) {
		for(UBYTE k = 0; k < 66; ++k) {
			s_pSqrt[k] = fix16_sqrt(fix16_from_int(k * 32));
		}
		s_isSqrtReady = 1;
	}
	if(fV2 <= 0) {
		return 0;
	}
	ULONG ulIdx = (ULONG)fV2 >> 21;          // / (32 << 16)
	if(ulIdx >= 65) {
		return fix16_sqrt(fV2);
	}
	fix16_t fFrac = (fV2 & 0x1FFFFF) >> 5;   // 0..65535 within the step
	fix16_t fA = s_pSqrt[ulIdx], fB = s_pSqrt[ulIdx + 1];
	return fA + fix16_mul(fB - fA, fFrac);
}

static WORD randJitter(tJumper *pJ) {
	// tiny LCG: deterministic gusts (host sim / replays reproducible)
	pJ->uwRand = pJ->uwRand * 25173 + 13849;
	return (WORD)((pJ->uwRand >> 8) & 7) - 3; // -3..4
}

static inline fix16_t absF(fix16_t f) {
	return f < 0 ? -f : f;
}

static void setPoseRate(tJumper *pJ, UBYTE ubPose, UBYTE ubRate) {
	if(pJ->ubPose != ubPose) {
		pJ->ubPosePrev = pJ->ubPose;
		pJ->ubPose = ubPose;
		pJ->ubPoseBlend = 0;
		pJ->ubPoseRate = ubRate;
	}
}

static void setPose(tJumper *pJ, UBYTE ubPose) {
	setPoseRate(pJ, ubPose, 2); // 8 steps
}

static void setPhase(tJumper *pJ, tJumpPhase ePhase) {
	pJ->ePhase = ePhase;
	pJ->uwPhaseTick = 0;
}

// Track sample at distance fS from the gate
static void inrunAt(fix16_t fS, fix16_t *pX, fix16_t *pY, WORD *pAngle, WORD *pCurve) {
	UWORD uwLast = g_sHillInfo.uwInrunCount - 1;
	UWORD uwIdx = (UWORD)(fS >> HILL_STEP_SHIFT);
	if(uwIdx >= uwLast) {
		uwIdx = uwLast - 1;
	}
	fix16_t fFrac = (fS - ((fix16_t)uwIdx << HILL_STEP_SHIFT)) << 1;
	const tHillInrunPoint *pA = &g_pHillInrun[uwIdx];
	const tHillInrunPoint *pB = &g_pHillInrun[uwIdx + 1];
	*pX = pA->fX + fix16_mul(pB->fX - pA->fX, fFrac);
	*pY = pA->fY + fix16_mul(pB->fY - pA->fY, fFrac);
	*pAngle = pA->wAngle;
	*pCurve = pA->wAngle - pB->wAngle; // angle decrease per 0.5 m (concave > 0)
}

static fix16_t inrunLength(void) {
	return (fix16_t)(g_sHillInfo.uwInrunCount - 1) << HILL_STEP_SHIFT;
}

// Terrain slope angle (descent, turn units) at x
static WORD terrainAngle(fix16_t fX) {
	fix16_t fY0 = hillYAt(fX - F16(0.25));
	fix16_t fY1 = hillYAt(fX + F16(0.25));
	return trigAtan2(fY0 - fY1, F16(0.5));
}

void jumperInit(tJumper *pJ, fix16_t fWind) {
	jumperInitAtGate(pJ, fWind, g_pHillGateS[g_ubHill]);
}

void jumperInitAtGate(tJumper *pJ, fix16_t fWind, fix16_t fGateS) {
	tJumper sZero = {0};
	*pJ = sZero;
	pJ->fWind = fWind;
	WORD wAngle, wCurve;
	pJ->fS = fGateS; // start gate
	inrunAt(pJ->fS, &pJ->fX, &pJ->fY, &wAngle, &wCurve);
	pJ->wSki = -wAngle;
	pJ->ePhase = JP_GATE;
	pJ->ubPose = POSE_SIT;       // on the start bench (user 2026-12-10)
	pJ->ubPosePrev = POSE_SIT;
	pJ->ubPoseBlend = 16;
	pJ->uwRand = 1 + (UWORD)(fWind & 0xFFFF);
	pJ->sWindP.fMean = fWind;
	pJ->sWindP.fVar = 0;
	pJ->sWindP.fCross = 0;
	pJ->sWindP.uwSeed = 1;
	jumperModsNeutral(&pJ->sMods);
}

void jumperSetWind(tJumper *pJ, const tWindParams *pWind) {
	pJ->sWindP = *pWind;
	pJ->fWind = windAt(&pJ->sWindP, 0, pJ->fX);
	pJ->uwRand = 1 + (UWORD)((pWind->fMean ^ pWind->uwSeed) & 0xFFFF);
}

WORD jumperFlightAlpha(const tJumper *pJ) {
	WORD wGamma = trigAtan2(pJ->fVy, pJ->fVx);
	return trigWrap(pJ->wSki - wGamma);
}

fix16_t jumperHeightAboveGround(const tJumper *pJ) {
	return pJ->fY - hillYAt(pJ->fX);
}

static void applyPush(tJumper *pJ, fix16_t fQuality) {
	if(fQuality <= 0) {
		return;
	}
	fix16_t fBtn = pJ->eTakeoffBtns == TAKEOFF_BOTH ? fix16_one : PUSH_ONE_BTN;
	fix16_t fPush = fix16_mul(fix16_mul(modMul(PUSH_MAX, pJ->sMods.fPush), fQuality), fBtn);
	// normal of the table, pointing up and forward
	WORD wTable = -g_pHillInrun[g_sHillInfo.uwInrunCount - 1].wAngle;
	WORD wNormal = wTable + ANGLE_QUARTER;
	pJ->fVx += fix16_mul(trigCos(wNormal), fPush);
	pJ->fVy += fix16_mul(trigSin(wNormal), fPush);
	pJ->fTakeoffQuality = fQuality;
	pJ->isPushed = 1;
}

static fix16_t earlyQuality(fix16_t fDist) {
	if(fDist <= PUSH_PERFECT_DIST) {
		return fix16_one;
	}
	fix16_t fQ = fix16_one - (fDist - PUSH_PERFECT_DIST) / PUSH_FADE_DIST;
	return fQ > 0 ? fQ : 0;
}

static void takeoffButtons(tJumper *pJ, const tJumpInput *pIn) {
	UBYTE ubBtn = pIn->ubPressed & (JUMP_BTN_L | JUMP_BTN_R);
	if(!ubBtn) {
		return;
	}
	if(pJ->eTakeoffBtns == TAKEOFF_NONE) {
		pJ->uwTakeoffPressTick = pJ->uwTick;
		pJ->eTakeoffBtns = (ubBtn == (JUMP_BTN_L | JUMP_BTN_R)) ? TAKEOFF_BOTH : TAKEOFF_ONE;
		pJ->ubTakeoffBtn = ubBtn; // remember which one came first
		if(pJ->ePhase == JP_INRUN) {
			pJ->fTakeoffDist = inrunLength() - pJ->fS;
			pJ->isPushPending = 1;
		}
		else {
			// late: already past the edge
			UWORD uwLate = pJ->uwPhaseTick;
			pJ->fTakeoffDist = -fix16_mul(fix16_mul(pJ->fTakeoffSpeed, F16(0.2778)), DT) * uwLate;
			fix16_t fQ = uwLate >= PUSH_LATE_TICKS ? 0 :
				fix16_one - fix16_from_int(uwLate) / PUSH_LATE_TICKS;
			applyPush(pJ, fQ);
		}
		setPose(pJ, POSE_TAKEOFF);
	}
	else if(
		pJ->eTakeoffBtns == TAKEOFF_ONE && !(ubBtn & pJ->ubTakeoffBtn) &&
		pJ->uwTick - pJ->uwTakeoffPressTick <= BOTH_WINDOW
	) {
		// second button in time: upgrade to a full push
		pJ->eTakeoffBtns = TAKEOFF_BOTH;
		if(pJ->isPushed) {
			fix16_t fQ = pJ->fTakeoffQuality;
			pJ->isPushed = 0;
			// add the missing part of the push
			fix16_t fMissing = fix16_mul(fQ, fix16_one - PUSH_ONE_BTN);
			WORD wNormal = -g_pHillInrun[g_sHillInfo.uwInrunCount - 1].wAngle + ANGLE_QUARTER;
			fix16_t fPush = fix16_mul(modMul(PUSH_MAX, pJ->sMods.fPush), fMissing);
			pJ->fVx += fix16_mul(trigCos(wNormal), fPush);
			pJ->fVy += fix16_mul(trigSin(wNormal), fPush);
			pJ->isPushed = 1;
		}
	}
}

static void stepInrun(tJumper *pJ, const tJumpInput *pIn) {
	fix16_t fX, fY;
	WORD wAngle, wCurve;
	inrunAt(pJ->fS, &fX, &fY, &wAngle, &wCurve);
	fix16_t fSin = trigSin(wAngle), fCos = trigCos(wAngle);
	fix16_t fV = pJ->fSpeed;
	fix16_t fV2 = fix16_mul(fV, fV);
	// curvature (1/m) = angle decrease per 0.5 m in radians * 2
	fix16_t fKappa = fix16_mul(fix16_from_int(wCurve), F16(2.0 * 6.2831853 / 4096));
	fix16_t fNormal = fix16_mul(G, fCos) + fix16_mul(fV2, fKappa);
	fix16_t fAcc = fix16_mul(G, fSin) - fix16_mul(modMul(INRUN_MU, pJ->sMods.fInrunFric), fNormal) -
		fix16_mul(modMul(INRUN_KD, pJ->sMods.fInrunFric), fV2);
	pJ->fSpeed += fix16_mul(fAcc, DT);
	pJ->fS += fix16_mul(pJ->fSpeed, DT);
	inrunAt(pJ->fS, &pJ->fX, &pJ->fY, &wAngle, &wCurve);
	pJ->wSki = -wAngle;
	takeoffButtons(pJ, pIn);

	if(pJ->fS >= inrunLength()) {
		// leave the table
		WORD wTable = -g_pHillInrun[g_sHillInfo.uwInrunCount - 1].wAngle;
		pJ->fX = 0;
		pJ->fY = 0;
		pJ->fVx = fix16_mul(trigCos(wTable), pJ->fSpeed);
		pJ->fVy = fix16_mul(trigSin(wTable), pJ->fSpeed);
		pJ->fTakeoffSpeed = fix16_mul(pJ->fSpeed, F16(3.6));
		pJ->wSki = wTable;
		pJ->isAirborne = 1;
		setPhase(pJ, JP_FLIGHT);
		if(pJ->isPushPending) {
			pJ->isPushPending = 0;
			applyPush(pJ, earlyQuality(pJ->fTakeoffDist));
		}
	}
}

static void landingButtons(tJumper *pJ, const tJumpInput *pIn) {
	UBYTE ubBtn = pIn->ubPressed & (JUMP_BTN_L | JUMP_BTN_R);
	if(!ubBtn) {
		return;
	}
	if(!pJ->uwLandPressTick) {
		pJ->uwLandPressTick = pJ->uwTick;
		pJ->ubLandBtn = ubBtn;
		// the landing posture builds up over ~0.3 s: pressed at the right
		// moment it is complete just as the skis touch, pressed late the
		// jumper touches down half-prepared, early he flies in it stiffly
		if(ubBtn == (JUMP_BTN_L | JUMP_BTN_R)) {
			pJ->isSplit = 0; // both at once: two-footed
			setPoseRate(pJ, POSE_TWO_FOOT, 1);
		}
		else {
			pJ->isSplit = 1; // one button: telemark, that leg in front
			setPoseRate(pJ, POSE_TELEMARK, 1);
		}
	}
	else if(
		pJ->isSplit && !(ubBtn & pJ->ubLandBtn) &&
		pJ->uwTick - pJ->uwLandPressTick <= BOTH_WINDOW
	) {
		// the other button almost together: two-footed after all
		pJ->isSplit = 0;
		setPoseRate(pJ, POSE_TWO_FOOT, 1);
	}
}

static void touchdown(tJumper *pJ) {
	pJ->isAirborne = 0;
	WORD wSlope = -terrainAngle(pJ->fX); // world angle of the slope surface
	// impact speed along the slope normal
	WORD wNormal = wSlope + ANGLE_QUARTER;
	fix16_t fVn = -(fix16_mul(pJ->fVx, trigCos(wNormal)) + fix16_mul(pJ->fVy, trigSin(wNormal)));
	pJ->fImpact = fVn;
	pJ->fWindAvg = pJ->uwFlightTicks ? pJ->fWindSum / pJ->uwFlightTicks : pJ->fWind;
	fix16_t fDist = hillDistAt(pJ->fX);
	pJ->fDistance = (fDist >> 15) << 15; // floor to 0.5 m

	WORD wSkiVsSlope = trigWrap(pJ->wSki - wSlope);
	if(wSkiVsSlope < 0) {
		wSkiVsSlope = -wSkiVsSlope;
	}
	UBYTE isFall = 0;
	if(pJ->ePhase == JP_FALL || !pJ->uwLandPressTick) {
		isFall = 1; // no landing prepared
	}
	else if(
		fVn > modMul(IMPACT_FALL, pJ->sMods.fLandTol) ||
		wSkiVsSlope > (WORD)(modMul(fix16_from_int(LAND_ANGLE_FALL), pJ->sMods.fLandTol) >> 16)
	) {
		isFall = 1;
	}
	else if(pJ->isSplit && pJ->uwTick - pJ->uwLandPressTick < TELEMARK_PREP_MIN) {
		// one button pressed a moment before the snow: the legs are still
		// splitting at the touchdown - a crash (user 2026-12-10; it used to
		// pass as a two-footed landing). Both buttons late stay two-footed.
		isFall = 1;
	}
	if(pJ->uwLandPressTick && pJ->uwTick - pJ->uwLandPressTick > PREP_EARLY_TICKS) {
		pJ->ubPrepEarly = 1;
	}

	// speed along the slope
	fix16_t fAlong = fix16_mul(pJ->fVx, trigCos(wSlope)) + fix16_mul(pJ->fVy, trigSin(wSlope));
	pJ->fSpeed = fAlong > 0 ? fAlong : 0;
	pJ->fY = hillYAt(pJ->fX);
	pJ->wSki = wSlope;

	if(isFall) {
		pJ->eLand = LAND_FALL;
		pJ->isSplit = 0;
		setPose(pJ, POSE_FALL);
		setPhase(pJ, JP_FALL);
	}
	else {
		pJ->eLand = pJ->isSplit ? LAND_TELEMARK : LAND_TWO_FOOT;
		// absorb the impact: knees go deep fast, then rise (stepGround)
		setPoseRate(pJ, POSE_ABSORB, 3);
		setPhase(pJ, JP_OUTRUN);
	}
}

static void stepFlight(tJumper *pJ, const tJumpInput *pIn) {
	if(pJ->ePhase == JP_FLIGHT) {
		// a late takeoff press (or the second takeoff button) is still
		// possible right after the edge; after that buttons mean landing
		UBYTE isTakeoffOpen = (
			(pJ->eTakeoffBtns == TAKEOFF_NONE && pJ->uwPhaseTick <= PUSH_LATE_TICKS) ||
			(pJ->eTakeoffBtns == TAKEOFF_ONE && pJ->uwTick - pJ->uwTakeoffPressTick <= BOTH_WINDOW)
		);
		if(isTakeoffOpen) {
			takeoffButtons(pJ, pIn);
		}
		else if(pJ->uwPhaseTick > 10) {
			landingButtons(pJ, pIn);
		}
	}

	// Wind acts as a lift factor (+ headwind = more lift): applying it to
	// the relative air velocity raised drag as much as lift and headwind
	// ended up SHORTER
	fix16_t fVxr = pJ->fVx;
	fix16_t fVyr = pJ->fVy;
	fix16_t fSpeed = fastSpeed(fix16_mul(fVxr, fVxr) + fix16_mul(fVyr, fVyr));
	WORD wAlpha = jumperFlightAlpha(pJ);

	fix16_t fKl, fKd;
	if(pJ->ePhase == JP_FALL) {
		fKl = 0;
		fKd = F16(0.006);
	}
	else {
		fix16_t fSinA = trigSin(wAlpha);
		fKl = fix16_mul(FLIGHT_KL, trigSin(wAlpha * 2));
		fKd = FLIGHT_KD0 + fix16_mul(FLIGHT_KD1, fix16_mul(fSinA, fSinA));
		fKl = fix16_mul(fKl, fix16_one + fix16_mul(pJ->fWind, WIND_LIFT));
		fKl = modMul(fKl, pJ->sMods.fLift);
		fKd = modMul(fKd, pJ->sMods.fDrag);
		if(pJ->uwLandPressTick) {
			fKl = fix16_mul(fKl, PREP_KL_FACTOR);
			fKd += PREP_KD_ADD;
		}
	}
	fix16_t fAx = fix16_mul(fSpeed, -fix16_mul(fKd, fVxr) - fix16_mul(fKl, fVyr));
	fix16_t fAy = fix16_mul(fSpeed, -fix16_mul(fKd, fVyr) + fix16_mul(fKl, fVxr)) - G;
	pJ->fVx += fix16_mul(fAx, DT);
	pJ->fVy += fix16_mul(fAy, DT);
	pJ->fX += fix16_mul(pJ->fVx, DT);
	pJ->fY += fix16_mul(pJ->fVy, DT);

	if(pJ->ePhase == JP_FLIGHT && pJ->uwLandPressTick) {
		// landing prepared: the skis come parallel to the slope by themselves
		WORD wSlope = -terrainAngle(pJ->fX);
		WORD wDiff = trigWrap(wSlope - pJ->wSki);
		if(wDiff > LAND_ROTATE) wDiff = LAND_ROTATE;
		if(wDiff < -LAND_ROTATE) wDiff = -LAND_ROTATE;
		pJ->wSki += wDiff;
	}
	else if(pJ->ePhase == JP_FLIGHT) {
		// pitch: player lean + instability around the equilibrium + gusts
		// instability + gusts are world motion: scaled with the game speed,
		// so balancing is as hard per metre of flight, just slower. In 1/16
		// turn units with the remainder carried over: scaled whole units
		// rounded the small drift away to nothing at 70 %
		WORD wDrift = 0;
		if(pJ->uwPhaseTick < TAKEOFF_SETTLE) {
			// leaving the table: the body snaps into the perfect flight
			// position (angle of attack = optimum); the player takes over
			// from there and has to hold it
			WORD wGamma = trigAtan2(pJ->fVy, pJ->fVx);
			WORD wDiff = trigWrap(wGamma + JUMPER_ALPHA_OPT - pJ->wSki);
			wDiff /= 4; // ease in: a quarter of what is left per step
			if(wDiff > TAKEOFF_SNAP) wDiff = TAKEOFF_SNAP;
			if(wDiff < -TAKEOFF_SNAP) wDiff = -TAKEOFF_SNAP;
			pJ->wSki += wDiff;
			pJ->wDriftAcc = 0;
		}
		else {
			LONG lDrift16 = ((LONG)(wAlpha - ALPHA_EQ) * 16) / INST_DIV + randJitter(pJ) * GUST_16;
			if(pJ->sWindP.fCross) {
				// cross wind shakes the body: extra gusts, ~0.5x per m/s
				lDrift16 += (randJitter(pJ) * (WORD)(fix16_mul(pJ->sWindP.fCross, F16(8)) >> 16));
			}
			if(pJ->sMods.fInstab != fix16_one) {
				lDrift16 = (LONG)fix16_mul(lDrift16, pJ->sMods.fInstab);
			}
			pJ->wDriftAcc += (WORD)((lDrift16 * (WORD)g_uwGameSpeed) / 100);
			wDrift = pJ->wDriftAcc >> 4;
			pJ->wDriftAcc -= wDrift << 4;
			pJ->wSki += pIn->wLean + wDrift;
		}
		pJ->wDrift = wDrift;
		if(pJ->uwPhaseTick >= TAKEOFF_SETTLE) {
			// keep the attack angle in range: leaning further does nothing
			WORD wGamma = trigAtan2(pJ->fVy, pJ->fVx);
			WORD wNew = trigWrap(pJ->wSki - wGamma);
			if(wNew < ALPHA_MIN) pJ->wSki = wGamma + ALPHA_MIN;
			if(wNew > ALPHA_MAX) pJ->wSki = wGamma + ALPHA_MAX;
		}
		WORD wErr = wAlpha - JUMPER_ALPHA_OPT;
		pJ->fBalanceErr += fix16_from_int(wErr < 0 ? -wErr : wErr) / 11; // ~degrees
		++pJ->uwFlightTicks;
		pJ->fWindSum += pJ->fWind;
		if(pJ->uwPhaseTick == 4 && pJ->ubPose == POSE_TAKEOFF) {
			setPose(pJ, POSE_FLIGHT);
		}
		else if(pJ->uwPhaseTick == 14 && pJ->ubPose == POSE_CROUCH) {
			setPose(pJ, POSE_FLIGHT); // never pushed: still go to flight pose
		}
	}
	else {
		pJ->wSki += ANGLE_DEG(4); // tumbling
	}

	fix16_t fH = jumperHeightAboveGround(pJ);
	if(fH > 0) {
		UWORD uwDm = (UWORD)(fix16_mul(fH, F16(10)) >> 16);
		if(uwDm > pJ->uwMaxHeight) {
			pJ->uwMaxHeight = uwDm;
		}
	}
	if(fH <= 0 && pJ->fX > 0) {
		touchdown(pJ);
	}
}

static void stepGround(tJumper *pJ, UBYTE isFall) {
	WORD wDescent = terrainAngle(pJ->fX);
	fix16_t fSin = trigSin(wDescent), fCos = trigCos(wDescent);
	fix16_t fV = pJ->fSpeed;
	fix16_t fAcc = fix16_mul(G, fSin) -
		fix16_mul(isFall ? FALL_MU : OUTRUN_MU, fix16_mul(G, fCos)) -
		fix16_mul(OUTRUN_KD, fix16_mul(fV, fV));
	if(wDescent < ANGLE_DEG(8) && pJ->fX > g_sHillInfo.fHsX) {
		fAcc -= OUTRUN_BRAKE;
	}
	fV += fix16_mul(fAcc, DT);
	if(fV <= F16(0.3)) {
		fV = 0;
		setPhase(pJ, JP_STOPPED);
		if(!isFall) {
			setPose(pJ, POSE_STAND);
			pJ->isSplit = 0;
		}
	}
	pJ->fSpeed = fV;
	pJ->fX += fix16_mul(fix16_mul(fV, fCos), DT);
	pJ->fY = hillYAt(pJ->fX);
	if(!isFall) {
		pJ->wSki = -wDescent;
		if(pJ->uwPhaseTick == 10) {
			// rise out of the absorb into the landing posture
			setPoseRate(pJ, pJ->eLand == LAND_TELEMARK ? POSE_TELEMARK : POSE_TWO_FOOT, 1);
		}
		else if(pJ->uwPhaseTick == 70) {
			setPoseRate(pJ, POSE_STAND, 1);
			pJ->isSplit = 0;
		}
	}
}

void jumperStep(tJumper *pJ, const tJumpInput *pIn) {
	++pJ->uwTick;
	++pJ->uwPhaseTick;
	// world clock for the wind (game speed scales world motion)
	pJ->ubWorldFrac += (UBYTE)g_uwGameSpeed;
	while(pJ->ubWorldFrac >= 100) {
		pJ->ubWorldFrac -= 100;
		++pJ->ulWorldTick;
	}
	if(pJ->sWindP.fVar) {
		pJ->fWind = windAt(&pJ->sWindP, pJ->ulWorldTick, pJ->fX);
	}
	if(pJ->ubPoseBlend < 16) {
		pJ->ubPoseBlend += pJ->ubPoseRate ? pJ->ubPoseRate : 2;
		if(pJ->ubPoseBlend > 16) {
			pJ->ubPoseBlend = 16;
		}
	}
	switch(pJ->ePhase) {
		case JP_GATE:
			if(pIn->ubPressed & JUMP_BTN_L) {
				pJ->fSpeed = START_SPEED;
				setPhase(pJ, JP_INRUN);
				setPose(pJ, POSE_CROUCH);
			}
			break;
		case JP_INRUN:
			stepInrun(pJ, pIn);
			break;
		case JP_FLIGHT:
			stepFlight(pJ, pIn);
			break;
		case JP_OUTRUN:
			stepGround(pJ, 0);
			break;
		case JP_FALL:
			if(pJ->isAirborne) {
				stepFlight(pJ, pIn); // falling through the air
			}
			else {
				stepGround(pJ, 1);
			}
			break;
		case JP_STOPPED:
			break;
	}
}
