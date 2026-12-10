/* ASJ - vector jumper on hardware sprites */
#include "jumper_gfx.h"
#include <ace/managers/blit.h>
#include <ace/macros.h>
#include <ace/managers/sprite.h>
#include <ace/managers/system.h>
#include <ace/utils/custom.h>
#include "jump_setup.h"
#include "game.h"
#include "trig.h"
#include "camera.h"
#include "falls_data.h"
#include "adverts_data.h"

#define JGFX_SIZE 64
#define JGFX_CHANNELS (JGFX_SIZE / 16)
// Binding point inside the work bitmap: lower than the middle, an upright
// figure (stand, telemark) reaches ~35 px above the binding at JGFX_SCALE;
// left of the middle, the flat flight body reaches ~34 px ahead of it and
// the ski tails only ~14 px behind
#define JGFX_CX 26
#define JGFX_CY 38
// Figure scale: the lengths below are 16 px/m, matched to the old 11.5 m
// camera (true scale there 18.0 px/m at the jumper's depth). The camera
// now sees him at 21.8 px/m (9 m, 80 deg) -> 16 * 1.215 / 21.8 = same ratio
#define JGFX_SCALE F16(1.215)

// Body segment lengths in pixels at 16 px/m (fix16). Mirrors
// tools/proto_jumper.py - tune poses there first (python preview).
#define LEN_SHANK F16(8.0)
#define LEN_THIGH F16(7.4)
// 2026-12-09: proportions from the user's layered sketch (Untitled.xcf):
// skis bound at 1/3 (front 2x back), longer torso and arms, bigger head
#define LEN_TORSO F16(9.9)
#define LEN_ARM F16(8.6)
#define LEN_NECK F16(1.0)
#define LEN_HEAD F16(4.0)
#define HEAD_TILT ANGLE_DEG(-10)   // head tipped forward from the torso line
#define SKI_FRONT F16(22.5)
#define SKI_BACK F16(11.5)
#define FOOT_Z F16(2.0)
#define HIP_Z F16(1.8)
#define SHOULDER_Z F16(2.8)
#define SPLIT_BACK F16(9.0)

// Sprite colours (plane 0 + plane 1): every limb OVERWRITES what is under it
// (one OR or ERASE line per plane), drawn far side first
// Only 3 sprite colours: one per body part group, so the pose reads at a
// glance (user 2026-12-09) - arms vs torso vs legs
// 2026-12-10 (user): lime skis and arms, blue torso, red legs and head
#define JCOL_GEAR 0x1   // skis, arms, gloves: lime
#define JCOL_TORSO 0x2  // torso: blue
#define JCOL_LEGS 0x3   // both legs and the head: red

// Rendered-figure cache: a jumper in a settled pose at a ~2.8 deg angle
// step is drawn once and then only copied into the sprites
#define CACHE_SLOTS 160          // array size; s_ubCacheSlots is the used count
#define CACHE_SLOTS_LOWMEM 32
#define CACHE_EMPTY 0xFFFF
#define ANGLE_BUCKET_SHIFT 5   // 4096 / 32 = 128 angle steps per turn

// The figure is a 3D skeleton seen from a fixed side camera: yaw 80 deg off
// the travel direction, pitch -14.4 deg - the chase camera's view of the
// jumper (camera.c: atan2(SIDE, LEAD + BACK), atan(UP / horizontal)).
// sin/cos as fix16. Mirrors tools/proto_jumper.py YAW / PITCH.
#define VIEW_SY F16(0.9846)
#define VIEW_CY F16(0.1750)
#define VIEW_SP F16(-0.2488)
#define VIEW_CP F16(0.9685)

#define D ANGLE_DEG
const tJumperPose g_pJumperPoses[POSE_COUNT] = {
	//               shank   thigh    torso   arm      spread armout rshank rthigh
	[POSE_STAND]    = {D(80), D(97),  D(86),  D(262),  0,     D(8),  0,     0},
	[POSE_CROUCH]   = {D(55), D(168), D(12),  D(196),  0,     D(4),  0,     0},
	[POSE_TAKEOFF]  = {D(42), D(52),  D(22),  D(200),  0,     D(4),  0,     0}, // forward-low extension (2026-12-09: the upright one stood up in the air)
	[POSE_FLIGHT]   = {D(10), D(10),  D(-5),  D(180),  D(17), D(7),  0,     0},
	[POSE_TELEMARK] = {D(95), D(160), D(95),  D(-5),   0,     D(72), D(50), D(120)}, // 2026-12-10: rear shin rises forward, knee low but off the ski (was flat on it: "doesn't look like a telemark")
	[POSE_TWO_FOOT] = {D(64), D(128), D(62),  D(-8),   0,     D(42), 0,     0},
	[POSE_FALL]     = {D(150),D(175), D(185), D(120),  D(25), D(50), 0,     0},
	[POSE_ABSORB]   = {D(85), D(175), D(75),  D(-12),  0,     D(66), D(40), D(125)}, // deeper telemark at touchdown, same leg shape
	[POSE_SIT]      = {D(105),D(200), D(105), D(300),  0,     D(25), 0,     0}, // start bench: thighs back onto the plank, hands down on it // deep telemark absorb (rear leg kneels; was 0/0 = folded flat)
};
#undef D

static tBitMap *s_pWork;
static tBitMap *s_pChannelBm[2][JGFX_CHANNELS];
static tSprite *s_pSprites[JGFX_CHANNELS];

// Balance gauge: hardware sprite 4 (colours 25..27), a vertical bar at the
// right screen edge - the player steers up / down, so the needle moves up /
// down with the hand (mouse forward = lean forward = needle up)
#define GAUGE_CHANNEL 4
// Snowfall: sprite 5 (colours 25..27, shared with the gauge), ONE channel
// reused down the screen - every flake is its own sprite in the DMA chain
// (control words, 2 data rows), sorted by y in fixed row slots
#define SNOW_CHANNEL 5
#define SNOW_FLAKES 24
#define SNOW_SLOT 9                   // rows per flake slot (24 x 9 = 216)
#define SNOW_ROWS (SNOW_FLAKES * 3 + 1)
static tBitMap *s_pSnowBm;
static tSprite *s_pSnow;
static const tView *s_pSnowView;
static UBYTE s_isSnowShown;
static WORD s_pFlakeX[SNOW_FLAKES];   // 1/16 px
static UBYTE s_pFlakeY[SNOW_FLAKES];  // 1/16 row inside the slot
static UBYTE s_pFlakeDepth[SNOW_FLAKES]; // 1 (far) .. 4 (near)
static UWORD s_uwSnowRand = 4711;
// Pink sponsor panel: sprites 6 + 7 side by side (colours 29..31), 32 px
// wide, AD_ROWS tall, double-buffered like the jumper
#define AD_CHANNEL 6
#define AD_ROWS 40   // canvas rows: the slanted panel / the plank seen end-on
static tBitMap *s_pAdBm[2][2];   // [set][left / right]
static tSprite *s_pAdSpr[2];
static UBYTE s_ubAdSet;
// start bench plank (same sprite pair, colour 3 = 31) - pending points
#define PLANK_N 6
static UBYTE s_isPlank;
static WORD s_pPlankX[PLANK_N], s_pPlankY[PLANK_N];

