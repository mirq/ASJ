/* ASJ - player input */
#include "input.h"
#include <ace/managers/key.h>
#include <ace/managers/mouse.h>
#include <ace/managers/joy.h>
#include "trig.h"

#define MOUSE_CENTER_X 160
#define MOUSE_CENTER_Y 128
// Held Q/A or joystick (port 2) down/up: lean per PHYSICS STEP, so it
// does not depend on the frame rate. 0.6 deg/step (30 deg/s) beats the
// pitch instability (~0.4 deg/step at 15 deg off the optimum); 1.2 tipped
// the jumper over within half a second of holding. Was 8 units per loop
// (~0.35 deg/step at 25 fps): too weak to steer with.
#define KEY_LEAN_STEP 7 // turn units, ~0.6 deg
// Smoothed balance: mouse counts (1 count = 1 turn unit, ~0.09 deg) go into
// a pool, each physics step takes 1/LEAN_EASE_DIV of it, at most
// LEAN_STEP_MAX. A flick no longer snaps the body over in one frame and a
// 2-step loop (25 fps) applies the lean over both steps, not the first.
#define LEAN_EASE_DIV 4
#define LEAN_STEP_MAX ANGLE_DEG(2)
#define LEAN_POOL_MAX ANGLE_DEG(20)

static WORD s_wLeanPool;

void inputCreate(void) {
	mouseSetBounds(MOUSE_PORT_1, 0, 0, 319, 255);
	mouseSetPosition(MOUSE_PORT_1, MOUSE_CENTER_X, MOUSE_CENTER_Y);
}

void inputDestroy(void) {
}

void inputPoll(tJumpInput *pIn) {
	pIn->ubPressed = 0;
	if(mouseUse(MOUSE_PORT_1, MOUSE_LMB) || keyUse(KEY_Z)) {
		pIn->ubPressed |= JUMP_BTN_L;
	}
	if(mouseUse(MOUSE_PORT_1, MOUSE_RMB) || keyUse(KEY_X)) {
		pIn->ubPressed |= JUMP_BTN_R;
	}
	// mouse forward (up, dy < 0) = lean back = nose up = positive lean
	// (user 2026-12-09: the other way round felt inverted)
	WORD wDy = MOUSE_CENTER_Y - (WORD)mouseGetY(MOUSE_PORT_1);
	mouseSetPosition(MOUSE_PORT_1, MOUSE_CENTER_X, MOUSE_CENTER_Y);
	LONG lPool = (LONG)s_wLeanPool + wDy;
	if(lPool > LEAN_POOL_MAX) lPool = LEAN_POOL_MAX;
	if(lPool < -LEAN_POOL_MAX) lPool = -LEAN_POOL_MAX;
	s_wLeanPool = (WORD)lPool;
	pIn->wLean = 0; // applied per physics step: inputLeanStep()
}

WORD inputLeanStep(void) {
	// digital lean, same sense as the mouse: Q / joystick up = lean back
	// (nose up), A / joystick down = lean forward
	WORD wKey = 0;
	if(keyCheck(KEY_Q) || joyCheck(JOY1_UP)) {
		wKey += KEY_LEAN_STEP;
	}
	if(keyCheck(KEY_A) || joyCheck(JOY1_DOWN)) {
		wKey -= KEY_LEAN_STEP;
	}
	WORD wTake = s_wLeanPool / LEAN_EASE_DIV;
	if(!wTake) {
		wTake = s_wLeanPool; // the last few counts
	}
	if(wTake > LEAN_STEP_MAX) wTake = LEAN_STEP_MAX;
	if(wTake < -LEAN_STEP_MAX) wTake = -LEAN_STEP_MAX;
	s_wLeanPool -= wTake;
	return wTake + wKey;
}

void inputLeanReset(void) {
	s_wLeanPool = 0;
}

UBYTE inputAnyPressed(const tJumpInput *pIn) {
	return pIn->ubPressed || keyUse(KEY_RETURN) || keyUse(KEY_SPACE);
}
