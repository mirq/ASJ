/* ASJ - blitter filled vector polygons via an edge buffer */
#include "vecfill.h"
#include "fastfix.h"
#include <ace/managers/blit.h>
#include <ace/managers/memory.h>
#include <ace/utils/custom.h>
#include <ace/macros.h>

typedef struct tEdgeLine {
	WORD wX1, wY1, wX2, wY2; // edge-buffer coordinates, wY1 < wY2
} tEdgeLine;

static tBitMap *s_pEdge;      // 1 plane, non-interleaved, height + 1 guard row
static UWORD *s_pDummy;       // chip word receiving each line's skipped first pixel
static UWORD s_uwWidth, s_uwHeight;
static UWORD s_uwDstWordX; // first destination word (hidden margin before it)
static tEdgeLine s_pLines[VECFILL_MAX_LINES];
static UWORD s_uwLineCount;
UWORD g_uwVecFillLines;
UWORD g_uwVecFillDropped; // edges lost to VECFILL_MAX_LINES (breaks the fill parity)
UWORD g_uwVecFillRows;
static WORD s_wEdgeMinX, s_wEdgeMaxX; // x extent of the added edges

void vecFillCreate(UWORD uwWidth, UWORD uwHeight, UWORD uwDstWordX) {
	s_uwDstWordX = uwDstWordX;
	s_uwWidth = uwWidth;
	s_uwHeight = uwHeight;
	s_pEdge = bitmapCreate(uwWidth, uwHeight + 1, 1, BMF_CLEAR);
	s_pDummy = memAllocChipClear(4);
}

void vecFillDestroy(void) {
	blitWait();
	bitmapDestroy(s_pEdge);
	memFree(s_pDummy, 4);
}

// One-dot XOR line on the edge plane, drawn downwards, first pixel skipped
// (written to s_pDummy). Based on ACE blitLinePlane / Cahir's blt-line.c.
static void edgeLine(const tEdgeLine *pLine) {
	WORD wX1 = pLine->wX1, wY1 = pLine->wY1;
	WORD wX2 = pLine->wX2, wY2 = pLine->wY2;
	UWORD uwBltCon1 = LINEMODE | ONEDOT;
	WORD wDx = wX2 - wX1;
	WORD wDy = wY2 - wY1;
	if(wDx < 0) {
		wDx = -wDx;
		if(wDx >= wDy) {
			uwBltCon1 |= AUL | SUD;
		}
		else {
			uwBltCon1 |= SUL;
			SWAP(wDx, wDy);
		}
	}
	else {
		if(wDx >= wDy) {
			uwBltCon1 |= SUD;
		}
		else {
			SWAP(wDx, wDy);
		}
	}
	WORD wDerr = wDy + wDy - wDx;
	if(wDerr < 0) {
		uwBltCon1 |= SIGNFLAG;
	}
	UWORD uwBltSize = (wDx << HSIZEBITS) + 66;
	UWORD uwBltCon0 = ror16(wX1 & 15, 4);
	UBYTE *pFirstWord = (UBYTE*)s_pEdge->Planes[0] +
		fixMulU16(s_pEdge->BytesPerRow, wY1) + ((wX1 / 8) & ~1);

	blitWait();
	g_pCustom->bltamod = wDerr - wDx;
	g_pCustom->bltbmod = wDy + wDy;
	g_pCustom->bltcon1 = uwBltCon1;
	g_pCustom->bltapt = (APTR)(LONG)wDerr;
	g_pCustom->bltcon0 = uwBltCon0 | (UWORD)BLIT_LINE_MODE_XOR;
	g_pCustom->bltcpt = pFirstWord;
	g_pCustom->bltdpt = s_pDummy;
	g_pCustom->bltsize = uwBltSize;
}

// Registers shared by every edge line - written once per batch
static void edgeLinesBegin(void) {
	blitWait();
	g_pCustom->bltafwm = 0xFFFF;
	g_pCustom->bltalwm = 0xFFFF;
	g_pCustom->bltadat = 0x8000;
	g_pCustom->bltbdat = 0xFFFF;
	g_pCustom->bltcmod = s_pEdge->BytesPerRow;
	g_pCustom->bltdmod = s_pEdge->BytesPerRow;
}

