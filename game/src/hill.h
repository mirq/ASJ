/* ASJ - hill set: inrun track, landing profile, terrain heightfield.
 * World space: fix16 metres, x right, y UP, origin at the takeoff edge.
 * Data comes from tools/make_hill.py (hill_data.c), start gates from
 * tools/host_sim.c --write-gates (hill_gates.c). Both generated. */
#ifndef _ASJ_HILL_H_
#define _ASJ_HILL_H_

#include "fastfix.h"
#include <ace/types.h>

#define HILL_STEP_SHIFT 15 // tables are sampled every 0.5 m = 1 << 15 in fix16

typedef struct tHillInfo {
	fix16_t fK, fHs;          // construction point / hill size (distances)
	fix16_t fKx, fKy, fHsX, fHsY;
	fix16_t fTopX, fTopY;     // top of the inrun track
	fix16_t fTerrainX0;       // x of pTerrainY[0]
	UWORD uwTerrainCount;
	UWORD uwDistCount;        // pDist[i] = distance at x = i * 0.5
	UWORD uwInrunCount;       // pInrun[i] at track arc length i * 0.5 from the top
	UWORD uwVertCount;
	fix16_t fTableHeight;
	fix16_t fMeterValue;      // FIS distance points per metre
	fix16_t fKPoints;         // points for a jump to K (60, flying hills 120)
	fix16_t fParallaxX;       // landscape px per metre of camera x
	fix16_t fParallaxY;       // landscape px per metre of camera y
} tHillInfo;

typedef struct tHillInrunPoint {
	fix16_t fX, fY;
	WORD wAngle;              // descent angle (turn units, positive = downhill to the right)
} tHillInrunPoint;

typedef struct tHillVertex {
	fix16_t fX, fY;
} tHillVertex;

// Track mark across the track (sorted by x): 0 = 5 m, 1 = 10 m, 2 = K, 3 = HS
typedef struct tHillMark {
	fix16_t fX, fY;
	UWORD uwKind;
} tHillMark;

typedef struct tHill {
	const char *szName;
	tHillInfo sInfo;
	const tHillInrunPoint *pInrun;
	const fix16_t *pTerrainY;
	const fix16_t *pDist;
	const tHillVertex *pVerts;
	const tHillMark *pMarks;
	UWORD uwMarkCount;
} tHill;

extern const UBYTE g_ubHillCount;
extern const tHill g_pHills[];
extern const fix16_t g_pHillGateS[];  // per hill: start distance from the inrun top
extern const tHill *g_pHill;          // the current hill
extern UBYTE g_ubHill;

// Current hill shortcuts
#define g_sHillInfo (g_pHill->sInfo)
#define g_pHillInrun (g_pHill->pInrun)
#define g_pHillTerrainY (g_pHill->pTerrainY)
#define g_pHillDist (g_pHill->pDist)
#define g_pHillVerts (g_pHill->pVerts)
#define g_szHillName (g_pHill->szName)

void hillSelect(UBYTE ubIdx);

// Start distance for a gate offset in 1 m steps (+ = higher = longer) from
// the current hill's default gate, clamped to the inrun
#define HILL_GATE_STEP F16(1)
fix16_t hillGateOffsetS(WORD wSteps);

// Compensation (tools/host_sim.c --write-gates, hill_gates.c): points per
// m/s of average headwind (subtracted; tailwind added x1.21, FIS-like) and
// per metre of start lowered (added)
extern const fix16_t g_pHillWindPts[];
extern const fix16_t g_pHillGatePts[];

// Terrain height at world x (linear interpolation, clamped to the table)
fix16_t hillYAt(fix16_t fX);

// Distance along the landing profile for x >= 0 (0 for x < 0)
fix16_t hillDistAt(fix16_t fX);

#endif // _ASJ_HILL_H_
