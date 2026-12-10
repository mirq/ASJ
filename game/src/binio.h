/* ASJ - big-endian byte-wise access for every file the game reads or
 * writes (saves, replays, language tables, roster). Never write or read
 * whole structs: host tools run on little-endian x86 and must produce /
 * read exactly the same bytes, and struct padding differs between
 * compilers. Pure inline helpers: builds on the Amiga and on the host. */
#ifndef _ASJ_BINIO_H_
#define _ASJ_BINIO_H_

#include <ace/types.h>

// Write cursor: helpers advance p and return it
static inline UBYTE *binPutU8(UBYTE *p, UBYTE v) {
	*p++ = v;
	return p;
}

static inline UBYTE *binPutU16(UBYTE *p, UWORD v) {
	*p++ = (UBYTE)(v >> 8);
	*p++ = (UBYTE)v;
	return p;
}

static inline UBYTE *binPutU32(UBYTE *p, ULONG v) {
	*p++ = (UBYTE)(v >> 24);
	*p++ = (UBYTE)(v >> 16);
	*p++ = (UBYTE)(v >> 8);
	*p++ = (UBYTE)v;
	return p;
}

static inline UBYTE *binPutBytes(UBYTE *p, const void *pSrc, UWORD uwLen) {
	const UBYTE *s = (const UBYTE *)pSrc;
	while(uwLen--) {
		*p++ = *s++;
	}
	return p;
}

// Read cursor: *pp advances
static inline UBYTE binGetU8(const UBYTE **pp) {
	return *(*pp)++;
}

static inline UWORD binGetU16(const UBYTE **pp) {
	const UBYTE *p = *pp;
	*pp = p + 2;
	return (UWORD)((p[0] << 8) | p[1]);
}

static inline ULONG binGetU32(const UBYTE **pp) {
	const UBYTE *p = *pp;
	*pp = p + 4;
	return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | p[3];
}

static inline void binGetBytes(const UBYTE **pp, void *pDst, UWORD uwLen) {
	UBYTE *d = (UBYTE *)pDst;
	while(uwLen--) {
		*d++ = *(*pp)++;
	}
}

// Signed variants (two's complement on both CPUs)
#define binPutS16(p, v) binPutU16((p), (UWORD)(WORD)(v))
#define binPutS32(p, v) binPutU32((p), (ULONG)(LONG)(v))
#define binGetS16(pp) ((WORD)binGetU16(pp))
#define binGetS32(pp) ((LONG)binGetU32(pp))

// 32-bit additive checksum with rotation (cheap on a 68000, catches
// truncated / swapped files; not cryptographic)
static inline ULONG binChecksum(const UBYTE *p, ULONG ulLen) {
	ULONG ulSum = 0x41534A31; // "ASJ1"
	while(ulLen--) {
		ulSum = ((ulSum << 5) | (ulSum >> 27)) + *p++;
	}
	return ulSum;
}

#endif // _ASJ_BINIO_H_
