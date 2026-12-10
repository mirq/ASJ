/* ASJ - game viewport renderer, fake-3D chase view.
 *
 * Plane contract (palette index = P3 P2 P1 P0):
 *   P0 mountains panorama (landscape.c), strip bottom on the horizon row
 *   P1 hillside rising ABOVE the horizon (heightfield fill, often empty)
 *   P2 track ribbon (+ fence rails, structures later) - polygon fill
 *   P3 objects: fences, posts, marks, shadow (trees / pillars later)
 * Below the horizon row the copper turns colours 0..3 into the snow
 * gradient, so the ground costs no fill at all: that is what makes the
 * chase view affordable on a 68000 (tools/proto_chase.py cost model).
 * Colours 4..7 track, 8..11 P3 alone, 12..15 P2+P3 (slate). */
#include "render.h"
#include <ace/managers/blit.h>
#include <ace/managers/copper.h>
#include <ace/managers/system.h>
#include <ace/utils/custom.h>
#include <ace/macros.h>
#include "game.h"
#include "camera.h"
#include "hill.h"
#include "vecfill.h"
#include "landscape.h"
#include "results.h"
#include "planeblit.h"
#include "trees_data.h"
#include "adverts_data.h"
#include <ace/managers/viewport/camera.h>

#define COP_NOOP 0x01FE0000UL                 // MOVE to the NO-OP register
#define COP_COLOR(c) ((ULONG)(0x180 + 2 * (c)) << 16)

// Track width (half, 1/32 m): narrow inrun deck, wide landing, outrun.
// Mirrors tools/proto_chase.py W_INRUN / W_LAND / W_OUT.
#define HALF_INRUN (2 * CAM_UNIT)
#define HALF_LAND (13 * CAM_UNIT)
#define HALF_OUT (17 * CAM_UNIT)
#define RAIL_OUT (CAM_UNIT / 2)          // fence 0.5 m outside the edge
#define RAIL_H (CAM_UNIT * 11 / 10)      // 1.1 m high
#define RAIL_FAR (100 * CAM_UNIT)        // rails / marks beyond: not drawn
#define POST_FAR (30 * CAM_UNIT)         // fence posts only near the camera
#define MARK5_FAR (25 * CAM_UNIT)        // 5 m marks only this near
#define MARK_FAR (40 * CAM_UNIT)         // marks beyond: not drawn (~22 lines each)
#define BANNER_FAR (60 * CAM_UNIT)       // fence banners only this near
#define LOD_DIV 20                       // keep a vertex >= ~10 px apart:
                                         // dx * FOCAL >= 10 * Z
#define SIDE_TAN F16(0.3249)             // ground beside the inrun: 18 deg

#define RIBBON_MAX 80
static tCamPt s_pCenter[RIBBON_MAX];
static WORD s_pHalf[RIBBON_MAX];
static fix16_t s_pVx[RIBBON_MAX];
static UWORD s_uwRibbon;
// near-plane clipped polygon: 2 * RIBBON_MAX + clip points
static tCamPt s_pPoly[2 * RIBBON_MAX + 4];
static tCamPt s_pClipped[220];   // CLIP_MAX
static tVecPoint s_pScreen[220];

// Triple buffering (2026-12-09): ACE's simplebuffer owns pages 0 / 1, page
// 2 is ours. A frame is rendered into the page that is neither on screen
// nor queued for the next vblank, so the loop never waits for the vblank
// to get a free page (it waited 100-230 beam lines per loop at R 700-800:
// 3 frames = 16.6 fps). renderPresent() writes the rendered page's plane
// pointers into the back copper list (ACE writes them once per list only).
#define RENDER_PAGES 3
static tBitMap *s_pPages[RENDER_PAGES];
static UBYTE s_ubRenderPage = 0;   // being drawn
static UBYTE s_ubPendingPage = 1;  // in the copper list shown from the next vblank on
static tVecFillBand s_pBand2[RENDER_PAGES];   // P2 rows that may hold pixels, per page
static tVecFillBand s_pBand1[RENDER_PAGES];   // P1 (banks, tree snow, red lines)
static WORD s_pP3Top[RENDER_PAGES], s_pP3Bottom[RENDER_PAGES]; // P3 dirty rows per page
static tVecFillBand s_pBand3[RENDER_PAGES];   // P3 rows that may hold pixels, per page
static tBitMap *s_pTreeBm;          // snowy pine frames (trees_data.h)
static WORD s_wLineTop, s_wLineBottom;   // rows touched by lines this frame
static WORD s_wP1Top, s_wP1Bottom;       // ... by lines / text that SET P1 (red, crowd)
static UWORD s_uwLinePattern = 0xFFFF;   // blitter line texture (crowd dots)

static UBYTE s_isShadow, s_isShadowAir, s_isShadowV;
static fix16_t s_fShadowX, s_fShadowY;
static WORD s_wShadowSki;
static WORD s_wFrameHorizon;

static tVPort *s_pVPort;
static tSimpleBufferManager *s_pBfr;
static tView *s_pView;
static UWORD s_pRowCmd[GAME_HEIGHT];   // copper index of each row's 2 slots
static UWORD s_pRowC0[GAME_HEIGHT];    // copper index of each row's colour 0 MOVE
static UWORD s_pBandCmd[SKY_BANDS];    // copper index of each band's moves

static const UWORD s_pGamePalette[16] = {
	0x47B, 0x89A, 0xBBD, 0xBBD,   // 0..3 copper bands
	0xFFF, 0xFFF,                 // 4, 5 track (P2): brightest, groomed
	0xABD, 0xABD,                 // 6, 7 P1+P2: the cut-in banks beside the track
	0x243, 0x243,                 // 8, 9 P3 alone: pine body, fences off the track
	0xEEF, 0xEEF,                 // 10, 11 P1+P3: snow on the branches
	0x567, 0x567,                 // 12, 13 P2+P3: slate (deck, pillars, marks, towers)
	0xE33, 0xE33,                 // 14, 15 P1+P2+P3: red (K/HS lines, banners, crowd; user 2026-12-09)
};

const UWORD g_pHudPalette[4] = {0x112, 0xEEF, 0xFB3, 0x68A};

tRenderStats g_sRenderStats;
UWORD g_pRenderProf[8];

static UBYTE pageIndex(const tBitMap *pBm) {
	for(UBYTE i = 1; i < RENDER_PAGES; ++i) {
		if(pBm == s_pPages[i]) {
			return i;
		}
	}
	return 0;
}



//---------------------------------------------------------------- copper bands

// 12-bit colour a -> b at t = 0..256 (clamped)
static UWORD lerp12(UWORD uwA, UWORD uwB, WORD wT) {
	if(wT < 0) wT = 0;
	if(wT > 256) wT = 256;
	UWORD uwOut = 0;
	for(BYTE bSh = 8; bSh >= 0; bSh -= 4) {
		WORD wCa = (uwA >> bSh) & 15, wCb = (uwB >> bSh) & 15;
		WORD wC = wCa + (WORD)((fixMulS16(wCb - wCa, wT) + 128) >> 8);
		uwOut |= (UWORD)wC << bSh;
	}
	return uwOut;
}

// Mirrors tools/proto_chase.py band_colours()
// Band colours by distance d = row - horizon, precomputed (renderCreate):
// per frame 3 lookups per band instead of ~10 multiplies. Mirrors
// tools/proto_chase.py band_colours(). Beyond the table the gradients are
// saturated anyway.
#define TAB_MIN (-256)
#define TAB_SIZE 512
static UWORD s_pSkyTab[TAB_SIZE], s_pMountTab[TAB_SIZE], s_pSnowTab[TAB_SIZE];

static void buildColourTables(void) {
	for(WORD i = 0; i < TAB_SIZE; ++i) {
		WORD wD = i + TAB_MIN;
		s_pSkyTab[i] = lerp12(0x36A, 0xACE, (WORD)(((LONG)(wD + 160) * 256) / 160));
		// panorama (strip of 96 rows above the horizon): white clouds and
		// snow caps at the top, blue-grey slopes, darker forest and village
		// at the base
		if(wD < -70) {
			s_pMountTab[i] = lerp12(0xEEF, 0xCDE, (WORD)(((LONG)(wD + 96) * 256) / 26));
		}
		else if(wD < -30) {
			s_pMountTab[i] = lerp12(0xCDE, 0x9AC, (WORD)(((LONG)(wD + 70) * 256) / 40));
		}
		else {
			s_pMountTab[i] = lerp12(0x9AC, 0x678, (WORD)(((LONG)(wD + 30) * 256) / 30));
		}
		// hazy blue-grey at the horizon -> near white; channels step at
		// different rows (4/4/3 levels), so the 8-line bands read smoother
		s_pSnowTab[i] = lerp12(0x9AC, 0xDEF, (WORD)(((LONG)wD * 256) / 200));
	}
}

static WORD tabIdx(WORD wD) {
	wD -= TAB_MIN;
	if(wD < 0) return 0;
	if(wD >= TAB_SIZE) return TAB_SIZE - 1;
	return wD;
}
static UWORD skyAt(WORD wY, WORD wH) {
	return s_pSkyTab[tabIdx(wY - wH)];
}
static UWORD mountAt(WORD wY, WORD wH) {
	return s_pMountTab[tabIdx(wY - wH)];
}
static UWORD snowAt(WORD wY, WORD wH) {
	return s_pSnowTab[tabIdx(wY - wH)];
}

void renderCopperUpdate(void) {
	static tCopCmd *s_pLists[2];
	static WORD s_pHorRow[2] = {-1, -1};
	tCopCmd *pList = s_pView->pCopList->pBackBfr->pList;
	UBYTE ubList = (pList == s_pLists[1]);
	if(pList != s_pLists[ubList]) {
		ubList = s_pLists[0] ? 1 : 0; // first time for this list
		s_pLists[ubList] = pList;
		s_pHorRow[ubList] = -1;
	}
	ULONG *pCmds = (ULONG*)pList;
	WORD wH = s_wFrameHorizon;
	for(UBYTE b = 0; b < SKY_BANDS; ++b) {
		WORD wY = b * SKY_BAND_H;
		UWORD uwC0, uwC1, uwC2;
		if(wY >= wH) {
			uwC0 = uwC1 = uwC2 = snowAt(wY + SKY_BAND_H / 2, wH);
		}
		else {
			uwC0 = skyAt(wY + SKY_BAND_H / 2, wH);
			uwC1 = mountAt(wY + SKY_BAND_H / 2, wH);
			uwC2 = snowAt(wH, wH);
		}
		ULONG *pM = &pCmds[s_pBandCmd[b]];
		pM[0] = COP_COLOR(1) | uwC1;
		pM[1] = COP_COLOR(2) | uwC2;
		pM[2] = COP_COLOR(3) | uwC2;
		// colour 0 per row, inside the display window only
		UWORD uwHorC0 = snowAt(wH, wH);
		for(UBYTE r = 0; r < SKY_BAND_H; ++r) {
			WORD wRowY = wY + r;
			UWORD uwRowC0 = (wY >= wH) ? uwC0 : (wRowY >= wH ? uwHorC0 : uwC0);
			if(wRowY == GAME_HEIGHT - 1) {
				// the last line has no right-edge switch (the HUD block needs
				// that copper time): border colour all along, else the right
				// border of this line and the left one of the HUD's first
				// line showed snow. Ground covers this row, colour 0 is rare.
				uwRowC0 = g_pHudPalette[0];
			}
			pCmds[s_pRowC0[wRowY]] = COP_COLOR(0) | uwRowC0;
		}
	}
	// horizon inside a band: colours 0/1 switch to snow on its exact row
	WORD wRow = (wH > 0 && wH < GAME_HEIGHT && (wH % SKY_BAND_H)) ? wH : -1;
	if(s_pHorRow[ubList] >= 0 && s_pHorRow[ubList] != wRow) {
		UWORD uwIdx = s_pRowCmd[s_pHorRow[ubList]];
		pCmds[uwIdx] = COP_NOOP;
		pCmds[uwIdx + 1] = COP_NOOP;
	}
	if(wRow >= 0) {
		// colour 1 only: colour 0 is set per row at the display edge (a
		// colour 0 change here would show in the left border)
		UWORD uwSnow = snowAt(wRow, wH);
		UWORD uwIdx = s_pRowCmd[wRow];
		pCmds[uwIdx] = COP_COLOR(1) | uwSnow;
		pCmds[uwIdx + 1] = COP_NOOP;
	}
	s_pHorRow[ubList] = wRow;
}

//---------------------------------------------------------------------- create

