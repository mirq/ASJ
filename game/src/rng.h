/* ASJ - deterministic random numbers. Every random decision in the career /
 * competition logic takes an explicit tRng: same seed => same result, on the
 * Amiga and on the host. xorshift32, 32-bit shifts only (cheap on a 68000).
 * Pure logic, host-buildable. */
#ifndef _ASJ_RNG_H_
#define _ASJ_RNG_H_

#include <ace/types.h>

typedef struct tRng {
	ULONG ulState;   // never 0
} tRng;

// Any seed (also 0) gives a valid, well mixed state
void rngSeed(tRng *pRng, ULONG ulSeed);
ULONG rngNext(tRng *pRng);
// 0 .. uwN - 1 (uwN = 0 gives 0)
UWORD rngRange(tRng *pRng, UWORD uwN);
// wMin .. wMax inclusive
WORD rngBetween(tRng *pRng, WORD wMin, WORD wMax);
// 1 in uwDen chance of uwNum, e.g. rngChance(r, 3, 100) = 3 %
UBYTE rngChance(tRng *pRng, UWORD uwNum, UWORD uwDen);
// Approximately normal, mean 0, sigma 256 (1/256 units), clamped to +-3.4 sigma
WORD rngNormal(tRng *pRng);
// Mixes two values into a seed (round / jump slot derived seeds)
ULONG rngHash(ULONG ulA, ULONG ulB);

#endif // _ASJ_RNG_H_