void jumperGfxSetPlank(UBYTE isOn, const WORD *pX, const WORD *pY) {
	s_isPlank = isOn;
	if(isOn) {
		for(UBYTE i = 0; i < PLANK_N; ++i) {
			s_pPlankX[i] = pX[i];
			s_pPlankY[i] = pY[i];
		}
	}
}

// One line of colour 3 into a 32 x AD_ROWS canvas (bit 31 = left column)
static void plankLine(ULONG *pRows, WORD wX0, WORD wY0, WORD wX1, WORD wY1) {
	WORD wDx = wX1 > wX0 ? wX1 - wX0 : wX0 - wX1;
	WORD wDy = wY1 > wY0 ? wY0 - wY1 : wY1 - wY0; // -|dy|
	WORD wSx = wX0 < wX1 ? 1 : -1, wSy = wY0 < wY1 ? 1 : -1;
	WORD wErr = wDx + wDy;
	for(UBYTE n = 0; n < 64; ++n) {
		if(wX0 >= 0 && wX0 < 32 && wY0 >= 0 && wY0 < AD_ROWS) {
			pRows[wY0] |= 0x80000000UL >> wX0;
		}
		if(wX0 == wX1 && wY0 == wY1) {
			break;
		}
		WORD wE2 = wErr * 2;
		if(wE2 >= wDy) { wErr += wDy; wX0 += wSx; }
		if(wE2 <= wDx) { wErr += wDx; wY0 += wSy; }
	}
}
#define GAUGE_H 96
#define GAUGE_MID (GAUGE_H / 2)
#define GAUGE_X 298
#define GAUGE_Y 60
static WORD s_wClipL, s_wClipR, s_wClipBottom = -1;
static tBitMap *s_pGaugeBm;
static tSprite *s_pGauge;
static UBYTE s_isGaugeShown;
static WORD s_wGaugeShown = 0x7FFF;
static UBYTE s_ubSet;
// Last rendered figure: skip the line pass while it would look the same
static tJumperPose s_sLastPose;
static WORD s_wLastAngle;
static UBYTE s_ubLastSplit;
static UBYTE s_isWorkValid;
static UWORD *s_pPalette;               // the view's global palette (sprite colours)
static tBitMap *s_pCache;               // CACHE_SLOTS figures stacked vertically
static UWORD s_pCacheKey[CACHE_SLOTS];
static UBYTE s_ubCacheNext;             // round-robin replacement
static UBYTE s_ubCacheSlots;            // CACHE_SLOTS, or fewer without fast RAM

static UBYTE *cacheSlot(UBYTE ubSlot) {
	return (UBYTE*)s_pCache->Planes[0] + (ULONG)ubSlot * JGFX_SIZE * s_pCache->BytesPerRow;
}
UWORD g_pJgfxLines[3]; // debug: beam lines for lines / column copy / sprite regs


// Smoothstep 0..16 (t^2 (3 - 2t)): pose changes start and end softly
static const UBYTE s_pEase[17] = {0, 0, 1, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14, 15, 15, 16, 16};

void jumperPoseBlend(const tJumperPose *pA, const tJumperPose *pB, UBYTE ubT, tJumperPose *pOut) {
	ubT = s_pEase[ubT > 16 ? 16 : ubT];
	pOut->wShank = pA->wShank + (WORD)(fixMulS16(trigWrap(pB->wShank - pA->wShank), ubT) >> 4);
	pOut->wThigh = pA->wThigh + (WORD)(fixMulS16(trigWrap(pB->wThigh - pA->wThigh), ubT) >> 4);
	pOut->wTorso = pA->wTorso + (WORD)(fixMulS16(trigWrap(pB->wTorso - pA->wTorso), ubT) >> 4);
	pOut->wArm = pA->wArm + (WORD)(fixMulS16(trigWrap(pB->wArm - pA->wArm), ubT) >> 4);
	pOut->wSpread = pA->wSpread + (WORD)(fixMulS16(trigWrap(pB->wSpread - pA->wSpread), ubT) >> 4);
	pOut->wArmOut = pA->wArmOut + (WORD)(fixMulS16(trigWrap(pB->wArmOut - pA->wArmOut), ubT) >> 4);
	pOut->wRearShank = pA->wRearShank + (WORD)(fixMulS16(trigWrap(pB->wRearShank - pA->wRearShank), ubT) >> 4);
	pOut->wRearThigh = pA->wRearThigh + (WORD)(fixMulS16(trigWrap(pB->wRearThigh - pA->wRearThigh), ubT) >> 4);
}

void jumperGfxCreate(tView *pView, UWORD *pPalette) {
	s_pWork = bitmapCreate(JGFX_SIZE, JGFX_SIZE, 2, BMF_CLEAR | BMF_INTERLEAVED);
	for(UBYTE ubSet = 0; ubSet < 2; ++ubSet) {
		for(UBYTE i = 0; i < JGFX_CHANNELS; ++i) {
			// +2 rows: sprite control words on top, terminator at the bottom
			s_pChannelBm[ubSet][i] = bitmapCreate(16, JGFX_SIZE + 2, 2, BMF_CLEAR | BMF_INTERLEAVED);
		}
	}
	spriteManagerCreate(pView, COP_SPRITES, 0);
	// sprite DMA goes on in jump.c viewShow, once this view's copper (with
	// the sprite pointers) is installed - the menu copper has none
	for(UBYTE i = 0; i < JGFX_CHANNELS; ++i) {
		s_pSprites[i] = spriteAdd(i, s_pChannelBm[0][i]);
	}
	s_pSnowBm = bitmapCreate(16, SNOW_ROWS, 2, BMF_CLEAR | BMF_INTERLEAVED);
	s_pSnow = spriteAdd(SNOW_CHANNEL, s_pSnowBm);
	s_pSnowView = pView;
	spriteSetEnabled(s_pSnow, 0);
	s_isSnowShown = 0;
	for(UBYTE i = 0; i < SNOW_FLAKES; ++i) {
		s_uwSnowRand = s_uwSnowRand * 25173 + 13849;
		s_pFlakeX[i] = (WORD)((s_uwSnowRand >> 4) % 320) << 4;
		s_pFlakeY[i] = (UBYTE)((s_uwSnowRand & 0x7F) % ((SNOW_SLOT - 3) * 16));
		s_pFlakeDepth[i] = 1 + (UBYTE)((s_uwSnowRand >> 12) & 3);
	}
	s_pGaugeBm = bitmapCreate(16, GAUGE_H + 2, 2, BMF_CLEAR | BMF_INTERLEAVED);
	s_pGauge = spriteAdd(GAUGE_CHANNEL, s_pGaugeBm);
	s_pGauge->wX = GAUGE_X;
	s_pGauge->wY = GAUGE_Y;
	spriteSetEnabled(s_pGauge, 0);
	s_isGaugeShown = 0;
	for(UBYTE ubSet = 0; ubSet < 2; ++ubSet) {
		for(UBYTE i = 0; i < 2; ++i) {
			s_pAdBm[ubSet][i] = bitmapCreate(16, AD_ROWS + 2, 2, BMF_CLEAR | BMF_INTERLEAVED);
		}
	}
	for(UBYTE i = 0; i < 2; ++i) {
		s_pAdSpr[i] = spriteAdd(AD_CHANNEL + i, s_pAdBm[0][i]);
		spriteSetEnabled(s_pAdSpr[i], 0);
	}
	s_ubAdSet = 0;
	s_wGaugeShown = 0x7FFF;
	s_ubSet = 1;
	s_isWorkValid = 0;
	s_ubCacheSlots = g_isLowMem ? CACHE_SLOTS_LOWMEM : CACHE_SLOTS;
	s_pCache = bitmapCreate(JGFX_SIZE, JGFX_SIZE * s_ubCacheSlots, 2, BMF_INTERLEAVED);
	for(UBYTE i = 0; i < CACHE_SLOTS; ++i) {
		s_pCacheKey[i] = CACHE_EMPTY;
	}
	s_ubCacheNext = 0;
	// Sprite pairs 0/1 and 2/3 use colours 17..19 and 21..23
	s_pPalette = pPalette;
	jumperGfxSetKit(g_pJumperKitDefault);
	// gauge (sprites 4/5): dim frame / zone, orange best zone, white needle
	pPalette[25] = 0x89A;
	pPalette[26] = 0xFA2;
	pPalette[27] = 0xFFF;
	// sponsor panel (sprites 6/7): Manner pink, white text
	pPalette[29] = 0xF59;
	pPalette[30] = 0xFFF;
	pPalette[31] = 0x852; // start bench plank: wood brown
}