void renderCreate(tView *pView) {
	s_pView = pView;
	s_pVPort = vPortCreate(0,
		TAG_VPORT_VIEW, pView,
		TAG_VPORT_BPP, GAME_BPP,
		TAG_VPORT_HEIGHT, GAME_HEIGHT,
		TAG_DONE
	);
	s_pBfr = simpleBufferCreate(0,
		TAG_SIMPLEBUFFER_VPORT, s_pVPort,
		TAG_SIMPLEBUFFER_COPLIST_OFFSET, COP_GAME_SB,
		TAG_SIMPLEBUFFER_BITMAP_FLAGS, BMF_CLEAR | BMF_INTERLEAVED,
		TAG_SIMPLEBUFFER_IS_DBLBUF, 1,
		TAG_SIMPLEBUFFER_BOUND_WIDTH, GAME_BM_WIDTH,
		TAG_SIMPLEBUFFER_BOUND_HEIGHT, GAME_BM_HEIGHT,
		TAG_SIMPLEBUFFER_USE_X_SCROLLING, 0,
		TAG_DONE
	);
	// show bitmap x 16..335: fixed one-word offset, no hardware scrolling
	cameraSetCoord(s_pBfr->pCamera, GAME_MARGIN, 0);

	for(UBYTE i = 0; i < 16; ++i) {
		s_pVPort->pPalette[i] = s_pGamePalette[i];
	}
	buildColourTables();

	// Static raw copper parts, written into BOTH copper buffers once; the
	// band colour values are rewritten per frame (renderCopperUpdate)
	tCopList *pCopList = pView->pCopList;
	for(UBYTE ubBfr = 0; ubBfr < 2; ++ubBfr) {
		tCopCmd *pList = (ubBfr ? pCopList->pFrontBfr : pCopList->pBackBfr)->pList;
		UWORD uwPos = COP_LINES;
		UBYTE isWrapped = 0;
		for(UWORD uwRow = 0; uwRow < GAME_HEIGHT; ++uwRow) {
			UWORD uwLine = pView->ubPosY + uwRow;
			if(uwLine > 255 && !isWrapped) {
				// PAL line 255 wrap: later WAITs compare the low 8 bits only.
				// Line 255's own right-edge WAIT (COP_EDGE_R, 255) already is that
				// wait: a second WAIT (0xDF, 255) after its MOVE could miss
				// the line end, hang the copper for the frame and lose the
				// HUD's commands.
				if(uwRow > 0 && uwLine - 1 == 255) {
					pList[uwPos++].ulCode = COP_NOOP;
				}
				else {
					copSetWait(&pList[uwPos++].sWait, 0xDF, 0xFF);
				}
				isWrapped = 1;
			}
			copSetWait(&pList[uwPos++].sWait, 0, (UBYTE)uwLine);
			if(uwRow) {
				s_pRowCmd[uwRow] = uwPos;
				pList[uwPos++].ulCode = COP_NOOP; // horizon switch, when on this row
				pList[uwPos++].ulCode = COP_NOOP;
			}
			if(!(uwRow % SKY_BAND_H)) {
				// band 0: in the vertical blank (COP_BAND0), not on row 0
				UWORD uwBand = uwRow ? uwPos : COP_BAND0;
				s_pBandCmd[uwRow / SKY_BAND_H] = uwBand;
				for(UBYTE c = 1; c <= COP_BAND_MOVES; ++c) {
					copSetMove(&pList[uwBand++].sMove, &g_pCustom->color[c], s_pGamePalette[c]);
				}
				if(uwRow) {
					uwPos = uwBand;
				}
			}
			// colour 0 = sky / snow only between the display window edges
			copSetWait(&pList[uwPos++].sWait, COP_EDGE_L, (UBYTE)uwLine);
			s_pRowC0[uwRow] = uwPos;
			copSetMove(&pList[uwPos++].sMove, &g_pCustom->color[0], s_pGamePalette[0]);
			if(!uwRow) {
				// row 0 starts late (ACE's bitplane-pointer block ends in it):
				// its unused horizon slots go after the edge switch (the
				// horizon is never switched on row 0, see renderCopperUpdate)
				s_pRowCmd[uwRow] = uwPos;
				pList[uwPos++].ulCode = COP_NOOP;
				pList[uwPos++].ulCode = COP_NOOP;
			}
			if(uwRow + 1 < GAME_HEIGHT) {
				copSetWait(&pList[uwPos++].sWait, COP_EDGE_R, (UBYTE)uwLine);
				copSetMove(&pList[uwPos++].sMove, &g_pCustom->color[0], g_pHudPalette[0]);
			}
			else {
				// last game line: the HUD's simplebuffer block follows, ACE
				// times its 13 MOVEs from hpos ~0xD8 to end before the HUD's
				// first fetch. A WAIT 0xDC + MOVE in front of it delayed them:
				// the HUD's plane 4 pointer came late and plane 3 showed
				// shifted HUD bytes (green specks in the HUD)
				pList[uwPos++].ulCode = COP_NOOP;
				pList[uwPos++].ulCode = COP_NOOP;
			}
		}
		if(!isWrapped) {
			copSetWait(&pList[uwPos++].sWait, 0xDF, 0xFF);
		}
		uwPos = COP_HUD_PAL;
		copSetWait(&pList[uwPos++].sWait, 0, (UBYTE)(pView->ubPosY + GAME_HEIGHT));
		for(UBYTE c = 0; c < 4; ++c) {
			copSetMove(&pList[uwPos++].sMove, &g_pCustom->color[c], g_pHudPalette[c]);
		}
	}
	vecFillCreate(GAME_WIDTH, GAME_BM_HEIGHT, GAME_MARGIN / 16);
	landscapeCreate();
	s_pTreeBm = bitmapCreateFromPath("data/trees.bm", 0);
	resultsCreate();
	s_pPages[0] = s_pBfr->pBack;
	s_pPages[1] = s_pBfr->pFront;
	s_pPages[2] = bitmapCreate(
		GAME_BM_WIDTH, GAME_BM_HEIGHT, GAME_BPP, BMF_CLEAR | BMF_INTERLEAVED
	);
	s_ubRenderPage = 0;
	s_ubPendingPage = 1;
	renderReset();
}

void renderReset(void) {
	// full clear of both pages, every layer redraws all its rows
	for(UBYTE i = 0; i < RENDER_PAGES; ++i) {
		blitRect(s_pPages[i], 0, 0, GAME_BM_WIDTH, GAME_BM_HEIGHT, 0);
	}
	for(UBYTE i = 0; i < RENDER_PAGES; ++i) {
		s_pBand2[i].uwTop = s_pBand2[i].uwBottom = 0;
		s_pBand1[i].uwTop = s_pBand1[i].uwBottom = 0;
		s_pP3Top[i] = s_pP3Bottom[i] = 0;
		s_pBand3[i].uwTop = s_pBand3[i].uwBottom = 0;
	}
	landscapeReset();
}

void renderDestroy(void) {
	resultsDestroy();
	vecFillDestroy();
	bitmapDestroy(s_pTreeBm);
	landscapeDestroy();
	blitWait();
	bitmapDestroy(s_pPages[2]);
	// copper blocks and ACE's two buffers go away with the view
}

tBitMap *renderGetPage(UBYTE ubPage) {
	return s_pPages[ubPage];
}

void renderPresent(void) {
	// the rendered page into the back copper list's bitplane pointers
	// (simplebuffer block: cmd 5 BPLCON1, 6.. BPLxPTH/L; x offset = the
	// hidden left margin, no scrolling)
	tCopCmd *pCmds = &s_pView->pCopList->pBackBfr->pList[COP_GAME_SB + 6];
	const tBitMap *pBm = s_pPages[s_ubRenderPage];
	for(UBYTE i = 0; i < GAME_BPP; ++i) {
		ULONG ulAddr = (ULONG)pBm->Planes[i] + (GAME_MARGIN / 8);
		copSetMoveVal(&(pCmds++)->sMove, ulAddr >> 16);
		copSetMoveVal(&(pCmds++)->sMove, ulAddr & 0xFFFF);
	}
	// the caller made sure a vblank passed since the last present: the
	// previously queued page is on screen now. Next frame: the third one.
	UBYTE ubShown = s_ubPendingPage;
	s_ubPendingPage = s_ubRenderPage;
	s_ubRenderPage = (UBYTE)(RENDER_PAGES * (RENDER_PAGES - 1) / 2 - ubShown - s_ubPendingPage);
}

tVPort *renderGetVPort(void) {
	return s_pVPort;
}

tSimpleBufferManager *renderGetBuffer(void) {
	return s_pBfr;
}

//----------------------------------------------------------------- object lines

// Solid blitter line OR-ed into one plane of the (interleaved) back buffer,
// screen coords already clipped to the screen. Own register setup: ACE's
// blitLinePlane costs ~2.5k cycles per call.
static void lineBlit(tBitMap *pBm, UBYTE ubPlane, WORD wX1, WORD wY1, WORD wX2, WORD wY2, UWORD uwMode) {
	wX1 += GAME_MARGIN;
	wX2 += GAME_MARGIN;
	if(wY1 > wY2) {
		WORD t;
		t = wX1; wX1 = wX2; wX2 = t;
		t = wY1; wY1 = wY2; wY2 = t;
	}
	UWORD uwBltCon1 = LINEMODE;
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
	UWORD uwStride = pBm->BytesPerRow;
	UBYTE *pFirst = (UBYTE*)pBm->Planes[ubPlane] + fixMulU16(uwStride, (UWORD)wY1) + ((wX1 >> 3) & ~1);
	blitWait();
	g_pCustom->bltafwm = 0xFFFF;
	g_pCustom->bltalwm = 0xFFFF;
	g_pCustom->bltadat = 0x8000;
	g_pCustom->bltbdat = s_uwLinePattern;
	g_pCustom->bltcmod = uwStride;
	g_pCustom->bltdmod = uwStride;
	g_pCustom->bltamod = wDerr - wDx;
	g_pCustom->bltbmod = wDy + wDy;
	g_pCustom->bltcon1 = uwBltCon1;
	g_pCustom->bltapt = (APTR)(LONG)wDerr;
	g_pCustom->bltcon0 = ror16(wX1 & 15, 4) | uwMode;
	g_pCustom->bltcpt = pFirst;
	g_pCustom->bltdpt = pFirst;
	g_pCustom->bltsize = (wDx << HSIZEBITS) + 66;
}

// Cohen-Sutherland clip to the screen, then draws into the given planes
// (bit mask) and widens the dirty rows
// ubErase: planes the line is cleared from (fence rails clear P1, so they
// never show the red P1+P2+P3 over the banks)
static void drawLine(
	tBitMap *pBm, UBYTE ubPlanes, UBYTE ubErase, WORD wX1, WORD wY1, WORD wX2, WORD wY2
) {
	LONG lX1 = wX1, lY1 = wY1, lX2 = wX2, lY2 = wY2;
	const LONG lMaxX = GAME_WIDTH - 1, lMaxY = GAME_HEIGHT - 1;
	for(UBYTE i = 0; i < 4; ++i) {
		UBYTE ub1 = (lX1 < 0) | ((lX1 > lMaxX) << 1) | ((lY1 < 0) << 2) | ((lY1 > lMaxY) << 3);
		UBYTE ub2 = (lX2 < 0) | ((lX2 > lMaxX) << 1) | ((lY2 < 0) << 2) | ((lY2 > lMaxY) << 3);
		if(!(ub1 | ub2)) {
			break;
		}
		if(ub1 & ub2) {
			return;
		}
		UBYTE ub = ub1 ? ub1 : ub2;
		LONG lX, lY;
		// endpoints are within +-8.2k px (camera.h), diffs fit a WORD
		if(ub & 1) { lY = lY1 + fixMulDivS16(lY2 - lY1, 0 - lX1, lX2 - lX1); lX = 0; }
		else if(ub & 2) { lY = lY1 + fixMulDivS16(lY2 - lY1, lMaxX - lX1, lX2 - lX1); lX = lMaxX; }
		else if(ub & 4) { lX = lX1 + fixMulDivS16(lX2 - lX1, 0 - lY1, lY2 - lY1); lY = 0; }
		else { lX = lX1 + fixMulDivS16(lX2 - lX1, lMaxY - lY1, lY2 - lY1); lY = lMaxY; }
		if(ub == ub1) { lX1 = lX; lY1 = lY; }
		else { lX2 = lX; lY2 = lY; }
	}
	if(lX1 < 0 || lX1 > lMaxX || lX2 < 0 || lX2 > lMaxX ||
		lY1 < 0 || lY1 > lMaxY || lY2 < 0 || lY2 > lMaxY) {
		return; // did not converge (degenerate)
	}
	if(lX1 == lX2 && lY1 == lY2) {
		return; // zero length: the blitter would draw 1024 pixels
	}
	for(UBYTE p = 0; p < 4; ++p) {
		if(ubPlanes & (1 << p)) {
			lineBlit(pBm, p, (WORD)lX1, (WORD)lY1, (WORD)lX2, (WORD)lY2, (UWORD)BLIT_LINE_MODE_OR);
		}
		else if(ubErase & (1 << p)) {
			lineBlit(pBm, p, (WORD)lX1, (WORD)lY1, (WORD)lX2, (WORD)lY2, (UWORD)BLIT_LINE_MODE_ERASE);
		}
	}
	WORD wTop = MIN(lY1, lY2), wBottom = MAX(lY1, lY2) + 1;
	if(wTop < s_wLineTop) s_wLineTop = wTop;
	if(wBottom > s_wLineBottom) s_wLineBottom = wBottom;
	if(ubPlanes & 0x2) {
		// P1 content: the next P1 fill on this page must clear these rows.
		// P3-only lines (meter lines, rails, posts - they only ERASE P1)
		// leave nothing in P1: in the outrun they reached the screen bottom
		// and the P1 fill ran over the whole screen
		if(wTop < s_wP1Top) s_wP1Top = wTop;
		if(wBottom > s_wP1Bottom) s_wP1Bottom = wBottom;
	}
}

static UBYTE clipSegment(tCamPt *pA, tCamPt *pB);

static UBYTE projectLineEx(
	tBitMap *pBm, UBYTE ubPlanes, UBYTE ubErase, const tCamPt *pA, const tCamPt *pB
) {
	WORD wX1, wY1, wX2, wY2;
	tCamPt sA = *pA, sB = *pB;
	// clipped in camera space first: an end behind the camera no longer
	// hides the whole line (marks / fences beside the camera)
	if(!clipSegment(&sA, &sB) ||
		!cameraProject(&sA, &wX1, &wY1) || !cameraProject(&sB, &wX2, &wY2)) {
		return 0;
	}
	drawLine(pBm, ubPlanes, ubErase, wX1, wY1, wX2, wY2);
	return 1;
}

static UBYTE projectLine(tBitMap *pBm, UBYTE ubPlanes, const tCamPt *pA, const tCamPt *pB) {
	return projectLineEx(pBm, ubPlanes, 0, pA, pB);
}

//----------------------------------------------------------------- track ribbon

// Per-hill width ramps, precomputed once per hill (fix16_div per vertex
// cost ~2 beam lines each)
static const tHill *s_pWidthHill;
static fix16_t s_fKnollX, s_fKnollRate, s_fOutX, s_fOutEnd, s_fOutRate;

static WORD halfWidthAt(fix16_t fX) {
	if(s_pWidthHill != g_pHill) {
		s_pWidthHill = g_pHill;
		s_fKnollX = g_sHillInfo.fKx >> 1;
		s_fKnollRate = fix16_div(fix16_from_int(HALF_LAND - HALF_INRUN), s_fKnollX);
		s_fOutX = g_sHillInfo.fHsX;
		s_fOutEnd = s_fOutX + (s_fOutX >> 1);
		s_fOutRate = fix16_div(fix16_from_int(HALF_OUT - HALF_LAND), s_fOutX >> 1);
	}
	if(fX <= 0) {
		return HALF_INRUN;
	}
	if(fX < s_fKnollX) {
		return HALF_INRUN + (WORD)(fix16_mul(fX, s_fKnollRate) >> 16);
	}
	if(fX < s_fOutX) {
		return HALF_LAND;
	}
	if(fX >= s_fOutEnd) {
		return HALF_OUT;
	}
	return HALF_LAND + (WORD)(fix16_mul(fX - s_fOutX, s_fOutRate) >> 16);
}

// Adds one ribbon vertex (centre line point) unless the LOD drops it
static void ribbonVertex(fix16_t fX, fix16_t fY, UBYTE isForced) {
	if(s_uwRibbon >= RIBBON_MAX) {
		return;
	}
	tCamPt sP;
	cameraToCam(fX, fY, 0, &sP);
	if(s_uwRibbon && !isForced) {
		// screen-space LOD: drop a vertex closer than ~10 px to the last kept
		// one (far parts of the hill collapse to a few segments)
		WORD wZ = sP.wZ;
		if(wZ > CAM_NEAR) {
			LONG lDx = (fX - s_pVx[s_uwRibbon - 1]) >> CAM_SHIFT;
			if(lDx < 0) lDx = -lDx;
			if(lDx < 1600 && fixMulS16((WORD)lDx, LOD_DIV) < wZ) {
				return;
			}
		}
	}
	s_pCenter[s_uwRibbon] = sP;
	s_pHalf[s_uwRibbon] = halfWidthAt(fX);
	s_pVx[s_uwRibbon] = fX;
	++s_uwRibbon;
}

// Cut-in bank size (buildBanks)
#define BANK_W (CAM_UNIT * 6)
#define BANK_H (CAM_UNIT * 5 / 2)
#define BANK_X0 F16(6)                // bank starts on the knoll, below the table
#define BANK_RAMP 20                  // m to grow to full width / height

