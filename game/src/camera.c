/* ASJ - fake-3D chase camera beside the jumper */
#include "camera.h"
#include "trig.h"

// Framing in metres relative to the jumper, along his travel direction
// (v): position = jumper - BACK * v + UP * y + SIDE * z, looking at
// jumper + LEAD * v. Mirrors tools/proto_chase.py (CAM_BACK, CAM_UP,
// CAM_SIDE, CAM_LEAD). 2026-12-09 (user): closer (9 m) and more to the
// side - the view is ~80 deg off the travel direction (was 66), so the
// jumper's body / ski angle reads clearly. The figure's fixed view
// (jumper_gfx.c VIEW_*) and scale (JGFX_SCALE) follow this framing.
#define CAM_BACK F16(0.0)
#define CAM_UP F16(2.348)
#define CAM_SIDE F16(9.0)
#define CAM_LEAD F16(1.6)
#define DIR_EASE_SHIFT 3   // travel direction eased 1/8 per call

tCamera g_sCamera;
static fix16_t s_fLastX, s_fLastY;
static fix16_t s_fDirX, s_fDirY;   // smoothed unit travel direction

static WORD toQ14(fix16_t f) {
	return (WORD)(f >> 2);
}

void cameraFollow(fix16_t fX, fix16_t fY, WORD wDirHint, UBYTE isSnap) {
	fix16_t fTx = trigCos(wDirHint), fTy = trigSin(wDirHint);
	fix16_t fMx = fX - s_fLastX, fMy = fY - s_fLastY;
	if(!isSnap && (fMx | fMy)) {
		// direction of the movement since the last call
		WORD wDir = trigAtan2(fMy, fMx);
		fTx = trigCos(wDir);
		fTy = trigSin(wDir);
	}
	s_fLastX = fX;
	s_fLastY = fY;
	if(isSnap) {
		s_fDirX = fTx;
		s_fDirY = fTy;
	}
	else {
		s_fDirX += (fTx - s_fDirX) >> DIR_EASE_SHIFT;
		s_fDirY += (fTy - s_fDirY) >> DIR_EASE_SHIFT;
	}
	tCamera *c = &g_sCamera;
	c->fX = fX - fix16_mul(CAM_BACK, s_fDirX);
	c->fY = fY + CAM_UP - fix16_mul(CAM_BACK, s_fDirY);
	c->fZ = CAM_SIDE;

	// look direction (target - camera)
	fix16_t fDx = fix16_mul(CAM_LEAD + CAM_BACK, s_fDirX);
	fix16_t fDy = fix16_mul(CAM_LEAD + CAM_BACK, s_fDirY) - CAM_UP;
	fix16_t fDz = -CAM_SIDE;
	c->wYaw = trigAtan2(-fDz, fDx);
	fix16_t fHor = fix16_sqrt(fix16_mul(fDx, fDx) + fix16_mul(fDz, fDz));
	c->wPitch = trigAtan2(fDy, fHor);

	fix16_t fSy = trigSin(c->wYaw), fCy = trigCos(c->wYaw);
	fix16_t fSp = trigSin(c->wPitch), fCp = trigCos(c->wPitch);
	// right = (sy, 0, cy), up = (-cy sp, cp, sy sp), fwd = (cp cy, sp, -cp sy)
	c->wR0 = toQ14(fSy);
	c->wR2 = toQ14(fCy);
	c->wU0 = toQ14(-fix16_mul(fCy, fSp));
	c->wU1 = toQ14(fCp);
	c->wU2 = toQ14(fix16_mul(fSy, fSp));
	c->wF0 = toQ14(fix16_mul(fCp, fCy));
	c->wF1 = toQ14(fSp);
	c->wF2 = toQ14(-fix16_mul(fCp, fSy));
	// horizon: a horizontal ray straight ahead -> y = cy + focal * tan(pitch)
	fix16_t fTan = fix16_div(fSp, fCp);
	c->wHorizon = CAM_SCREEN_CY + (WORD)(fix16_mul(fTan, fix16_from_int(CAM_FOCAL)) >> 16);
}
