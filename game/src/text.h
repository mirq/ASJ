/* ASJ - tiny string formatting (no libc printf on the Bartman toolchain) */
#ifndef _ASJ_TEXT_H_
#define _ASJ_TEXT_H_

#include <ace/types.h>
#include "fastfix.h"

char *textAppend(char *p, const char *s);
// Appends at most uwMax characters of s (bounded copy of table strings)
char *textAppendMax(char *p, const char *s, UWORD uwMax);
char *textAppendUInt(char *p, ULONG ulVal);
// fix16 with one decimal, optional explicit '+' for positive values
char *textAppendFix1(char *p, fix16_t fVal, UBYTE isSigned);
// half points (e.g. judge notes) as "19.5"
char *textAppendHalf(char *p, UWORD uwHalf);

// Replaces characters the game font (g_pFont) has no glyph for with spaces
// (keeps '\n'). Big-font text must only use glyphs of the small font too
// (tools/make_font.py makes both from the same set).
// A missing glyph is zero pixels wide and fontDrawStr then issues a
// zero-width blit = memory corruption (seen as a garbage screen).
void textSanitize(char *sz);

// Cuts sz so it is at most uwMaxW pixels wide in g_pFont (call after
// textSanitize). fontDrawStr renders into a fixed-width text bitmap:
// a wider string writes past it into chip RAM (seen as corrupted
// bitplanes with the long F1 debug line).
void textClipWidth(char *sz, UWORD uwMaxW);

#endif // _ASJ_TEXT_H_
