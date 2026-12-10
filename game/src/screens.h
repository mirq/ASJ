/* ASJ - screens shared between the menu files */
#ifndef _ASJ_SCREENS_H_
#define _ASJ_SCREENS_H_

#include "menu.h"
#include "jump_setup.h"

extern const tScreen g_sScreenCareerStart;
extern const tScreen g_sScreenCompSetup;
extern const tScreen g_sScreenTeamSetup;
extern const tScreen g_sScreenReplays;
extern const tScreen g_sScreenRecords;

// Wind settings (training, single / team competitions; user 2026-12-10:
// the strength must be adjustable): direction, strength 0..4 m/s in
// 0.5 steps, gustiness
#define WIND_DIR_COUNT 4        // head, tail, variable, random
#define WIND_STRENGTH_MAX 8     // x 0.5 m/s
#define WIND_GUST_COUNT 5       // none, light, medium, strong, storm
const char *windDirName(UBYTE ubDir);
const char *windGustName(UBYTE ubGusts);
void windStrengthText(char *sz, UBYTE ubStrength);
void windSetupApply(UBYTE ubDir, UBYTE ubStrength, UBYTE ubGusts, tJumpSetup *pSetup);

#endif // _ASJ_SCREENS_H_
