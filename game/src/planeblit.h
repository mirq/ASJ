/* ASJ - single-bitplane blits on (interleaved) bitmaps: the renderer writes
 * one plane at a time, ACE's blitRect/blitCopy work on all planes. */
#ifndef _ASJ_PLANEBLIT_H_
#define _ASJ_PLANEBLIT_H_

#include <ace/utils/bitmap.h>

// Sets uwRows rows of plane ubPlane to all 0 / all 1, words uwWordX..+uwWords
void planeFillRows(
	tBitMap *pBm, UBYTE ubPlane, UWORD uwWordX, UWORD uwWords,
	UWORD uwRow, UWORD uwRows, UBYTE isOnes
);

// Copies uwRows rows from a 1-plane source starting at source pixel x uwSrcX
// (any alignment) into plane ubPlane words uwDstWordX..+uwWords-1.
// Left-shift copy in descending mode: the rightmost destination word gets
// garbage shifted in, so it must be a hidden margin word.
void planeCopyRowsShifted(
	const tBitMap *pSrc, UWORD uwSrcX, UWORD uwSrcRow,
	tBitMap *pDst, UBYTE ubPlane, UWORD uwDstWordX, UWORD uwWords,
	UWORD uwDstRow, UWORD uwRows
);

#endif // _ASJ_PLANEBLIT_H_
