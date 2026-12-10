/* ASJ - roster helpers (data in roster_data.c) */
#include "roster.h"

UBYTE rosterNationByCode(const char *szCode) {
	for(UBYTE i = 0; i < g_ubNationCount; ++i) {
		const char *a = g_pNations[i].szCode;
		UBYTE n = 0;
		while(n < 3 && a[n] == szCode[n]) {
			++n;
		}
		if(n == 3) {
			return i;
		}
	}
	return 0xFF;
}

static UBYTE copyStr(char *szOut, UBYTE ubPos, const char *szSrc) {
	while(*szSrc && ubPos < NAME_LEN - 1) {
		szOut[ubPos++] = *szSrc++;
	}
	return ubPos;
}

void rosterNameFormat(char *szOut, UWORD uwFirst, UWORD uwLast) {
	UBYTE ubPos = 0;
	if(uwFirst == NAME_ROSTER) {
		if(uwLast < g_uwRosterCount) {
			ubPos = copyStr(szOut, 0, g_pRoster[uwLast].szName);
		}
	}
	else if(uwFirst < g_uwFirstNameCount && uwLast < g_uwLastNameCount) {
		ubPos = copyStr(szOut, 0, g_pFirstNames[uwFirst]);
		szOut[ubPos++] = ' ';
		ubPos = copyStr(szOut, ubPos, g_pLastNames[uwLast]);
	}
	szOut[ubPos] = 0;
}
