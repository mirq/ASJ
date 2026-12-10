/* ASJ - the jumper: vector stick figure (skis, legs, torso, arms, head)
 * re-posed and rotated every frame, drawn with blitter lines into a
 * 64x64x2 work bitmap and shown on hardware sprites 0..3 (4 x 16 px). */
#ifndef _ASJ_JUMPER_GFX_H_
#define _ASJ_JUMPER_GFX_H_

#include <ace/utils/extview.h>
#include "fastfix.h"
#include "jumper_pose.h"

// Joint angles relative to the ski direction (turn units, trig.h), 0 = along
// the skis forward, ANGLE_QUARTER = straight up from the skis
typedef struct tJumperPose {
	WORD wShank;     // ankle -> knee (lead leg; both legs unless split)
	WORD wThigh;     // knee -> hip
	WORD wTorso;     // hip -> shoulder
	WORD wArm;       // shoulder -> hand, in the side plane
	WORD wSpread;    // V-style: each ski yawed outwards by this
	WORD wArmOut;    // arms raised sideways from the body
	WORD wRearShank; // telemark split: the rear leg
	WORD wRearThigh;
} tJumperPose;


extern const tJumperPose g_pJumperPoses[POSE_COUNT];

// Blends two poses, ubT = 0..16 (0 = A, 16 = B)
void jumperPoseBlend(const tJumperPose *pA, const tJumperPose *pB, UBYTE ubT, tJumperPose *pOut);

void jumperGfxCreate(tView *pView, UWORD *pPalette);
void jumperGfxDestroy(void);

// Jumper kit: sprite colours 17..19 / 21..23 = gear (skis, arms, gloves),
// torso, legs + head (default: g_pJumperKitDefault, jump_setup.h).
// Writes the palette and the colour registers.
void jumperGfxSetKit(const UWORD *pCols);

// Renders the settled poses at the angles they take into the figure cache
// (~1 s at start-up instead of dropped frames during the jump)
void jumperGfxPrewarm(void);

// Draws the jumper: binding point at screen (wScreenX, wScreenY), skis
// pointing at world angle wSkiAngle (turn units, y up), with given pose.
// ubSplit: 0 = feet together, JGFX_SPLIT_RIGHT / _LEFT = telemark with that
// leg in front (the jumper's right side faces the chase camera). isVisible 0 hides the sprites.
// ubPoseKey: the settled pose id (figure comes from the render cache) or
// JGFX_NO_CACHE while blending between poses (drawn live).
#define JGFX_NO_CACHE 0xFF
#define JGFX_SPLIT_RIGHT 1
#define JGFX_SPLIT_LEFT 2
// bLean -LEAN_LEVELS..LEAN_LEVELS: body rotated over the skis by
// bLean * LEAN_STEP (flight; 3 deg steps since 2026-12-09, 6 looked jerky)
// balance shown as the jumper moving up/down, the skis stay steady)
#define LEAN_STEP ANGLE_DEG(3)
#define LEAN_LEVELS 6
void jumperGfxDraw(
	WORD wScreenX, WORD wScreenY, WORD wSkiAngle, const tJumperPose *pPose,
	UBYTE ubPoseKey, UBYTE ubSplit, BYTE bLean, UBYTE isVisible
);

// Fall ("ragdoll", tools/make_falls.py): binding/ground point at screen
// (wScreenX, wScreenY), slope at wScreenSlope (screen angle, y up), frame
// of the precomputed variant (25 frames per second)
void jumperGfxDrawFall(
	WORD wScreenX, WORD wScreenY, WORD wScreenSlope, UBYTE ubVariant, UWORD uwFrame,
	UBYTE isVisible
);

// Sprites are always in front of the playfield: while the results panel
// shows, the jumper's rows above wBottom are blanked if he overlaps
// x wLeft..wRight, so he stands BEHIND the panel. wBottom < 0 = off.
void jumperGfxSetPanelClip(WORD wLeft, WORD wRight, WORD wBottom);

// Balance gauge (hardware sprite 4, right screen edge): needle wNeedle px
// from the middle, + = down. Call every loop (the sprite pointers live in
// the double-buffered copper list).
void jumperGfxSetGauge(UBYTE isOn, WORD wNeedle);

// Snowfall on sprite 5: flakes drift by wFlowX16 (1/16 px per loop, scaled
// by each flake's depth); none at or above wPanelBottom (results panel)
void jumperGfxSetSnow(UBYTE isOn, WORD wFlowX16, WORD wPanelBottom);

// Pink sponsor panel (sprites 6 + 7, 32 px wide, white word ubWord from
// adverts_data.h on Manner pink): centre wCx, wCy (game px), wH rows,
// sheared along the board's screen slope wSlope (Q8). Call every loop.
void jumperGfxSetAdBoard(UBYTE isOn, UBYTE ubWord, WORD wCx, WORD wCy, WORD wH, WORD wSlope);

// Start bench plank (brown, same sprite pair - used when the pink panel is
// off): screen points far top, near top, far foot, near foot. Call before
// jumperGfxSetAdBoard, every loop.
void jumperGfxSetPlank(UBYTE isOn, const WORD *pX, const WORD *pY);

#endif // _ASJ_JUMPER_GFX_H_
