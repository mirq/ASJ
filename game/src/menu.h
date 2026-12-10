/* ASJ - the menu state: the UI view (ui.h) and a stack of screens. The
 * jump state is pushed on top of it (menuRunJump) and pops back here. */
#ifndef _ASJ_MENU_H_
#define _ASJ_MENU_H_

#include <ace/types.h>
#include "ui.h"

typedef struct tScreen {
	void (*cbEnter)(void);   // first show: set up + draw everything
	void (*cbLoop)(void);    // per frame: uiPoll() + partial redraws
	void (*cbResume)(void);  // back from a child screen / a jump (0 = cbEnter)
	void (*cbLeave)(void);   // popped / replaced (may be 0)
} tScreen;

void screenPush(const tScreen *pScreen);
void screenPop(void);                      // back to the previous screen
void screenReplace(const tScreen *pScreen);
void screenPopAll(void);                   // back to the main menu
// Shows the outcome of a jump: g_sJumpSetup must be filled. The current
// screen's cbResume runs when the jump state pops (g_sJumpOutcome).
void menuRunJump(void);

// Message box over the current screen (any button closes it; the screen
// is redrawn after). 0-terminated text, wrapped.
void menuMessage(const char *szTitle, const char *szText);

void gsMenuCreate(void);
void gsMenuLoop(void);
void gsMenuDestroy(void);
void gsMenuSuspend(void);
void gsMenuResume(void);

// Screens (screens_*.c)
extern const tScreen g_sScreenLanguage;
extern const tScreen g_sScreenMain;
extern const tScreen g_sScreenOptions;
extern const tScreen g_sScreenTraining;

#endif // _ASJ_MENU_H_
