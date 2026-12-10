/* ASJ - helpers shared by the screens */
#include "screens.h"
#include "lang.h"
#include "text.h"

static const tStrId s_pDirNames[WIND_DIR_COUNT] = {
	STR_WIND_HEAD, STR_WIND_TAIL, STR_WIND_VARIABLE, STR_WIND_RANDOM,
};
static const tStrId s_pGustNames[WIND_GUST_COUNT] = {
	STR_GUSTS_NONE, STR_GUSTS_LIGHT, STR_GUSTS_MEDIUM, STR_GUSTS_STRONG, STR_GUSTS_STORM,
};
// gust amplitude (m/s) and cross wind per gust level
static const fix16_t s_pGustVar[WIND_GUST_COUNT] = {
	0, F16(0.3), F16(0.7), F16(1.3), F16(2.4)
};
static const fix16_t s_pGustCross[WIND_GUST_COUNT] = {
	0, 0, F16(0.4), F16(1.0), F16(2.0)
};

const char *windDirName(UBYTE ubDir) {
	return S(s_pDirNames[ubDir < WIND_DIR_COUNT ? ubDir : 0]);
}

const char *windGustName(UBYTE ubGusts) {
	return S(s_pGustNames[ubGusts < WIND_GUST_COUNT ? ubGusts : 0]);
}

void windStrengthText(char *sz, UBYTE ubStrength) {
	char *p = textAppendUInt(sz, ubStrength / 2);
	p = textAppend(p, (ubStrength & 1) ? ".5 " : ".0 ");
	textAppend(p, "M/S");
}

void windSetupApply(UBYTE ubDir, UBYTE ubStrength, UBYTE ubGusts, tJumpSetup *pSetup) {
	tWindParams *pW = &pSetup->sWind;
	fix16_t fStrength = (fix16_t)ubStrength * F16(0.5);
	if(ubGusts >= WIND_GUST_COUNT) {
		ubGusts = 0;
	}
	pW->fVar = s_pGustVar[ubGusts];
	pW->fCross = s_pGustCross[ubGusts];
	pSetup->isRandomWind = 0;
	switch(ubDir) {
		case 0: pW->fMean = fStrength; break;              // head
		case 1: pW->fMean = -fStrength; break;             // tail
		case 2:                                            // variable: swings
			pW->fMean = 0;                                 // around 0 with the
			pW->fVar += fStrength;                         // strength as range
			break;
		default:                                           // random per jump,
			pW->fMean = 0;                                 // up to +-strength
			pSetup->isRandomWind = 1;
			pSetup->fRandomWindMax = fStrength;
			break;
	}
	pW->uwSeed = (UWORD)(pW->uwSeed * 25173 + 13849);
}
