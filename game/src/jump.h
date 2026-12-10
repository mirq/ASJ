/* ASJ - the jump state: gate, inrun, takeoff, flight, landing, results */
#ifndef _ASJ_JUMP_H_
#define _ASJ_JUMP_H_

#include "jump_setup.h"

// The modes fill g_sJumpSetup before entering the jump state (or call
// jumpRestart while it runs); the session writes g_sJumpOutcome once the
// results panel is up (isDone = 1).
extern tJumpSetup g_sJumpSetup;
extern tJumpOutcome g_sJumpOutcome;

// Starts a new jump from g_sJumpSetup (state must be running)
void jumpRestart(void);

void gsJumpCreate(void);
void gsJumpLoop(void);
void gsJumpDestroy(void);

#endif // _ASJ_JUMP_H_
