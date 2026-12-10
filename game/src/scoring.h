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
	fix16_t fWindPts;              // wind compensation (+ for tailwind)
	fix16_t fGatePts;              // gate compensation (+ for a lowered gate)
	fix16_t fTotal;
} tJumpScore;

// fGateLowered: metres the start was lowered vs the round's base gate
// (+ = lower = points added, - = raised = deducted). Wind compensation
// uses pJ->fWindAvg (only when isWindComp).
void scoringCompute(
	const tJumper *pJ, UWORD uwSeed, fix16_t fGateLowered, UBYTE isWindComp,
	tJumpScore *pScore
);

#endif // _ASJ_SCORING_H_