// Which side of the screen a centre-line point lies (X and Z only, 5 muls):
// -1 left / behind, 1 right, 0 on screen. The margin covers the track's
// half width seen at an angle (edges reach further out than the centre).
#define SIDE_MARGIN (8 * CAM_UNIT)
static BYTE screenSide(fix16_t fX, fix16_t fY) {
	const tCamera *c = &g_sCamera;
	WORD wDx = camClampW((fX - c->fX) >> CAM_SHIFT);
	WORD wDy = camClampW((fY - c->fY) >> CAM_SHIFT);
	WORD wDz = camClampW((0 - c->fZ) >> CAM_SHIFT);
	WORD wX = (WORD)((fixMulS16(wDx, c->wR0) + fixMulS16(wDz, c->wR2)) >> 14);
	WORD wZ = (WORD)((fixMulS16(wDx, c->wF0) + fixMulS16(wDy, c->wF1) + fixMulS16(wDz, c->wF2)) >> 14);
	if(wZ < CAM_NEAR) {
		return fX < c->fX ? -1 : 1;
	}
	// |screen x - centre| > 200 px <=> |X| * 200 / Z > 200 <=> |X| > Z
	// the far side's outermost edge (bank top, half width + BANK_W beyond the
	// centre) is deeper and projects nearer the centre: with 8 m only, the
	// outrun bank ended inside the picture in a slanted cap (recording
	// 2026-12-09)
	WORD wMargin = MAX(SIDE_MARGIN, halfWidthAt(fX) + BANK_W + 2 * CAM_UNIT);
	if(wX - wMargin > wZ) {
		return 1;
	}
	if(wX + wMargin < -wZ) {
		return -1;
	}
	return 0;
}

static fix16_t s_fWinLo, s_fWinHi; // world x range of the visible ribbon

static void buildRibbon(void) {
	s_uwRibbon = 0;
	UWORD uwCount = g_sHillInfo.uwVertCount;
	const tHillVertex *pV = g_pHillVerts;
	// Visible window: from the vertex nearest the camera walk outwards to the
	// first vertex off each side of the screen (the hill's screen x grows
	// with world x in the side view). Only that range is projected: from
	// the side camera ~10 of 40-60 vertices are on screen.
	UWORD uwMid = 0;
	{
		UWORD uwLo = 0, uwHi = uwCount - 1;
		while(uwLo < uwHi) {
			UWORD uwM = (uwLo + uwHi) >> 1;
			if(pV[uwM].fX < g_sCamera.fX) {
				uwLo = uwM + 1;
			}
			else {
				uwHi = uwM;
			}
		}
		uwMid = uwLo;
	}
	UWORD uwFirst = uwMid, uwLast = uwMid;
	while(uwFirst > 0 && screenSide(pV[uwFirst].fX, pV[uwFirst].fY) >= 0) {
		--uwFirst;
	}
	while(uwLast + 1 < uwCount && screenSide(pV[uwLast].fX, pV[uwLast].fY) <= 0) {
		++uwLast;
	}
	s_fWinLo = pV[uwFirst].fX;
	s_fWinHi = pV[uwLast].fX;
	// width ramp breakpoints, merged into the (sorted) render vertices
	fix16_t pBreak[4] = {
		0, g_sHillInfo.fKx >> 1, g_sHillInfo.fHsX,
		g_sHillInfo.fHsX + (g_sHillInfo.fHsX >> 1)
	};
	UBYTE ubBreak = 0;
	while(ubBreak < 4 && pBreak[ubBreak] <= s_fWinLo) {
		++ubBreak;
	}
	for(UWORD i = uwFirst; i <= uwLast; ++i) {
		fix16_t fX = pV[i].fX;
		while(ubBreak < 4 && pBreak[ubBreak] < fX) {
			if(pBreak[ubBreak] != 0) {
				ribbonVertex(pBreak[ubBreak], hillYAt(pBreak[ubBreak]), 1);
			}
			++ubBreak;
		}
		// both x = 0 vertices (table edge, knoll under it) always stay: the
		// ribbon is split there (deck / landing hill, see addRibbonPolygon)
		ribbonVertex(fX, pV[i].fY, i == uwFirst || i == uwLast || fX == 0);
	}
}

// View-frustum clipping in camera space, before any projection: the near
// plane plus a guard band around the screen (|x| <= 1.6 z -> +-320 px,
// |y| <= 1.4 z -> +-280 px from the centre). Projected points then stay a
// few hundred pixels off the screen at most. With only the near plane, a
// point just past it projected to up to +-32000 px and the WORD maths of
// the edge clipping (fixMulDivS16) overflowed: the even-odd fill flipped
// (the track vanished near the camera, structures lost P2), and lines with
// one end behind the camera (marks, fences) were not drawn at all.
#define CLIP_GX 410   // Q8: 1.6
#define CLIP_GY 358   // Q8: 1.4
#define CLIP_PLANES 5
#define CLIP_MAX 220  // points of a clipped polygon

// Signed distance to a clip plane: >= 0 inside
static LONG planeDist(const tCamPt *p, UBYTE ubPlane) {
	switch(ubPlane) {
		case 0: return (LONG)p->wZ - CAM_NEAR;
		case 1: return (fixMulS16(p->wZ, CLIP_GX) >> 8) - p->wX;
		case 2: return (fixMulS16(p->wZ, CLIP_GX) >> 8) + p->wX;
		case 3: return (fixMulS16(p->wZ, CLIP_GY) >> 8) - p->wY;
		default: return (fixMulS16(p->wZ, CLIP_GY) >> 8) + p->wY;
	}
}

// Point where the segment A-B crosses the plane (dA, dB of opposite signs).
// Computed from the lower end point, so A-B and B-A give the SAME point:
// a shared edge of two polygons must cancel pixel-exactly in the XOR fill.
static void planeCut(
	const tCamPt *pA, const tCamPt *pB, LONG lDa, LONG lDb, UBYTE ubPlane, tCamPt *pC
) {
	if(pB->wZ < pA->wZ || (pB->wZ == pA->wZ && (pB->wX < pA->wX ||
		(pB->wX == pA->wX && pB->wY < pA->wY)))
	) {
		const tCamPt *pT = pA; pA = pB; pB = pT;
		LONG lT = lDa; lDa = lDb; lDb = lT;
	}
	LONG lDen = lDa - lDb;
	while(lDen > 32767 || lDen < -32767) {
		lDa >>= 1;
		lDen >>= 1;
	}
	if(!lDen) {
		*pC = *pA;
		return;
	}
	// t = dA / (dA - dB) in Q14, 0..1
	WORD wT = fixDivS16(lDa << 14, (WORD)lDen);
	// differences halved so they fit a WORD (Q14 * half >> 13)
	LONG lDx = (LONG)pB->wX - pA->wX, lDy = (LONG)pB->wY - pA->wY, lDz = (LONG)pB->wZ - pA->wZ;
	pC->wX = pA->wX + (WORD)(fixMulS16((WORD)(lDx >> 1), wT) >> 13);
	pC->wY = pA->wY + (WORD)(fixMulS16((WORD)(lDy >> 1), wT) >> 13);
	pC->wZ = pA->wZ + (WORD)(fixMulS16((WORD)(lDz >> 1), wT) >> 13);
	if(ubPlane == 0) {
		// exactly on the near plane: rounding left it at CAM_NEAR - 1, which
		// cameraProject rejects (it then kept stale screen coordinates)
		pC->wZ = CAM_NEAR;
	}
}

static UBYTE outCode(const tCamPt *p) {
	UBYTE ub = 0;
	for(UBYTE k = 0; k < CLIP_PLANES; ++k) {
		if(planeDist(p, k) < 0) {
			ub |= 1 << k;
		}
	}
	return ub;
}

// One Sutherland-Hodgman pass; output capped at uwMax points
static UWORD clipPlane(const tCamPt *pIn, UWORD uwCount, tCamPt *pOut, UBYTE ubPlane, UWORD uwMax) {
	UWORD uwOut = 0;
	const tCamPt *pA = &pIn[uwCount - 1];
	LONG lDa = planeDist(pA, ubPlane);
	for(UWORD i = 0; i < uwCount && uwOut + 2 <= uwMax; ++i) {
		const tCamPt *pB = &pIn[i];
		LONG lDb = planeDist(pB, ubPlane);
		if((lDa >= 0) != (lDb >= 0)) {
			planeCut(pA, pB, lDa, lDb, ubPlane, &pOut[uwOut++]);
		}
		if(lDb >= 0) {
			pOut[uwOut++] = *pB;
		}
		pA = pB;
		lDa = lDb;
	}
	return uwOut;
}

static tCamPt s_pClipA[CLIP_MAX], s_pClipB[CLIP_MAX];

// Polygon clipped to the frustum + guard band into pOut (CLIP_MAX points)
static UWORD clipFrustum(const tCamPt *pIn, UWORD uwCount, tCamPt *pOut) {
	UBYTE ubAny = 0, ubAll = 0xFF;
	for(UWORD i = 0; i < uwCount; ++i) {
		UBYTE ub = outCode(&pIn[i]);
		ubAny |= ub;
		ubAll &= ub;
	}
	if(ubAll || uwCount < 3) {
		return 0; // all points outside one plane
	}
	const tCamPt *pSrc = pIn;
	tCamPt *pDst = s_pClipA;
	for(UBYTE k = 0; k < CLIP_PLANES && uwCount >= 3; ++k) {
		if(!(ubAny & (1 << k))) {
			continue;
		}
		uwCount = clipPlane(pSrc, uwCount, pDst, k, CLIP_MAX);
		pSrc = pDst;
		pDst = (pDst == s_pClipA) ? s_pClipB : s_pClipA;
	}
	if(uwCount < 3) {
		return 0;
	}
	if(pSrc != pOut) {
		for(UWORD i = 0; i < uwCount; ++i) {
			pOut[i] = pSrc[i];
		}
	}
	return uwCount;
}

// Segment clipped to the frustum + guard band in place; 0 = invisible
static UBYTE clipSegment(tCamPt *pA, tCamPt *pB) {
	for(UBYTE k = 0; k < CLIP_PLANES; ++k) {
		LONG lDa = planeDist(pA, k), lDb = planeDist(pB, k);
		if(lDa < 0 && lDb < 0) {
			return 0;
		}
		if(lDa < 0) {
			tCamPt sC;
			planeCut(pA, pB, lDa, lDb, k, &sC);
			*pA = sC;
		}
		else if(lDb < 0) {
			tCamPt sC;
			planeCut(pA, pB, lDa, lDb, k, &sC);
			*pB = sC;
		}
	}
	return 1;
}

// Ribbon split at the take-off: index of the table edge vertex (the knoll
// vertex under it follows) when both the deck and the landing hill are in
// the window, else 0. Seen from behind the table the knoll start lies
// under the deck on screen; one even-odd fill would cancel the overlap, so
// the deck (and its face / pillars) is ORed over the landing hill instead.
static UWORD s_uwSplit;

static void findSplit(void) {
	s_uwSplit = 0;
	for(UWORD i = 1; i + 2 < s_uwRibbon; ++i) {
		if(s_pVx[i] >= 0) {
			if(s_pVx[i] == 0 && s_pVx[i + 1] == 0) {
				s_uwSplit = i;
			}
			return;
		}
	}
}

static tCamPt s_pFar[RIBBON_MAX], s_pNear[RIBBON_MAX];

// One camera-space polygon: frustum-clipped, projected, into the fill
static void addCamPolygon(const tCamPt *pPts, UWORD uwCount) {
	UWORD uwClip = clipFrustum(pPts, uwCount, s_pClipped);
	if(!uwClip) {
		return;
	}
	for(UWORD i = 0; i < uwClip; ++i) {
		if(!cameraProject(&s_pClipped[i], &s_pScreen[i].wX, &s_pScreen[i].wY)) {
			return; // cannot happen after clipping; never use stale points
		}
	}
	vecFillPolyAdd(s_pScreen, uwClip);
}

// Strip between two edge polylines (pA forward, pB back) of n points.
// Clipping a whole curved strip at the NEAR plane is wrong: its cut line
// is a straight chord between the two cut points, and with the camera
// standing inside the track (outrun) that chord ran above the screen
// instead of through the ground under the camera - the fill flipped (the
// track vanished, white appeared above it). Every strip segment is a flat
// quad, so segments that reach behind the near plane go in as single quads
// (exact cut); the rest stays one polygon. Shared cross edges cancel in the
// even-odd fill. Guard-plane cuts lie off the screen and cannot flip it.
static void addStrip(const tCamPt *pA, const tCamPt *pB, UWORD n) {
	UWORD i = 0;
	while(i + 1 < n) {
		UWORD j = i;
		while(j + 1 < n && pA[j].wZ >= CAM_NEAR && pA[j + 1].wZ >= CAM_NEAR &&
			pB[j].wZ >= CAM_NEAR && pB[j + 1].wZ >= CAM_NEAR
		) {
			++j;
		}
		if(j > i) {
			// segments i..j-1 fully in front: one polygon
			UWORD m = j - i + 1;
			for(UWORD k = 0; k < m; ++k) {
				s_pPoly[k] = pA[i + k];
				s_pPoly[2 * m - 1 - k] = pB[i + k];
			}
			addCamPolygon(s_pPoly, 2 * m);
		}
		if(j + 1 < n) {
			// segment j..j+1 crosses the near plane: one flat quad
			tCamPt pQ[4] = {pA[j], pA[j + 1], pB[j + 1], pB[j]};
			addCamPolygon(pQ, 4);
			++j;
		}
		i = j;
	}
}

// Ribbon vertices [uwFrom, uwTo]: far edge (z = -half), near edge (+half)
static void addRibbonPolygon(UWORD uwFrom, UWORD uwTo) {
	if(uwTo <= uwFrom || uwTo >= s_uwRibbon) {
		return;
	}
	UWORD n = uwTo - uwFrom + 1;
	const tCamPt *pC = &s_pCenter[uwFrom];
	const WORD *pH = &s_pHalf[uwFrom];
	for(UWORD i = 0; i < n; ++i) {
		cameraOffsetZ(&pC[i], -pH[i], &s_pFar[i]);
		cameraOffsetZ(&pC[i], pH[i], &s_pNear[i]);
	}
	addStrip(s_pFar, s_pNear, n);
}

//------------------------------------------------------------ hillside (P1)

static fix16_t groundYAt(fix16_t fX) {
	fix16_t fY = hillYAt(fX);
	if(fX < 0) {
		fix16_t fSide = -g_sHillInfo.fTableHeight + fix16_mul(-fX, SIDE_TAN);
		if(fSide < fY) {
			fY = fSide;
		}
	}
	return fY;
}

//------------------------------------------------------- fences, marks, shadow

// Ribbon vertex on the inrun deck: x < 0, or the table edge (the first of
// the two x = 0 vertices; the second is the knoll under it)
static UBYTE isDeckVertex(UWORD i) {
	return s_pVx[i] < 0 || (s_pVx[i] == 0 && (i == 0 || s_pVx[i - 1] != 0));
}