// Adds an edge, top to bottom, with y already inside 0..height (edge rows)
static void addEdge(WORD wX1, WORD wY1, WORD wX2, WORD wY2) {
	if(wY1 == wY2) {
		return; // horizontal edges never toggle the fill
	}
	if(s_uwLineCount >= VECFILL_MAX_LINES) {
		++g_uwVecFillDropped;
		return;
	}
	tEdgeLine *pLine = &s_pLines[s_uwLineCount++];
	// x extent of the edges (vecFillPolyCover blits only those words)
	if(wX1 < s_wEdgeMinX) s_wEdgeMinX = wX1;
	if(wX2 < s_wEdgeMinX) s_wEdgeMinX = wX2;
	if(wX1 > s_wEdgeMaxX) s_wEdgeMaxX = wX1;
	if(wX2 > s_wEdgeMaxX) s_wEdgeMaxX = wX2;
	if(wY1 < wY2) {
		*pLine = (tEdgeLine){wX1, wY1, wX2, wY2};
	}
	else {
		*pLine = (tEdgeLine){wX2, wY2, wX1, wY1};
	}
}

// Clips a segment (edge-buffer coords, x already inside) to y 0..height
static void addClippedEdge(LONG lX1, LONG lY1, LONG lX2, LONG lY2) {
	LONG lMaxY = s_uwHeight;
	if((lY1 < 0 && lY2 < 0) || (lY1 > lMaxY && lY2 > lMaxY) || lY1 == lY2) {
		return;
	}
	if(lY1 > lY2) {
		LONG t;
		t = lX1; lX1 = lX2; lX2 = t;
		t = lY1; lY1 = lY2; lY2 = t;
	}
	// now lY1 < lY2
	if(lY1 < 0) {
		lX1 += fixMulDivS16(lX2 - lX1, 0 - lY1, lY2 - lY1);
		lY1 = 0;
	}
	if(lY2 > lMaxY) {
		lX2 = lX1 + fixMulDivS16(lX2 - lX1, lMaxY - lY1, lY2 - lY1);
		lY2 = lMaxY;
	}
	addEdge(lX1, lY1, lX2, lY2);
}

static LONG clampY(LONG lY) {
	if(lY < 0) {
		return 0;
	}
	if(lY > (LONG)s_uwHeight) {
		return s_uwHeight;
	}
	return lY;
}

// Fills screen rows uwTop..uwBottom-1 (edge rows uwTop+1..uwBottom)
static void fillToPlane(tBitMap *pDst, UBYTE ubPlane, UWORD uwTop, UWORD uwBottom) {
	UWORD uwWords = s_uwWidth / 16;
	UWORD uwByteW = uwWords * 2;
	UWORD uwRows = uwBottom - uwTop;
	if(!uwRows) {
		return; // zero-height blit = 1024 rows of garbage
	}
	// Descending: start at the last word of the last row
	UBYTE *pA = (UBYTE*)s_pEdge->Planes[0] + fixMulU16(s_pEdge->BytesPerRow, uwBottom) + uwByteW - 2;
	UBYTE *pD = (UBYTE*)pDst->Planes[ubPlane] + fixMulU16(pDst->BytesPerRow, uwBottom - 1) +
		s_uwDstWordX * 2 + uwByteW - 2;
	blitWait();
	g_pCustom->bltcon0 = USEA | USED | MINTERM_A;
	g_pCustom->bltcon1 = BLITREVERSE | FILL_OR;
	g_pCustom->bltafwm = 0xFFFF;
	g_pCustom->bltalwm = 0xFFFF;
	g_pCustom->bltamod = s_pEdge->BytesPerRow - uwByteW;
	g_pCustom->bltdmod = pDst->BytesPerRow - uwByteW;
	g_pCustom->bltapt = pA;
	g_pCustom->bltdpt = pD;
	g_pCustom->bltsize = (uwRows << HSIZEBITS) | uwWords;
}

