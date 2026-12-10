/* ASJ - fixed point atan2 */
#include "trig.h"

WORD trigAtan2(fix16_t fY, fix16_t fX) {
	ULONG ulAx = fX < 0 ? -fX : fX;
	ULONG ulAy = fY < 0 ? -fY : fY;
	if(!ulAx && !ulAy) {
		return 0;
	}
	// Scale both down so the ratio division stays within 16 bits (divu)
	while((ulAx | ulAy) & 0xFFFF0000) {
		ulAx >>= 1;
		ulAy >>= 1;
	}
	WORD wOct;
	if(ulAx >= ulAy) {
		UWORD uwIdx = ulAx ? (UWORD)fixDivU16(ulAy << 8, (UWORD)ulAx) : 0;
		wOct = g_pAtanTab[uwIdx];
	}
	else {
		UWORD uwIdx = (UWORD)fixDivU16(ulAx << 8, (UWORD)ulAy);
		wOct = ANGLE_QUARTER - g_pAtanTab[uwIdx];
	}
	if(fX < 0) {
		wOct = ANGLE_HALF - wOct;
	}
	if(fY < 0) {
		wOct = -wOct;
	}
	return trigWrap(wOct);
}
