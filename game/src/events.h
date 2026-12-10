/* ASJ - random career events (between events and at the competition).
 * Only ids and numbers: the texts live in the language files, keyed by the
 * enum names. Events involving real rivals are equipment DSQs only.
 * Pure logic, host-buildable. */
#ifndef _ASJ_EVENTS_H_
#define _ASJ_EVENTS_H_

#include <ace/types.h>

typedef enum tEventId {
	EVT_DSQ_RIVAL_SUIT,
	EVT_DSQ_PLAYER_SUIT,
	EVT_DSQ_PLAYER_SKIS,
	EVT_GATE_CHANGE,
	EVT_ROUND_CANCELLED,
	EVT_ILLNESS,
	EVT_LOST_LUGGAGE,
	EVT_SPONSOR_OFFER,
	EVT_NEW_COACH,
	EVT_PRESS_RUMOUR,
	EVT_FAN_CLUB,
	EVT_EQUIPMENT_GIFT,
	EVT_BAD_WAX,
	EVT_MINOR_INJURY,
	EVT_TV_SHOW,
	EVT_TRAINING_CAMP,
	EVT_WEATHER_DELAY,
	EVT_HOME_CROWD,
	EVT_COUNT
} tEventId;

#define EVT_NONE 0xFF

// What a UI shows. Arguments per event:
//   DSQ_RIVAL_SUIT   lArg0 = rival index (career rival pool), lArg1 = main round (1-based)
//   DSQ_PLAYER_SUIT / _SKIS   lArg0 = main round
//   GATE_CHANGE      lArg0 = metres the gate moves (+ = higher)
//   ROUND_CANCELLED  lArg0 = main round that is cancelled
//   ILLNESS          lArg0 = events the player is weakened
//   LOST_LUGGAGE     lArg0 = money paid for replacements
//   SPONSOR_OFFER    lArg0 = new sponsor level, lArg1 = signing bonus (choice)
//   NEW_COACH        lArg0 = new coach level (choice)
//   PRESS_RUMOUR     lArg0 = +1 flattering, -1 nasty
//   FAN_CLUB         lArg0 = fans gained, lArg1 = money
//   EQUIPMENT_GIFT   lArg0 = shop item (tShopItem), lArg1 = new level; everything maxed:
//                    lArg0 = SHOP_COUNT, lArg1 = -1 and 1500 money instead
//   BAD_WAX          lArg0 = steps of wax error at the next event
//   MINOR_INJURY     lArg0 = events missed
//   TV_SHOW          lArg0 = money, lArg1 = fans (choice)
//   TRAINING_CAMP    lArg0 = cost, lArg1 = free sessions (choice)
//   HOME_CROWD       -
typedef struct tEventRes {
	UBYTE ubId;        // tEventId, EVT_NONE = nothing happened
	UBYTE hasChoice;   // 1: call eventChoose() (accept / decline); effects wait for it
	LONG lArg0, lArg1;
} tEventRes;

#define EVENT_PLAN_MAX 8

// Rolled when a competition starts; careerBuildComp copies the flags into
// the tCompDef and forces the DSQs.
typedef struct tEventPlan {
	UBYTE ubCount;
	tEventRes pRes[EVENT_PLAN_MAX];
	ULONG ulMask;              // bit (1UL << tEventId): 18 events > 16 bits
	UWORD uwDsqRival;          // career rival pool index, 0xFFFF none
	UBYTE ubDsqRivalRound;     // main round (1-based)
	UBYTE ubDsqPlayerRound;    // main round (1-based), 0 none (suit or skis)
	UBYTE ubCancelRound;       // 0 or main round
	UBYTE isForceGateChange;
	UBYTE isHomeCrowd;
	UBYTE isWeatherDelay;
} tEventPlan;

struct tCareer;
struct tCareerEvent;

// Between two events: one roll, ~30 % something happens (pOut->ubId = EVT_NONE
// otherwise). Without a choice the effect is already applied.
void eventsRollWeek(struct tCareer *pC, tEventRes *pOut);
// A choice event: ubAccept 1 / 0
void eventChoose(struct tCareer *pC, const tEventRes *pRes, UBYTE ubAccept);
// At the start of the competition (careerBuildComp calls it)
void eventsRollContest(struct tCareer *pC, const struct tCareerEvent *pEv, tEventPlan *pPlan);

#endif // _ASJ_EVENTS_H_