void jumperGfxSetKit(const UWORD *pCols) {
	// the view runs ACE's global palette, loaded once by viewLoad; the
	// copper only rewrites colours 0..3, so sprite colours set here stay
	for(UBYTE i = 0; i < 3; ++i) {
		s_pPalette[17 + i] = pCols[i];
		s_pPalette[21 + i] = pCols[i];
		g_pCustom->color[17 + i] = pCols[i];
		g_pCustom->color[21 + i] = pCols[i];
	}
}

// Renders a settled pose at one angle bucket into the cache (if missing)
static void cacheFill(UBYTE ubPose, UBYTE ubSplit, UWORD uwBucket, BYTE bLean);

void jumperGfxPrewarm(void) {
	// The angles each pose really takes (ski angle, y up): inrun 10..38 deg
	// down, flight -25..+25, landing slopes 30..42 deg down. One cache miss
	// costs ~180 beam lines = a dropped frame, so pay them all up front.
	// flight: the skis hold the flight path + optimal attack (-10..+20
	// deg), the body leans over them (7 levels)
	// SCREEN angles the chase view produces (side camera): inrun -32..-6,
	// flight 0..+32 with 7 lean levels, landing slopes -45..-20
	static const struct { UBYTE ubPose, ubSplit; WORD wFrom, wTo; BYTE bLeanMax; } pRanges[] = {
		{POSE_FLIGHT,   0, ANGLE_DEG(-12), ANGLE_DEG(24),  3},  // shown level at the optimum (jump.c FLIGHT_LEVEL_ANGLE)
		{POSE_CROUCH,   0, ANGLE_DEG(-32), ANGLE_DEG(-6),  0},
		{POSE_TWO_FOOT, 0, ANGLE_DEG(-45), ANGLE_DEG(-20), 0},
		{POSE_TELEMARK, JGFX_SPLIT_RIGHT, ANGLE_DEG(-45), ANGLE_DEG(-25), 0},
		{POSE_TELEMARK, JGFX_SPLIT_LEFT, ANGLE_DEG(-45), ANGLE_DEG(-25), 0},
		{POSE_ABSORB,   0, ANGLE_DEG(-45), ANGLE_DEG(-25), 0},
		{POSE_STAND,    0, ANGLE_DEG(-20), ANGLE_DEG(5),   0},
		{POSE_SIT,      0, ANGLE_DEG(-42), ANGLE_DEG(-22), 0},  // gate: inrun top angles
	};
	for(UBYTE r = 0; r < sizeof(pRanges) / sizeof(pRanges[0]); ++r) {
		for(WORD w = pRanges[r].wFrom; w <= pRanges[r].wTo; w += 1 << ANGLE_BUCKET_SHIFT) {
			for(BYTE l = -pRanges[r].bLeanMax; l <= pRanges[r].bLeanMax; ++l) {
				cacheFill(
					pRanges[r].ubPose, pRanges[r].ubSplit,
					((UWORD)w & ANGLE_MASK) >> ANGLE_BUCKET_SHIFT, l
				);
			}
		}
	}
}

void jumperGfxDestroy(void) {
	systemSetDmaBit(DMAB_SPRITE, 0);
	spriteManagerDestroy();
	blitWait();
	for(UBYTE ubSet = 0; ubSet < 2; ++ubSet) {
		for(UBYTE i = 0; i < JGFX_CHANNELS; ++i) {
			bitmapDestroy(s_pChannelBm[ubSet][i]);
		}
	}
	bitmapDestroy(s_pWork);
	bitmapDestroy(s_pCache);
	bitmapDestroy(s_pGaugeBm);
	bitmapDestroy(s_pSnowBm);
	for(UBYTE ubSet = 0; ubSet < 2; ++ubSet) {
		for(UBYTE i = 0; i < 2; ++i) {
			bitmapDestroy(s_pAdBm[ubSet][i]);
		}
	}
}

static WORD clampPx(fix16_t f) {
	WORD w = (WORD)((f + F16(0.5)) >> 16);
	if(w < 1) {
		return 1;
	}
	if(w > JGFX_SIZE - 2) {
		return JGFX_SIZE - 2;
	}
	return w;
}

// Blitter OR line on the 64x64x2 interleaved work bitmap. Registers shared
// by all lines are set once per draw (workLinesBegin); a work row is 16
// bytes (2 planes x 8), so addressing is shifts only. ACE's general
// blitLinePlane cost ~2.5k cycles per call here (row multiply, setup).
static void workLinesBegin(void) {
	blitWait();
	g_pCustom->bltafwm = 0xFFFF;
	g_pCustom->bltalwm = 0xFFFF;
	g_pCustom->bltadat = 0x8000;
	g_pCustom->bltbdat = 0xFFFF;
	g_pCustom->bltcmod = JGFX_SIZE / 8 * 2;
	g_pCustom->bltdmod = JGFX_SIZE / 8 * 2;
}

// line texture (BLTBDAT): BLIT_LINE_MODE_OR copies it along the line (D =
// A&B | ~A&C), so a checker on plane 0 of a red limb alternates red and
// blue pixels - the far leg reads darker (no 4th sprite colour)
static UWORD s_uwLinePat = 0xFFFF;

