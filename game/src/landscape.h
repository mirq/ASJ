/* ASJ - far landscape panorama on plane P0 with parallax */
#ifndef _ASJ_LANDSCAPE_H_
#define _ASJ_LANDSCAPE_H_

#include <ace/utils/bitmap.h>

void landscapeCreate(void);
void landscapeDestroy(void);

// Both buffers were cleared: rewrite every row next time
void landscapeReset(void);

// Rewrites plane 0 of pBack for the current camera. ubPage = physical buffer
// index (0/1), used to know which rows that buffer already holds.
void landscapeDraw(tBitMap *pBack, UBYTE ubPage);

#endif // _ASJ_LANDSCAPE_H_
