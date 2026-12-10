/* ASJ - player input: mouse port 1 (LMB/RMB + Y movement), keys Z = LMB,
 * X = RMB, Q/A = lean back/forward, joystick port 2 up/down = lean back /
 * forward (the arrow keys in FS-UAE), and the F2 autoplay bot. Mouse
 * forward = lean back (nose up). */
#ifndef _ASJ_INPUT_H_
#define _ASJ_INPUT_H_

#include "jumper.h"
#include "jumper_bot.h"

void inputCreate(void);
void inputDestroy(void);

// Samples devices once per frame into pIn. Mouse / Q-A lean goes into a
// smoothing pool (pIn->wLean = 0): take it per physics step with
// inputLeanStep(), drop it outside the flight with inputLeanReset()
void inputPoll(tJumpInput *pIn);
WORD inputLeanStep(void);
void inputLeanReset(void);

// 1 if any button / Return was pressed this frame (menus, results)
UBYTE inputAnyPressed(const tJumpInput *pIn);

#endif // _ASJ_INPUT_H_
