/* ASJ - options file (game side of cfg.c) */
#include "cfg.h"
#include "fileio.h"
#include "hill.h"
#include "roster.h"

#define CFG_PATH "asj.cfg"

UBYTE cfgLoad(void) {
	UBYTE pBuf[CFG_BYTES + 4];
	ULONG ulSize = fileioLoadInto(CFG_PATH, pBuf, sizeof(pBuf));
	if(
		!cfgRead(&g_sConfig, pBuf, ulSize) ||
		g_sConfig.ubTrainHill >= g_ubHillCount || g_sConfig.ubNation >= g_ubNationCount
	) {
		// checksum-valid is not sane: indices are checked against the tables
		cfgDefaults(&g_sConfig);
		return 0;
	}
	g_sConfig.szName[CFG_NAME_LEN - 1] = '\0';
	return 1;
}

UBYTE cfgSave(void) {
	UBYTE pBuf[CFG_BYTES];
	cfgWrite(&g_sConfig, pBuf);
	return fileioSave(CFG_PATH, pBuf, CFG_BYTES);
}
