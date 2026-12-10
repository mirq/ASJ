/* ASJ - the jump state: gate, inrun, takeoff, flight, landing, results */
#ifndef _ASJ_JUMP_H_
#define _ASJ_JUMP_H_

#include "jump_setup.h"

// The modes fill g_sJumpSetup before entering the jump state (or call
// jumpRestart while it runs); the session writes g_sJumpOutcome once the
// results panel is up (isDone = 1).
extern tJumpSetup g_sJumpSetup;
extern tJumpOutcome g_sJumpOutcome;

#include "replay.h"
extern tReplay g_sReplayRec;    // last recorded jump (any mode but replay)
extern tReplay g_sReplayPlay;   // source for JUMP_CONTROL_REPLAY
#define REPLAY_DIR "replays"
// One shared buffer for encoding / reading replay files (studio + save)
extern UBYTE g_pReplayFile[REPLAY_FILE_MAX];
UBYTE jumpSaveReplay(const tReplay *pR);         // file I/O
void jumpReplayPath(char *szPath, UWORD uwNum);  // replays/RNNN.RPL

// Starts a new jump from g_sJumpSetup (state must be running)
void jumpRestart(void);

// The state is pushed over the menu and popped back (ESC, or a click on
// the results outside free play). Its view, jumper cache (prewarm ~1.5 s)
// etc. are created on the first push and kept; freed here at exit.
void jumpShutdown(void);

void gsJumpCreate(void);
void gsJumpLoop(void);
void gsJumpDestroy(void);

#endif // _ASJ_JUMP_H_