static void drawFences(tBitMap *pBack) {
	// rails along both edges from the knoll on, per kept ribbon vertex
	for(BYTE bSide = -1; bSide <= 1; bSide += 2) {
		tCamPt sPrev;
		UBYTE isPrev = 0;
		for(UWORD i = 0; i < s_uwRibbon; ++i) {
			if(s_pVx[i] < F16(2)) {
				continue;
			}
			if(s_pCenter[i].wZ > RAIL_FAR) {
				isPrev = 0;
				continue;
			}
			tCamPt sE, sR;
			cameraOffsetZ(&s_pCenter[i], bSide * (s_pHalf[i] + RAIL_OUT), &sE);
			cameraOffsetY(&sE, RAIL_H, &sR);
			if(isPrev) {
				projectLineEx(pBack, 0x8, 0x2, &sPrev, &sR);
				// banners: a red strip under the far rail around the landing zone
				if(bSide < 0 && s_pCenter[i].wZ < BANNER_FAR && s_pVx[i] > g_sHillInfo.fKx - F16(45) &&
					s_pVx[i - 1] < g_sHillInfo.fHsX + F16(15)) {
					tCamPt sP2, sR2;
					cameraOffsetY(&sPrev, -(CAM_UNIT * 5 / 10), &sP2);
					cameraOffsetY(&sR, -(CAM_UNIT * 5 / 10), &sR2);
					projectLine(pBack, 0xA, &sP2, &sR2);
				}
			}
			sPrev = sR;
			isPrev = 1;
		}
	}
	// inrun rail: low, on the near deck edge only (the far one runs along
	// the deck's own far edge on screen)
	for(BYTE bSide = 1; bSide <= 1; bSide += 2) {
		tCamPt sPrev;
		UBYTE isPrev = 0;
		for(UWORD i = 0; i < s_uwRibbon && isDeckVertex(i); ++i) {
			if(s_pVx[i] < g_sHillInfo.fTopX) {
				continue;
			}
			tCamPt sE, sR;
			cameraOffsetZ(&s_pCenter[i], bSide * s_pHalf[i], &sE);
			cameraOffsetY(&sE, CAM_UNIT * 9 / 10, &sR);
			if(isPrev) {
				projectLineEx(pBack, 0x8, 0x2, &sPrev, &sR);
			}
			sPrev = sR;
			isPrev = 1;
		}
	}
}

// Distance marks across the landing track (every 5 m, K and HS doubled)
// and fence posts at the same places near the camera
static void drawMarks(tBitMap *pBack) {
	const tHillMark *pMarks = g_pHill->pMarks;
	for(UWORD m = 0; m < g_pHill->uwMarkCount; ++m) {
		if(pMarks[m].fX <= 0 || pMarks[m].fX < s_fWinLo) {
			continue;
		}
		if(pMarks[m].fX > s_fWinHi) {
			break; // sorted by x
		}
		// 5 m marks only near the camera, 10 m / K / HS further out
		UWORD uwKind = pMarks[m].uwKind;
		tCamPt sC;
		cameraToCam(pMarks[m].fX, pMarks[m].fY, 0, &sC);
		if(sC.wZ > MARK_FAR || sC.wZ < CAM_NEAR || (!uwKind && sC.wZ > MARK5_FAR)) {
			continue;
		}
		WORD wHalf = halfWidthAt(pMarks[m].fX);
		tCamPt sA, sB;
		WORD wIn = wHalf - (wHalf >> 4);
		cameraOffsetZ(&sC, -wIn, &sA);
		cameraOffsetZ(&sC, wIn, &sB);
		// K and HS: red (P1 too: P1+P2+P3), doubled
		projectLine(pBack, uwKind >= 2 ? 0xA : 0x8, &sA, &sB);
		if(uwKind && sC.wZ < POST_FAR) { // posts every 10 m
			for(BYTE bSide = -1; bSide <= 1; bSide += 2) {
				tCamPt sE, sR;
				cameraOffsetZ(&sC, bSide * (wHalf + RAIL_OUT), &sE);
				cameraOffsetY(&sE, RAIL_H, &sR);
				projectLineEx(pBack, 0x8, 0x2, &sE, &sR);
			}
		}
	}
}

void renderSetShadow(UBYTE isOn, fix16_t fX, fix16_t fY, WORD wSki, UBYTE isAirborne, UBYTE isSpread) {
	s_isShadow = isOn;
	s_fShadowX = fX;
	s_fShadowY = fY;
	s_wShadowSki = wSki;
	s_isShadowAir = isAirborne;
	s_isShadowV = isSpread;
}

// Shadow outlines in the ground plane: x = metres along the skis from the
// binding, z = metres sideways. Sun straight overhead.
typedef struct tShadowPt {
	fix16_t fDx, fZ;
} tShadowPt;

// V-style flight: skis spread at the tips, body inside the V
static const tShadowPt s_pShadowV[] = {
	{F16(-1.0), 0}, {F16(1.45), F16(0.50)}, {F16(1.30), F16(0.34)},
	{F16(0.95), F16(0.13)}, {F16(0.95), F16(-0.13)}, {F16(1.30), F16(-0.34)},
	{F16(1.45), F16(-0.50)},
};
// skis parallel (inrun, outrun, stand)
static const tShadowPt s_pShadowSkis[] = {
	{F16(-1.0), F16(-0.18)}, {F16(1.35), F16(-0.18)}, {F16(1.45), 0},
	{F16(1.35), F16(0.18)}, {F16(-1.0), F16(0.18)},
};

// Jumper's shadow: a filled silhouette on the snow, ORed into P1 (on the
// track P1+P2 = the bank's blue-grey) only where P3 is clear: drawn LAST,
// so trees, structures, fences and marks stay in front of it (a P3 mark
// under P1+P2 would turn yellow). Airborne it lies on the terrain under
// him; on the ground it follows the skis.
static void drawShadow(tBitMap *pBack, UBYTE ubPage) {
	if(!s_isShadow) {
		return;
	}
	const tShadowPt *pShape = s_isShadowV ? s_pShadowV : s_pShadowSkis;
	UBYTE ubCount = s_isShadowV ?
		sizeof(s_pShadowV) / sizeof(s_pShadowV[0]) :
		sizeof(s_pShadowSkis) / sizeof(s_pShadowSkis[0]);
	fix16_t fCos = trigCos(s_wShadowSki), fSin = trigSin(s_wShadowSki);
	tVecPoint pPts[8];
	for(UBYTE i = 0; i < ubCount; ++i) {
		fix16_t fX = s_fShadowX + fix16_mul(pShape[i].fDx, fCos);
		fix16_t fY = s_isShadowAir ? hillYAt(fX) : s_fShadowY + fix16_mul(pShape[i].fDx, fSin);
		tCamPt sC;
		cameraToCam(fX, fY, pShape[i].fZ, &sC);
		if(!cameraProject(&sC, &pPts[i].wX, &pPts[i].wY)) {
			return;
		}
	}
	vecFillPolyBegin();
	vecFillPolyAdd(pPts, ubCount);
	vecFillPolyCover(pBack, 1, &s_pBand1[ubPage], 0xFF, 3);
}

//------------------------------------------------------------------- scenery

#define DECK_FACE (CAM_UNIT * 12 / 10)     // inrun deck side face, 1.2 m
#define PILLAR_STEP F16(18)
#define PILLAR_HALF (CAM_UNIT * 6 / 10)    // pillar 1.2 m wide
#define PILLAR_Z F16(2.0)                  // pillars stand in the deck face plane (buildDeckFace)
#define STRUCT_PTS_MAX 480
static tVecPoint s_pStructPts[STRUCT_PTS_MAX];
#define STRUCT_MAX 32
static UBYTE s_pStructLen[STRUCT_MAX];
static UBYTE s_pStructMask[STRUCT_MAX]; // planes: bit 1 P1, 2 P2, 3 P3
static UBYTE s_ubStructCount;
static UWORD s_uwStructPts;
#define PILLAR_FEET_MAX 8
static fix16_t s_pFootX[PILLAR_FEET_MAX];
static UBYTE s_ubFeet;
static UBYTE s_isStands;
#define STAND_DEPTH (CAM_UNIT * 12)   // seating 12 m deep ...
#define STAND_RISE (CAM_UNIT * 7)     // ... rising 7 m
static tCamPt s_pStandF[RIBBON_MAX], s_pStandB[RIBBON_MAX]; // front / back edges
static fix16_t s_pStandX[RIBBON_MAX];  // world x of each front / back pair
static UBYTE s_ubStandPts;
static tCamPt s_pFace[2 * RIBBON_MAX + 4 * PILLAR_FEET_MAX];
static tCamPt s_pFaceClip[220]; // CLIP_MAX
static WORD s_wTreeTop, s_wTreeBottom;

// Projects a camera-space polygon (near-clipped) into the structure list
#define SM_DECK 0x1   // inrun structure: ORed over the landing hill when split
#define SM_P1 0x2
#define SM_P2 0x4
#define SM_P3 0x8
static void structAddM(const tCamPt *pPts, UWORD uwCount, UBYTE ubMask) {
	if(s_ubStructCount >= STRUCT_MAX) {
		return;
	}
	UWORD uwClip = clipFrustum(pPts, uwCount, s_pFaceClip);
	if(uwClip < 3 || s_uwStructPts + uwClip > STRUCT_PTS_MAX) {
		return;
	}
	tVecPoint *pOut = &s_pStructPts[s_uwStructPts];
	for(UWORD i = 0; i < uwClip; ++i) {
		if(!cameraProject(&s_pFaceClip[i], &pOut[i].wX, &pOut[i].wY)) {
			return; // never keep stale points
		}
	}
	s_pStructMask[s_ubStructCount] = ubMask;
	s_pStructLen[s_ubStructCount++] = (UBYTE)uwClip;
	s_uwStructPts += uwClip;
}


// Cut-in banks: the landing hill lies in a cutting; on the far side a bank
// rises from the track edge (shares the ribbon's far edge, so the P2 fill
// merges them) to the hillside 2.5 m higher. P1+P2 = the bank shade; the
// copper snow beyond it is the hillside.
// BANK_W / BANK_H / BANK_X0 / BANK_RAMP: see above screenSide()
static void buildBanks(void) {
	UWORD n = 0, uwFirst = 0;
	for(UWORD i = 0; i < s_uwRibbon; ++i) {
		if(s_pVx[i] < BANK_X0) {
			uwFirst = i + 1;
			continue;
		}
		++n;
	}
	if(n < 2) {
		return;
	}
	for(UWORD k = 0; k < n; ++k) {
		const tCamPt *pC = &s_pCenter[uwFirst + k];
		WORD wHalf = s_pHalf[uwFirst + k];
		// grows from nothing: never floats beside the table / deck end
		WORD wM = fix16_to_int(s_pVx[uwFirst + k] - BANK_X0);
		WORD wW = BANK_W, wH = BANK_H;
		if(wM < BANK_RAMP) {
			wW = fixDivS16(fixMulS16(BANK_W, wM), BANK_RAMP) + 2;
			wH = fixDivS16(fixMulS16(BANK_H, wM), BANK_RAMP);
		}
		cameraOffsetZ(pC, -wHalf, &s_pFace[k]);
		tCamPt sT;
		cameraOffsetZ(pC, -(wHalf + wW), &sT);
		cameraOffsetY(&sT, wH, &s_pFace[2 * n - 1 - k]);
	}
	structAddM(s_pFace, 2 * n, SM_P1 | SM_P2);
}

// One box standing on the slope: front face (+z side, towards the camera)
// with its bottom edge following the ground (fY0 at fX, fY1 at the far x
// end), flat top, the visible end face, window slots. Sizes in 1/32 m.
// Front: P2+P3 slate, window slots = P3 holes (white), top: P2 (white),
// end face: P2 alone (lit side, white; P1 there would leave a P1+P2+P3
// seam column where it meets the front's P3).
static void boxAdd(fix16_t fX, fix16_t fY0, fix16_t fY1, fix16_t fZ, WORD wW, WORD wH, WORD wD,
	UBYTE ubWindows
) {
	fix16_t fYTop = MAX(fY0, fY1) + ((fix16_t)wH << CAM_SHIFT);
	fix16_t fX1 = fX + ((fix16_t)wW << CAM_SHIFT);
	tCamPt pQ[4];
	cameraToCam(fX, fY0, fZ, &pQ[0]);
	cameraToCam(fX1, fY1, fZ, &pQ[1]);
	cameraToCam(fX1, fYTop, fZ, &pQ[2]);
	cameraToCam(fX, fYTop, fZ, &pQ[3]);
	structAddM(pQ, 4, SM_P2 | SM_P3);
	tCamPt sTopL = pQ[3], sTopR = pQ[2];
	if(g_sCamera.fY > fYTop) {
		tCamPt pT[4];
		pT[0] = sTopL;
		pT[1] = sTopR;
		cameraOffsetZ(&sTopR, -wD, &pT[2]);
		cameraOffsetZ(&sTopL, -wD, &pT[3]);
		structAddM(pT, 4, SM_P2);
	}
	if(g_sCamera.fX < fX || g_sCamera.fX > fX1) {
		UBYTE isLeft = g_sCamera.fX < fX;
		tCamPt pE[4];
		pE[0] = isLeft ? pQ[0] : pQ[1];
		pE[1] = isLeft ? sTopL : sTopR;
		cameraOffsetZ(&pE[1], -wD, &pE[2]);
		cameraOffsetZ(&pE[0], -wD, &pE[3]);
		structAddM(pE, 4, SM_P2);
	}
	// window slots: rows of holes in the front's P3, from the top down
	for(UBYTE r = 0; r < ubWindows; ++r) {
		tCamPt pW[4];
		WORD wDown = (WORD)(r + 1) * (CAM_UNIT * 2);
		cameraOffsetX(&sTopL, CAM_UNIT * 6 / 10, &pW[0]);
		cameraOffsetY(&pW[0], -wDown, &pW[0]);
		cameraOffsetX(&pW[0], wW - CAM_UNIT * 12 / 10, &pW[1]);
		cameraOffsetY(&pW[1], CAM_UNIT * 9 / 10, &pW[2]);
		cameraOffsetY(&pW[0], CAM_UNIT * 9 / 10, &pW[3]);
		structAddM(pW, 4, SM_P3);
	}
}

static UBYTE nearWindow(fix16_t fX0, fix16_t fX1) {
	return fX1 > s_fWinLo - F16(30) && fX0 < s_fWinHi + F16(30);
}

//------------------------------------------------------- boards (gate, adverts)

// Text on a board: the CPU ORs / clears a small 1bpp word (adverts_data.h,
// HUD font glyphs) into the planes after the fills - a few dozen bytes, no
// blitter set-up. Red boards (P1+P2+P3) get white text (P1, P3 cleared),
// white boards (P2) red text (P1, P3 set = P1+P2+P3). A pink board has no
// pink in the palette: it is a white board with a pink sprite panel on it
// (jumper_gfx.c, sprites 6/7), placed through g_sAdSprite.
#define BOARD_TEXT_MAX 8
#define BOARD_WHITE 0
#define BOARD_RED 1
#define BOARD_PINK 2
#define BOARD_BLUE 3   // P1+P2 blue-grey, red text slanted up (Red Bull, user 2026-12-10)
typedef struct tBoardText {
	tCamPt sMid, sTop, sBot; // centre, top / bottom of the board above it
	tCamPt sL, sR;           // mid-line ends: the text follows the board's slope
	WORD wWidthPx;           // board width on screen (text must fit)
	UBYTE ubWord, ubStyle;
} tBoardText;
tAdSprite g_sAdSprite;
tPlankSprite g_sPlank;
static tBoardText s_pBoardText[BOARD_TEXT_MAX];
static UBYTE s_ubBoardText;

static void camLerp(const tCamPt *pA, const tCamPt *pB, WORD wT, tCamPt *pOut);