static void workLine(WORD wX1, WORD wY1, WORD wX2, WORD wY2, UBYTE ubPlane, UWORD uwMode) {
	if(wY1 > wY2) {
		WORD t = wX1; wX1 = wX2; wX2 = t;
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
			WORD t = wDx; wDx = wDy; wDy = t;
		}
	}
	else {
		if(wDx >= wDy) {
			uwBltCon1 |= SUD;
		}
		else {
			WORD t = wDx; wDx = wDy; wDy = t;
		}
	}
	WORD wDerr = wDy + wDy - wDx;
	if(wDerr < 0) {
		uwBltCon1 |= SIGNFLAG;
	}
	UBYTE *pWord = (UBYTE*)s_pWork->Planes[0] + (wY1 << 4) + (ubPlane << 3) + ((wX1 >> 3) & ~1);
	blitWait();
	g_pCustom->bltbdat = s_uwLinePat;
	g_pCustom->bltcon0 = ((wX1 & 15) << 12) | uwMode;
	g_pCustom->bltcon1 = uwBltCon1;
	g_pCustom->bltamod = wDerr - wDx;
	g_pCustom->bltbmod = wDy + wDy;
	g_pCustom->bltapt = (APTR)(LONG)wDerr;
	g_pCustom->bltcpt = pWord;
	g_pCustom->bltdpt = pWord;
	g_pCustom->bltsize = (wDx << HSIZEBITS) + 66;
}

// Thick 2D segment (work bitmap px, fix16) that OVERWRITES: per plane an OR
// line where the colour has the bit, an ERASE line where it has not.
static void segment2(
	fix16_t fX1, fix16_t fY1, fix16_t fX2, fix16_t fY2, UBYTE ubColor, UBYTE ubThick, UBYTE isDither
) {
	WORD wX1 = clampPx(fX1), wY1 = clampPx(fY1);
	WORD wX2 = clampPx(fX2), wY2 = clampPx(fY2);
	WORD wDx = wX2 - wX1, wDy = wY2 - wY1;
	UBYTE isStepY = (wDx < 0 ? -wDx : wDx) > (wDy < 0 ? -wDy : wDy);
	WORD wStart = -(WORD)(ubThick >> 1);
	for(UBYTE t = 0; t < ubThick; ++t) {
		WORD wO = wStart + t;
		WORD wAx = wX1, wAy = wY1, wBx = wX2, wBy = wY2;
		if(isStepY) {
			wAy += wO; wBy += wO;
		}
		else {
			wAx += wO; wBx += wO;
		}
		if(wAx < 0 || wBx < 0 || wAy < 0 || wBy < 0 ||
			wAx >= JGFX_SIZE || wBx >= JGFX_SIZE || wAy >= JGFX_SIZE || wBy >= JGFX_SIZE) {
			continue;
		}
		if(wAx == wBx && wAy == wBy) {
			wBx += 1; // a dot: the blitter line needs a length
		}
		for(UBYTE ubPlane = 0; ubPlane < 2; ++ubPlane) {
			// dithered: plane 0 checkered (phase flips per parallel line)
			s_uwLinePat = (isDither && !ubPlane) ? ((t & 1) ? 0xAAAA : 0x5555) : 0xFFFF;
			workLine(wAx, wAy, wBx, wBy, ubPlane, (UWORD)(
				(ubColor & (1 << ubPlane)) ? BLIT_LINE_MODE_OR : BLIT_LINE_MODE_ERASE
			));
		}
		s_uwLinePat = 0xFFFF;
	}
}

typedef struct tP3 {
	fix16_t fX, fY, fZ; // skeleton space px: x along the skis, y up, z right
} tP3;

typedef struct tLimb {
	tP3 sA, sB;
	UBYTE ubColor, ubThick;
	WORD wDepth;        // draw order: far (negative) first
	UBYTE isDither;     // far leg: red / blue (torso colour) checker = darker (user 2026-12-10)
} tLimb;

#define LIMBS_MAX 16
static tLimb s_pLimbs[LIMBS_MAX];
static UBYTE s_ubLimbs;
static fix16_t s_fFigCos, s_fFigSin;

static void limb(tP3 sA, tP3 sB, UBYTE ubColor, UBYTE ubThick, WORD wDepth) {
	if(s_ubLimbs < LIMBS_MAX) {
		s_pLimbs[s_ubLimbs++] = (tLimb){sA, sB, ubColor, ubThick, wDepth, 0};
	}
}

static tP3 p3Add(tP3 s, WORD wAngle, fix16_t fLen, fix16_t fZ) {
	// in the side (x-y) plane, angle relative to the skis
	return (tP3){s.fX + fix16_mul(trigCos(wAngle), fLen), s.fY + fix16_mul(trigSin(wAngle), fLen), fZ};
}

// skeleton -> work bitmap: rotate by the figure angle in the side plane,
// scale to the camera distance, then the fixed side view (orthographic)
static void p3Project(tP3 s, fix16_t *pX, fix16_t *pY) {
	fix16_t fX = fix16_mul(fix16_mul(s.fX, s_fFigCos) - fix16_mul(s.fY, s_fFigSin), JGFX_SCALE);
	fix16_t fY = fix16_mul(fix16_mul(s.fX, s_fFigSin) + fix16_mul(s.fY, s_fFigCos), JGFX_SCALE);
	fix16_t fZ = fix16_mul(s.fZ, JGFX_SCALE);
	*pX = fix16_from_int(JGFX_CX) + fix16_mul(fX, VIEW_SY) + fix16_mul(fZ, VIEW_CY);
	fix16_t fUp = -fix16_mul(fix16_mul(fX, VIEW_CY), VIEW_SP) + fix16_mul(fY, VIEW_CP) +
		fix16_mul(fix16_mul(fZ, VIEW_SY), VIEW_SP);
	*pY = fix16_from_int(JGFX_CY) - fUp;
}

// Draws the figure into the work bitmap. wScreenAngle = the skis' angle on
// screen (y up); the skeleton angle that projects onto it is solved here.
static void setFigureAngle(WORD wScreenAngle) {
	fix16_t fSs = trigSin(wScreenAngle), fCs = trigCos(wScreenAngle);
	WORD wFig = trigAtan2(
		fix16_mul(fSs, VIEW_SY) + fix16_mul(fix16_mul(fCs, VIEW_CY), VIEW_SP),
		fix16_mul(fCs, VIEW_CP)
	);
	s_fFigCos = trigCos(wFig);
	s_fFigSin = trigSin(wFig);
}

// Sorts the collected limbs far to near and draws them into the work bitmap
static void drawLimbs(void) {
	for(UBYTE i = 1; i < s_ubLimbs; ++i) {
		tLimb t = s_pLimbs[i];
		BYTE j = i - 1;
		while(j >= 0 && s_pLimbs[j].wDepth > t.wDepth) {
			s_pLimbs[j + 1] = s_pLimbs[j];
			--j;
		}
		s_pLimbs[j + 1] = t;
	}
	blitRect(s_pWork, 0, 0, JGFX_SIZE, JGFX_SIZE, 0);
	workLinesBegin();
	for(UBYTE i = 0; i < s_ubLimbs; ++i) {
		fix16_t fX1, fY1, fX2, fY2;
		p3Project(s_pLimbs[i].sA, &fX1, &fY1);
		p3Project(s_pLimbs[i].sB, &fX2, &fY2);
		segment2(fX1, fY1, fX2, fY2, s_pLimbs[i].ubColor, s_pLimbs[i].ubThick, s_pLimbs[i].isDither);
	}
	blitWait();
}

