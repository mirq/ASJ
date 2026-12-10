/* ASJ - FIS-style scoring */
#include "scoring.h"
#include "hill.h"


void scoringCompute(
	const tJumper *pJ, UWORD uwSeed, fix16_t fGateLowered, UBYTE isWindComp,
	tJumpScore *pScore
) {
	// Distance points
	fix16_t fPts = g_sHillInfo.fKPoints + fix16_mul(g_sHillInfo.fMeterValue, pJ->fDistance - g_sHillInfo.fK);
	pScore->fDistPts = fPts > 0 ? fPts : 0;

	// Style: deductions in half points, common to all judges
	WORD wDeduct = 0;
	if(pJ->uwFlightTicks) {
		// average |alpha - optimum| in degrees: 1 point per 3 degrees, max 4
		WORD wAvg = (WORD)((pJ->fBalanceErr / pJ->uwFlightTicks) >> 16);
		WORD wFlight = (wAvg * 2) / 3;
		wDeduct += wFlight > 8 ? 8 : wFlight;
	}
	if(pJ->eTakeoffBtns == TAKEOFF_ONE) {
		wDeduct += 1;
	}
	if(pJ->fTakeoffQuality < F16(0.5)) {
		wDeduct += 1;
	}
	switch(pJ->eLand) {
		case LAND_TELEMARK: break;
		case LAND_TWO_FOOT: wDeduct += 4; break;
		case LAND_FALL: wDeduct += 14; break;
		default: wDeduct += 14; break;
	}
	if(pJ->ubPrepEarly) {
		wDeduct += 1;
	}

	UWORD uwRand = uwSeed | 1;
	UBYTE ubHi = 0, ubLo = 0;
	for(UBYTE i = 0; i < JUDGE_COUNT; ++i) {
		uwRand = uwRand * 25173 + 13849;
		WORD wJitter = (WORD)((uwRand >> 9) % 3) - 1; // -1..1 half point
		WORD wNote = 40 - wDeduct + wJitter;
		if(wNote > 40) wNote = 40;
		if(wNote < 0) wNote = 0;
		pScore->pJudgeHalf[i] = (UBYTE)wNote;
		if(wNote > pScore->pJudgeHalf[ubHi]) ubHi = i;
		if(wNote < pScore->pJudgeHalf[ubLo]) ubLo = i;
	}
	if(ubHi == ubLo) {
		ubLo = (ubHi + 1) % JUDGE_COUNT; // all equal: drop two different ones
	}
	pScore->ubDropHi = ubHi;
	pScore->ubDropLo = ubLo;
	UWORD uwSum = 0;
	for(UBYTE i = 0; i < JUDGE_COUNT; ++i) {
		if(i != ubHi && i != ubLo) {
			uwSum += pScore->pJudgeHalf[i];
		}
	}
	pScore->uwStyleHalf = uwSum;
	pScore->fWindPts = 0;
	if(isWindComp) {
		fix16_t fF = g_pHillWindPts[g_ubHill];
		pScore->fWindPts = pJ->fWindAvg > 0 ?
			-fix16_mul(pJ->fWindAvg, fF) : fix16_mul(-pJ->fWindAvg, fix16_mul(fF, F16(1.21)));
	}
	pScore->fGatePts = fix16_mul(fGateLowered, g_pHillGatePts[g_ubHill]);
	pScore->fTotal = pScore->fDistPts + fix16_from_int(uwSum) / 2 + pScore->fWindPts + pScore->fGatePts;
	if(pScore->fTotal < 0) {
		pScore->fTotal = 0;
	}
}