static void boardTextAdd(
	const tCamPt *pMid, const tCamPt *pTop, const tCamPt *pBot,
	const tCamPt *pL, const tCamPt *pR, WORD wWidthPx, UBYTE ubWord, UBYTE ubStyle
) {
	if(s_ubBoardText >= BOARD_TEXT_MAX) {
		return;
	}
	tBoardText *pT = &s_pBoardText[s_ubBoardText++];
	pT->sMid = *pMid;
	pT->sTop = *pTop;
	pT->sBot = *pBot;
	pT->sL = *pL;
	pT->sR = *pR;
	pT->wWidthPx = wWidthPx;
	pT->ubWord = ubWord;
	pT->ubStyle = ubStyle;
}

// Screen width between two camera points (0 if either is not projectable)
static WORD camSpanX(const tCamPt *pA, const tCamPt *pB) {
	WORD wX1, wY1, wX2, wY2;
	if(pA->wZ < CAM_NEAR || pB->wZ < CAM_NEAR ||
		!cameraProject(pA, &wX1, &wY1) || !cameraProject(pB, &wX2, &wY2)) {
		return 0;
	}
	return wX2 > wX1 ? wX2 - wX1 : wX1 - wX2;
}

static void drawBoardTexts(tBitMap *pBack) {
	if(!s_ubBoardText) {
		return;
	}
	blitWait(); // the CPU writes the planes the blitter just drew into
	UWORD uwStride = pBack->BytesPerRow;
	for(UBYTE i = 0; i < s_ubBoardText; ++i) {
		const tBoardText *pT = &s_pBoardText[i];
		WORD wMx, wMy, wTx, wTy, wBx, wBy;
		if(pT->sMid.wZ < CAM_NEAR || pT->sTop.wZ < CAM_NEAR || pT->sBot.wZ < CAM_NEAR ||
			!cameraProject(&pT->sMid, &wMx, &wMy) || !cameraProject(&pT->sTop, &wTx, &wTy) ||
			!cameraProject(&pT->sBot, &wBx, &wBy)
		) {
			continue;
		}
		WORD wBoardH = wBy - wTy;
		// the board's screen slope (Q8): the word is sheared along it, so it
		// stays on its sloped board (level text ran off the board's end and
		// onto the next one - user 2026-12-10)
		WORD wSlope = 0;
		{
			WORD wLx, wLy, wRx, wRy;
			if(pT->sL.wZ >= CAM_NEAR && pT->sR.wZ >= CAM_NEAR &&
				cameraProject(&pT->sL, &wLx, &wLy) && cameraProject(&pT->sR, &wRx, &wRy) &&
				wRx - wLx > 4
			) {
				wSlope = fixDivS16((LONG)(wRy - wLy) << 8, wRx - wLx);
				wSlope = MAX(-128, MIN(wSlope, 128));
			}
		}
		if(pT->ubStyle == BOARD_PINK) {
			// the sprite panel: 32 px wide, board height (7..16 rows)
			if(wBoardH >= 7) {
				g_sAdSprite.isOn = 1;
				g_sAdSprite.ubWord = pT->ubWord;
				g_sAdSprite.wH = MIN(wBoardH, 16);
				g_sAdSprite.wX = wMx;
				g_sAdSprite.wY = wMy;
				g_sAdSprite.wSlope = wSlope;
			}
			continue;
		}
		// x2 from 13 px board height, x1 from 7 px, smaller: plain board
		UBYTE ubScale = wBoardH >= 13 ? 1 : (wBoardH >= 7 ? 0 : 0xFF);
		if(ubScale == 0xFF) {
			continue;
		}
		const tAdvText *pA = &s_pAdvText[ubScale][pT->ubWord];
		if(pA->ubW + 4 > pT->wWidthPx) {
			if(!ubScale) {
				continue;
			}
			pA = &s_pAdvText[0][pT->ubWord]; // x2 too wide: x1
			if(pA->ubW + 4 > pT->wWidthPx) {
				continue;
			}
		}
		WORD wX0 = wMx - (pA->ubW >> 1) + GAME_MARGIN; // bitmap x
		WORD wY0 = wMy - (pA->ubH >> 1);
		if(wX0 + pA->ubW <= 0 || wX0 >= GAME_BM_WIDTH || wY0 + pA->ubH + 16 <= 0 || wY0 - 16 >= GAME_HEIGHT) {
			continue;
		}
		const UBYTE *pSrc = &s_pAdvBits[pA->uwOffs];
		// per column: its y offset along the slope, then its set pixels
		// (red board: P1 / P3 cleared = white; others: set = red)
		UBYTE *pPl1 = (UBYTE*)pBack->Planes[1], *pPl3 = (UBYTE*)pBack->Planes[3];
		UBYTE isClear = pT->ubStyle == BOARD_RED;
		WORD wTop = GAME_HEIGHT, wBot = 0;
		WORD wHalfW = pA->ubW >> 1;
		for(UBYTE x = 0; x < pA->ubW; ++x) {
			WORD wX = wX0 + x;
			if(wX < 0 || wX >= GAME_BM_WIDTH) {
				continue;
			}
			WORD wYc = wY0 + (WORD)((((WORD)x - wHalfW) * wSlope) >> 8);
			UBYTE ubBit = 0x80 >> (wX & 7);
			UBYTE ubSrcBit = 0x80 >> (x & 7);
			const UBYTE *pCol = pSrc + (x >> 3);
			for(UBYTE r = 0; r < pA->ubH; ++r, pCol += pA->ubBytes) {
				if(!(*pCol & ubSrcBit)) {
					continue;
				}
				WORD wY = wYc + r;
				if(wY < 0 || wY >= GAME_HEIGHT) {
					continue;
				}
				ULONG ulOff = fixMulU16(uwStride, (UWORD)wY) + (wX >> 3);
				if(isClear) {
					pPl1[ulOff] &= (UBYTE)~ubBit;
					pPl3[ulOff] &= (UBYTE)~ubBit;
				}
				else {
					pPl1[ulOff] |= ubBit;
					pPl3[ulOff] |= ubBit;
					if(wY < wTop) wTop = wY;
					if(wY + 1 > wBot) wBot = wY + 1;
				}
			}
		}
		if(!isClear && wBot > wTop) {
			if(wTop < s_wLineTop) s_wLineTop = wTop;
			if(wBot > s_wLineBottom) s_wLineBottom = wBot;
			if(wTop < s_wP1Top) s_wP1Top = wTop;
			if(wBot > s_wP1Bottom) s_wP1Bottom = wBot;
		}
	}
}

// Fan-area adverts: boards on the lowest strip of the stand's seating,
// below the crowd rows. Built from the stand's own sample points (lerped
// in camera space), so they lie exactly inside the stand polygon: a red
// board adds P1 (P1+P2+P3), a white one XORs a hole into the stand's P3
// (P2 alone). Own invented brand names (tools/make_adverts.py).
#define ADV_T0 655    // Q14 0.04 of the seating depth
#define ADV_T1 4260   // Q14 0.26
#define ADV_BOARDS 4
#define ADV_LEN F16(10.6)
#define ADV_STEP F16(11.8)
// per board: style; word = 1 + board (tools/make_adverts.py WORDS)
static const UBYTE s_pAdvStyle[ADV_BOARDS] = {
	BOARD_BLUE,  // RED BULL
	BOARD_RED,   // BIEDRONKA
	BOARD_PINK,  // MANNER
	BOARD_WHITE, // VIESSMANN
};

// Stand x range: HS + 25 m .. HS + 75 m, snapped to the nearest hill
// render vertices (= ribbon vertices). Its ends are then sample points in
// every frame, wherever the ribbon window is: before, the stand began at
// the first ribbon vertex past HS + 25 m inside the window but at exactly
// HS + 25 m outside it, and the advert boards did not fit (2 of 5 shown).
static const tHill *s_pStandHill;
static fix16_t s_fStandS0, s_fStandS1;

static fix16_t nearestVertX(fix16_t fX) {
	const tHillVertex *pV = g_pHillVerts;
	fix16_t fBest = fX, fBestD = F16(30000);
	for(UWORD i = 0; i < g_sHillInfo.uwVertCount; ++i) {
		fix16_t fD = pV[i].fX - fX;
		if(fD < 0) fD = -fD;
		if(fD < fBestD) {
			fBestD = fD;
			fBest = pV[i].fX;
		}
	}
	return fBest;
}

static void standRange(fix16_t *pS0, fix16_t *pS1) {
	if(s_pStandHill != g_pHill) {
		s_pStandHill = g_pHill;
		s_fStandS0 = nearestVertX(g_sHillInfo.fHsX + F16(25));
		s_fStandS1 = nearestVertX(g_sHillInfo.fHsX + F16(75));
	}
	*pS0 = s_fStandS0;
	*pS1 = s_fStandS1;
}

// Stand front / back edge points at world x (inside the samples): lerped
// along the stand's own segments in camera space (32/16 divide only)
static void standEdgeAt(fix16_t fX, tCamPt *pF, tCamPt *pB) {
	UBYTE k = 0;
	while(k + 2 < s_ubStandPts && s_pStandX[k + 1] < fX) {
		++k;
	}
	WORD wSpan = (WORD)((s_pStandX[k + 1] - s_pStandX[k]) >> CAM_SHIFT);
	WORD wDx = (WORD)((fX - s_pStandX[k]) >> CAM_SHIFT);
	WORD wU = 0;
	if(wSpan > 0) {
		wDx = MAX(0, MIN(wDx, wSpan));
		wU = fixDivS16((LONG)wDx << 14, wSpan); // Q14
	}
	camLerp(&s_pStandF[k], &s_pStandF[k + 1], wU, pF);
	camLerp(&s_pStandB[k], &s_pStandB[k + 1], wU, pB);
}

// Screen side of a camera point: bit 0 left of the screen, bit 1 right
// (|x| > 0.8 z = 160 px from the centre), 3 = behind the near plane
static UBYTE screenSideBits(const tCamPt *p) {
	if(p->wZ < CAM_NEAR) {
		return 3;
	}
	LONG lX5 = (LONG)p->wX * 5, lZ4 = (LONG)p->wZ * 4;
	return (lX5 < -lZ4 ? 1 : 0) | (lX5 > lZ4 ? 2 : 0);
}

#define ADV_XS_MAX 6
static void addStandBoards(void) {
	// whole stand beyond one side of the SCREEN: nothing to add (the stand
	// is built from 200 m away and stays inside the clip guard band long
	// before it shows - the boards then cost 25-45 lines of CPU per frame)
	UBYTE ubAll = 3;
	for(UBYTE k = 0; k < s_ubStandPts && ubAll; ++k) {
		ubAll &= screenSideBits(&s_pStandF[k]) & screenSideBits(&s_pStandB[k]);
	}
	if(ubAll) {
		return;
	}
	fix16_t fLo = s_pStandX[0], fHi = s_pStandX[s_ubStandPts - 1];
	// as many boards as fit, centred on the stand
	UBYTE ubBoards = 0;
	while(ubBoards < ADV_BOARDS &&
		F16(1) + (fix16_t)(ubBoards + 1) * ADV_STEP - (ADV_STEP - ADV_LEN) <= fHi - fLo) {
		++ubBoards;
	}
	if(!ubBoards) {
		return;
	}
	fix16_t fUsed = (fix16_t)ubBoards * ADV_STEP - (ADV_STEP - ADV_LEN);
	fix16_t fStart = fLo + ((fHi - fLo - fUsed) >> 1);
	for(UBYTE i = 0; i < ubBoards; ++i) {
		fix16_t fX0 = fStart + i * ADV_STEP, fX1 = fX0 + ADV_LEN;
		// corners lerped on the stand's segments; every stand sample between
		// is used as it is (the board follows the stand's own chords)
		tCamPt pF[ADV_XS_MAX], pB[ADV_XS_MAX], pP[2 * ADV_XS_MAX];
		UBYTE n = 0;
		standEdgeAt(fX0, &pF[0], &pB[0]);
		n = 1;
		for(UBYTE k = 0; k < s_ubStandPts && n < ADV_XS_MAX - 1; ++k) {
			if(s_pStandX[k] > fX0 && s_pStandX[k] < fX1) {
				pF[n] = s_pStandF[k];
				pB[n++] = s_pStandB[k];
			}
		}
		standEdgeAt(fX1, &pF[n], &pB[n]);
		++n;
		// this board beyond one screen side: skip it
		if(screenSideBits(&pF[0]) & screenSideBits(&pB[0]) &
			screenSideBits(&pF[n - 1]) & screenSideBits(&pB[n - 1])) {
			continue;
		}
		for(UBYTE j = 0; j < n; ++j) {
			camLerp(&pF[j], &pB[j], ADV_T0, &pP[j]);
			camLerp(&pF[j], &pB[j], ADV_T1, &pP[2 * n - 1 - j]);
		}
		UBYTE ubStyle = s_pAdvStyle[i];
		// red: + P1; white: P3 hole; blue-grey: P3 hole + P1 (P1+P2). Pink:
		// no playfield board at all - the 32 px sprite panel IS the board
		// (a white board under it showed white margins, user 2026-12-10)
		if(ubStyle != BOARD_PINK) {
			structAddM(pP, 2 * n,
				ubStyle == BOARD_RED ? SM_P1 : (ubStyle == BOARD_BLUE ? SM_P1 | SM_P3 : SM_P3)
			);
		}
		// text anchor: middle of the board's chord (corners only)
		tCamPt sBot, sTop, sMid, sL, sR;
		camLerp(&pP[0], &pP[n - 1], 8192, &sBot);
		camLerp(&pP[2 * n - 1], &pP[n], 8192, &sTop);
		camLerp(&sBot, &sTop, 8192, &sMid);
		camLerp(&pP[0], &pP[2 * n - 1], 8192, &sL);
		camLerp(&pP[n - 1], &pP[n], 8192, &sR);
		boardTextAdd(&sMid, &sTop, &sBot, &sL, &sR, camSpanX(&sL, &sR), (UBYTE)(1 + i), ubStyle);
	}
}

// Start gate: a red START board facing the camera on the far side of the
// inrun above the gate, on two posts, and a frame over the track: posts on
// both deck edges joined by cross beams (seen from the side the track's
// width is foreshortened, so a board across it would be a thin sliver)
#define GATE_HALF F16(1.6)       // board / frame half length along the track
#define GATE_BOARD_LO F16(2.1)   // board bottom above the deck at the gate
#define GATE_BOARD_HI F16(2.8)
#define GATE_EDGE (HALF_INRUN + CAM_UNIT / 8)
static UBYTE s_isGate;
static fix16_t s_fGateX, s_fGateY;

static void gateWorldPos(fix16_t *pX, fix16_t *pY) {
	fix16_t fS = g_pHillGateS[g_ubHill];
	UWORD uwLast = g_sHillInfo.uwInrunCount - 1;
	UWORD uwIdx = (UWORD)(fS >> HILL_STEP_SHIFT);
	if(uwIdx >= uwLast) {
		uwIdx = uwLast - 1;
	}
	fix16_t fFrac = (fS - ((fix16_t)uwIdx << HILL_STEP_SHIFT)) << 1;
	const tHillInrunPoint *pA = &g_pHillInrun[uwIdx];
	const tHillInrunPoint *pB = &g_pHillInrun[uwIdx + 1];
	*pX = pA->fX + fix16_mul(pB->fX - pA->fX, fFrac);
	*pY = pA->fY + fix16_mul(pB->fY - pA->fY, fFrac);
}