static void renderFigure(WORD wScreenAngle, const tJumperPose *pPose, UBYTE ubSplit, WORD wLean) {
	setFigureAngle(wScreenAngle);
	s_ubLimbs = 0;
	tP3 pHip[2];
	for(UBYTE ubSide = 0; ubSide < 2; ++ubSide) {
		fix16_t fSide = ubSide ? -F16(1) : F16(1);  // 0 = right (near), 1 = left
		UBYTE isRear = ubSplit && ((ubSide == 0) != (ubSplit == JGFX_SPLIT_RIGHT));
		fix16_t fFx = isRear ? -SPLIT_BACK : 0;
		WORD wSh = (isRear ? pPose->wRearShank : pPose->wShank) + wLean;
		WORD wTh = (isRear ? pPose->wRearThigh : pPose->wThigh) + wLean;
		tP3 sAnkle = {fFx, 0, fix16_mul(fSide, FOOT_Z)};
		tP3 sKnee = p3Add(sAnkle, wSh, LEN_SHANK, sAnkle.fZ);
		pHip[ubSide] = p3Add(sKnee, wTh, LEN_THIGH, fix16_mul(fSide, HIP_Z));
		UBYTE ubCol = JCOL_LEGS;
		WORD wDepth = ubSide ? -10 : 10;
		limb(sAnkle, sKnee, ubCol, 3, wDepth);
		limb(sKnee, pHip[ubSide], ubCol, 3, wDepth);
		if(ubSide && s_ubLimbs >= 2) {
			// the leg behind: darker
			s_pLimbs[s_ubLimbs - 1].isDither = 1;
			s_pLimbs[s_ubLimbs - 2].isDither = 1;
		}
		// ski: yawed outwards around the binding (V-style), a bit below it.
		// The yaw alone barely shows from the side camera, so the V is also
		// splayed in the side plane (sketch: near tip down, far tip up,
		// +-11.5 deg = 2/3 of the spread)
		fix16_t fSc = trigCos(pPose->wSpread), fSn = fix16_mul(fSide, trigSin(pPose->wSpread));
		WORD wSplay = (WORD)(pPose->wSpread * 2 / 3);
		fix16_t fPc = fix16_mul(fSc, trigCos(wSplay));
		fix16_t fPs = -fix16_mul(fSide, trigSin(wSplay));
		tP3 sTail = {
			fFx - fix16_mul(fPc, SKI_BACK), -F16(0.6) - fix16_mul(fPs, SKI_BACK),
			sAnkle.fZ - fix16_mul(fSn, SKI_BACK)
		};
		tP3 sTip = {
			fFx + fix16_mul(fPc, SKI_FRONT), -F16(0.6) + fix16_mul(fPs, SKI_FRONT),
			sAnkle.fZ + fix16_mul(fSn, SKI_FRONT)
		};
		limb(sTail, sTip, JCOL_GEAR, 2, wDepth - 5);
	}
	tP3 sHipC = {(pHip[0].fX + pHip[1].fX) >> 1, (pHip[0].fY + pHip[1].fY) >> 1, 0};
	WORD wTorso = pPose->wTorso + wLean;
	tP3 sSho = p3Add(sHipC, wTorso, LEN_TORSO, 0);
	// torso over both legs (drawn after them), only the near arm in front
	limb(sHipC, sSho, JCOL_TORSO, 5, 12);
	tP3 sNeck = p3Add(sSho, wTorso + HEAD_TILT, fix16_mul(LEN_NECK + LEN_HEAD, F16(0.35)), 0);
	tP3 sHead = p3Add(sSho, wTorso + HEAD_TILT, LEN_NECK + LEN_HEAD, 0);
	limb(sNeck, sHead, JCOL_LEGS, 4, 13);
	WORD wArm = pPose->wArm + wLean;
	fix16_t fAc = fix16_mul(trigCos(wArm), trigCos(pPose->wArmOut));
	fix16_t fAs = fix16_mul(trigSin(wArm), trigCos(pPose->wArmOut));
	fix16_t fAo = trigSin(pPose->wArmOut);
	for(UBYTE ubSide = 0; ubSide < 2; ++ubSide) {
		fix16_t fSide = ubSide ? -F16(1) : F16(1);
		tP3 sS = {sSho.fX, sSho.fY, fix16_mul(fSide, SHOULDER_Z)};
		fix16_t fOz = fix16_mul(fSide, fAo);
		tP3 sHand = {sS.fX + fix16_mul(fAc, LEN_ARM), sS.fY + fix16_mul(fAs, LEN_ARM), sS.fZ + fix16_mul(fOz, LEN_ARM)};
		tP3 sGlove = {sHand.fX + fAc * 2, sHand.fY + fAs * 2, sHand.fZ + fOz * 2};
		WORD wDepth = ubSide ? -15 : 15;
		limb(sS, sHand, JCOL_GEAR, 2, wDepth);
		limb(sHand, sGlove, JCOL_GEAR, 2, wDepth + 1);
	}
	drawLimbs();
}

static void copyRows(UBYTE *pSrc, UBYTE *pDst, UWORD uwRows) {
	blitWait();
	g_pCustom->bltcon0 = USEA | USED | MINTERM_A;
	g_pCustom->bltcon1 = 0;
	g_pCustom->bltafwm = 0xFFFF;
	g_pCustom->bltalwm = 0xFFFF;
	g_pCustom->bltamod = 0;
	g_pCustom->bltdmod = 0;
	g_pCustom->bltapt = pSrc;
	g_pCustom->bltdpt = pDst;
	g_pCustom->bltsize = (uwRows << HSIZEBITS) | (JGFX_SIZE / 16);
}

static UBYTE cacheFind(UWORD uwKey) {
	for(UBYTE i = 0; i < s_ubCacheSlots; ++i) {
		if(s_pCacheKey[i] == uwKey) {
			return i;
		}
	}
	return CACHE_SLOTS;
}

static UBYTE cacheRender(
	UWORD uwKey, const tJumperPose *pPose, UBYTE ubSplit, UWORD uwBucket, BYTE bLean
) {
	UBYTE ubSlot = s_ubCacheNext;
	s_ubCacheNext = (s_ubCacheNext + 1) % s_ubCacheSlots;
	s_pCacheKey[ubSlot] = uwKey;
	WORD wAngle = (WORD)((uwBucket << ANGLE_BUCKET_SHIFT) + (1 << (ANGLE_BUCKET_SHIFT - 1)));
	renderFigure(wAngle, pPose, ubSplit, bLean * LEAN_STEP);
	copyRows((UBYTE*)s_pWork->Planes[0], cacheSlot(ubSlot), JGFX_SIZE * 2);
	s_isWorkValid = 0; // work no longer matches a live pose
	return ubSlot;
}

static UWORD cacheKey(UBYTE ubPose, UBYTE ubSplit, UWORD uwBucket, BYTE bLean) {
	// bucket bits 0..6, lean + LEAN_LEVELS 7..10 (0..12), pose * 3 + split
	// 11..15 (0..26 with POSE_COUNT 9 - pose alone in 3 bits held only 8
	// poses); never 0xFFFF (CACHE_EMPTY)
	return ((UWORD)(ubPose * 3 + ubSplit) << 11) | ((UWORD)(bLean + LEAN_LEVELS) << 7) | uwBucket;
}

static void cacheFill(UBYTE ubPose, UBYTE ubSplit, UWORD uwBucket, BYTE bLean) {
	UWORD uwKey = cacheKey(ubPose, ubSplit, uwBucket, bLean);
	if(cacheFind(uwKey) == CACHE_SLOTS) {
		cacheRender(uwKey, &g_pJumperPoses[ubPose], ubSplit, uwBucket, bLean);
		blitWait();
	}
}

