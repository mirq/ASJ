/* ASJ - HUD viewport (bottom strip): speed, wind, distance, debug timings */
#ifndef _ASJ_HUD_H_
#define _ASJ_HUD_H_

#include <ace/utils/extview.h>
#include "fastfix.h"

void hudCreate(tView *pView);
void hudDestroy(void);

// The bottom viewport: wait for ITS end, so the beam is in vertical blank
tVPort *hudGetVPort(void);

// Wind indicator: arrow (+ = headwind, blows against the jump direction,
// points left) with the length scaled by the strength. Redraws on change.
void hudSetWind(fix16_t fWind);

// Sets a HUD text field; redraws only when the text changed
void hudSetText(UBYTE ubField, const char *szText);

// Timing / balance meter in place of the MID text (x 92..251, rows 3..9):
// a thin base line, a zone (dim), a perfect zone (accent) and the needle
// (white); positions in meter pixels 0..HUD_METER_W-1, lo > hi = no zone.
// ubIsOn 0 hides it and lets the MID text back. Redraws on change only.
#define HUD_METER_W 160
typedef struct tHudMeter {
	UBYTE ubIsOn;
	WORD wNeedle;
	WORD wZoneLo, wZoneHi;     // dim zone
	WORD wBestLo, wBestHi;     // accent zone
} tHudMeter;
void hudSetMeter(const tHudMeter *pMeter);

#define HUD_FIELD_LEFT 0
#define HUD_FIELD_MID 1
#define HUD_FIELD_RIGHT 2
#define HUD_FIELD_DEBUG 3
#define HUD_FIELD_COUNT 4

#endif // _ASJ_HUD_H_
