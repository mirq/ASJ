/* ASJ - blitter filled vector polygons (line + area fill, as in ACE's
 * showcase lines.c), rendered via a separate 1-plane EDGE buffer:
 *   1. one-dot XOR edge lines into the (clean) edge buffer
 *   2. fill blit A = edge buffer -> D = one plane of the display bitmap.
 *      The fill OVERWRITES the whole destination plane, so it needs no clear.
 *   3. the same lines again in XOR leave the edge buffer clean for the next
 *      polygon - much cheaper than a clear blit.
 * The edge buffer has one guard row on top (edge row = screen row + 1):
 * one-dot lines skip their first (top) pixel, and a polygon clipped at the
 * screen top puts that skipped pixel into the guard row. */
#ifndef _ASJ_VECFILL_H_
#define _ASJ_VECFILL_H_

#include <ace/utils/bitmap.h>

#define VECFILL_MAX_LINES 192

typedef struct tVecPoint {
	WORD wX, wY;   // screen pixels, may lie far outside the screen
} tVecPoint;

// uwWidth x uwHeight screen area; the destination area starts at word
// uwDstWordX of the destination bitmap (hidden margin before it)
void vecFillCreate(UWORD uwWidth, UWORD uwHeight, UWORD uwDstWordX);
void vecFillDestroy(void);

// Per destination buffer: rows the last fill on it could have touched
// (rows outside are already empty above / full below). Start with 0, height.
typedef struct tVecFillBand {
	UWORD uwTop, uwBottom;
} tVecFillBand;

// Fills the area BELOW a heightfield polyline (points sorted by x, equal x
// allowed for vertical steps) into plane ubPlane of pDst (rows 0..height-1).
// Everything outside the polyline's x range counts as "not filled".
void vecFillHeightfield(
	const tVecPoint *pPoints, UWORD uwCount, tBitMap *pDst, UBYTE ubPlane,
	tVecFillBand *pBand
);

// vecFillHeightfield starts the fill blit and returns; call this (it waits
// for the blitter) before the next blitter use - XOR-erases the edges
void vecFillFinish(void);

// General polygons (the chase view's track ribbon, structure faces):
//   vecFillPolyBegin(); vecFillPolyAdd(...) per closed polygon;
//   vecFillPolyRun(pDst, plane, pBand);  ... CPU work ...  vecFillFinish();
// Polygons are filled even-odd: separate polygons must not overlap, a
// shared edge (same two points) cancels out = the two merge. Points may lie
// far off screen: parts left of the screen are dropped (the right-to-left
// fill runs on to column 0 anyway), parts right of it collapse onto the last
// column. pBand: rows that may hold set pixels on this buffer now (the
// caller widens it after drawing extra things into the plane); the fill
// overwrites union(pBand, polygon rows) and sets pBand = polygon rows.
void vecFillPolyBegin(void);
void vecFillPolyAdd(const tVecPoint *pPoints, UWORD uwCount);
void vecFillPolyRun(tBitMap *pDst, UBYTE ubPlane, tVecFillBand *pBand);

// Covering variant for polygons that lie IN FRONT of what the plane already
// holds (inrun deck over the knoll): fills the added polygons in the edge
// buffer, ORs them into the plane (no even-odd cancel with its content) and
// clears the edge rows. ubClearPlane (0xFF = none): that plane is cleared
// under the polygons (AND NOT). Synchronous; no vecFillFinish needed. Costs
// a fill, one or two mask blits and a clear over the polygon rows. pBand
// (of ubPlane) grows to the union.
// ubMaskPlane != 0xFF: OR only where that plane is clear (shadow under objects)
void vecFillPolyCover(
	tBitMap *pDst, UBYTE ubPlane, tVecFillBand *pBand, UBYTE ubClearPlane, UBYTE ubMaskPlane
);

// Lines drawn by the last vecFillHeightfield (debug/stats)
extern UWORD g_uwVecFillLines;
extern UWORD g_uwVecFillDropped;
extern UWORD g_uwVecFillRows;

#endif // _ASJ_VECFILL_H_