static void addGate(void) {
	s_isGate = 0;
	fix16_t fX, fY;
	gateWorldPos(&fX, &fY);
	if(!nearWindow(fX - GATE_HALF, fX + GATE_HALF)) {
		return;
	}
	s_isGate = 1;
	s_fGateX = fX;
	s_fGateY = fY;
	fix16_t fZ = -((fix16_t)GATE_EDGE << CAM_SHIFT);
	tCamPt pQ[4];
	cameraToCam(fX - GATE_HALF, fY + GATE_BOARD_LO, fZ, &pQ[0]);
	cameraToCam(fX + GATE_HALF, fY + GATE_BOARD_LO, fZ, &pQ[1]);
	cameraToCam(fX + GATE_HALF, fY + GATE_BOARD_HI, fZ, &pQ[2]);
	cameraToCam(fX - GATE_HALF, fY + GATE_BOARD_HI, fZ, &pQ[3]);
	structAddM(pQ, 4, SM_DECK | SM_P1 | SM_P2 | SM_P3);
	tCamPt sMid, sTop, sBot;
	fix16_t fYm = fY + ((GATE_BOARD_LO + GATE_BOARD_HI) >> 1);
	cameraToCam(fX, fYm, fZ, &sMid);
	cameraToCam(fX, fY + GATE_BOARD_HI, fZ, &sTop);
	cameraToCam(fX, fY + GATE_BOARD_LO, fZ, &sBot);
	tCamPt sGL, sGR;
	camLerp(&pQ[0], &pQ[3], 8192, &sGL);
	camLerp(&pQ[1], &pQ[2], 8192, &sGR);
	boardTextAdd(&sMid, &sTop, &sBot, &sGL, &sGR, camSpanX(&pQ[0], &pQ[1]), 0, BOARD_RED);
}

// Start bench: a plank across the deck just uphill of the gate, at the
// sitting jumper's hips (POSE_SIT: hips ~0.25 m behind the bindings,
// ~0.35 m above the deck there), on a leg at each end
#define PLANK_BACK F16(0.25)
#define PLANK_H F16(0.30)
#define PLANK_HALF F16(1.2)   // across the track: from 9 m it runs almost straight at the camera, longer looked like a door

static void setPlank(void) {
	g_sPlank.isOn = 0;
	if(!s_isGate) {
		return;
	}
	fix16_t fX = s_fGateX - PLANK_BACK;
	fix16_t fDeck = hillYAt(fX);
	// a board 0.3 m deep along the track: seen from the side camera the
	// plank runs almost straight at the viewer, as a line it read as a pole
	static const BYTE pDx[PLANK_PTS] = {-1, 1, 1, -1, 0, 0};
	static const BYTE pSide[PLANK_PTS] = {-1, -1, 1, 1, -1, 1};
	for(UBYTE i = 0; i < PLANK_PTS; ++i) {
		tCamPt sP;
		cameraToCam(
			fX + pDx[i] * F16(0.15), fDeck + (i < 4 ? PLANK_H : 0),
			fix16_mul(pSide[i] * PLANK_HALF, i < 4 ? F16(1) : F16(0.85)), &sP
		);
		if(!cameraProject(&sP, &g_sPlank.pX[i], &g_sPlank.pY[i])) {
			return;
		}
	}
	g_sPlank.isOn = 1;
}

static void drawGate(tBitMap *pBack) {
	setPlank();
	if(!s_isGate) {
		return;
	}
	fix16_t fFar = -((fix16_t)GATE_EDGE << CAM_SHIFT), fNear = -fFar;
	fix16_t fTop = s_fGateY + GATE_BOARD_HI;
	for(BYTE bEnd = -1; bEnd <= 1; bEnd += 2) {
		fix16_t fX = s_fGateX + bEnd * GATE_HALF;
		fix16_t fDeck = hillYAt(fX);
		// posts (2 px: two lines 0.12 m apart) on both deck edges
		for(UBYTE d = 0; d < 2; ++d) {
			fix16_t fXd = fX - bEnd * d * F16(0.12);
			tCamPt sA, sB;
			cameraToCam(fXd, fDeck, fFar, &sA);
			cameraToCam(fXd, fTop, fFar, &sB);
			projectLineEx(pBack, 0x8, 0x2, &sA, &sB);
			cameraToCam(fXd, fDeck, fNear, &sA);
			cameraToCam(fXd, fTop, fNear, &sB);
			projectLineEx(pBack, 0x8, 0x2, &sA, &sB);
		}
		// cross beam over the track at the top
		tCamPt sA, sB;
		cameraToCam(fX, fTop, fFar, &sA);
		cameraToCam(fX, fTop, fNear, &sB);
		projectLineEx(pBack, 0x8, 0x2, &sA, &sB);
	}
}

// Judges' tower beside the landing hill, stands at the outrun, start cabin
// on top of the inrun (own simple designs)
static void buildBuildings(void) {
	const tHillInfo *pI = &g_sHillInfo;
	// judges' tower: far side, beyond the bank, around 60 % of K
	fix16_t fTx = fix16_mul(pI->fKx, F16(0.6));
	if(nearWindow(fTx, fTx + F16(5))) {
		WORD wHalf = halfWidthAt(fTx);
		fix16_t fZ = -((fix16_t)(wHalf + BANK_W + CAM_UNIT * 3) << CAM_SHIFT);
		fix16_t fBank = (fix16_t)BANK_H << CAM_SHIFT;
		boxAdd(fTx, hillYAt(fTx) + fBank, hillYAt(fTx + F16(5)) + fBank, fZ,
			CAM_UNIT * 5, CAM_UNIT * 13, CAM_UNIT * 6, 3);
	}
	// stands along the outrun, far side: a sloped seating block standing ON
	// the bank's outer top edge. Its front edge is made of the bank's own
	// top-edge points (same ribbon vertices, same maths as buildBanks), so
	// the shared edge cancels pixel-exactly in the even-odd P2 fill: no gap
	// (it looked like levitating), no overlap. The seating rises away from
	// that edge, so it always projects above it.
	fix16_t fS0, fS1;
	standRange(&fS0, &fS1);
	s_ubStandPts = 0;
	fix16_t fCamX = g_sCamera.fX;
	if(fS1 > fCamX - F16(200) && fS0 < fCamX + F16(200)) {
		// x range of the ribbon (= the drawn bank) at full bank size
		fix16_t fRibLo = F16(30000), fRibHi = -F16(30000);
		for(UWORD i = 0; i < s_uwRibbon; ++i) {
			if(s_pVx[i] >= BANK_X0 + F16(BANK_RAMP)) {
				if(s_pVx[i] < fRibLo) fRibLo = s_pVx[i];
				if(s_pVx[i] > fRibHi) fRibHi = s_pVx[i];
			}
		}
		fix16_t fBankH = (fix16_t)BANK_H << CAM_SHIFT;
		fix16_t fX = fS0;
		UWORD i = 0;
		// beyond the drawn bank the stand still shows (it is high and set
		// back): those points come straight from the hill data, every 10 m;
		// under the drawn bank they are the bank's own top-edge points
		while(fX <= fS1 && s_ubStandPts < RIBBON_MAX) {
			if(fX >= fRibLo && fX <= fRibHi) {
				// ribbon part: every ribbon vertex inside the stand range
				while(i < s_uwRibbon && s_pVx[i] < fX) {
					++i;
				}
				while(i < s_uwRibbon && s_pVx[i] <= MIN(fS1, fRibHi) && s_ubStandPts < RIBBON_MAX) {
					tCamPt sT;
					cameraOffsetZ(&s_pCenter[i], -(s_pHalf[i] + BANK_W), &sT);
					s_pStandX[s_ubStandPts] = s_pVx[i];
					cameraOffsetY(&sT, BANK_H, &s_pStandF[s_ubStandPts++]);
					++i;
				}
				if(fRibHi >= fS1) {
					break;
				}
				fX = MIN(fRibHi + F16(10), fS1);
				continue;
			}
			fix16_t fZ = -((fix16_t)(halfWidthAt(fX) + BANK_W) << CAM_SHIFT);
			s_pStandX[s_ubStandPts] = fX;
			cameraToCam(fX, hillYAt(fX) + fBankH, fZ, &s_pStandF[s_ubStandPts++]);
			fix16_t fNext = fX + F16(10);
			if(fX < fRibLo && fNext > fRibLo && fRibLo <= fS1) {
				fNext = fRibLo; // continue exactly on the ribbon part
			}
			else if(fX < fS1 && fNext > fS1) {
				fNext = fS1;
			}
			else if(fX >= fS1) {
				break;
			}
			fX = fNext;
		}
		for(UBYTE k = 0; k < s_ubStandPts; ++k) {
			cameraOffsetZ(&s_pStandF[k], -STAND_DEPTH, &s_pStandB[k]);
			cameraOffsetY(&s_pStandB[k], STAND_RISE, &s_pStandB[k]);
		}
	}
	if(s_ubStandPts >= 2) {
		UBYTE n = s_ubStandPts;
		for(UBYTE k = 0; k < n; ++k) {
			s_pFace[k] = s_pStandF[k];
			s_pFace[2 * n - 1 - k] = s_pStandB[k];
		}
		structAddM(s_pFace, 2 * n, SM_P2 | SM_P3);
		// the end facing the camera: a solid wedge down to the bank-top
		// level behind (P2, lit like the boxes' end faces)
		fix16_t fEnd0 = fS0, fEnd1 = fS1;
		if(g_sCamera.fX < fEnd0 || g_sCamera.fX > fEnd1) {
			UBYTE ubK = g_sCamera.fX < fEnd0 ? 0 : n - 1;
			tCamPt pE[3];
			pE[0] = s_pStandF[ubK];
			pE[1] = s_pStandB[ubK];
			cameraOffsetY(&pE[1], -STAND_RISE, &pE[2]);
			structAddM(pE, 3, SM_P2);
		}
		s_isStands = 1;
		addStandBoards();
	}
	addGate();
	// start cabin on the inrun top
	fix16_t fC = pI->fTopX - F16(2);
	if(nearWindow(fC, fC + F16(4))) {
		boxAdd(fC, hillYAt(fC), hillYAt(fC + F16(4)), F16(3.2),
			CAM_UNIT * 4, CAM_UNIT * 3, CAM_UNIT * 64 / 10, 1);
	}
}

// Rows of spectators on the stands: dotted red lines (P1 over the slate)
static void camLerp(const tCamPt *pA, const tCamPt *pB, WORD wT, tCamPt *pOut);

static void drawCrowd(tBitMap *pBack) {
	if(!s_isStands) {
		return;
	}
	s_uwLinePattern = 0xB6DB;
	for(UBYTE r = 1; r <= 5; ++r) {
		// row r of 6 across the seating depth, along the stand's segments
		// rows at 0.34 .. 0.94 of the depth: the advert boards take the
		// strip in front (ADV_T0..ADV_T1)
		WORD wT = (WORD)(5571 + (r - 1) * 2458);
		tCamPt sPrev;
		for(UBYTE k = 0; k < s_ubStandPts; ++k) {
			tCamPt sP;
			camLerp(&s_pStandF[k], &s_pStandB[k], wT, &sP);
			if(k) {
				projectLine(pBack, 0x2, &sPrev, &sP);
			}
			sPrev = sP;
		}
	}
	s_uwLinePattern = 0xFFFF;
}

// Inrun deck near side face + pillars down to the ground. Filled into P2
// (with the ribbon - the face shares the deck's near edge, the XOR fill
// merges them) and into P3 (P2+P3 = slate).
#define FACE_MAX (2 * RIBBON_MAX + 4 * PILLAR_FEET_MAX)

// Camera point on the segment A-B at fraction t (Q14)
static void camLerp(const tCamPt *pA, const tCamPt *pB, WORD wT, tCamPt *pOut) {
	pOut->wX = pA->wX + (WORD)(fixMulS16(pB->wX - pA->wX, wT) >> 14);
	pOut->wY = pA->wY + (WORD)(fixMulS16(pB->wY - pA->wY, wT) >> 14);
	pOut->wZ = pA->wZ + (WORD)(fixMulS16(pB->wZ - pA->wZ, wT) >> 14);
}

// Inrun deck near face + its pillars as ONE polygon: the face's bottom edge
// steps down to the ground and back up at every pillar ("teeth"). Separate
// pillar quads overlapped the face (and each other) in the even-odd fill
// and cancelled into holes / odd shapes; the pillars now stand in the
// face's plane, right under the deck edge.
static void buildDeckFace(void) {
	UWORD n = 0, uwStart = 0;
	while(uwStart < s_uwRibbon && isDeckVertex(uwStart) && s_pVx[uwStart] < g_sHillInfo.fTopX) {
		++uwStart;
	}
	for(UWORD i = uwStart; i < s_uwRibbon && isDeckVertex(i); ++i) {
		++n;
	}
	s_ubFeet = 0;
	if(n < 2) {
		return;
	}
	tCamPt *pF = s_pFace;
	// top edge: deck near edge, increasing x (same camera points as the ribbon's)
	for(UWORD i = 0; i < n; ++i) {
		cameraOffsetZ(&s_pCenter[uwStart + i], s_pHalf[uwStart + i], &pF[i]);
	}
	UWORD k = n;
	fix16_t fFaceZ = (fix16_t)HALF_INRUN << CAM_SHIFT;
	fix16_t fPil = -F16(10); // pillars every 18 m from 10 m before the edge
	while(fPil > s_pVx[uwStart + n - 1]) {
		fPil -= PILLAR_STEP;
	}
	// bottom edge back, decreasing x, with the pillar teeth
	for(WORD i = n - 1; i >= 0; --i) {
		tCamPt sB;
		cameraOffsetY(&pF[i], -DECK_FACE, &sB);
		pF[k++] = sB;
		if(i == 0) {
			break;
		}
		fix16_t fXa = s_pVx[uwStart + i - 1], fXb = s_pVx[uwStart + i];
		tCamPt sA;
		cameraOffsetY(&pF[i - 1], -DECK_FACE, &sA);
		while(fPil > fXa) {
			fix16_t fTop = hillYAt(fPil) - F16(1.25);
			fix16_t fBot = groundYAt(fPil);
			if(fPil > g_sHillInfo.fTopX + F16(6) && fTop - fBot > F16(1) &&
				k + 4 <= FACE_MAX - (UWORD)i && fXb > fXa
			) {
				fix16_t fR = fPil + F16(0.6), fL = fPil - F16(0.6);
				if(fR > fXb - F16(0.05)) fR = fXb - F16(0.05);
				if(fL < fXa + F16(0.05)) fL = fXa + F16(0.05);
				if(fR > fL) {
					WORD wTr = (WORD)(fix16_div(fR - fXa, fXb - fXa) >> 2);
					WORD wTl = (WORD)(fix16_div(fL - fXa, fXb - fXa) >> 2);
					camLerp(&sA, &sB, wTr, &pF[k++]);                       // under the deck, right
					cameraToCam(fR, groundYAt(fR), fFaceZ, &pF[k++]);       // ground, right
					cameraToCam(fL, groundYAt(fL), fFaceZ, &pF[k++]);       // ground, left
					camLerp(&sA, &sB, wTl, &pF[k++]);                       // under the deck, left
					if(s_ubFeet < PILLAR_FEET_MAX) {
						s_pFootX[s_ubFeet++] = fPil;
					}
				}
			}
			fPil -= PILLAR_STEP;
		}
	}
	structAddM(pF, k, SM_DECK | SM_P2 | SM_P3);
}