static UBYTE s_isFallFrame; // work bitmap already holds a fall frame

static tP3 fallPt(const BYTE (*pFr)[2], UBYTE ubPt) {
	return (tP3){
		fix16_from_int(pFr[ubPt][0]), fix16_from_int(pFr[ubPt][1]), fix16_from_int(g_pFallZ[ubPt])
	};
}

void jumperGfxDrawFall(
	WORD wScreenX, WORD wScreenY, WORD wScreenSlope, UBYTE ubVariant, UWORD uwFrame,
	UBYTE isVisible
) {
	if(isVisible) {
		if(uwFrame >= FALL_FRAMES) {
			uwFrame = FALL_FRAMES - 1;
		}
		const BYTE (*pFr)[2] = g_pFallFrames[ubVariant][uwFrame];
		setFigureAngle(wScreenSlope);
		s_ubLimbs = 0;
		tP3 sHead = fallPt(pFr, FP_HEAD), sSho = fallPt(pFr, FP_SHO), sHip = fallPt(pFr, FP_HIP);
		tP3 sNeck = {
			sSho.fX + fix16_mul(sHead.fX - sSho.fX, F16(0.35)),
			sSho.fY + fix16_mul(sHead.fY - sSho.fY, F16(0.35)), 0
		};
		limb(sNeck, sHead, JCOL_LEGS, 4, 13);
		limb(sSho, sHip, JCOL_TORSO, 5, 12);
		limb(sHip, fallPt(pFr, FP_KNEER), JCOL_LEGS, 4, 10);
		limb(fallPt(pFr, FP_KNEER), fallPt(pFr, FP_ANKR), JCOL_LEGS, 3, 10);
		limb(sHip, fallPt(pFr, FP_KNEEL), JCOL_LEGS, 4, -10);
		limb(fallPt(pFr, FP_KNEEL), fallPt(pFr, FP_ANKL), JCOL_LEGS, 3, -10);
		limb(sSho, fallPt(pFr, FP_HANDR), JCOL_GEAR, 2, 15);
		limb(sSho, fallPt(pFr, FP_HANDL), JCOL_GEAR, 2, -15);
		limb(fallPt(pFr, FP_SKIRTAIL), fallPt(pFr, FP_SKIRTIP), JCOL_GEAR, 2, 5);
		limb(fallPt(pFr, FP_SKILTAIL), fallPt(pFr, FP_SKILTIP), JCOL_GEAR, 2, -15);
		drawLimbs();
		s_isFallFrame = 1;
	}
	static const tJumperPose sNone = {0};
	jumperGfxDraw(wScreenX, wScreenY, wScreenSlope, &sNone, JGFX_NO_CACHE, 0, 0, isVisible);
}

void jumperGfxDraw(
	WORD wScreenX, WORD wScreenY, WORD wSkiAngle, const tJumperPose *pPose,
	UBYTE ubPoseKey, UBYTE ubSplit, BYTE bLean, UBYTE isVisible
) {
	tBitMap **pSet = s_pChannelBm[s_ubSet];
	ULONG uwT = beamNow();
	UBYTE *pSrc = (UBYTE*)s_pWork->Planes[0];
	if(isVisible && ubPoseKey != JGFX_NO_CACHE) {
		// settled pose: from the cache, rendered on a miss
		UWORD uwBucket = ((UWORD)wSkiAngle & ANGLE_MASK) >> ANGLE_BUCKET_SHIFT;
		UWORD uwKey = cacheKey(ubPoseKey, ubSplit, uwBucket, bLean);
		UBYTE ubSlot = cacheFind(uwKey);
		if(ubSlot == CACHE_SLOTS) {
			ubSlot = cacheRender(uwKey, pPose, ubSplit, uwBucket, bLean);
		}
		pSrc = cacheSlot(ubSlot);
	}
	else if(isVisible && s_isFallFrame) {
		s_isFallFrame = 0;     // drawn by jumperGfxDrawFall
		s_isWorkValid = 0;
	}
	else if(isVisible) {
		// blending between poses: live, unless nothing changed (~1.4 deg)
		WORD wQAngle = wSkiAngle & ~15;
		UBYTE isSame = s_isWorkValid && wQAngle == s_wLastAngle && ubSplit == s_ubLastSplit &&
			pPose->wShank == s_sLastPose.wShank && pPose->wThigh == s_sLastPose.wThigh &&
			pPose->wTorso == s_sLastPose.wTorso && pPose->wArm == s_sLastPose.wArm &&
			pPose->wSpread == s_sLastPose.wSpread && pPose->wArmOut == s_sLastPose.wArmOut &&
			pPose->wRearShank == s_sLastPose.wRearShank && pPose->wRearThigh == s_sLastPose.wRearThigh;
		if(!isSame) {
			s_isWorkValid = 1;
			s_wLastAngle = wQAngle;
			s_ubLastSplit = ubSplit;
			s_sLastPose = *pPose;
			renderFigure(wQAngle, pPose, ubSplit, bLean * LEAN_STEP);
		}
	}
	g_pJgfxLines[0] = beamSince(uwT);
	uwT = beamNow();
	if(isVisible) {
		// Copy the four 16 px columns into this set's channel bitmaps: the
		// interleaved 2-plane work rows form a 1-word wide, 128-row column
		for(UBYTE i = 0; i < JGFX_CHANNELS; ++i) {
			blitWait();
			g_pCustom->bltcon0 = USEA | USED | MINTERM_A;
			g_pCustom->bltcon1 = 0;
			g_pCustom->bltafwm = 0xFFFF;
			g_pCustom->bltalwm = 0xFFFF;
			g_pCustom->bltamod = (JGFX_SIZE / 8) - 2;
			g_pCustom->bltdmod = 0;
			g_pCustom->bltapt = pSrc + i * 2;
			g_pCustom->bltdpt = (UBYTE*)pSet[i]->Planes[0] + pSet[i]->BytesPerRow;
			g_pCustom->bltsize = ((JGFX_SIZE * 2) << HSIZEBITS) | 1;
		}
		blitWait();
		g_pJgfxLines[1] = beamSince(uwT);
	}
	uwT = beamNow();

	WORD wX = wScreenX - JGFX_CX;
	WORD wY = wScreenY - JGFX_CY;
	if(wY < 0) {
		wY = 0;
	}
	if(wY > GAME_HEIGHT - JGFX_SIZE) {
		wY = GAME_HEIGHT - JGFX_SIZE;
	}
	if(isVisible && s_wClipBottom > wY && wX + JGFX_SIZE > s_wClipL && wX < s_wClipR) {
		// behind the results panel: blank the sprite rows above its bottom
		UWORD uwRows = s_wClipBottom - wY;
		if(uwRows > JGFX_SIZE) {
			uwRows = JGFX_SIZE;
		}
		for(UBYTE i = 0; i < JGFX_CHANNELS; ++i) {
			UWORD *pData = (UWORD*)pSet[i]->Planes[0] + 2; // row 0 = control words
			for(UWORD r = 0; r < uwRows * 2; ++r) {
				pData[r] = 0;
			}
		}
	}
	for(UBYTE i = 0; i < JGFX_CHANNELS; ++i) {
		tSprite *pSpr = s_pSprites[i];
		spriteSetBitmap(pSpr, pSet[i]);
		pSpr->wX = wX + i * 16;
		pSpr->wY = wY;
		spriteSetEnabled(pSpr, isVisible && pSpr->wX > -16 && pSpr->wX < GAME_WIDTH);
		spriteRequestMetadataUpdate(pSpr);
		spriteProcess(pSpr);
		spriteProcessChannel(i);
	}
	s_ubSet ^= 1;
	g_pJgfxLines[2] = beamSince(uwT);
}

