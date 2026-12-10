/* ASJ - far landscape panorama on plane P0.
 * The panorama is a 1bpp strip (tools/make_art.py). Per frame the visible
 * strip rows are copied (shifted) into P0; rows above the strip are sky (0),
 * rows below are solid land (1). Only rows whose content can differ from
 * what this buffer already holds are rewritten. */
#include "landscape.h"
#include "camera.h"
#include "game.h"
#include "planeblit.h"
#include "hill.h"

#define LAND_PLANE 0
#define PARALLAX_X_SHIFT 0 // see landscapeDraw: x parallax = 1/10 of the camera

static tBitMap *s_pStrip;
static UWORD s_uwStripH;
static WORD s_pPrevTop[3];   // strip top row last drawn on each buffer
static WORD s_pPrevSrcX[3];  // strip x offset last drawn on each buffer

void landscapeCreate(void) {
	s_pStrip = bitmapCreateFromPath("data/landscape.bm", 0);
	s_uwStripH = s_pStrip->Rows;
	// force a full rewrite on both buffers: pretend the strip was far below
	s_pPrevTop[0] = s_pPrevTop[1] = s_pPrevTop[2] = -1000;
}

void landscapeReset(void) {
	s_pPrevTop[0] = s_pPrevTop[1] = s_pPrevTop[2] = -1000;
}

void landscapeDestroy(void) {
	bitmapDestroy(s_pStrip);
}

void landscapeDraw(tBitMap *pBack, UBYTE ubPage) {
	// Vertical: the strip's bottom (its land row) sits on the horizon; below
	// it the copper turns everything into snow (render.c)
	WORD wTop = g_sCamera.wHorizon - (WORD)s_uwStripH + 2;
	// Horizontal: the whole hill length maps onto the panorama width
	LONG lSrcX = fix16_mul(g_sCamera.fX - g_sHillInfo.fTerrainX0, g_sHillInfo.fParallaxX) >> 16;
	UWORD uwMaxSrcX = bitmapGetByteWidth(s_pStrip) * 8 - (GAME_BM_WIDTH - GAME_MARGIN);
	if(lSrcX < 0) {
		lSrcX = 0;
	}
	else if(lSrcX > uwMaxSrcX) {
		lSrcX = uwMaxSrcX;
	}

	// The parallax moves ~1 px every few frames: nothing to do if this
	// buffer already shows the strip at the same place
	if(wTop == s_pPrevTop[ubPage] && lSrcX == s_pPrevSrcX[ubPage]) {
		return;
	}
	s_pPrevSrcX[ubPage] = (WORD)lSrcX;
	WORD wBottom = wTop + s_uwStripH;
	WORD wPrevTop = s_pPrevTop[ubPage];
	WORD wPrevBottom = wPrevTop + s_uwStripH;
	s_pPrevTop[ubPage] = wTop;

	const UWORD uwWords = GAME_WIDTH / 16;
	const UWORD uwFirstWord = GAME_MARGIN / 16;
	// Sky rows above the strip that the old strip (or its land) covered
	if(wTop > 0) {
		WORD wFrom = MAX(0, MIN(wPrevTop, wTop));
		if(wPrevTop < -500) {
			wFrom = 0;
		}
		WORD wTo = MIN(wTop, GAME_HEIGHT);
		if(wTo > wFrom) {
			planeFillRows(pBack, LAND_PLANE, uwFirstWord, uwWords, wFrom, wTo - wFrom, 0);
		}
	}
	// Land rows below the strip that were sky or strip before
	if(wBottom < GAME_HEIGHT) {
		WORD wFrom = MAX(0, wBottom);
		WORD wTo = GAME_HEIGHT;
		if(wPrevTop > -500) {
			wTo = MIN(GAME_HEIGHT, MAX(wPrevBottom, wBottom));
		}
		if(wTo > wFrom) {
			planeFillRows(pBack, LAND_PLANE, uwFirstWord, uwWords, wFrom, wTo - wFrom, 1);
		}
	}
	// The strip itself (moves horizontally every frame)
	WORD wRow0 = MAX(0, wTop);
	WORD wRow1 = MIN(GAME_HEIGHT, wBottom);
	if(wRow1 > wRow0) {
		// one extra word: the shifted copy's garbage lands in the right margin
		planeCopyRowsShifted(
			s_pStrip, (UWORD)lSrcX, wRow0 - wTop,
			pBack, LAND_PLANE, uwFirstWord, uwWords + 1, wRow0, wRow1 - wRow0
		);
	}
}
