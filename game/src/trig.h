/* ASJ - fixed point trigonometry on lookup tables (no FPU, no libm).
 * Angles are WORD turn units: ANGLE_FULL = 4096 = 360 degrees,
 * counter-clockwise, y axis up (world space). */
#ifndef _ASJ_TRIG_H_
#define _ASJ_TRIG_H_

#include "fastfix.h"
#include <ace/types.h>

#define ANGLE_FULL 4096
#define ANGLE_HALF 2048
#define ANGLE_QUARTER 1024
#define ANGLE_MASK (ANGLE_FULL - 1)
// Degrees -> turn units, compile-time constants only
#define ANGLE_DEG(d) ((WORD)((d) * ANGLE_FULL / 360))

extern const fix16_t g_pSinQuarter[ANGLE_QUARTER + 1];
extern const UWORD g_pAtanTab[257];

static inline fix16_t trigSin(WORD wAngle) {
	UWORD uwA = (UWORD)wAngle & ANGLE_MASK;
	if(uwA < ANGLE_QUARTER) {
		return g_pSinQuarter[uwA];
	}
	if(uwA < ANGLE_HALF) {
		return g_pSinQuarter[ANGLE_HALF - uwA];
	}
	if(uwA < ANGLE_HALF + ANGLE_QUARTER) {
		return -g_pSinQuarter[uwA - ANGLE_HALF];
	}
	return -g_pSinQuarter[ANGLE_FULL - uwA];
}

static inline fix16_t trigCos(WORD wAngle) {
	return trigSin(wAngle + ANGLE_QUARTER);
}

// atan2 in turn units, result in -2048..2047. Inputs in any consistent unit.
WORD trigAtan2(fix16_t fY, fix16_t fX);

// Wraps an angle difference into -2048..2047
static inline WORD trigWrap(WORD wAngle) {
	return (WORD)(wAngle << 4) >> 4;
}

#endif // _ASJ_TRIG_H_
