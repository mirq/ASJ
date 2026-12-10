/* ASJ - results panel drawn over the frozen game view */
#ifndef _ASJ_RESULTS_H_
#define _ASJ_RESULTS_H_

#include "jumper.h"
#include "scoring.h"

// Panel rectangle in screen coordinates (game viewport): the jumper sprite
// is cut off above its bottom edge while it shows (jumper_gfx.c)
#define RESULTS_PANEL_X0 48
#define RESULTS_PANEL_X1 272
#define RESULTS_PANEL_Y1 106

void resultsCreate(void);
void resultsDestroy(void);

// Draws the panel on BOTH pages of the game buffer (call in vertical blank)
void resultsDraw(const tJumper *pJ, const tJumpScore *pScore, UBYTE isFreePlay);

#endif // _ASJ_RESULTS_H_
