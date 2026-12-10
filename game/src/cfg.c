/* ASJ - options */
#include "cfg.h"
#include "binio.h"

#define CFG_VERSION 3

tConfig g_sConfig;

void cfgDefaults(tConfig *pCfg) {
	pCfg->ubLang = 0;
	pCfg->ubGameSpeed = 70;
	pCfg->ubSfx = 8;
	pCfg->isLangChosen = 0;
	pCfg->ubTrainAssists = 0x0F;
	pCfg->ubTrainHill = 3;
	pCfg->ubTrainWind = 2;
	pCfg->ubTrainStrength = 2;
	pCfg->ubTrainGusts = 1;
	const char *szDef = "PLAYER";
	UBYTE i = 0;
	for(; szDef[i]; ++i) {
		pCfg->szName[i] = szDef[i];
	}
	pCfg->szName[i] = '\0';
	pCfg->ubNation = 0;
}

void cfgWrite(const tConfig *pCfg, UBYTE *pBuf) {
	UBYTE *p = pBuf;
	p = binPutBytes(p, "ASJC", 4);
	p = binPutU16(p, CFG_VERSION);
	p = binPutU8(p, pCfg->ubLang);
	p = binPutU8(p, pCfg->ubGameSpeed);
	p = binPutU8(p, pCfg->ubSfx);
	p = binPutU8(p, pCfg->isLangChosen);
	p = binPutU8(p, pCfg->ubTrainAssists);
	p = binPutU8(p, pCfg->ubTrainHill);
	p = binPutU8(p, pCfg->ubTrainWind);
	p = binPutU8(p, pCfg->ubTrainStrength);
	p = binPutU8(p, pCfg->ubTrainGusts);
	p = binPutBytes(p, pCfg->szName, CFG_NAME_LEN);
	p = binPutU8(p, pCfg->ubNation);
	while(p < pBuf + CFG_BYTES - 4) {
		*p++ = 0;
	}
	binPutU32(p, binChecksum(pBuf, CFG_BYTES - 4));
}

UBYTE cfgRead(tConfig *pCfg, const UBYTE *pBuf, ULONG ulSize) {
	if(ulSize != CFG_BYTES || pBuf[0] != 'A' || pBuf[1] != 'S' || pBuf[2] != 'J' || pBuf[3] != 'C') {
		return 0;
	}
	const UBYTE *p = pBuf + CFG_BYTES - 4;
	if(binGetU32(&p) != binChecksum(pBuf, CFG_BYTES - 4)) {
		return 0;
	}
	p = pBuf + 4;
	if(binGetU16(&p) != CFG_VERSION) {
		return 0;
	}
	tConfig s;
	s.ubLang = binGetU8(&p);
	s.ubGameSpeed = binGetU8(&p);
	s.ubSfx = binGetU8(&p);
	s.isLangChosen = binGetU8(&p);
	s.ubTrainAssists = binGetU8(&p);
	s.ubTrainHill = binGetU8(&p);
	s.ubTrainWind = binGetU8(&p);
	s.ubTrainStrength = binGetU8(&p);
	s.ubTrainGusts = binGetU8(&p);
	binGetBytes(&p, s.szName, CFG_NAME_LEN);
	s.szName[CFG_NAME_LEN - 1] = '\0';
	s.ubNation = binGetU8(&p);
	if(s.ubTrainWind > 3 || s.ubTrainStrength > 8 || s.ubTrainGusts > 4 || s.ubLang > 2 || s.ubGameSpeed < 30 || s.ubGameSpeed > 100 || s.ubSfx > 10) {
		return 0;
	}
	*pCfg = s;
	return 1;
}