void vecFillHeightfield(
	const tVecPoint *pPoints, UWORD uwCount, tBitMap *pDst, UBYTE ubPlane,
	tVecFillBand *pBand
) {
	s_uwLineCount = 0;
	const LONG lMaxX = s_uwWidth - 1;
	LONG lYRight = 0; // curve y at the right screen edge
	UBYTE hasRight = 0;
	LONG lMinY = s_uwHeight, lMaxY = 0; // curve extent in edge rows
	LONG lPrevX = 0, lPrevY = 0;

	for(UWORD i = 0; i < uwCount; ++i) {
		LONG lX = pPoints[i].wX;
		LONG lY = pPoints[i].wY + 1; // guard row
		if(i == 0) {
			lPrevX = lX;
			lPrevY = lY;
			continue;
		}
		LONG lX1 = lPrevX, lY1 = lPrevY, lX2 = lX, lY2 = lY;
		lPrevX = lX;
		lPrevY = lY;
		if(lX2 < 0 || lX1 > lMaxX) {
			continue; // segment entirely left / right of the screen
		}
		if(lX1 < 0) { // clip at left edge
			lY1 = lY1 + fixMulDivS16(lY2 - lY1, 0 - lX1, lX2 - lX1);
			lX1 = 0;
		}
		if(lX2 > lMaxX) { // clip at right edge
			lY2 = lY1 + fixMulDivS16(lY2 - lY1, lMaxX - lX1, lX2 - lX1);
			lX2 = lMaxX;
		}
		if(lY1 < lMinY) lMinY = lY1;
		if(lY2 < lMinY) lMinY = lY2;
		if(lY1 > lMaxY) lMaxY = lY1;
		if(lY2 > lMaxY) lMaxY = lY2;
		if(lX2 == lMaxX) {
			lYRight = lY2;
			hasRight = 1;
		}
		addClippedEdge(lX1, lY1, lX2, lY2);
	}
	// Close the polygon down the right screen side only: the fill runs right
	// to left and simply ends at column 0, so no left edge is needed. A curve
	// above the top gives a full-height edge (its skipped first pixel lands in
	// the guard row), below the bottom gives none (addEdge skips dy = 0).
	if(hasRight) {
		addEdge(lMaxX, clampY(lYRight), lMaxX, s_uwHeight);
	}

	// Rows that can differ from what this buffer already holds: rows above
	// both the old and the new curve are empty, rows below both are full.
	// Edge rows -> screen rows: the curve spans screen rows lMinY-1..lMaxY-1.
	WORD wTop = clampY(lMinY) - 1;
	if(wTop < 0) wTop = 0;
	WORD wBottom = clampY(lMaxY); // exclusive (screen rows)
	if(!hasRight) {
		wBottom = s_uwHeight; // curve ends inside the screen: be safe
	}
	UWORD uwTop = MIN((UWORD)wTop, pBand->uwTop);
	UWORD uwBottom = MAX((UWORD)wBottom, pBand->uwBottom);
	pBand->uwTop = wTop;
	pBand->uwBottom = wBottom;

	g_uwVecFillLines = s_uwLineCount;
	g_uwVecFillRows = uwBottom - uwTop;
	edgeLinesBegin();
	for(UWORD i = 0; i < s_uwLineCount; ++i) {
		edgeLine(&s_pLines[i]);
	}
	// Starts the fill blit and returns WITHOUT waiting: the caller can run
	// CPU work while the blitter fills (~110 beam lines on a steep slope),
	// then must call vecFillFinish() before using the blitter or the edges
	fillToPlane(pDst, ubPlane, uwTop, uwBottom);
}

//------------------------------------------------------------ general polygons

static LONG s_lPolyMinY, s_lPolyMaxY; // edge rows touched by the polygons

static void polyEdge(LONG lX1, LONG lY1, LONG lX2, LONG lY2) {
	const LONG lMaxX = s_uwWidth - 1;
	lY1 += 1; // guard row
	lY2 += 1;
	if(lX1 < 0 && lX2 < 0) {
		return; // left of the screen: the fill reaches column 0 by itself
	}
	if(lX1 > lMaxX && lX2 > lMaxX) {
		addClippedEdge(lMaxX, lY1, lMaxX, lY2);
		goto extent;
	}
	if(lX1 > lX2) { // left to right from here on
		LONG t;
		t = lX1; lX1 = lX2; lX2 = t;
		t = lY1; lY1 = lY2; lY2 = t;
	}
	if(lX1 < 0) {
		lY1 += fixMulDivS16(lY2 - lY1, 0 - lX1, lX2 - lX1);
		lX1 = 0;
	}
	if(lX2 > lMaxX) {
		LONG lYc = lY1 + fixMulDivS16(lY2 - lY1, lMaxX - lX1, lX2 - lX1);
		addClippedEdge(lMaxX, lYc, lMaxX, lY2); // outside part on the last column
		lX2 = lMaxX;
		lY2 = lYc;
	}
	addClippedEdge(lX1, lY1, lX2, lY2);
extent:
	if(lY1 < s_lPolyMinY) s_lPolyMinY = lY1;
	if(lY2 < s_lPolyMinY) s_lPolyMinY = lY2;
	if(lY1 > s_lPolyMaxY) s_lPolyMaxY = lY1;
	if(lY2 > s_lPolyMaxY) s_lPolyMaxY = lY2;
}

void vecFillPolyBegin(void) {
	s_uwLineCount = 0;
	s_wEdgeMinX = 0x7FFF;
	s_wEdgeMaxX = -1;
	s_lPolyMinY = 0x7FFF;
	s_lPolyMaxY = -0x7FFF;
}