static void buildStructures(void) {
	s_ubBoardText = 0;
	g_sAdSprite.isOn = 0;
	g_sPlank.isOn = 0;
	s_ubStructCount = 0;
	s_uwStructPts = 0;
	s_isStands = 0;
	buildDeckFace();
	buildBanks();
	buildBuildings();
}

// A short soft shadow on the snow at each pillar's foot (the ground itself
// is the copper gradient, without it the pillars float)
static void drawPillarFeet(tBitMap *pBack) {
	for(UBYTE i = 0; i < s_ubFeet; ++i) {
		fix16_t fX = s_pFootX[i];
		fix16_t fY = groundYAt(fX);
		for(UBYTE r = 0; r < 2; ++r) {
			tCamPt sA, sB;
			cameraToCam(fX - F16(2.2) + r * F16(0.4), fY, PILLAR_Z + F16(0.6) - r * F16(0.6), &sA);
			cameraOffsetX(&sA, (WORD)(CAM_UNIT * 44 / 10) - r * (CAM_UNIT * 8 / 10), &sB);
			projectLineEx(pBack, 0x8, 0x2, &sA, &sB);
		}
	}
}

// ubDeck: 0 = all, 1 = all but the inrun ones, 2 = only the inrun ones
static void addStructPolygons(UBYTE ubPlane, UBYTE ubDeck) {
	const tVecPoint *p = s_pStructPts;
	for(UBYTE i = 0; i < s_ubStructCount; ++i) {
		UBYTE isDeck = s_pStructMask[i] & SM_DECK;
		if((s_pStructMask[i] & (1 << ubPlane)) &&
			!(ubDeck == 1 && isDeck) && !(ubDeck == 2 && !isDeck)
		) {
			vecFillPolyAdd(p, s_pStructLen[i]);
		}
		p += s_pStructLen[i];
	}
}

// Trees: placed per hill with a fixed seed (own layout), both sides,
// sparse near the track, denser further out
#define TREES_MAX 240
#define TREE_DRAW_MAX 12
typedef struct tTree {
	fix16_t fX;
	fix16_t fY;   // ground height, fixed at placement
	WORD wZ;      // 1/32 m
	UBYTE ubH;    // metres
} tTree;
static tTree s_pTrees[TREES_MAX];
static UWORD s_uwTrees;
static const tHill *s_pTreeHill;

static ULONG s_ulSeed;
static UWORD treeRand(UWORD uwMax) {
	s_ulSeed = s_ulSeed * 1103515245UL + 12345;
	return (UWORD)((s_ulSeed >> 16) % uwMax);
}

// Far-side trees are drawn UNDER P2 (behind the track, banks and
// buildings), so none may stand between the track and a building: it would
// be cut by the building in front of it. Zones mirror buildBuildings().
static UBYTE treeBlocked(fix16_t fX) {
	const tHillInfo *pI = &g_sHillInfo;
	fix16_t fTx = fix16_mul(pI->fKx, F16(0.6));
	// judges' tower (fTx..+5 m, 13 m tall): none in front of it, and none
	// behind it either (only a sliced top showed over the tower)
	if(fX > fTx - F16(14) && fX < fTx + F16(19)) {
		return 1;
	}
	// stands (HS + 25..75 m): no far tree in front of them, behind them or
	// near their ends at any distance - from the side camera a tree behind
	// a stand showed only its top over the seating (user: "half of tree is
	// cut next to the stands"), and seen obliquely the stand also covers
	// trees up to ~25 m past its ends
	if(fX > pI->fHsX && fX < pI->fHsX + F16(100)) {
		return 1;
	}
	return 0;
}

// Far tree under / behind the inrun deck (x < 4 m): seen from the chase
// camera beside it (CAM_SIDE 9 m out, CAM_UP 2.35 m above the deck) the
// deck covers the screen band tan 0.214 (far top edge, 11 m away) .. 0.507
// (near face bottom, 7 m away, 1.2 m below the deck) below eye level. A
// tree straddling that band was sliced by the deck - only its top above it
// or its lowest tier below it showed (user 2026-12-09). The test does not
// depend on where the camera is along the inrun: a tree ahead / behind is
// lower / higher by the slope, and so is the deck part covering it on
// screen. Returns the lateral offset (1/32 m) that keeps the tree wholly
// below or wholly above the band: the same, or pushed out until it shows
// above the deck (smaller, further away); -1 = drop it.
#define TREE_FAR_MAX (100 * CAM_UNIT)
static WORD treeDeckOffset(fix16_t fX, WORD wOff, UBYTE ubH) {
	if(fX >= F16(4)) {
		return wOff;
	}
	fix16_t fDeck = hillYAt(MIN(fX, 0));
	fix16_t fG = fDeck - groundYAt(fX);  // deck height above the tree's foot
	fix16_t fL = F16(9) + ((fix16_t)wOff << CAM_SHIFT); // camera to tree, across
	fix16_t fBase = fix16_div(F16(2.35) + fG, fL);
	fix16_t fTop = fix16_div(F16(2.35) + fG - fix16_from_int(ubH), fL);
	if(fTop > F16(0.58) || fBase < F16(0.17)) {
		return wOff;
	}
	// wholly above the band: base tan < 0.17 -> across > (2.35 + G) / 0.17
	fix16_t fNeed = fix16_div(F16(2.35) + fG, F16(0.17)) - F16(9) + F16(1);
	if(fNeed > ((fix16_t)TREE_FAR_MAX << CAM_SHIFT)) {
		return -1;
	}
	return (WORD)(fNeed >> CAM_SHIFT);
}

static void placeTrees(void) {
	s_pTreeHill = g_pHill;
	s_ulSeed = 7 + g_ubHill * 101;
	s_uwTrees = 0;
	fix16_t fX = g_sHillInfo.fTerrainX0 + F16(10);
	fix16_t fEnd = g_sHillInfo.fTerrainX0 + fix16_from_int(g_sHillInfo.uwTerrainCount / 2) - F16(10);
	while(fX < fEnd && s_uwTrees < TREES_MAX) {
		fX += fix16_from_int(4 + treeRand(10));
		for(BYTE bSide = -1; bSide <= 1 && s_uwTrees < TREES_MAX; bSide += 2) {
			if(treeRand(100) >= 55) {
				continue;
			}
			// lateral: track half width + 7 m + skewed spread up to 28 m (was
			// 90: the far ones sat on the horizon, scrolled slowly with no
			// ground between them and the hill and looked stuck at the top
			// of the screen while the hill rushed down - user 2026-12-09)
			UWORD uwU = treeRand(100);
			WORD wOff = halfWidthAt(fX) + 7 * CAM_UNIT +
				(WORD)((fixMulU16(uwU, uwU) * (28 * CAM_UNIT / 100)) / 100);
			if(bSide < 0 && treeBlocked(fX)) {
				continue;
			}
			tTree *pT = &s_pTrees[s_uwTrees++];
			pT->fX = fX;
			pT->fY = groundYAt(fX);
			if(bSide < 0 && fX > BANK_X0) {
				// beyond the cut-in bank: on the hillside, BANK_H higher
				fix16_t fUp = (fix16_t)BANK_H << CAM_SHIFT;
				fix16_t fRamp = fX - BANK_X0;
				if(fRamp < F16(BANK_RAMP)) {
					fUp = fix16_mul(fUp, fRamp / BANK_RAMP);
				}
				pT->fY += fUp;
			}
			pT->wZ = bSide * wOff;
			pT->ubH = 9 + treeRand(9);
			if(bSide < 0) {
				// decided after its random draws: the rest keep their places
				WORD wNew = treeDeckOffset(fX, wOff, pT->ubH);
				if(wNew < 0) {
					--s_uwTrees;
				}
				else {
					pT->wZ = -wNew;
				}
			}
		}
	}
}

// One tree plane blit: A = tree plane (shifted), B = P2 (far trees only),
// C/D = destination plane. 3 words wide, last word masked off.
// One tree plane blit: A = tree plane (shifted), B = P2 (far trees only),
// C/D = destination plane. uwWords 3 (last source word masked off) or 2 at
// a screen side (see drawTree); wAMod / ALWM match the source read width.
static void treeBlitPlane(
	const UBYTE *pSrc, UBYTE *pDst, UBYTE *pB, UWORD uwShift, UWORD uwMinterm,
	UWORD uwRows, WORD wMod, UWORD uwWords, UWORD uwAlwm, WORD wAMod
) {
	blitWait();
	g_pCustom->bltcon0 = USEA | USEC | USED | (pB ? USEB : 0) | (uwShift << 12) | uwMinterm;
	g_pCustom->bltcon1 = 0;
	g_pCustom->bltafwm = 0xFFFF;
	g_pCustom->bltalwm = uwAlwm;
	g_pCustom->bltamod = wAMod;
	g_pCustom->bltbmod = wMod;
	g_pCustom->bltcmod = wMod;
	g_pCustom->bltdmod = wMod;
	g_pCustom->bltapt = (APTR)pSrc;
	if(pB) {
		g_pCustom->bltbpt = pB;
	}
	g_pCustom->bltcpt = pDst;
	g_pCustom->bltdpt = pDst;
	g_pCustom->bltsize = (uwRows << HSIZEBITS) | uwWords;
}

#define MT_OR 0xFA        // D = A | C
#define MT_ANDNOT 0x0A    // D = C & ~A
#define MT_OR_UNDER 0xBA  // D = C | (A & ~B): behind the track / deck
#define MT_ANDNOT_UNDER 0x8A // D = C & ~(A & ~B): clear only where not behind it

// Trees are clipped at the screen sides through the bitmap's hidden 16 px
// margins (a tree was dropped whole once its centre left the screen and
// popped away - user 2026-12-09). The frame (2 words) normally goes out
// as 3 shifted words; at a side only 2 are written and the part that is
// cut off always lands in a hidden margin word, never outside the bitmap.
static void drawTree(tBitMap *pBack, UBYTE ubFrame, WORD wSx, WORD wSy, UBYTE isFar) {
	WORD wH = s_pTreeH[ubFrame];
	WORD wY0 = wSy - wH + 1;
	WORD wBx = wSx - TREE_W / 2 + GAME_MARGIN; // bitmap x of the frame
	if(wBx + TREE_W <= GAME_MARGIN || wBx >= GAME_BM_WIDTH - GAME_MARGIN) {
		return; // entirely in a hidden margin / off the screen
	}
	WORD wSrcRow = s_pTreeY[ubFrame];
	if(wY0 < 0) {
		wSrcRow -= wY0;
		wH += wY0;
		wY0 = 0;
	}
	if(wY0 + wH > GAME_HEIGHT) {
		wH = GAME_HEIGHT - wY0;
	}
	if(wH <= 0) {
		return;
	}
	UWORD uwStride = pBack->BytesPerRow;
	WORD wWord0 = wBx >> 4; // -1 .. 20 here
	UWORD uwShift = wBx & 15;
	UWORD uwWords = 3, uwAlwm = 0x0000;
	WORD wAMod = (TREE_W / 8) - 6;
	UWORD uwSrcSkip = 0;
	if(wWord0 < 0) {
		// left side: start at bitmap word 0 with the tree's 2nd source word;
		// word 0 (left margin) misses the 1st word's bits - not shown
		wWord0 = 0;
		uwSrcSkip = 2;
		uwWords = 2;
		wAMod = (TREE_W / 8) - 4;
	}
	else if(wWord0 + 3 > GAME_BM_WIDTH / 16) {
		// right side: 2 words, the lost 3rd would fall in the right margin.
		// The 2nd source word stays MASKED (ALWM 0): unmasked, its shifted-out
		// bits carried into the next row's first word (BLTAOLD) and drew a
		// copy of the tree's right half at screen x 304 - a "half tree" with
		// a straight left edge (user screenshot 2026-12-10). Its own bits
		// would only land in word 21, the hidden right margin.
		uwWords = 2;
		uwAlwm = 0x0000;
		wAMod = (TREE_W / 8) - 4;
	}
	ULONG ulDstOff = fixMulU16(uwStride, (UWORD)wY0) + (wWord0 << 1);
	ULONG ulSrcOff = fixMulU16(TREE_W / 8, (UWORD)wSrcRow) + uwSrcSkip;
	WORD wMod = uwStride - (uwWords << 1);
	const UBYTE *pBody = (const UBYTE*)s_pTreeBm->Planes[0] + ulSrcOff;
	const UBYTE *pSnow = (const UBYTE*)s_pTreeBm->Planes[1] + ulSrcOff;
	UBYTE *pP1 = (UBYTE*)pBack->Planes[1] + ulDstOff;
	UBYTE *pP2 = (UBYTE*)pBack->Planes[2] + ulDstOff;
	UBYTE *pP3 = (UBYTE*)pBack->Planes[3] + ulDstOff;
	// the body clears P1 first (a tree on the P1 hillside would turn snow
	// white), then the snow ORs P1 back
	if(isFar) {
		treeBlitPlane(pBody, pP1, pP2, uwShift, MT_ANDNOT_UNDER, wH, wMod, uwWords, uwAlwm, wAMod);
		treeBlitPlane(pBody, pP3, pP2, uwShift, MT_OR_UNDER, wH, wMod, uwWords, uwAlwm, wAMod);
		treeBlitPlane(pSnow, pP1, pP2, uwShift, MT_OR_UNDER, wH, wMod, uwWords, uwAlwm, wAMod);
	}
	else {
		treeBlitPlane(pBody, pP1, 0, uwShift, MT_ANDNOT, wH, wMod, uwWords, uwAlwm, wAMod);
		treeBlitPlane(pBody, pP3, 0, uwShift, MT_OR, wH, wMod, uwWords, uwAlwm, wAMod);
		treeBlitPlane(pSnow, pP1, 0, uwShift, MT_OR, wH, wMod, uwWords, uwAlwm, wAMod);
		treeBlitPlane(pBody, pP2, 0, uwShift, MT_ANDNOT, wH, wMod, uwWords, uwAlwm, wAMod);
	}
	if(wY0 < s_wTreeTop) s_wTreeTop = wY0;
	if(wY0 + wH > s_wTreeBottom) s_wTreeBottom = wY0 + wH;
}

// Far-side terrain boundary at x: the bank's outer top edge where the
// bank is, else the ground beyond the track's far edge
static void hillsideEdge(fix16_t fX, fix16_t *pY, fix16_t *pZ) {
	WORD wHalf = halfWidthAt(fX);
	fix16_t fY = groundYAt(fX);
	WORD wOut = wHalf;
	if(fX > BANK_X0) {
		WORD wM = fix16_to_int(fX - BANK_X0);
		WORD wW = BANK_W, wH = BANK_H;
		if(wM < BANK_RAMP) {
			wW = fixDivS16(fixMulS16(BANK_W, wM), BANK_RAMP) + 2;
			wH = fixDivS16(fixMulS16(BANK_H, wM), BANK_RAMP);
		}
		wOut += wW;
		fY += (fix16_t)wH << CAM_SHIFT;
	}
	*pY = fY;
	*pZ = -((fix16_t)wOut << CAM_SHIFT);
}

#define HILLSIDE_FAR F16(-800) // far end of the hillside strip (~ the horizon)
#define HILLSIDE_EXT F16(400)  // flat continuation past both ribbon window ends

