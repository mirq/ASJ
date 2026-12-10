/* ASJ - career mode: 16 seasons, Continental Cup -> World Cup, rivals that
 * age and retire, stats / training / equipment, money, sponsors, records.
 * Pure logic (no graphics, no file I/O, no libc), deterministic from the
 * seed, host-buildable. See docs/career_api.md for the call sequences. */
#ifndef _ASJ_CAREER_H_
#define _ASJ_CAREER_H_

#include "comp.h"
#include "calendar.h"
#include "roster.h"
#include "events.h"
#include "interview.h"

#define CAREER_NAME_LEN 20
#define CAREER_RIVALS 224           // pool slots (roster incl. later debutants + generated rookies)
#define CAREER_RIVAL_ACTIVE 124     // active jumpers kept in the pool
#define CAREER_WC_FIELD 48          // rivals in the World Cup tier
#define CAREER_VENUES 40            // >= g_ubVenueCount
#define CAREER_START_YEAR 2000      // season 1 = winter 2000 / 01 (user 2026-12-10)
#define CAREER_START_AGE 17
#define CAREER_TRAIN_MAX 12
#define CAREER_NOPTS_LIMIT 6        // WC events without points -> back to the CC
#define RIVAL_NONE 0xFFFF
#define NAME_PLAYER 0xFFFE          // hill record holder = the player

typedef enum tStat {
	STAT_TAKEOFF,
	STAT_FLIGHT,
	STAT_LANDING,
	STAT_NERVES,
	STAT_FITNESS,
	STAT_FORM,
	STAT_COUNT
} tStat;

typedef enum tTrainFocus {
	TRAIN_TAKEOFF,     // = tStat values for the first five
	TRAIN_FLIGHT,
	TRAIN_LANDING,
	TRAIN_NERVES,
	TRAIN_FITNESS,
	TRAIN_REST,
	TRAIN_COUNT
} tTrainFocus;

typedef enum tShopItem {
	SHOP_SKIS,         // inrun friction
	SHOP_SUIT,         // lift
	SHOP_BINDINGS,     // stability
	SHOP_COACH,        // training gains
	SHOP_COUNT
} tShopItem;
#define SHOP_MAX_LEVEL 3

typedef enum tCareerState {
	CST_EVENT,         // next event waits (also between events: training, shop)
	CST_SEASON_END,    // all events done: careerEndSeason()
	CST_RETIRED,       // after season 16
} tCareerState;

// RIVAL_WAITING: a real jumper whose debut season (roster.txt) is still
// to come - he joins the field in that season
enum { RIVAL_FREE = 0, RIVAL_ACTIVE = 1, RIVAL_RETIRED = 2, RIVAL_WAITING = 3 };

typedef struct tRival {
	UWORD uwFirst, uwLast;      // name reference (rosterNameFormat)
	UBYTE ubNation;
	UBYTE ubSkill;              // 0..100
	UBYTE ubAge;
	BYTE bForm;                 // -12..+10, rerolled per event
	UBYTE ubStatus;             // RIVAL_*
	UBYTE ubTier;               // tTier
	UWORD uwPts;                // season points in the player's tier
	UWORD uwTourPts;            // Four Hills raw points (whole points)
	UBYTE ubWins, ubPodiums;    // this season
} tRival;

typedef struct tHillRecord {
	UWORD uwDm;                 // decimetres
	UWORD uwFirst, uwLast;      // holder: NAME_PLAYER / rosterNameFormat reference
	UBYTE ubSeason;
} tHillRecord;

typedef struct tSeasonRec {
	UBYTE ubTier;
	UBYTE ubRank;               // overall rank in the tier, 0 = did not compete
	UWORD uwPts;
	UBYTE ubWins, ubPodiums, ubEvents;
	UBYTE ubTourRank;           // Four Hills, 0 = none
	UBYTE ubTrophies;           // TROPHY_* bits
	UBYTE ubMedals[3];          // gold, silver, bronze won this season
} tSeasonRec;

#define TROPHY_OVERALL 0x01     // World Cup overall winner
#define TROPHY_CC      0x02     // Continental Cup overall winner
#define TROPHY_TOUR    0x04     // Four Hills Tour winner
#define TROPHY_WCH     0x08     // World Championships gold
#define TROPHY_SFWC    0x10     // Ski Flying Championships gold
#define TROPHY_OLY     0x20     // Olympic gold

