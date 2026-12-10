/* ASJ - deterministic random numbers */
#include "rng.h"

ULONG rngHash(ULONG ulA, ULONG ulB) {
	ULONG h = ulA * 0x9E3779B1UL + 0x7F4A7C15UL;
	h ^= h >> 15;
	h += ulB * 0x85EBCA6BUL;
	h ^= h >> 13;
	h *= 0xC2B2AE35UL;
	h ^= h >> 16;
	return h;
}

void rngSeed(tRng *pRng, ULONG ulSeed) {
	ULONG h = rngHash(ulSeed, 0x5EED);
	pRng->ulState = h ? h : 0x1234567;
}

ULONG rngNext(tRng *pRng) {
	ULONG x = pRng->ulState;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	pRng->ulState = x;
	return x;
}

UWORD rngRange(tRng *pRng, UWORD uwN) {
	if(!uwN) {
		return 0;
	}
	UWORD uwHi = (UWORD)(rngNext(pRng) >> 16);
	return (UWORD)(((ULONG)uwHi * uwN) >> 16);
}

WORD rngBetween(tRng *pRng, WORD wMin, WORD wMax) {
	return (WORD)(wMin + rngRange(pRng, (UWORD)(wMax - wMin + 1)));
}

UBYTE rngChance(tRng *pRng, UWORD uwNum, UWORD uwDen) {
	return rngRange(pRng, uwDen) < uwNum;
}

WORD rngNormal(tRng *pRng) {
	LONG lSum = 0;
	for(UBYTE i = 0; i < 4; ++i) {
		lSum += (UWORD)(rngNext(pRng) >> 16);
	}
	// 4 uniform 16 bit values: mean 131070, sigma 37837 -> 256 = 1 sigma
	LONG lVal = ((lSum - 131070) * 7) >> 10;
	if(lVal > 870) lVal = 870;
	if(lVal < -870) lVal = -870;
	return (WORD)lVal;
}