// The far-side hillside where it rises ABOVE eye level (up the hill behind
// the camera): above the horizon only sky and the panorama are drawn, and
// the trees standing there hung in the sky / were culled and popped
// (user 2026-12-09). P1 above the horizon is the snow colour (copper bands
// 2/3), below it P1 is invisible - so only the part above eye level is
// built: strips from the boundary to HILLSIDE_FAR, cut where the boundary
// crosses the camera height. ORed into P1 where P2 is clear (cover pass).
static void addHillside(void) {
	fix16_t fEye = g_sCamera.fY;
	tCamPt pA[RIBBON_MAX + 2], pB[RIBBON_MAX + 2];
	UWORD n = 0;
	if(s_uwRibbon < 2) {
		return;
	}
	fix16_t fPrevX = 0, fPrevY = 0, fPrevZ = 0;
	// one extra vertex HILLSIDE_EXT beyond each end of the ribbon window,
	// same edge height: towards the horizon the screen spans a far wider x
	// range than the window, and the strip's end edge showed as a slanted
	// wedge across the horizon (outrun, recording 2026-12-09)
	for(WORD i = -1; i <= (WORD)s_uwRibbon; ++i) {
		fix16_t fY, fZ;
		fix16_t fX = s_pVx[i < 0 ? 0 : (i == s_uwRibbon ? s_uwRibbon - 1 : i)];
		hillsideEdge(fX, &fY, &fZ);
		if(i < 0) {
			fX -= HILLSIDE_EXT;
		}
		else if(i == s_uwRibbon) {
			fX += HILLSIDE_EXT;
		}
		UBYTE isUp = fY > fEye;
		if(i > -1 && (isUp != (fPrevY > fEye))) {
			// boundary crosses eye level inside this segment: cut there
			fix16_t fT = fix16_div(fEye - fPrevY, fY - fPrevY);
			fix16_t fXc = fPrevX + fix16_mul(fX - fPrevX, fT);
			fix16_t fZc = fPrevZ + fix16_mul(fZ - fPrevZ, fT);
			if(n == RIBBON_MAX + 2) {
				--n; // full: the cut replaces the last point
			}
			cameraToCam(fXc, fEye, fZc, &pA[n]);
			cameraToCam(fXc, fEye, HILLSIDE_FAR, &pB[n]);
			++n;
			if(!isUp) {
				addStrip(pA, pB, n); // run ends
				n = 0;
			}
		}
		if(isUp && n < RIBBON_MAX + 2) {
			cameraToCam(fX, fY, fZ, &pA[n]);
			cameraToCam(fX, fY, HILLSIDE_FAR, &pB[n]);
			++n;
		}
		fPrevX = fX;
		fPrevY = fY;
		fPrevZ = fZ;
	}
	if(n >= 2) {
		addStrip(pA, pB, n);
	}
}

typedef struct tTreeShow {
	WORD wZ, wSx, wSy;
	UBYTE ubFrame, isFar;
	const tTree *pTree;
} tTreeShow;

// Contact shadow at a tree's foot: two short dark strokes along the slope
// (P3 = pine, the darkest snow-side colour). Beyond the bank there is no
// drawn ground, only the copper's horizontal bands, and the trunks ended
// in mid-band - the trees looked like floating (user 2026-12-09).
// P2 (track, deck, banks, buildings) at screen x/y: ground hidden there
static UBYTE isP2At(const tBitMap *pBack, const tCamPt *pC) {
	WORD wSx = -1, wSy = -1;
	cameraProject(pC, &wSx, &wSy);
	if(wSx < 0 || wSx >= GAME_WIDTH || wSy < 0 || wSy >= GAME_HEIGHT) {
		return 0;
	}
	UWORD uwX = wSx + GAME_MARGIN;
	const UBYTE *pB = (const UBYTE*)pBack->Planes[2] +
		fixMulU16(pBack->BytesPerRow, (UWORD)wSy) + (uwX >> 3);
	return (*pB >> (7 - (uwX & 7))) & 1;
}

static void drawTreeFoot(tBitMap *pBack, const tTree *pT) {
	// three strokes across the foot, the shadow stretched downhill (+x)
	fix16_t fR = (fix16_t)pT->ubH * F16(0.28); // ~ canopy radius at the base
	fix16_t fZ = (fix16_t)pT->wZ << CAM_SHIFT;
	static const fix16_t pZ[3] = {0, F16(-0.45), F16(0.45)};
	static const fix16_t pK[3] = {F16(1.0), F16(0.7), F16(0.6)};
	if(pT->wZ < 0) {
		// a far tree's foot behind the track / inrun deck: the strokes are
		// lines, not masked by P2 like the tree body - they lay across the
		// deck (recording 2026-12-09). Foot and the longest stroke's ends.
		tCamPt sP;
		cameraToCam(pT->fX, pT->fY, fZ, &sP);
		if(isP2At(pBack, &sP)) return;
		cameraToCam(pT->fX - (fR >> 2), pT->fY, fZ, &sP);
		if(isP2At(pBack, &sP)) return;
		cameraToCam(pT->fX + fR, pT->fY, fZ, &sP);
		if(isP2At(pBack, &sP)) return;
	}
	for(UBYTE r = 0; r < 3; ++r) {
		fix16_t fL = fix16_mul(fR, pK[r]);
		tCamPt sA, sB;
		cameraToCam(pT->fX - (fL >> 2), pT->fY, fZ + pZ[r], &sA);
		cameraToCam(pT->fX + fL, pT->fY, fZ + pZ[r], &sB);
		projectLineEx(pBack, 0x8, 0x2, &sA, &sB); // P1 off: stays dark on the hillside
	}
}

static void drawTrees(tBitMap *pBack) {
	if(s_pTreeHill != g_pHill) {
		placeTrees();
	}
	static tTreeShow pShow[TREE_DRAW_MAX];
	UBYTE ubShow = 0;
	// around the camera, not the ribbon window: the far side shows a wider
	// x range than the track, trees popped when the window jumped
	fix16_t fLo = g_sCamera.fX - F16(130), fHi = g_sCamera.fX + F16(130);
	// first tree in range (sorted by x)
	UWORD uwLo = 0, uwHi = s_uwTrees;
	while(uwLo < uwHi) {
		UWORD uwM = (uwLo + uwHi) >> 1;
		if(s_pTrees[uwM].fX < fLo) uwLo = uwM + 1; else uwHi = uwM;
	}
	for(UWORD i = uwLo; i < s_uwTrees && s_pTrees[i].fX <= fHi; ++i) {
		const tTree *pT = &s_pTrees[i];
		tCamPt sC;
		cameraToCam(pT->fX, pT->fY, (fix16_t)pT->wZ << CAM_SHIFT, &sC);
		if(sC.wZ < 4 * CAM_UNIT || sC.wZ > 120 * CAM_UNIT) {
			continue;
		}
		WORD wHpx = fixDivS16(fixMulS16(pT->ubH * CAM_UNIT, CAM_FOCAL), sC.wZ);
		if(wHpx < 6) {
			continue;
		}
		WORD wSx, wSy;
		cameraProject(&sC, &wSx, &wSy);
		if(wSx < -TREE_W / 2 || wSx > GAME_WIDTH + TREE_W / 2 || wSy < 0 || wSy - wHpx >= GAME_HEIGHT) {
			continue;
		}
		UBYTE ubFrame = 0;
		while(ubFrame + 1 < TREE_FRAMES && s_pTreeH[ubFrame + 1] <= wHpx + (wHpx >> 3)) {
			++ubFrame;
		}
		// keep the nearest TREE_DRAW_MAX
		UBYTE ubAt = ubShow;
		if(ubShow == TREE_DRAW_MAX) {
			UBYTE ubFar = 0;
			for(UBYTE k = 1; k < ubShow; ++k) {
				if(pShow[k].wZ > pShow[ubFar].wZ) ubFar = k;
			}
			if(pShow[ubFar].wZ <= sC.wZ) {
				continue;
			}
			ubAt = ubFar;
		}
		else {
			++ubShow;
		}
		pShow[ubAt] = (tTreeShow){sC.wZ, wSx, wSy, ubFrame, pT->wZ < 0, pT};
	}
	// far to near (insertion sort, a dozen items)
	for(UBYTE i = 1; i < ubShow; ++i) {
		tTreeShow t = pShow[i];
		BYTE j = i - 1;
		while(j >= 0 && pShow[j].wZ < t.wZ) {
			pShow[j + 1] = pShow[j];
			--j;
		}
		pShow[j + 1] = t;
	}
	for(UBYTE i = 0; i < ubShow; ++i) {
		drawTreeFoot(pBack, pShow[i].pTree);
		drawTree(pBack, pShow[i].ubFrame, pShow[i].wSx, pShow[i].wSy, pShow[i].isFar);
	}
}

//----------------------------------------------------------------------- frame

static ULONG s_uwFrameStart;
UBYTE g_ubRenderBare;

void renderFrameBegin(void) {
	s_uwFrameStart = beamNow();
	tBitMap *pBack = s_pPages[s_ubRenderPage];
	UBYTE ubPage = pageIndex(pBack);
	s_wFrameHorizon = g_sCamera.wHorizon;

	// Blitter priority over the CPU while it only feeds and waits on blits
	g_pCustom->dmacon = DMAF_SETCLR | DMAF_BLITHOG;
	ULONG uwLs = beamNow();
	if(g_ubRenderBare < 2) {
		landscapeDraw(pBack, ubPage);
	}
	g_pCustom->dmacon = DMAF_BLITHOG;
	g_sRenderStats.uwLandLines = beamSince(uwLs);

	ULONG uwPr = beamNow();
	buildRibbon();
	g_pRenderProf[0] = beamSince(uwPr);
	ULONG ulP = beamNow();
	vecFillPolyBegin();
	findSplit();
	if(s_uwSplit) {
		addRibbonPolygon(s_uwSplit + 1, s_uwRibbon - 1); // landing hill only
	}
	else {
		addRibbonPolygon(0, s_uwRibbon - 1);
	}
	if(g_ubRenderBare) {
		// experiment: track ribbon only (no deck face, pillars, banks, buildings)
		s_ubStructCount = 0;
		s_uwStructPts = 0;
		s_ubFeet = 0;
		s_isStands = 0;
		s_ubBoardText = 0;
		s_isGate = 0;
		g_sAdSprite.isOn = 0;
		g_sPlank.isOn = 0;
	}
	else {
		buildStructures();
	}
	addStructPolygons(2, s_uwSplit ? 1 : 0);
	g_pRenderProf[1] = beamSince(ulP);
	g_sRenderStats.uwProjLines = beamSince(uwPr);
	g_sRenderStats.uwRibbonVerts = s_uwRibbon;
	g_pCustom->dmacon = DMAF_SETCLR | DMAF_BLITHOG;
	g_uwVecFillDropped = 0;
	vecFillPolyRun(pBack, 2, &s_pBand2[ubPage]);
	g_pRenderProf[7] = g_uwVecFillLines; // P2 edges this frame
	// the fill runs on: give the CPU the bus back for the caller's work
	g_pCustom->dmacon = DMAF_BLITHOG;
	g_sRenderStats.uwFillRows = g_uwVecFillRows;
}

void renderFrameEnd(void) {
	tBitMap *pBack = s_pPages[s_ubRenderPage];
	UBYTE ubPage = pageIndex(pBack);
	vecFillFinish();
	ULONG uwOb = beamNow();
	ULONG ulP = beamNow();
	// P3: structure faces filled over union(last frame's P3 rows, structure
	// rows) - this also clears the objects this page showed last time
	vecFillPolyBegin();
	addStructPolygons(3, 0);
	vecFillPolyRun(pBack, 3, &s_pBand3[ubPage]);
	vecFillFinish();
	// P1: banks filled the same way (also clears last frame's tree snow and
	// red lines on this page)
	vecFillPolyBegin();
	addStructPolygons(1, 0);
	vecFillPolyRun(pBack, 1, &s_pBand1[ubPage]);
	vecFillFinish();
	if(s_uwSplit) {
		// inrun deck + face + pillars in front of the knoll and the bank:
		// ORed over P2, P1 (bank) cleared under them
		vecFillPolyBegin();
		addRibbonPolygon(0, s_uwSplit);
		addStructPolygons(2, 2);
		vecFillPolyCover(pBack, 2, &s_pBand2[ubPage], 1, 0xFF);
	}
	// uphill hillside above the horizon: P1 where P2 is clear
	vecFillPolyBegin();
	addHillside();
	vecFillPolyCover(pBack, 1, &s_pBand1[ubPage], 0xFF, 2);
	s_wLineTop = GAME_HEIGHT;
	s_wLineBottom = 0;
	s_wP1Top = GAME_HEIGHT;
	s_wP1Bottom = 0;
	s_wTreeTop = GAME_HEIGHT;
	s_wTreeBottom = 0;
	drawPillarFeet(pBack);
	blitWait();
	g_pRenderProf[3] = beamSince(ulP);
	ulP = beamNow();
	if(!g_ubRenderBare) {
		drawTrees(pBack);
	}
	blitWait();
	g_pRenderProf[2] = beamSince(ulP);
	ulP = beamNow();
	if(!g_ubRenderBare) {
		drawFences(pBack);
	}
	blitWait();
	g_pRenderProf[4] = beamSince(ulP);
	ulP = beamNow();
	if(!g_ubRenderBare) {
		drawMarks(pBack);
	}
	blitWait();
	g_pRenderProf[5] = beamSince(ulP);
	ulP = beamNow();
	if(!g_ubRenderBare) {
		drawCrowd(pBack);
		drawGate(pBack);
		drawBoardTexts(pBack);
	}
	drawShadow(pBack, ubPage);
	blitWait();
	g_pRenderProf[6] = beamSince(ulP);
	// everything drawn into P3 this frame: the next P3 fill on this page
	// must cover it (it clears by filling)
	WORD wTop = MIN(s_wLineTop, s_wTreeTop), wBottom = MAX(s_wLineBottom, s_wTreeBottom);
	if(wBottom > wTop) {
		tVecFillBand *pB = &s_pBand3[ubPage];
		if(pB->uwBottom <= pB->uwTop) {
			pB->uwTop = wTop;
			pB->uwBottom = wBottom;
		}
		else {
			pB->uwTop = MIN(pB->uwTop, (UWORD)wTop);
			pB->uwBottom = MAX(pB->uwBottom, (UWORD)wBottom);
		}
	}
	// P1 got tree snow, red lines, banners and crowd: tree rows and the rows
	// of lines that set P1 (not the P3-only lines)
	wTop = MIN(s_wP1Top, s_wTreeTop);
	wBottom = MAX(s_wP1Bottom, s_wTreeBottom);
	if(wBottom > wTop) {
		tVecFillBand *pB = &s_pBand1[ubPage];
		if(pB->uwBottom <= pB->uwTop) {
			pB->uwTop = wTop;
			pB->uwBottom = wBottom;
		}
		else {
			pB->uwTop = MIN(pB->uwTop, (UWORD)wTop);
			pB->uwBottom = MAX(pB->uwBottom, (UWORD)wBottom);
		}
	}
	g_sRenderStats.uwObjLines = beamSince(uwOb);
	g_sRenderStats.uwLinesTotal = beamSince(s_uwFrameStart);
}