typedef struct tPlayer {
	char szName[CAREER_NAME_LEN + 1];
	UBYTE ubNation;
	UWORD pKit[3];
	UBYTE ubAge;
	UBYTE pStat[STAT_COUNT];    // 0..100
	UBYTE ubFatigue;            // 0..100
	UBYTE ubTier;
	UBYTE pEquip[SHOP_COUNT];   // levels 0..3 (coach: 0..3)
	UBYTE isAggressive;         // aggressive suit: more lift, DSQ risk
	UBYTE ubWax;                // chosen wax 0..3
	UBYTE ubWaxPenalty;         // extra wax error steps (EVT_BAD_WAX), cleared after the event
	UBYTE ubIllness;            // events left weakened
	UBYTE ubInjury;             // events left that are missed
	UBYTE ubTrainLeft;          // training sessions available
	LONG lMoney;
	UWORD uwFans;               // 0..9999
	UBYTE ubCoachTrust;         // 0..100
	UBYTE ubMorale;             // 0..100
	UBYTE ubSponsor;            // sponsor level 0..3
	UBYTE ubSponsorMood;        // 0..100
	// season counters
	UWORD uwPts;
	UBYTE ubWins, ubPodiums, ubEvents;
	UBYTE ubNoPtsRun;           // World Cup events in a row without points
	UBYTE ubCcPodiums;          // CC podiums this season
	UWORD uwTourPts;
	UBYTE ubMedals[3];          // this season
	BYTE bHomeForm;             // temporary form bonus of the current event
	// career totals
	UWORD pBest[3];             // personal best, decimetres: normal, large, flying
	UBYTE pMedals[3];           // gold, silver, bronze, career
	UBYTE ubTrophies;           // all TROPHY_* ever won
	UWORD uwWins, uwPodiums, uwEvents;
	UBYTE ubFlags;              // PF_* milestones
} tPlayer;

#define PF_FIRST_WC     0x01
#define PF_FIRST_POINTS 0x02
#define PF_FIRST_WIN    0x04
#define PF_ROOKIE_DONE  0x08
#define PF_WC_WIN       0x10     // won a World Cup event

typedef struct tCareer {
	ULONG ulSeq;                // save sequence counter (the UI bumps it)
	ULONG ulSeed;               // career seed
	tRng sRng;
	UBYTE ubSeason;             // 1..16
	UBYTE ubEvent;              // index of the next calendar event
	UBYTE eState;               // tCareerState
	UBYTE isShort;              // short season option
	UBYTE ubEventsPlayed;       // this season
	tPlayer sP;
	tRival pRival[CAREER_RIVALS];
	tHillRecord pRec[CAREER_VENUES][3];
	tSeasonRec pHist[CAREER_SEASONS];
	// ---- derived / transient, not saved
	tCalEvent pCal[CAL_MAX_EVENTS];
	UBYTE ubCalCount;
	tEventPlan sPlan;           // plan of the competition in progress
	UBYTE isPlanned;
} tCareer;

// ---- creation
// szName upper case Latin-2, <= 20 chars; ubNation index into g_pNations
void careerNew(
	tCareer *pC, ULONG ulSeed, const char *szName, UBYTE ubNation,
	const UWORD *pKit, UBYTE isShort
);

// ---- the player's numbers
// Equivalent skill 0..100 (stats, form, fatigue, equipment, wax chosen vs
// the snow temperature; CAREER_NO_TEMP = ignore the wax)
#define CAREER_NO_TEMP 100
UBYTE careerPlayerSkill(const tCareer *pC, BYTE bSnowTemp);
// Mods of the player's 3D jump (same math, per stat)
void careerPlayerMods(const tCareer *pC, BYTE bSnowTemp, tJumperMods *pMods);
// Wax 0..3 that fits a snow temperature (deg C, -15 .. +1)
UBYTE careerIdealWax(BYTE bSnowTemp);
// Name of a rival pool entry (NAME_LEN bytes), "" for RIVAL_NONE
void careerRivalName(const tCareer *pC, UWORD uwRival, char *szOut);

// ---- events
typedef struct tCareerEvent {
	tCalEvent sCal;
	const char *szVenue;
	UBYTE ubVenueNation;
	UBYTE ubIndex;              // calendar index
	UBYTE ubNo, ubTotal;        // n-th of the player's events this season
	UBYTE isPlayerStarting;     // selection / tier / health
	UBYTE isHome;
	BYTE bSnowTemp;             // deg C
	UBYTE ubIdealWax;
	UBYTE ubWeeksSince;         // weeks since the previous event
} tCareerEvent;

// Describes the next event for the player; 0 if the season has no more
UBYTE careerEventInfo(const tCareer *pC, tCareerEvent *pEv);
// Builds the competition of the next event. The player is an entrant if
// isPlayerStarting. Rolls the contest events (DSQ, gate change...) into
// pC->sPlan and applies them to the tComp. Returns the entry index of the
// player in pComp->pEntry, or 0xFF when he does not start.
UBYTE careerBuildComp(tCareer *pC, tComp *pComp);

