/* ASJ - game viewport renderer (fake-3D chase view): copper sky / snow
 * bands from the horizon, mountains panorama, projected track ribbon,
 * fences, marks, shadow. */
#ifndef _ASJ_RENDER_H_
#define _ASJ_RENDER_H_

#include <ace/utils/extview.h>
#include <ace/managers/viewport/simplebuffer.h>
#include "fastfix.h"

typedef struct tRenderStats {
	UWORD uwLinesTotal;   // beam lines spent in renderFrameBegin + End
	UWORD uwProjLines;    // ribbon projection + polygon build
	UWORD uwRibbonVerts;  // ribbon vertices kept after LOD
	UWORD uwFillRows;     // rows covered by the ribbon fill blit
	UWORD uwLandLines;    // panorama + copper bands
	UWORD uwObjLines;     // ground, P3 clear, fences, marks, shadow
} tRenderStats;

// Creates the game viewport + double buffer + copper bands on given view.
// Must be called before the HUD viewport is created (top viewport).
void renderCreate(tView *pView);
void renderDestroy(void);

// Clears both pages and forces every layer to redraw fully (new jump,
// after the results panel overwrote the view)
void renderReset(void);

tVPort *renderGetVPort(void);
tSimpleBufferManager *renderGetBuffer(void);

// Renders one frame on the back buffer in two halves: Begin projects the
// hill and starts the ribbon fill blit (run CPU work - physics - meanwhile),
// End finishes it and draws the rest. Uses g_sCamera as set before Begin.
void renderFrameBegin(void);
void renderFrameEnd(void);

// Jumper's shadow (drawn by renderFrameEnd): binding at world (fX, fY),
// skis at world angle wSki. Airborne: on the terrain below; else along
// the skis. isSpread: V-style flight outline, else parallel skis.
void renderSetShadow(UBYTE isOn, fix16_t fX, fix16_t fY, WORD wSki, UBYTE isAirborne, UBYTE isSpread);

// Call right after viewProcessManagers(): writes this frame's sky / snow
// band colours and the horizon switch into the back copper list
void renderCopperUpdate(void);

// Triple buffering: the 3 game pages (results panel draws into all), and
// renderPresent() = the page just rendered into the back copper list, the
// next frame goes to the third page. Call it only when a vblank passed
// since the last copProcessBlocks (the back list is then off screen), before
// renderCopperUpdate() / copProcessBlocks().
#define RENDER_PAGE_COUNT 3

// Pink sponsor panel (no pink in the playfield palette): a 32 px wide sprite
// pair over its white board, placed by renderFrameEnd, shown by jumper_gfx
typedef struct tAdSprite {
	UBYTE isOn, ubWord;  // word: adverts_data.h index
	WORD wX, wY, wH;     // game screen px, CENTRE of the panel; 7..16 rows
	WORD wSlope;         // the board's screen slope, Q8 (dy per dx * 256)
} tAdSprite;
extern tAdSprite g_sAdSprite;

// Start bench plank at the gate (brown: no brown in the playfield palette,
// so it is drawn with the same sprite pair, colour 31): screen points of
// its top surface (quad 0..3: far uphill, far downhill, near downhill, near
// uphill), then its two legs' feet on the deck (4 far, 5 near)
#define PLANK_PTS 6
typedef struct tPlankSprite {
	UBYTE isOn;
	WORD pX[PLANK_PTS], pY[PLANK_PTS];
} tPlankSprite;
extern tPlankSprite g_sPlank;
tBitMap *renderGetPage(UBYTE ubPage);
void renderPresent(void);

extern tRenderStats g_sRenderStats;
// Debug F4 (experiment): 0 full scene, 1 track ribbon + jumper + panorama,
// 2 track ribbon + jumper only (panorama frozen)
extern UBYTE g_ubRenderBare;
// debug profile (F1 line): 0 ribbon verts, 1 polygon, 2 hillside, 3 P3 clear,
// 4 fences, 5 marks, 6 shadow + crowd, 7 P2 polygon edges
extern UWORD g_pRenderProf[8];
extern const UWORD g_pHudPalette[4];

#endif // _ASJ_RENDER_H_
