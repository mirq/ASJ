/* ASJ - FIS-style scoring: distance points + 5 style judges
 * (highest and lowest dropped). Pure logic, host-buildable. */
#ifndef _ASJ_SCORING_H_
#define _ASJ_SCORING_H_

#include "jumper.h"

#define JUDGE_COUNT 5

typedef struct tJumpScore {
	UBYTE pJudgeHalf[JUDGE_COUNT]; // style notes in half points (0..40)
	UBYTE ubDropHi, ubDropLo;      // indices of the dropped notes
	UWORD uwStyleHalf;             // sum of the middle three, half points
	fix16_t fDistPts;
	fix16_t fTotal;
} tJumpScore;

void scoringCompute(const tJumper *pJ, UWORD uwSeed, tJumpScore *pScore);

#endif // _ASJ_SCORING_H_
