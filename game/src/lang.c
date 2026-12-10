/* ASJ - language tables */
#include "lang.h"
#include <ace/managers/memory.h>
#include "fileio.h"
#include "binio.h"

tLang g_eLang = LANG_EN;

static UBYTE *s_pData;      // whole file
static ULONG s_ulDataSize;
static const UBYTE *s_pBlob;
static const UBYTE *s_pOffs;
static UWORD s_uwCount;

static const char *s_pFiles[LANG_COUNT] = {
	"data/lang_en.dat", "data/lang_pl.dat", "data/lang_de.dat"
};
// native names, Latin-2: "POLSKI", "DEUTSCH"
static const char *s_pNames[LANG_COUNT] = {"ENGLISH", "POLSKI", "DEUTSCH"};

const char *langName(tLang eLang) {
	return eLang < LANG_COUNT ? s_pNames[eLang] : "?";
}

void langFree(void) {
	if(s_pData) {
		memFree(s_pData, s_ulDataSize);
		s_pData = 0;
		s_uwCount = 0;
	}
}

UBYTE langLoad(tLang eLang) {
	if(eLang >= LANG_COUNT) {
		return 0;
	}
	ULONG ulSize = 0;
	UBYTE *pData = fileioLoad(s_pFiles[eLang], &ulSize);
	if(!pData) {
		return 0;
	}
	const UBYTE *p = pData;
	UBYTE isOk = ulSize > 12 && p[0] == 'A' && p[1] == 'S' && p[2] == 'J' && p[3] == 'L';
	p += 4;
	UWORD uwVer = isOk ? binGetU16(&p) : 0;
	UWORD uwCount = isOk ? binGetU16(&p) : 0;
	ULONG ulBlob = isOk ? binGetU32(&p) : 0;
	if(
		!isOk || uwVer != LANG_FILE_VERSION || uwCount != STR_COUNT || !ulBlob ||
		12 + (ULONG)uwCount * 2 + ulBlob != ulSize
	) {
		memFree(pData, ulSize);
		return 0;
	}
	// every offset inside the blob, the blob NUL-terminated, every string
	// at most LANG_STR_MAX bytes (callers format into fixed buffers)
	const UBYTE *pBlob = p + uwCount * 2;
	if(pBlob[ulBlob - 1]) {
		isOk = 0;
	}
	for(UWORD i = 0; isOk && i < uwCount; ++i) {
		ULONG ulOff = (p[i * 2] << 8) | p[i * 2 + 1];
		if(ulOff >= ulBlob) {
			isOk = 0;
			break;
		}
		ULONG ulLen = 0;
		while(pBlob[ulOff + ulLen]) {
			++ulLen;
		}
		if(ulLen > LANG_STR_MAX) {
			isOk = 0;
		}
	}
	if(!isOk) {
		memFree(pData, ulSize);
		return 0;
	}
	langFree();
	s_pData = pData;
	s_ulDataSize = ulSize;
	s_pOffs = p;
	s_pBlob = p + uwCount * 2;
	s_uwCount = uwCount;
	g_eLang = eLang;
	return 1;
}

const char *langGet(tStrId eId) {
	if((UWORD)eId >= s_uwCount) {
		return "?";
	}
	const UBYTE *p = s_pOffs + eId * 2;
	return (const char *)s_pBlob + ((p[0] << 8) | p[1]);
}

char *textFormat(char *pDst, UWORD uwSize, const char *szFmt,
	const char *a0, const char *a1, const char *a2, const char *a3
) {
	const char *pArgs[4] = {a0, a1, a2, a3};
	char *d = pDst;
	char *pEnd = pDst + uwSize - 1;
	for(const char *s = szFmt; *s && d < pEnd; ++s) {
		if(s[0] == '{' && s[1] >= '0' && s[1] <= '3' && s[2] == '}') {
			const char *a = pArgs[s[1] - '0'];
			while(a && *a && d < pEnd) {
				*d++ = *a++;
			}
			s += 2;
		}
		else {
			*d++ = *s;
		}
	}
	*d = '\0';
	return d;
}
