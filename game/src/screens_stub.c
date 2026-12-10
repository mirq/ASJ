/* ASJ - TEMPORARY: screens not built yet (removed as they arrive) */
#include "screens.h"
#include "lang.h"
static void stubEnter(void) { uiClear(); uiTitle("..."); uiFooter(S(STR_FOOTER_NAV)); }
static void stubLoop(void) { tUiEv e = uiPoll(); if(e == UI_OK || e == UI_BACK) screenPop(); }
const tScreen g_sScreenCareerStart = {.cbEnter = stubEnter, .cbLoop = stubLoop};
const tScreen g_sScreenCompSetup = {.cbEnter = stubEnter, .cbLoop = stubLoop};
const tScreen g_sScreenTeamSetup = {.cbEnter = stubEnter, .cbLoop = stubLoop};
const tScreen g_sScreenReplays = {.cbEnter = stubEnter, .cbLoop = stubLoop};
const tScreen g_sScreenRecords = {.cbEnter = stubEnter, .cbLoop = stubLoop};
