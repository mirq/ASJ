/* ASJ - whole-file load / save. Wraps the OS access in systemUse /
 * systemUnuse, so it can be called while the game owns the machine. */
#ifndef _ASJ_FILEIO_H_
#define _ASJ_FILEIO_H_

#include <ace/types.h>

// Loads a whole file into fast (any) memory; free with memFree(p, size).
// 0 if missing / empty.
UBYTE *fileioLoad(const char *szPath, ULONG *pSize);
// Loads at most ulMax bytes into pDst; returns bytes read (0 = missing)
ULONG fileioLoadInto(const char *szPath, UBYTE *pDst, ULONG ulMax);
// Writes the buffer; 1 = ok (also verified length)
UBYTE fileioSave(const char *szPath, const UBYTE *pSrc, ULONG ulSize);
UBYTE fileioDelete(const char *szPath);
UBYTE fileioExists(const char *szPath);
// Lists file names in a directory (sorted ascending, at most ubMax, each
// up to 15 chars + 0); returns the count
UBYTE fileioListDir(const char *szPath, char pNames[][16], UBYTE ubMax);
// Creates a directory if missing
UBYTE fileioMakeDir(const char *szPath);

#endif // _ASJ_FILEIO_H_
