/* ASJ - dynamic wind. Deterministic: the wind is a pure function of the
 * parameters, the WORLD time and the jumper's x - the host sim, rival
 * jumps watched in 3D and replays all see the same wind.
 *   wind = mean + var * (0.55 drift + 0.45 gust) + sector offset
 * drift: smooth value noise, knots every 4 s; gusts: knots every 0.6 s;
 * five sectors from the table to HS, each with its own offset (+-0.35 var).
 * var = 0 and cross = 0 give exactly the mean (old constant wind). */
#ifndef _ASJ_WIND_H_
#define _ASJ_WIND_H_

#include "fastfix.h"
#include <ace/types.h>

typedef struct tWindParams {
	fix16_t fMean;    // m/s, + = headwind
	fix16_t fVar;     // drift + gust amplitude, m/s
	fix16_t fCross;   // cross wind, m/s: extra pitch disturbance in flight
	UWORD uwSeed;
} tWindParams;

// World time in 1/50 s steps (physics ticks x game speed)
fix16_t windAt(const tWindParams *pW, ULONG ulWorldTick, fix16_t fX);
// Average over the five sectors (what the HUD "live wind" shows)
fix16_t windHillAverage(const tWindParams *pW, ULONG ulWorldTick);

#endif // _ASJ_WIND_H_
