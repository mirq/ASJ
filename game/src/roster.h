/* ASJ - roster and nations (generated data, see tools/data/roster.txt and
 * tools/make_data.py). Names are upper case ISO-8859-2 strings. Pure data,
 * host-buildable. */
#ifndef _ASJ_ROSTER_H_
#define _ASJ_ROSTER_H_

#include <ace/types.h>

#define NAME_LEN 24           // buffer for a full jumper name (23 chars + NUL)

typedef struct tNation {
	char szCode[4];           // matches the flag codes in ui.c: "POL", "GER" ...
	UBYTE ubWeight;           // share of generated rookies
	UWORD uwFirstStart, uwFirstCount;   // slice of g_pFirstNames
	UWORD uwLastStart, uwLastCount;     // slice of g_pLastNames
} tNation;

typedef struct tRosterEntry {
	const char *szName;       // full name, upper case Latin-2
	UBYTE ubNation;           // index into g_pNations
	UBYTE ubSkill;            // 0..100
	UBYTE isWc;               // 1 = World Cup, 0 = Continental Cup
	UWORD uwBirth;            // birth year
	UWORD uwDebut;            // first career season (autumn year); 2000 = active from the start
	UBYTE ubPeak;             // skill reached in the best years (>= ubSkill)
} tRosterEntry;

extern const UBYTE g_ubNationCount;
extern const tNation g_pNations[];
extern const UWORD g_uwFirstNameCount;
extern const char *const g_pFirstNames[];
extern const UWORD g_uwLastNameCount;
extern const char *const g_pLastNames[];
extern const UWORD g_uwRosterCount;
extern const tRosterEntry g_pRoster[];

// Index of a nation code ("POL") or 0xFF
UBYTE rosterNationByCode(const char *szCode);

// Name reference: a roster entry (uwFirst = 0xFFFF) or a generated name
// (first name index + last name index). Writes at most NAME_LEN bytes.
#define NAME_ROSTER 0xFFFF
void rosterNameFormat(char *szOut, UWORD uwFirst, UWORD uwLast);

#endif // _ASJ_ROSTER_H_
