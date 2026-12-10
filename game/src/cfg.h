/* ASJ - options, stored in asj.cfg (big-endian, binio.h) */
#ifndef _ASJ_CFG_H_
#define _ASJ_CFG_H_

#include <ace/types.h>

#define CFG_NAME_LEN 20

typedef struct tConfig {
	UBYTE ubLang;        // tLang
	UBYTE ubGameSpeed;   // percent (jumper.h GAME_SPEED_*)
	UBYTE ubSfx;         // 0..10
	UBYTE isLangChosen;  // first start asks for the language
	UBYTE ubTrainAssists; // ASSIST_* last used in training
	UBYTE ubTrainHill;
	UBYTE ubTrainWind;   // wind direction (screens.h WIND_DIR_*)
	UBYTE ubTrainStrength; // x 0.5 m/s
	UBYTE ubTrainGusts;
	char szName[CFG_NAME_LEN];  // player profile (upper case Latin-2)
	UBYTE ubNation;             // index into g_pNations
} tConfig;

extern tConfig g_sConfig;

void cfgDefaults(tConfig *pCfg);
// Pure (de)serialisers: host-testable. Size of the image: CFG_BYTES.
#define CFG_BYTES 48
void cfgWrite(const tConfig *pCfg, UBYTE *pBuf);
UBYTE cfgRead(tConfig *pCfg, const UBYTE *pBuf, ULONG ulSize);

// File I/O (game only)
UBYTE cfgLoad(void);
UBYTE cfgSave(void);

#endif // _ASJ_CFG_H_
