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