// One gauge row: colour 1..3 over the bit mask (plane 0 = bit 0, plane 1 = bit 1)
static void gaugeRow(UWORD *pRow, UWORD uwMask, UBYTE ubColor) {
	pRow[0] = (pRow[0] & ~uwMask) | ((ubColor & 1) ? uwMask : 0);
	pRow[1] = (pRow[1] & ~uwMask) | ((ubColor & 2) ? uwMask : 0);
}

void jumperGfxSetSnow(UBYTE isOn, WORD wFlowX16, WORD wPanelBottom) {
	if(isOn) {
		// rewrite the whole chain: per flake POS / CTL + 2 data rows
		UWORD *pW = (UWORD*)s_pSnowBm->Planes[0];
		const tView *pView = s_pSnowView;
		for(UBYTE i = 0; i < SNOW_FLAKES; ++i) {
			UBYTE ubD = s_pFlakeDepth[i];
			// near flakes drift and fall faster (parallax)
			s_pFlakeX[i] += (wFlowX16 * ubD) / 2 + ((s_uwSnowRand >> (i & 7)) & 3) - 1;
			if(s_pFlakeX[i] < 0) s_pFlakeX[i] += 320 << 4;
			if(s_pFlakeX[i] >= (320 << 4)) s_pFlakeX[i] -= 320 << 4;
			s_pFlakeY[i] += 2 + ubD * 2;
			if(s_pFlakeY[i] >= (SNOW_SLOT - 3) * 16) {
				s_pFlakeY[i] = 0;
				s_uwSnowRand = s_uwSnowRand * 25173 + 13849;
				s_pFlakeX[i] = (WORD)((s_uwSnowRand >> 4) % 320) << 4;
			}
			WORD wY = i * SNOW_SLOT + (s_pFlakeY[i] >> 4);
			WORD wX = s_pFlakeX[i] >> 4;
			// the declared height must match the reserved 2 rows: with 1 the
			// DMA read the padding row as the next POS/CTL (0 = end of chain)
			UBYTE ubH = 2;
			UBYTE isHidden = wY + ubH > GAME_HEIGHT - 2 || wY <= wPanelBottom;
			UWORD uwVStart = pView->ubPosY + wY;
			UWORD uwVStop = uwVStart + ubH;
			UWORD uwHStart = pView->ubPosX - 1 + wX;
			pW[0] = (UWORD)((uwVStart << 8) | ((uwHStart >> 1) & 0xFF));
			pW[1] = (UWORD)((uwVStop << 8) | (((uwVStart >> 8) & 1) << 2) |
				(((uwVStop >> 8) & 1) << 1) | (uwHStart & 1));
			// colour 3 = white (grey-blue colour 1 vanished in the sky);
			// far flakes 1 px, near ones 2 x 2
			UWORD uwPix = isHidden ? 0 : (ubD >= 3 ? 0xC000 : 0x8000);
			UBYTE ubRows = ubD >= 3 ? 2 : 1;   // far flakes 1 px, near 2 x 2
			for(UBYTE r = 0; r < 2; ++r) {
				pW[2 + r * 2] = r < ubRows ? uwPix : 0;
				pW[3 + r * 2] = r < ubRows ? uwPix : 0;
			}
			pW += 6;
		}
		pW[0] = 0;
		pW[1] = 0;
	}
	if(isOn != s_isSnowShown) {
		spriteSetEnabled(s_pSnow, isOn);
		s_isSnowShown = isOn;
	}
	spriteProcessChannel(SNOW_CHANNEL);
}

void jumperGfxSetGauge(UBYTE isOn, WORD wNeedle) {
	if(wNeedle < -(GAUGE_MID - 2)) wNeedle = -(GAUGE_MID - 2);
	if(wNeedle > GAUGE_MID - 3) wNeedle = GAUGE_MID - 3;
	if(isOn && (!s_isGaugeShown || wNeedle != s_wGaugeShown)) {
		// redraw the image rows (row 0 = sprite control words, last = end)
		UWORD *pData = (UWORD*)s_pGaugeBm->Planes[0] + 2;
		for(UWORD r = 0; r < GAUGE_H; ++r) {
			UWORD *pRow = pData + r * 2;
			pRow[0] = 0;
			pRow[1] = 0;
			WORD wD = (WORD)r - GAUGE_MID;
			UWORD uwAbs = wD < 0 ? -wD : wD;
			if(r < 2 || r >= GAUGE_H - 2) {
				gaugeRow(pRow, 0x1FF0, 1);       // end caps
			}
			else if(uwAbs <= 8) {
				gaugeRow(pRow, 0x0FE0, 2);       // best: +-3 deg
			}
			else if(uwAbs <= 20) {
				gaugeRow(pRow, 0x0FE0, 1);       // good: +-8 deg
			}
			else {
				gaugeRow(pRow, 0x0380, 1);       // rail
			}
			WORD wN = (WORD)r - (GAUGE_MID + wNeedle);
			if(wN >= -1 && wN <= 1) {
				gaugeRow(pRow, 0xFFFE, 3);       // needle
			}
		}
		s_wGaugeShown = wNeedle;
	}
	if(isOn != s_isGaugeShown) {
		spriteSetEnabled(s_pGauge, isOn);
		s_isGaugeShown = isOn;
	}
	spriteRequestMetadataUpdate(s_pGauge);
	spriteProcess(s_pGauge);
	spriteProcessChannel(GAUGE_CHANNEL);
}

void jumperGfxSetPanelClip(WORD wLeft, WORD wRight, WORD wBottom) {
	s_wClipL = wLeft;
	s_wClipR = wRight;
	s_wClipBottom = wBottom;
}

