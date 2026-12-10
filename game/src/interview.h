/* ASJ - post-event interviews: situation enum (texts per situation x 3
 * answers live in the language files, keys derived from these names) and
 * the effects of the answer. Pure logic, host-buildable. */
#ifndef _ASJ_INTERVIEW_H_
#define _ASJ_INTERVIEW_H_

#include <ace/types.h>

typedef enum tInterviewSit {
	INT_WIN,
	INT_PODIUM,
	INT_TOP10,
	INT_POINTS,
	INT_NO_POINTS,
	INT_FALL,
	INT_HILL_RECORD,
	INT_PERSONAL_BEST,
	INT_FIRST_WC,
	INT_FIRST_POINTS,
	INT_FIRST_WIN,
	INT_DSQ_SUIT,
	INT_DSQ_START,
	INT_BAD_WIND,
	INT_GOOD_WIND,
	INT_SHORT_JUMP,
	INT_LEAD_AFTER_R1,
	INT_LOST_LEAD,
	INT_CALLUP,
	INT_DROPPED,
	INT_TEAM_WIN,
	INT_TEAM_PODIUM,
	INT_TEAM_BAD,
	INT_MEDAL_GOLD,
	INT_MEDAL_SILVER,
	INT_MEDAL_BRONZE,
	INT_CHAMPS_FOURTH,
	INT_TOUR_LEAD,
	INT_TOUR_WIN,
	INT_SEASON_WIN,
	INT_RETIRE,
	INT_HOME_CROWD,
	INT_RIVAL_DSQ,
	INT_ROOKIE,
	INT_VETERAN,
	INT_NEW_SPONSOR,
	INT_COUNT
} tInterviewSit;

#define INT_NONE 0xFF

#define ANSWER_MODEST 0
#define ANSWER_COCKY 1
#define ANSWER_ABSURD 2

struct tCareer;
struct tCareerResult;
struct tSeasonSummary;

// Most interesting situation after an event, or INT_NONE (~60 % of the
// ordinary events, always for milestones). Uses the career's RNG.
UBYTE interviewPick(struct tCareer *pC, const struct tCareerResult *pRes);
// After the season: INT_RETIRE after season 16, INT_SEASON_WIN for the
// overall winner, else INT_NONE
UBYTE interviewPickSeason(struct tCareer *pC, const struct tSeasonSummary *pSum);
// After a random event was resolved: INT_NEW_SPONSOR when a sponsor offer
// (EVT_SPONSOR_OFFER) was accepted, else INT_NONE
UBYTE interviewPickEvent(struct tCareer *pC, UBYTE ubEventId, UBYTE ubAccepted);

typedef struct tInterviewEffect {
	BYTE bMorale, bFans, bSponsor, bCoach;   // what changed (for the UI)
} tInterviewEffect;

// ubAnswer: ANSWER_*. pEff may be 0.
void interviewApply(struct tCareer *pC, UBYTE ubSit, UBYTE ubAnswer, tInterviewEffect *pEff);

#endif // _ASJ_INTERVIEW_H_
