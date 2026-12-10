/* ASJ - whole-file load / save.
 * ACE's disk files take the OS AND hand the blitter to it for the whole
 * open..close when opened "uninterrupted" (Kickstart 1.3's trackdisk
 * decodes MFM with the blitter). Directory calls (dir.c) only take the OS,
 * so they get the blitter hand-off here. */
#include "fileio.h"
#include <ace/managers/system.h>
#include <ace/managers/memory.h>
#include <ace/utils/disk_file.h>
#include <ace/utils/file.h>
#include <ace/utils/dir.h>

#define CHUNK 256   // < ACE's 512 byte buffer: fileWriteBytes returns bytes

static void osEnter(void) {
	systemUse();
	systemReleaseBlitterToOs();
}

static void osLeave(void) {
	systemGetBlitterFromOs();
	systemUnuse();
}

UBYTE *fileioLoad(const char *szPath, ULONG *pSize) {
	*pSize = 0;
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
	return pData;
}

ULONG fileioLoadInto(const char *szPath, UBYTE *pDst, ULONG ulMax) {
	ULONG ulRead = 0;
	tFile *pFile = diskFileOpen(szPath, DISK_FILE_MODE_READ, 1);
	if(pFile) {
		LONG lSize = fileGetSize(pFile);
		if(lSize > 0 && (ULONG)lSize <= ulMax) {
			ulRead = fileReadBytes(pFile, pDst, lSize);
			if(ulRead != (ULONG)lSize) {
				ulRead = 0;
			}
		}
		fileClose(pFile);
	}
	return ulRead;
}

UBYTE fileioSave(const char *szPath, const UBYTE *pSrc, ULONG ulSize) {
	tFile *pFile = diskFileOpen(szPath, DISK_FILE_MODE_WRITE, 1);
	if(!pFile) {
		return 0;
	}
	for(ULONG ulPos = 0; ulPos < ulSize; ulPos += CHUNK) {
		ULONG ulLen = ulSize - ulPos < CHUNK ? ulSize - ulPos : CHUNK;
		fileWriteBytes(pFile, pSrc + ulPos, ulLen);
	}
	fileClose(pFile);
	// ACE does not report the final flush: read the file back and compare
	pFile = diskFileOpen(szPath, DISK_FILE_MODE_READ, 1);
	if(!pFile) {
		return 0;
	}
	UBYTE isOk = fileGetSize(pFile) == (LONG)ulSize;
	UBYTE pChunk[CHUNK];
	for(ULONG ulPos = 0; isOk && ulPos < ulSize; ulPos += CHUNK) {
		ULONG ulLen = ulSize - ulPos < CHUNK ? ulSize - ulPos : CHUNK;
		if(fileReadBytes(pFile, pChunk, ulLen) != ulLen) {
			isOk = 0;
			break;
		}
		for(UWORD i = 0; i < ulLen; ++i) {
			if(pChunk[i] != pSrc[ulPos + i]) {
				isOk = 0;
				break;
			}
		}
	}
	fileClose(pFile);
	return isOk;
}

UBYTE fileioDelete(const char *szPath) {
	return diskFileDelete(szPath);
}

UBYTE fileioExists(const char *szPath) {
	return diskFileExists(szPath);
}

UBYTE fileioMakeDir(const char *szPath) {
	osEnter();
	UBYTE isOk = dirExists(szPath) || dirCreate(szPath);
	osLeave();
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
	osEnter();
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
	osLeave();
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