static void plankDraw(void) {
	// the pair's canvas origin: top left of the plank's points
	WORD wX = s_pPlankX[0], wY = s_pPlankY[0], wY1 = s_pPlankY[0];
	for(UBYTE i = 1; i < PLANK_N; ++i) {
		wX = MIN(wX, s_pPlankX[i]);
		wY = MIN(wY, s_pPlankY[i]);
		wY1 = MAX(wY1, s_pPlankY[i]);
	}
	UBYTE isOn = wY >= 0 && wY1 < GAME_HEIGHT && wY1 - wY < AD_ROWS &&
		wX > -32 && wX < GAME_WIDTH;
	s_ubAdSet ^= 1;
	UWORD *pL = (UWORD*)s_pAdBm[s_ubAdSet][0]->Planes[0] + 2;
	UWORD *pR = (UWORD*)s_pAdBm[s_ubAdSet][1]->Planes[0] + 2;
	if(isOn) {
		ULONG pRows[AD_ROWS];
		for(UBYTE r = 0; r < AD_ROWS; ++r) {
			pRows[r] = 0;
		}
		WORD pX[PLANK_N], pY[PLANK_N];
		for(UBYTE i = 0; i < PLANK_N; ++i) {
			pX[i] = s_pPlankX[i] - wX;
			pY[i] = s_pPlankY[i] - wY;
		}
		// top surface: the convex quad 0..3, row by row (x span of the edges
		// at the row centre) plus its outline, so thin rows never break up
		for(WORD r = 0; r < AD_ROWS; ++r) {
			WORD wL = 32, wR = -1;
			for(UBYTE e = 0; e < 4; ++e) {
				WORD wAx = pX[e], wAy = pY[e], wBx = pX[(e + 1) & 3], wBy = pY[(e + 1) & 3];
				if((wAy <= r && wBy > r) || (wBy <= r && wAy > r)) {
					WORD wXi = wAx + (WORD)(((LONG)(wBx - wAx) * (r - wAy)) / (wBy - wAy));
					wL = MIN(wL, wXi);
					wR = MAX(wR, wXi);
				}
			}
			for(WORD x = MAX(wL, 0); x <= MIN(wR, 31); ++x) {
				pRows[r] |= 0x80000000UL >> x;
			}
		}
		for(UBYTE e = 0; e < 4; ++e) {
			plankLine(pRows, pX[e], pY[e], pX[(e + 1) & 3], pY[(e + 1) & 3]);
		}
		// legs: from the middle of each end down to the deck (2 px)
		for(UBYTE k = 0; k < 2; ++k) {
			UBYTE a = k ? 2 : 0, b = k ? 3 : 1; // end edge: far 0-1, near 2-3
			WORD wMx = (pX[a] + pX[b]) >> 1, wMy = (pY[a] + pY[b]) >> 1;
			plankLine(pRows, wMx, wMy, pX[4 + k], pY[4 + k]);
			plankLine(pRows, wMx + 1, wMy, pX[4 + k] + 1, pY[4 + k]);
		}
		for(UBYTE r = 0; r < AD_ROWS; ++r) {
			pL[r * 2] = pL[r * 2 + 1] = (UWORD)(pRows[r] >> 16);
			pR[r * 2] = pR[r * 2 + 1] = (UWORD)pRows[r];
		}
	}
	for(UBYTE i = 0; i < 2; ++i) {
		tSprite *pSpr = s_pAdSpr[i];
		spriteSetBitmap(pSpr, s_pAdBm[s_ubAdSet][i]);
		pSpr->wX = wX + i * 16;
		pSpr->wY = wY;
		spriteSetEnabled(pSpr, isOn && pSpr->wX > -16 && pSpr->wX < GAME_WIDTH);
		spriteRequestMetadataUpdate(pSpr);
		spriteProcess(pSpr);
		spriteProcessChannel(AD_CHANNEL + i);
	}
}

void jumperGfxSetAdBoard(UBYTE isOn, UBYTE ubWord, WORD wCx, WORD wCy, WORD wH, WORD wSlope) {
	if(!isOn && s_isPlank) {
		plankDraw(); // the gate and the stands are never on screen together
		return;
	}
	if(wH > 16) {
		wH = 16;
	}
	// canvas: AD_ROWS rows centred on the panel; each column is shifted by
	// the board's slope (Q8) so the panel and its word lie along the board
	// canvas half height: half the panel + the slant over 16 px + 1
	WORD wAbsSlope = wSlope < 0 ? -wSlope : wSlope;
	WORD wHalf = (wH >> 1) + ((16 * wAbsSlope) >> 8) + 1;
	if(wHalf > AD_ROWS / 2) {
		wHalf = AD_ROWS / 2;
	}
	WORD wX = wCx - 16, wY = wCy - wHalf;
	if(wY < 0 || wY + 2 * wHalf > GAME_HEIGHT || wX <= -32 || wX >= GAME_WIDTH) {
		isOn = 0; // inside the game area only (it would run on into the HUD)
	}
	if(isOn && s_wClipBottom > wY && wX + 32 > s_wClipL && wX < s_wClipR) {
		isOn = 0; // behind the results panel, like the jumper
	}
	s_ubAdSet ^= 1;
	if(isOn) {
		// colour 1 (plane 0) = pink, colour 2 (plane 1 only) = white word
		const tAdvText *pA = &s_pAdvText[0][ubWord];
		const UBYTE *pSrc = &s_pAdvBits[pA->uwOffs];
		ULONG pPink[AD_ROWS], pInk[AD_ROWS];
		for(UBYTE r = 0; r < AD_ROWS; ++r) {
			pPink[r] = pInk[r] = 0;
		}
		UBYTE ubX0 = (UBYTE)((32 - pA->ubW) >> 1);
		for(UBYTE x = 0; x < 32; ++x) {
			ULONG ulBit = 0x80000000UL >> x;
			WORD wOff = (WORD)((((WORD)x - 16) * wSlope) >> 8);
			WORD wTop = wHalf - (wH >> 1) + wOff;
			for(WORD r = 0; r < wH; ++r) {
				WORD wR = wTop + r;
				if(wR >= 0 && wR < AD_ROWS) {
					pPink[wR] |= ulBit;
				}
			}
			WORD wTx = (WORD)x - ubX0;
			if(wTx < 0 || wTx >= pA->ubW) {
				continue;
			}
			WORD wTextTop = wHalf - (pA->ubH >> 1) + wOff;
			const UBYTE *pCol = pSrc + (wTx >> 3);
			UBYTE ubSrcBit = 0x80 >> (wTx & 7);
			for(UBYTE r = 0; r < pA->ubH; ++r, pCol += pA->ubBytes) {
				WORD wR = wTextTop + r;
				if((*pCol & ubSrcBit) && wR >= 0 && wR < AD_ROWS) {
					pInk[wR] |= ulBit;
				}
			}
		}
		UWORD *pL = (UWORD*)s_pAdBm[s_ubAdSet][0]->Planes[0] + 2; // row 0 = control words
		UWORD *pR = (UWORD*)s_pAdBm[s_ubAdSet][1]->Planes[0] + 2;
		for(UBYTE r = 0; r < AD_ROWS; ++r) {
			ULONG ulP0 = pPink[r] & ~pInk[r], ulP1 = pInk[r];
			pL[r * 2] = (UWORD)(ulP0 >> 16);
			pL[r * 2 + 1] = (UWORD)(ulP1 >> 16);
			pR[r * 2] = (UWORD)ulP0;
			pR[r * 2 + 1] = (UWORD)ulP1;
		}
	}
	for(UBYTE i = 0; i < 2; ++i) {
		tSprite *pSpr = s_pAdSpr[i];
		spriteSetBitmap(pSpr, s_pAdBm[s_ubAdSet][i]);
		pSpr->wX = wX + i * 16;
		pSpr->wY = wY;
		spriteSetEnabled(pSpr, isOn && pSpr->wX > -16 && pSpr->wX < GAME_WIDTH);
		spriteRequestMetadataUpdate(pSpr);
		spriteProcess(pSpr);
		spriteProcessChannel(AD_CHANNEL + i);
	}
}
