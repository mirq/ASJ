/* ASJ - vector ski jumping for the Amiga 500, built with ACE */
#ifndef _ASJ_GAME_H_
#define _ASJ_GAME_H_

#include <ace/managers/state.h>
#include <ace/utils/extview.h>
#include <ace/utils/font.h>

//---------------------------------------------------------------------- DEFINES

// Game viewport (top): lores 4bpp, double buffered, re-rendered every frame
#define GAME_BPP 4
#define GAME_WIDTH 320
#define GAME_HEIGHT 224
// The game bitmap has a hidden 16 px margin on both sides (the viewport
// shows bitmap x 16..335): it absorbs shifted-blit spill and sub-word
// clipping of objects at the screen edges. Screen x 0 = bitmap x 16.
#define GAME_MARGIN 16
#define GAME_BM_WIDTH (GAME_WIDTH + 2 * GAME_MARGIN)

// Fake-3D chase view (camera.h): the track ribbon, structures and objects
// are projected per frame; below the horizon row the copper turns the
// background colours into the snow gradient (render.c).
#define GAME_BM_HEIGHT GAME_HEIGHT

// HUD viewport (bottom). The view uses ACE's default GLOBAL palette (the
// first viewport's), so no gap lines between viewports: 224 + 32 = 256.
// HUD colours 0..3 are switched by a copper block at the HUD's first line
// (render.c) and restored at the top of the game viewport.
#define HUD_BPP 4 // same depth as the game vport: the view runs one global BPLCON0
#define HUD_HEIGHT 32

// Raw copper list layout (ACE block mode re-merged the WHOLE list every
// frame: 52 beam lines). Static parts are written once into both buffers.
#define SKY_BAND_H 8
#define SKY_BANDS (GAME_HEIGHT / SKY_BAND_H)
#define COP_SPRITES 0                      // 16 sprite pointer MOVEs
#define COP_BAND0 16                       // band 0's colour 1..3 MOVEs, in the vertical blank:
                                           // on row 0 they pushed the left-edge colour 0 switch
                                           // 16 px into the picture (ACE's block ends late there)
#define COP_GAME_SB (COP_BAND0 + COP_BAND_MOVES) // game simplebuffer (14 cmds)
// Per game line: WAIT + 2 free MOVE slots (colours 0/1 -> snow on the
// horizon row, no-ops elsewhere); every 8th line also the band colours 0..3
// (sky, mountains, hillside / snow below the horizon - rewritten per frame;
// line 0 also brings colours 2/3 back from the HUD); one line-255 wrap WAIT
// Then per line: WAIT at the display window's left edge + MOVE colour 0 =
// that row's sky / snow colour, WAIT at its right edge + MOVE colour 0 =
// border colour: OCS shows colour 0 in the border, and the per-band sky
// gradient drew bars down both sides of the picture (user 2026-12-09).
#define COP_LINES (COP_GAME_SB + 14)
// colours 1..3 only: colour 0 is already the border colour there (the
// previous line's right-edge MOVE / the HUD palette), and on row 0 the
// extra MOVE pushed the left-edge switch ~16-40 px into the picture
#define COP_BAND_MOVES 3
#define COP_LINE_CMDS 7                    // WAIT, 2 slots, WAIT+MOVE, WAIT+MOVE
#define COP_EDGE_L 0x40                    // colour clocks, measured: colour 0 starts 3 px inside the picture (0x3C: 1 px into the border)
#define COP_EDGE_R 0xDC                    // measured: colour 0 ends 3 px inside the picture (0xDE: 1 px into the border); copper steps are 4 px
#define DIW_TRIM_L 3                       // display window starts where colour 0 turns sky (jump.c)
#define DIW_TRIM_R 5                       // ... and ends where it turns border again
#define COP_LINES_COUNT (GAME_HEIGHT * COP_LINE_CMDS + (SKY_BANDS - 1) * COP_BAND_MOVES + 1)
#define COP_HUD_SB (COP_LINES + COP_LINES_COUNT) // HUD simplebuffer (14 cmds)
#define COP_HUD_PAL (COP_HUD_SB + 14)      // WAIT + 4 colour MOVEs
#define COP_COUNT (COP_HUD_PAL + 5)

// Game palette contract (see ai-agent-instructions.md "Plane contract"):
// P0 = mountains panorama, P1 = hillside above the horizon, P2 = track
// ribbon + structures, P3 = objects. 0..3 copper bands (sky / mountains /
// hillside, all snow below the horizon), 4..7 track, 8..11 P3 alone
// (trees), 12..15 P2+P3 (structures, fences, marks, shadow).
#define COL_SKY 0
#define COL_LAND 1
#define COL_SNOW 2
#define COL_SNOW_DUP 3
#define COL_OBJ_FIRST 4

// HUD palette (indices 0..3, loaded by copper at the HUD start)
#define HCOL_BG 0
#define HCOL_TEXT 1
#define HCOL_ACCENT 2
#define HCOL_DIM 3

typedef enum tGameState {
	STATE_MENU,
	STATE_JUMP,
	STATE_COUNT
} tGameState;

//---------------------------------------------------------------------- GLOBALS

extern tStateManager *g_pGameStateManager;
extern tState g_pGameStates[STATE_COUNT];
extern tFont *g_pFont;     // small (9 rows)
extern tFont *g_pFontBig;  // titles (18 rows)
// No (or little) fast RAM: code, data and graphics all share the 1 MB of
// chip RAM. Smaller jumper cache, no jingles (set once at boot).
extern UBYTE g_isLowMem;

//-------------------------------------------------------------------- FUNCTIONS

// Beam-line timestamp that does not wrap at a frame: vblank count * 313 +
// beam row. Section costs measured with it stay right when a section runs
// longer than one frame (the old beam-row deltas wrapped at 313).
#include <ace/managers/timer.h>
#include <ace/utils/custom.h>
static inline ULONG beamNow(void) {
	return timerGet() * 313 + getRayPos().bfPosY;
}
static inline UWORD beamSince(ULONG ulStart) {
	ULONG ulD = beamNow() - ulStart;
	return ulD > 65535 ? 65535 : (UWORD)ulD;
}


void genericCreate(void);
void genericProcess(void);
void genericDestroy(void);

#endif // _ASJ_GAME_H_
