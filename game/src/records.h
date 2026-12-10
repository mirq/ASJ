/* ASJ - hill records over all modes (records.dat, big-endian). Only
 * landed jumps count (no falls), like real hill records. */
#ifndef _ASJ_RECORDS_H_
#define _ASJ_RECORDS_H_

#include <ace/types.h>
#include "fastfix.h"

#define RECORDS_HILLS 16
#define RECORDS_NAME_LEN 22

typedef struct tRecordEntry {
	fix16_t fDistance;            // 0 = none
	char szName[RECORDS_NAME_LEN];
	UBYTE ubMode;                 // RECORD_MODE_*
} tRecordEntry;

#define RECORD_MODE_TRAINING 0
#define RECORD_MODE_COMPETITION 1
#define RECORD_MODE_CAREER 2

extern tRecordEntry g_pRecords[RECORDS_HILLS];

void recordsLoad(void);   // file I/O
UBYTE recordsSave(void);
// 1 if the jump beat the record (and stored it; call recordsSave after)
UBYTE recordsCheck(UBYTE ubHill, fix16_t fDistance, const char *szName, UBYTE ubMode);

#endif // _ASJ_RECORDS_H_
