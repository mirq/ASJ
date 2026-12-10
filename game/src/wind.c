/* ASJ - dynamic wind */
#include "wind.h"
#include "hill.h"

#define DRIFT_SHIFT 8     // knots every 256 world ticks (~5 s)
#define GUST_SHIFT 5      // knots every 32 world ticks (~0.6 s)
#define SECTORS 5

// hash -> fix16 in -1..1
static fix16_t noise(UWORD uwSeed, ULONG ulKnot) {
	ULONG h = (ulKnot * 2654435761UL) ^ ((ULONG)uwSeed * 40503UL);
	h ^= h >> 15;
	h *= 2246822519UL;
	h ^= h >> 13;
	return (fix16_t)((h >> 15) & 0x1FFFF) - 65536; // 17 bits: -65536..65535
}

// smooth value noise at time t with knots every (1 << ubShift) ticks
static fix16_t valueNoise(UWORD uwSeed, ULONG ulT, UBYTE ubShift) {
	ULONG ulK = ulT >> ubShift;
	fix16_t fA = noise(uwSeed, ulK);
	fix16_t fB = noise(uwSeed, ulK + 1);
	// fraction 0..1 in fix16, smoothstep
	fix16_t fT = (fix16_t)((ulT & ((1UL << ubShift) - 1)) << (16 - ubShift));
	fix16_t fS = fix16_mul(fix16_mul(fT, fT), F16(3) - 2 * fT);
	return fA + fix16_mul(fB - fA, fS);
}

static UBYTE sectorOf(fix16_t fX) {
	if(fX <= 0) {
		return 0;
	}
	fix16_t fLen = g_sHillInfo.fHsX / SECTORS;
	if(fLen <= 0) {
		return 0;
	}
	LONG lS = fX / fLen;
	return lS >= SECTORS ? SECTORS - 1 : (UBYTE)lS;
}

static fix16_t windSector(const tWindParams *pW, ULONG ulT, UBYTE ubSector) {
	if(!pW->fVar) {
		return pW->fMean;
	}
	fix16_t fDrift = valueNoise(pW->uwSeed, ulT, DRIFT_SHIFT);
	// gusts run a little out of phase per sector (wind travels down the hill)
	fix16_t fGust = valueNoise(pW->uwSeed ^ 0x5A5A, ulT + ubSector * 11, GUST_SHIFT);
	fix16_t fOffs = fix16_mul(noise(pW->uwSeed ^ 0x1234, 1000 + ubSector), F16(0.35));
	fix16_t fN = fix16_mul(fDrift, F16(0.55)) + fix16_mul(fGust, F16(0.45)) + fOffs;
	return pW->fMean + fix16_mul(pW->fVar, fN);
}

fix16_t windAt(const tWindParams *pW, ULONG ulWorldTick, fix16_t fX) {
	return windSector(pW, ulWorldTick, sectorOf(fX));
}

fix16_t windHillAverage(const tWindParams *pW, ULONG ulWorldTick) {
	if(!pW->fVar) {
		return pW->fMean;
	}
	fix16_t fSum = 0;
	for(UBYTE i = 0; i < SECTORS; ++i) {
		fSum += windSector(pW, ulWorldTick, i);
	}
	return fSum / SECTORS;
}
