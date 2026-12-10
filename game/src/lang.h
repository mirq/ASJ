/* ASJ - language tables (PL / EN / DE). Strings come from
 * data/lang_<xx>.dat (tools/make_lang.py): upper case, ISO-8859-2. */
#ifndef _ASJ_LANG_H_
#define _ASJ_LANG_H_

#include <ace/types.h>
#include "lang_keys.h"

typedef enum tLang {
	LANG_EN,
	LANG_PL,
	LANG_DE,
	LANG_COUNT
} tLang;

extern tLang g_eLang;

// Longest string a table may hold (langLoad rejects longer ones;
// tools/make_lang.py enforces it too)
#define LANG_STR_MAX 255

// Loads one language (file I/O: wraps itself in systemUse/Unuse). On
// failure the previous table stays (or "?" strings if none).
UBYTE langLoad(tLang eLang);
void langFree(void);

// Never 0. Unknown / missing = "?"
const char *langGet(tStrId eId);
#define S(id) langGet(id)

// Native name of a language ("POLSKI", ...)
const char *langName(tLang eLang);

// Copies szFmt into pDst, replacing {0}..{3} with the arguments (0 = "")
// Always terminates; cuts at uwSize - 1.
char *textFormat(char *pDst, UWORD uwSize, const char *szFmt,
	const char *a0, const char *a1, const char *a2, const char *a3);
#define langFormat(pDst, uwSize, eId, a0, a1, a2, a3) \
	textFormat((pDst), (uwSize), langGet(eId), (a0), (a1), (a2), (a3))

#endif // _ASJ_LANG_H_
