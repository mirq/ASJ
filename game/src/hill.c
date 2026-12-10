/* ASJ - hill profile lookups */
#include "hill.h"

const tHill *g_pHill = &g_pHills[3];
UBYTE g_ubHill = 3;

void hillSelect(UBYTE ubIdx) {
	g_ubHill = ubIdx;
	g_pHill = &g_pHills[ubIdx];
}

static fix16_t lerpTable(const fix16_t *pTab, UWORD uwCount, fix16_t fOffs) {
	if(fOffs <= 0) {
		return pTab[0];
	}
	UWORD uwIdx = (UWORD)(fOffs >> HILL_STEP_SHIFT);
	if(uwIdx >= uwCount - 1) {
		return pTab[uwCount - 1];
	}
	// fraction within the 0.5 m step, as fix16 0..1
	fix16_t fFrac = (fOffs & ((1 << HILL_STEP_SHIFT) - 1)) << 1;
	fix16_t fA = pTab[uwIdx];
	fix16_t fB = pTab[uwIdx + 1];
	return fA + fix16_mul(fB - fA, fFrac);
}

fix16_t hillYAt(fix16_t fX) {
	return lerpTable(
		g_pHillTerrainY, g_sHillInfo.uwTerrainCount, fX - g_sHillInfo.fTerrainX0
	);
}

fix16_t hillDistAt(fix16_t fX) {
	if(fX <= 0) {
		return 0;
	}
	return lerpTable(g_pHillDist, g_sHillInfo.uwDistCount, fX);
}

fix16_t hillGateOffsetS(WORD wSteps) {
	fix16_t fS = g_pHillGateS[g_ubHill] - (fix16_t)wSteps * HILL_GATE_STEP;
	fix16_t fMax = ((fix16_t)(g_sHillInfo.uwInrunCount - 1) << HILL_STEP_SHIFT) - F16(30);
	if(fS < 0) fS = 0;
	if(fS > fMax) fS = fMax;
	return fS;
}
