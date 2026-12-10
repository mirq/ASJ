/* ASJ - whole-file load / save */
#include "fileio.h"
#include <ace/managers/system.h>
#include <ace/managers/memory.h>
#include <ace/utils/disk_file.h>
#include <ace/utils/file.h>
#include <ace/utils/dir.h>

UBYTE *fileioLoad(const char *szPath, ULONG *pSize) {
	*pSize = 0;
	systemUse();
	UBYTE *pData = 0;
	tFile *pFile = diskFileOpen(szPath, DISK_FILE_MODE_READ, 1);
	if(pFile) {
		LONG lSize = fileGetSize(pFile);
		if(lSize > 0) {
			pData = memAllocFast(lSize);
			if(pData && fileReadBytes(pFile, pData, lSize) == (ULONG)lSize) {
				*pSize = lSize;
			}
			else if(pData) {
				memFree(pData, lSize);
				pData = 0;
			}
		}
		fileClose(pFile);
	}
	systemUnuse();
	return pData;
}

ULONG fileioLoadInto(const char *szPath, UBYTE *pDst, ULONG ulMax) {
	ULONG ulRead = 0;
	systemUse();
	tFile *pFile = diskFileOpen(szPath, DISK_FILE_MODE_READ, 1);
	if(pFile) {
		LONG lSize = fileGetSize(pFile);
		if(lSize > 0) {
			ulRead = fileReadBytes(pFile, pDst, (ULONG)lSize < ulMax ? (ULONG)lSize : ulMax);
		}
		fileClose(pFile);
	}
	systemUnuse();
	return ulRead;
}

UBYTE fileioSave(const char *szPath, const UBYTE *pSrc, ULONG ulSize) {
	UBYTE isOk = 0;
	systemUse();
	tFile *pFile = diskFileOpen(szPath, DISK_FILE_MODE_WRITE, 1);
	if(pFile) {
		isOk = fileWriteBytes(pFile, pSrc, ulSize) == ulSize;
		fileClose(pFile);
	}
	systemUnuse();
	return isOk;
}

UBYTE fileioDelete(const char *szPath) {
	systemUse();
	UBYTE isOk = diskFileDelete(szPath);
	systemUnuse();
	return isOk;
}

UBYTE fileioExists(const char *szPath) {
	systemUse();
	UBYTE isOk = diskFileExists(szPath);
	systemUnuse();
	return isOk;
}

UBYTE fileioMakeDir(const char *szPath) {
	systemUse();
	UBYTE isOk = dirExists(szPath) || dirCreate(szPath);
	systemUnuse();
	return isOk;
}

static UBYTE nameLess(const char *a, const char *b) {
	while(*a && *a == *b) {
		++a;
		++b;
	}
	return (UBYTE)*a < (UBYTE)*b;
}

UBYTE fileioListDir(const char *szPath, char pNames[][16], UBYTE ubMax) {
	UBYTE ubCount = 0;
	systemUse();
	tDir *pDir = dirExists(szPath) ? dirOpen(szPath) : 0;
	if(pDir) {
		char szName[32];
		while(ubCount < ubMax && dirRead(pDir, szName, sizeof(szName))) {
			UBYTE i = 0;
			for(; i < 15 && szName[i]; ++i) {
				pNames[ubCount][i] = szName[i];
			}
			pNames[ubCount][i] = '\0';
			++ubCount;
		}
		dirClose(pDir);
	}
	systemUnuse();
	// insertion sort (a few dozen names)
	for(UBYTE i = 1; i < ubCount; ++i) {
		char szTmp[16];
		for(UBYTE c = 0; c < 16; ++c) szTmp[c] = pNames[i][c];
		UBYTE j = i;
		while(j && nameLess(szTmp, pNames[j - 1])) {
			for(UBYTE c = 0; c < 16; ++c) pNames[j][c] = pNames[j - 1][c];
			--j;
		}
		for(UBYTE c = 0; c < 16; ++c) pNames[j][c] = szTmp[c];
	}
	return ubCount;
}
