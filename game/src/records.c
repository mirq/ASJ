/* ASJ - hill records */
#include "records.h"
#include "binio.h"
#include "fileio.h"

#define RECORDS_PATH "records.dat"
#define RECORDS_VERSION 1
#define RECORD_BYTES (4 + RECORDS_NAME_LEN + 1)
#define FILE_BYTES (4 + 2 + RECORDS_HILLS * RECORD_BYTES + 4)

tRecordEntry g_pRecords[RECORDS_HILLS];

void recordsLoad(void) {
	UBYTE pBuf[FILE_BYTES];
	for(UBYTE i = 0; i < RECORDS_HILLS; ++i) {
		g_pRecords[i].fDistance = 0;
		g_pRecords[i].szName[0] = '\0';
		g_pRecords[i].ubMode = 0;
	}
	ULONG ulSize = fileioLoadInto(RECORDS_PATH, pBuf, sizeof(pBuf));
	if(ulSize != FILE_BYTES || pBuf[0] != 'A' || pBuf[1] != 'S' || pBuf[2] != 'J' || pBuf[3] != 'H') {
		return;
	}
	const UBYTE *p = pBuf + FILE_BYTES - 4;
	if(binGetU32(&p) != binChecksum(pBuf, FILE_BYTES - 4)) {
		return;
	}
	p = pBuf + 4;
	if(binGetU16(&p) != RECORDS_VERSION) {
		return;
	}
	for(UBYTE i = 0; i < RECORDS_HILLS; ++i) {
		g_pRecords[i].fDistance = binGetS32(&p);
		binGetBytes(&p, g_pRecords[i].szName, RECORDS_NAME_LEN);
		g_pRecords[i].szName[RECORDS_NAME_LEN - 1] = '\0';
		g_pRecords[i].ubMode = binGetU8(&p);
	}
}

UBYTE recordsSave(void) {
	UBYTE pBuf[FILE_BYTES];
	UBYTE *p = binPutBytes(pBuf, "ASJH", 4);
	p = binPutU16(p, RECORDS_VERSION);
	for(UBYTE i = 0; i < RECORDS_HILLS; ++i) {
		p = binPutS32(p, g_pRecords[i].fDistance);
		p = binPutBytes(p, g_pRecords[i].szName, RECORDS_NAME_LEN);
		p = binPutU8(p, g_pRecords[i].ubMode);
	}
	binPutU32(p, binChecksum(pBuf, FILE_BYTES - 4));
	return fileioSave(RECORDS_PATH, pBuf, FILE_BYTES);
}

UBYTE recordsCheck(UBYTE ubHill, fix16_t fDistance, const char *szName, UBYTE ubMode) {
	if(ubHill >= RECORDS_HILLS || fDistance <= g_pRecords[ubHill].fDistance) {
		return 0;
	}
	tRecordEntry *pR = &g_pRecords[ubHill];
	pR->fDistance = fDistance;
	UBYTE i = 0;
	for(; i < RECORDS_NAME_LEN - 1 && szName && szName[i]; ++i) {
		pR->szName[i] = szName[i];
	}
	pR->szName[i] = '\0';
	pR->ubMode = ubMode;
	return 1;
}
