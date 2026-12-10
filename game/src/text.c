/* ASJ - tiny string formatting */
#include "text.h"
#include "fastfix.h"

char *textAppend(char *p, const char *s) {
	while(*s) {
		*p++ = *s++;
	}
	*p = '\0';
	return p;
}

char *textAppendUInt(char *p, ULONG ulVal) {
	char szTmp[11];
	UBYTE i = 0;
	// 32-bit / and % are libgcc calls (~700 cycles each on a 68000); the
	// hardware divu.w (quotient < 65536) handles anything below 655360
	while(ulVal >= 655360) {
		szTmp[i++] = '0' + (ulVal % 10);
		ulVal /= 10;
	}
	do {
		ULONG ulQR = fixDivU16(ulVal, 10);
		szTmp[i++] = '0' + (UBYTE)(ulQR >> 16);
		ulVal = ulQR & 0xFFFF;
	} while(ulVal);
	while(i) {
		*p++ = szTmp[--i];
	}
	*p = '\0';
	return p;
}

char *textAppendFix1(char *p, fix16_t fVal, UBYTE isSigned) {
	if(fVal < 0) {
		*p++ = '-';
		fVal = -fVal;
	}
	else if(isSigned) {
		*p++ = '+';
	}
	// round to 0.1
	ULONG ulTenths = ((ULONG)fVal * 10 + 0x8000) >> 16;
	ULONG ulQR = ulTenths < 655360 ? fixDivU16(ulTenths, 10) : ((ulTenths % 10) << 16) | (ulTenths / 10);
	p = textAppendUInt(p, ulQR & 0xFFFF);
	*p++ = '.';
	*p++ = '0' + (UBYTE)(ulQR >> 16);
	*p = '\0';
	return p;
}

char *textAppendHalf(char *p, UWORD uwHalf) {
	p = textAppendUInt(p, uwHalf / 2);
	*p++ = '.';
	*p++ = (uwHalf & 1) ? '5' : '0';
	*p = '\0';
	return p;
}

void textSanitize(char *sz) {
	for(; *sz; ++sz) {
		char c = *sz;
		UBYTE isOk = (
			(c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= ':') ||
			c == ' ' || c == '!' || c == '(' || c == ')' || c == '+' || c == '-' ||
			c == '.' || c == '/' || c == '<' || c == '>' || c == '_'
		);
		if(!isOk) {
			*sz = ' ';
		}
	}
}