typedef struct tCareerResult {
	UBYTE isStarted;            // the player took part
	UBYTE isTeam;
	UBYTE ubChamp;              // tChamp
	UBYTE ubRank;               // final rank (team events: team rank), 0 = n/a
	UBYTE ubRankR1;             // rank after the first main round
	UBYTE ubFieldSize;
	UBYTE ubWcPoints;           // season points earned
	UBYTE ubMedal;              // 0 none, 1 gold, 2 silver, 3 bronze (championships)
	UBYTE isFall, isDsq, isDsqSuit;
	UBYTE isPb, isHillRecord, isRivalRecord;
	UBYTE isFirstWc, isFirstPoints, isFirstWin, isFirstEvent;
	UBYTE isLeadR1, isLostLead;
	UBYTE ubWindClass;          // 0 neutral, 1 bad (tailwind), 2 good (headwind)
	UBYTE isShortJump;          // best jump below 0.9 K
	UBYTE isTourLead, isTourWin;
	UBYTE isCallup, isDropped;
	UBYTE isRivalDsq, isHomeCrowd;
	UBYTE isCancelled;
	UBYTE ubTourRank;
	UWORD uwWinner;             // winner's rival index / COMP_ID_PLAYER
	fix16_t fTotal;             // player's total points
	fix16_t fBestDist;
	LONG lPrize;                // money won
	LONG lSponsor;              // sponsor income
	BYTE bExpected;             // expected rank minus real rank (+ = better than expected)
} tCareerResult;

// After the competition is DONE: points, money, fans, records, call-up /
// relegation, rival form, next event.
void careerFinishEvent(tCareer *pC, tComp *pComp, tCareerResult *pRes);
// Simulate the next event completely (the player with his equivalent skill
// + bSkillBonus, e.g. a human's play). Fills the result as above.
void careerSimulateEvent(tCareer *pC, BYTE bSkillBonus, tCareerResult *pRes);

// ---- between events
// Training session (focus tTrainFocus). Returns 0 if none left / bad focus.
// pGain: stat change (or fatigue change for REST).
UBYTE careerTrain(tCareer *pC, UBYTE ubFocus, BYTE *pGain);
UBYTE careerSetWax(tCareer *pC, UBYTE ubWax);
void careerSetAggressive(tCareer *pC, UBYTE isOn);
// Next level price of an item, 0 if at max
LONG careerShopPrice(const tCareer *pC, UBYTE ubItem);
UBYTE careerShopBuy(tCareer *pC, UBYTE ubItem);

// ---- season
typedef struct tSeasonSummary {
	UBYTE ubSeason;
	UBYTE ubTier;               // tier played in
	UBYTE ubRank;               // overall rank of the player, 0 = none
	UBYTE ubFieldSize;
	UWORD uwPts;
	UBYTE ubWins, ubPodiums, ubEvents;
	UBYTE ubTourRank;
	UBYTE ubTrophies;           // won this season
	UBYTE ubMedals[3];
	UBYTE isCallup, isRelegated;
	UBYTE isLastSeason;         // the career ends
	UWORD pTop[3];              // rival index of the top 3 (COMP_ID_PLAYER = the player)
	LONG lMoney;
	LONG lSeasonPrize;          // overall prize money
} tSeasonSummary;

// All events played: closes the season (overall result, trophies, history,
// tier change, aging, retirements, rookies) and starts the next one (or
// sets CST_RETIRED after season 16).
void careerEndSeason(tCareer *pC, tSeasonSummary *pSum);

typedef struct tCareerStand {
	UWORD uwId;                 // rival index, COMP_ID_PLAYER
	UWORD uwPts;
	UBYTE ubWins, ubPodiums;
	UBYTE ubRank;
} tCareerStand;
// Season standings of the player's tier, best first (at most uwMax rows)
UWORD careerStandings(const tCareer *pC, tCareerStand *pOut, UWORD uwMax);

// Career totals after retirement (or any time)
typedef struct tCareerSummary {
	UBYTE ubSeasons;
	UWORD uwWins, uwPodiums, uwEvents;
	UBYTE pMedals[3];
	UBYTE ubTrophies;
	UBYTE ubBestRank;           // best overall rank
	UBYTE ubBestTier;
	LONG lMoney;
	UWORD uwFans;
	UWORD pBest[3];
	UBYTE ubAge;
} tCareerSummary;
void careerSummary(const tCareer *pC, tCareerSummary *pSum);

// Internal helpers shared with events.c / interview.c
UBYTE careerClamp(WORD wV, WORD wMin, WORD wMax);
void careerAddMoney(tCareer *pC, LONG lAmount);
void careerAddFans(tCareer *pC, WORD wAmount);
void careerAddMorale(tCareer *pC, WORD wAmount);
void careerAddTrust(tCareer *pC, WORD wAmount);
void careerAddSponsorMood(tCareer *pC, WORD wAmount);
BYTE careerSnowTemp(const tCareer *pC, UBYTE ubEventIdx);
UBYTE careerRecordKind(UBYTE ubKind);

#endif // _ASJ_CAREER_H_
