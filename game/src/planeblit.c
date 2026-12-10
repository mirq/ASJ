/* ASJ - single-bitplane blits */
#include "planeblit.h"
#include <ace/managers/blit.h>
#include <ace/utils/custom.h>

#ifndef ASHIFTSHIFT
#define ASHIFTSHIFT 12
#endif

void planeFillRows(
	tBitMap *pBm, UBYTE ubPlane, UWORD uwWordX, UWORD uwWords,
	UWORD uwRow, UWORD uwRows, UBYTE isOnes
) {
	if(!uwRows || !uwWords) {
		return; // zero-size blit = 1024 rows / words of garbage
	}
	UBYTE *pD = (UBYTE*)pBm->Planes[ubPlane] + pBm->BytesPerRow * uwRow + uwWordX * 2;
	blitWait();
	g_pCustom->bltcon0 = USED | (isOnes ? 0xFF : 0x00);
	g_pCustom->bltcon1 = 0;
	g_pCustom->bltdmod = pBm->BytesPerRow - uwWords * 2;
	g_pCustom->bltdpt = pD;
	g_pCustom->bltsize = (uwRows << HSIZEBITS) | uwWords;
}

void planeCopyRowsShifted(
	const tBitMap *pSrc, UWORD uwSrcX, UWORD uwSrcRow,
	tBitMap *pDst, UBYTE ubPlane, UWORD uwDstWordX, UWORD uwWords,
	UWORD uwDstRow, UWORD uwRows
) {
	if(!uwRows || !uwWords) {
		return;
	}
	UWORD uwSrcWord = uwSrcX >> 4;
	UWORD uwShift = uwSrcX & 15;
	// Descending: pointers at the last word of the last row
	UBYTE *pA = (UBYTE*)pSrc->Planes[0] + pSrc->BytesPerRow * (uwSrcRow + uwRows - 1) +
		(uwSrcWord + uwWords - 1) * 2;
	UBYTE *pD = (UBYTE*)pDst->Planes[ubPlane] + pDst->BytesPerRow * (uwDstRow + uwRows - 1) +
		(uwDstWordX + uwWords - 1) * 2;
	blitWait();
	g_pCustom->bltcon0 = USEA | USED | MINTERM_A | (uwShift << ASHIFTSHIFT);
	g_pCustom->bltcon1 = BLITREVERSE;
	g_pCustom->bltafwm = 0xFFFF;
	g_pCustom->bltalwm = 0xFFFF;
	g_pCustom->bltamod = pSrc->BytesPerRow - uwWords * 2;
	g_pCustom->bltdmod = pDst->BytesPerRow - uwWords * 2;
	g_pCustom->bltapt = pA;
	g_pCustom->bltdpt = pD;
	g_pCustom->bltsize = (uwRows << HSIZEBITS) | uwWords;
}
