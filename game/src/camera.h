/* ASJ - fake-3D chase camera.
 * World: fix16 metres, x along the hill, y UP, z lateral (track centre z = 0,
 * the camera stands on the +z side). Physics stays 2D (x, y).
 * The camera sits beside and a bit above the jumper, looks a few metres
 * ahead of him along his (smoothed) direction of travel: fixed side angle
 * (~80 deg off the travel direction), pitch follows the flight path, no
 * roll. Framing set with the user 2026-12-09, 9 m beside him
 * (tools/proto_chase.py CAM_BACK/CAM_UP/CAM_SIDE/CAM_LEAD - keep both in sync).
 *
 * Camera space: WORD units of 1/32 m (CAM_SHIFT), X right, Y up, Z forward.
 * Basis vectors are Q14 WORDs, so one coordinate = 2-3 muls.w. Projection
 * = one divs.w per screen coordinate. */
#ifndef _ASJ_CAMERA_H_
#define _ASJ_CAMERA_H_

#include "fastfix.h"
#include <ace/types.h>
#include "game.h"

#define CAM_SHIFT 11                 // fix16 >> 11 = 1/32 m units
#define CAM_UNIT 32                  // camera units per metre
#define CAM_FOCAL 200                // px (~77 deg horizontal field of view)
#define CAM_NEAR (CAM_UNIT * 1)      // 1 m near plane
#define CAM_SCREEN_CX (GAME_WIDTH / 2)
#define CAM_SCREEN_CY (GAME_HEIGHT / 2)
#define CAM_SCREEN_FAR 8000          // "very far off screen" coordinate

typedef struct tCamera {
	fix16_t fX, fY, fZ;              // camera position (world)
	WORD wR0, wR2;                   // right = (wR0, 0, wR2), Q14
	WORD wU0, wU1, wU2;              // up, Q14
	WORD wF0, wF1, wF2;              // forward, Q14
	WORD wHorizon;                   // screen row of the horizon (may be off screen)
	WORD wYaw, wPitch;               // turn units (trig.h)
} tCamera;

typedef struct tCamPt {
	WORD wX, wY, wZ;                 // camera space, 1/32 m
} tCamPt;

extern tCamera g_sCamera;

// Follows the jumper at (fX, fY). Travel direction is taken from his
// movement between calls and smoothed; isSnap = 1 jumps straight to the
// framing (new jump), wDirHint = direction to use until he moves.
void cameraFollow(fix16_t fX, fix16_t fY, WORD wDirHint, UBYTE isSnap);

static inline WORD camClampW(LONG l) {
	if(l > 32767) {
		return 32767;
	}
	if(l < -32767) {
		return -32767;
	}
	return (WORD)l;
}

// World point -> camera space (8 muls.w)
static inline void cameraToCam(fix16_t fX, fix16_t fY, fix16_t fZ, tCamPt *pOut) {
	const tCamera *c = &g_sCamera;
	WORD wDx = camClampW((fX - c->fX) >> CAM_SHIFT);
	WORD wDy = camClampW((fY - c->fY) >> CAM_SHIFT);
	WORD wDz = camClampW((fZ - c->fZ) >> CAM_SHIFT);
	pOut->wX = (WORD)((fixMulS16(wDx, c->wR0) + fixMulS16(wDz, c->wR2)) >> 14);
	pOut->wY = (WORD)((fixMulS16(wDx, c->wU0) + fixMulS16(wDy, c->wU1) + fixMulS16(wDz, c->wU2)) >> 14);
	pOut->wZ = (WORD)((fixMulS16(wDx, c->wF0) + fixMulS16(wDy, c->wF1) + fixMulS16(wDz, c->wF2)) >> 14);
}

// Camera-space point moved by wDz (1/32 m) along world z (3 muls.w): the
// track edges, fences and mark ends from one centre-line projection
static inline void cameraOffsetZ(const tCamPt *pIn, WORD wDz, tCamPt *pOut) {
	const tCamera *c = &g_sCamera;
	pOut->wX = pIn->wX + (WORD)(fixMulS16(wDz, c->wR2) >> 14);
	pOut->wY = pIn->wY + (WORD)(fixMulS16(wDz, c->wU2) >> 14);
	pOut->wZ = pIn->wZ + (WORD)(fixMulS16(wDz, c->wF2) >> 14);
}

// ... moved by wDx (1/32 m) along world x (3 muls.w)
static inline void cameraOffsetX(const tCamPt *pIn, WORD wDx, tCamPt *pOut) {
	const tCamera *c = &g_sCamera;
	pOut->wX = pIn->wX + (WORD)(fixMulS16(wDx, c->wR0) >> 14);
	pOut->wY = pIn->wY + (WORD)(fixMulS16(wDx, c->wU0) >> 14);
	pOut->wZ = pIn->wZ + (WORD)(fixMulS16(wDx, c->wF0) >> 14);
}

// ... moved by wDy (1/32 m) along world y (2 muls.w)
static inline void cameraOffsetY(const tCamPt *pIn, WORD wDy, tCamPt *pOut) {
	const tCamera *c = &g_sCamera;
	pOut->wX = pIn->wX;
	pOut->wY = pIn->wY + (WORD)(fixMulS16(wDy, c->wU1) >> 14);
	pOut->wZ = pIn->wZ + (WORD)(fixMulS16(wDy, c->wF1) >> 14);
}

// One screen coordinate: c + v * FOCAL / z, clamped far off screen when the
// quotient would not fit divs.w
static inline WORD camDivCoord(WORD wV, WORD wZ) {
	WORD wAbs = wV < 0 ? -wV : wV;
	if(fixMulS16(wZ, 160) <= wAbs) {
		return wV < 0 ? -CAM_SCREEN_FAR : CAM_SCREEN_FAR;
	}
	return fixDivS16(fixMulS16(wV, CAM_FOCAL), wZ);
}

// Camera-space point -> screen pixel; 0 if in front of the near plane
static inline UBYTE cameraProject(const tCamPt *p, WORD *pX, WORD *pY) {
	if(p->wZ < CAM_NEAR) {
		return 0;
	}
	*pX = CAM_SCREEN_CX + camDivCoord(p->wX, p->wZ);
	*pY = CAM_SCREEN_CY - camDivCoord(p->wY, p->wZ);
	return 1;
}

// World point straight to the screen
static inline UBYTE cameraWorldToScreen(fix16_t fX, fix16_t fY, fix16_t fZ, WORD *pX, WORD *pY) {
	tCamPt sP;
	cameraToCam(fX, fY, fZ, &sP);
	return cameraProject(&sP, pX, pY);
}

#endif // _ASJ_CAMERA_H_