void vecFillPolyAdd(const tVecPoint *pPoints, UWORD uwCount) {
	if(uwCount < 3) {
		return;
	}
	const tVecPoint *pPrev = &pPoints[uwCount - 1];
	for(UWORD i = 0; i < uwCount; ++i) {
		polyEdge(pPrev->wX, pPrev->wY, pPoints[i].wX, pPoints[i].wY);
		pPrev = &pPoints[i];
	}
}

// D-only clear of screen rows [uwTop, uwBottom) of one plane: half the bus
// cycles of a fill blit (no A channel)
static void clearRows(tBitMap *pDst, UBYTE ubPlane, UWORD uwTop, UWORD uwBottom) {
	if(uwBottom <= uwTop) {
		return;
	}
	UWORD uwWords = s_uwWidth / 16;
	UBYTE *pD = (UBYTE*)pDst->Planes[ubPlane] + fixMulU16(pDst->BytesPerRow, uwTop) + s_uwDstWordX * 2;
	blitWait();
	g_pCustom->bltcon0 = USED;
	g_pCustom->bltcon1 = 0;
	g_pCustom->bltdmod = pDst->BytesPerRow - uwWords * 2;
	g_pCustom->bltdpt = pD;
	g_pCustom->bltsize = ((uwBottom - uwTop) << HSIZEBITS) | uwWords;
}

void vecFillPolyRun(tBitMap *pDst, UBYTE ubPlane, tVecFillBand *pBand) {
	// edge rows -> screen rows (edge row = screen row + 1)
	WORD wTop = 0, wBottom = 0;
	if(s_lPolyMaxY >= s_lPolyMinY) {
		wTop = clampY(s_lPolyMinY) - 1;
		if(wTop < 0) wTop = 0;
		wBottom = clampY(s_lPolyMaxY);
		if(wBottom > (WORD)s_uwHeight) wBottom = s_uwHeight;
	}
	// rows the page may still hold outside the new polygons: plain clear
	UWORD uwOldTop = pBand->uwTop, uwOldBottom = MIN(pBand->uwBottom, s_uwHeight);
	if(uwOldBottom > uwOldTop) {
		if(wBottom <= wTop) {
			clearRows(pDst, ubPlane, uwOldTop, uwOldBottom);
		}
		else {
			clearRows(pDst, ubPlane, uwOldTop, MIN(uwOldBottom, (UWORD)wTop));
			clearRows(pDst, ubPlane, MAX(uwOldTop, (UWORD)wBottom), uwOldBottom);
		}
	}
	pBand->uwTop = wTop;
	pBand->uwBottom = wBottom;
	g_uwVecFillLines = s_uwLineCount;
	g_uwVecFillRows = wBottom > wTop ? wBottom - wTop : 0;
	edgeLinesBegin();
	for(UWORD i = 0; i < s_uwLineCount; ++i) {
		edgeLine(&s_pLines[i]);
	}
	if(wBottom > wTop) {
		fillToPlane(pDst, ubPlane, wTop, wBottom);
	}
}

