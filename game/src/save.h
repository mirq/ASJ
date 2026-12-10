/* ASJ - career save / load. Big-endian, written field by field with
 * binio.h (never whole structs). Layout: "ASJS", version, sequence
 * counter, then the career, then a binChecksum over everything before it.
 * The UI writes two alternating files and loads the one with the higher
 * valid sequence counter. Pure logic, host-buildable. */
#ifndef _ASJ_SAVE_H_
#define _ASJ_SAVE_H_

#include "career.h"

#define SAVE_VERSION 2   // 2: 224 rivals, waiting debutants, career from 2000/01
#define CAREER_SAVE_SIZE 4730       // exact size of every save (checked by host_career)
#define CAREER_SAVE_MAX 5120        // buffer size for the UI

// Writes the career, returns the number of bytes (CAREER_SAVE_SIZE) or 0 if
// ulMax is too small. pC->ulSeq is written as is: bump it first.
ULONG careerSave(const tCareer *pC, UBYTE *pBuf, ULONG ulMax);
// Returns 1 and fills pC (also the derived calendar) when the buffer is a
// valid save: magic, version, size, checksum and field ranges all checked.
// pC is left untouched on failure.
UBYTE careerLoad(tCareer *pC, const UBYTE *pBuf, ULONG ulLen);
// Sequence counter of a buffer without loading it (0 = not a valid save)
ULONG careerSaveSeq(const UBYTE *pBuf, ULONG ulLen);

#endif // _ASJ_SAVE_H_