// Covering fill (see vecfill.h): fill in place in the edge buffer, OR the
// rows into the plane, clear them in the edge buffer. Synchronous.
void vecFillPolyCover(
	tBitMap *pDst, UBYTE ubPlane, tVecFillBand *pBand, UBYTE ubClearPlane, UBYTE ubMaskPlane
) {
	if(s_lPolyMaxY < s_lPolyMinY) {
		s_uwLineCount = 0;
		return;
	}
	WORD wTop = clampY(s_lPolyMinY) - 1;
	if(wTop < 0) wTop = 0;
	WORD wBottom = clampY(s_lPolyMaxY);
	if(wBottom <= wTop) {
		s_uwLineCount = 0;
		return;
	}
	edgeLinesBegin();
	for(UWORD i = 0; i < s_uwLineCount; ++i) {
		edgeLine(&s_pLines[i]);
	}
	s_uwLineCount = 0; // the edges are cleared by the row clear below
	// Only the words the edges touch: right of the rightmost edge nothing is
	// filled, left of the leftmost the even-odd parity is back to 0 (an edge
	// cut at the screen's left side sits at x = 0). The pass ORs into the
	// plane, so untouched words need no write. The uphill hillside covers
	// only the uphill side of the screen: full-width rows cost 80-110 beam
	// lines on the landing hill.
	if(s_wEdgeMaxX < s_wEdgeMinX) {
		return;
	}
	UWORD uwWord0 = (UWORD)s_wEdgeMinX >> 4;
	UWORD uwWords = ((UWORD)s_wEdgeMaxX >> 4) - uwWord0 + 1;
	UWORD uwByteW = uwWords * 2;
	UWORD uwByte0 = uwWord0 * 2;
	UWORD uwRows = wBottom - wTop;
	UWORD uwEdgeMod = s_pEdge->BytesPerRow - uwByteW;
	// 1. fill edge rows wTop+1..wBottom in place (descending)
	UBYTE *pE = (UBYTE*)s_pEdge->Planes[0] + fixMulU16(s_pEdge->BytesPerRow, wBottom) + uwByte0 + uwByteW - 2;
	blitWait();
	g_pCustom->bltcon0 = USEA | USED | MINTERM_A;
	g_pCustom->bltcon1 = BLITREVERSE | FILL_OR;
	g_pCustom->bltafwm = 0xFFFF;
	g_pCustom->bltalwm = 0xFFFF;
	g_pCustom->bltamod = uwEdgeMod;
	g_pCustom->bltdmod = uwEdgeMod;
	g_pCustom->bltapt = pE;
	g_pCustom->bltdpt = pE;
	g_pCustom->bltsize = (uwRows << HSIZEBITS) | uwWords;
	// 2. D = A | C into the plane rows wTop..wBottom-1
	UBYTE *pA = (UBYTE*)s_pEdge->Planes[0] + fixMulU16(s_pEdge->BytesPerRow, wTop + 1) + uwByte0;
	UBYTE *pD = (UBYTE*)pDst->Planes[ubPlane] + fixMulU16(pDst->BytesPerRow, wTop) + s_uwDstWordX * 2 + uwByte0;
	UWORD uwDstMod = pDst->BytesPerRow - uwByteW;
	blitWait();
	if(ubMaskPlane != 0xFF) {
		// D = C | (A & ~B): only where the mask plane is clear
		g_pCustom->bltcon0 = USEA | USEB | USEC | USED | 0xBA;
		g_pCustom->bltbmod = uwDstMod;
		g_pCustom->bltbpt = (UBYTE*)pDst->Planes[ubMaskPlane] +
			fixMulU16(pDst->BytesPerRow, wTop) + s_uwDstWordX * 2 + uwByte0;
	}
	else {
		g_pCustom->bltcon0 = USEA | USEC | USED | 0xFA;
	}
	g_pCustom->bltcon1 = 0;
	g_pCustom->bltamod = uwEdgeMod;
	g_pCustom->bltcmod = uwDstMod;
	g_pCustom->bltdmod = uwDstMod;
	g_pCustom->bltapt = pA;
	g_pCustom->bltcpt = pD;
	g_pCustom->bltdpt = pD;
	g_pCustom->bltsize = (uwRows << HSIZEBITS) | uwWords;
	if(ubClearPlane != 0xFF) {
		// 2b. D = C & ~A: the covered area hides that plane's content
		UBYTE *pD2 = (UBYTE*)pDst->Planes[ubClearPlane] + fixMulU16(pDst->BytesPerRow, wTop) + s_uwDstWordX * 2 + uwByte0;
		blitWait();
		g_pCustom->bltcon0 = USEA | USEC | USED | 0x0A;
		g_pCustom->bltapt = pA;
		g_pCustom->bltcpt = pD2;
		g_pCustom->bltdpt = pD2;
		g_pCustom->bltsize = (uwRows << HSIZEBITS) | uwWords;
	}
	// 3. clear edge rows wTop..wBottom (incl. a skipped pixel in the row above)
	UBYTE *pC = (UBYTE*)s_pEdge->Planes[0] + fixMulU16(s_pEdge->BytesPerRow, wTop) + uwByte0;
	blitWait();
	g_pCustom->bltcon0 = USED;
	g_pCustom->bltcon1 = 0;
	g_pCustom->bltdmod = uwEdgeMod;
	g_pCustom->bltdpt = pC;
	g_pCustom->bltsize = ((uwRows + 1) << HSIZEBITS) | uwWords;
	// rows this plane may now hold: union with what the band already had
	if(pBand->uwBottom <= pBand->uwTop) {
		pBand->uwTop = wTop;
		pBand->uwBottom = wBottom;
	}
	else {
		pBand->uwTop = MIN(pBand->uwTop, (UWORD)wTop);
		pBand->uwBottom = MAX(pBand->uwBottom, (UWORD)wBottom);
	}
}

void vecFillFinish(void) {
	// XOR the same edges again: edge buffer is clean for the next polygon
	edgeLinesBegin(); // waits for the fill
	for(UWORD i = 0; i < s_uwLineCount; ++i) {
		edgeLine(&s_pLines[i]);
	}
}
