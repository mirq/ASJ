/* ASJ - competition engine: individual (qualification, round 1, final of the
 * best 30 in reverse order, flying championships with 4 rounds) and team
 * events (up to 12 nations x 4 jumpers, 2 rounds, 4 groups, best 8 teams
 * jump again). Rival jumps are instant (ai_model.c); the player's jump and
 * rivals watched in 3D come back as a tJumpOutcome. A UI walks it jump by
 * jump with compNext(). Pure logic, fixed arrays, no malloc, host-buildable.
 * See docs/career_api.md for the call sequences. */
#ifndef _ASJ_COMP_H_
#define _ASJ_COMP_H_

#include "jump_setup.h"
#include "ai_model.h"
#include "rng.h"
#include "wind.h"

#define COMP_MAX_ENTRANTS 72
#define COMP_MAX_TEAMS 12
#define COMP_TEAM_SIZE 4
#define COMP_MAX_ROUNDS 5            // qualification + 4 main rounds
#define COMP_NAME_LEN 24
#define COMP_ID_PLAYER 0xFFFF        // tCompEntrant.uwId of the player
#define COMP_MAX_TOUR 96

typedef enum tCompType {
	COMP_INDIVIDUAL,
	COMP_TEAM,
} tCompType;

// Entrant, in SEED order (best first); the caller sorts (World Cup ranking)
typedef struct tCompEntrant {
	UWORD uwId;             // caller's id: roster index / career rival index / COMP_ID_PLAYER
	UBYTE ubNation;         // index into g_pNations
	UBYTE ubSkill;          // 0..100
	BYTE bForm;             // added to the skill
	UBYTE isPlayer;
	UBYTE ubTeam;           // team events: team index (0 = best seed), members in list order
	char szName[COMP_NAME_LEN];
} tCompEntrant;

typedef struct tCompDef {
	UBYTE eType;            // tCompType
	UBYTE ubHill;
	UBYTE ubRounds;         // main rounds: 2, flying championships 4
	UBYTE isQuali;          // single qualification jump before round 1
	UBYTE ubPreQual;        // the best N seeds skip the qualification
	UBYTE ubFieldMax;       // round 1 field (50)
	UBYTE ubCut;            // later rounds: best N after the previous round (30)
	UBYTE ubTeamFinalists;  // team: teams in round 2 (8)
	UBYTE ubDsqPermille;    // rival equipment DSQ chance per jump (per mille)
	UBYTE isWindComp;       // wind compensation points
	UBYTE ubCancelRound;    // 0, or main round (>= 2) that is cancelled (weather)
	UBYTE isForceGateChange;// jury changes the gate once in main round 1
	ULONG ulSeed;
	tWindParams sWind;      // wind of the day: mean, var, cross; seed re-rolled per jump
	tJumperMods sPlayerMods;// mods of the player's 3D jump
	UWORD pKit[3];          // the player's kit colours
} tCompDef;

#define CF_JUMPED 0x01
#define CF_DSQ    0x02
#define CF_FALL   0x04
#define CF_IN     0x08       // admitted to this round

typedef struct tCompEntry {
	tCompEntrant sE;
	UBYTE ubSeed;            // index in the input list
	UBYTE ubMember;          // team events: 0..3
	UBYTE ubForceDsq;        // bit r = the jump of round r is void
	UBYTE pFlags[COMP_MAX_ROUNDS];   // CF_*
	UBYTE pLand[COMP_MAX_ROUNDS];    // tLandType
	BYTE pGate[COMP_MAX_ROUNDS];     // gate steps used (+ = higher than the default)
	UWORD pStyleHalf[COMP_MAX_ROUNDS];
	fix16_t pDist[COMP_MAX_ROUNDS];
	fix16_t pPts[COMP_MAX_ROUNDS];   // points of that jump (0 if DSQ)
	fix16_t pWindPts[COMP_MAX_ROUNDS];
	fix16_t pGatePts[COMP_MAX_ROUNDS];
	fix16_t pWind[COMP_MAX_ROUNDS];  // average headwind
	fix16_t fTotal;                  // main rounds only (the qualification does not count)
} tCompEntry;

typedef struct tCompStand {
	UBYTE ubEntry;           // index into pEntry
	UBYTE ubRank;            // 1-based, ties share the rank
	fix16_t fTotal;
} tCompStand;

typedef struct tCompTeam {
	UBYTE ubNation;
	UBYTE ubCount;           // members
	UBYTE pMember[COMP_TEAM_SIZE];   // entry indices
	UBYTE ubRoundsIn;        // rounds this team was admitted to
	UBYTE ubRank;
	fix16_t fTotal;
	fix16_t pRoundPts[COMP_MAX_ROUNDS];
} tCompTeam;

typedef enum tCompState {
	CS_INIT,
	CS_JUMPING,
	CS_ROUND_END,
	CS_DONE,
} tCompState;

typedef enum tCompNext {
	COMP_NEXT_JUMP,          // *pEntry jumps now
	COMP_NEXT_ROUND_DONE,    // a round just finished (show the standings)
	COMP_NEXT_DONE,          // competition over
} tCompNext;

typedef struct tComp {
	tCompDef sDef;
	UBYTE ubEntryCount;
	UBYTE ubTeamCount;
	UBYTE ubRoundCount;      // incl. qualification
	UBYTE ubFirstMain;       // 1 with qualification else 0
	UBYTE eState;
	UBYTE ubRound;           // current round index (0 = qualification if isQuali)
	UBYTE ubPos;             // next jumper in pOrder
	UBYTE ubOrderCount;
	UBYTE ubRoundsDone;      // completed rounds (incl. qualification)
	UBYTE isCancelled;
	// jury
	BYTE bGateBase;          // round's base gate, steps (+ = higher), 1 step = 1 m
	BYTE bGateNow;
	BYTE bGateMin, bGateMax;
	UBYTE isGateChanged;     // the gate was changed for the CURRENT jump
	UBYTE ubSinceGate;       // jumps since the last change
	UBYTE isForcedDone;
	fix16_t fGateWind;       // wind the gate was last set for
	UBYTE isSlotReady;       // compNext prepared the slot ubPos (idempotent)
	tCompEntry pEntry[COMP_MAX_ENTRANTS];
	UBYTE pOrder[COMP_MAX_ENTRANTS];
	tCompStand pStand[COMP_MAX_ENTRANTS];    // individual ranking, best first
	UBYTE ubStandCount;
	tCompTeam pTeam[COMP_MAX_TEAMS];
	UBYTE pTeamStand[COMP_MAX_TEAMS];        // team indices, best first
} tComp;

// Builds the competition. pEntrants in seed order (best first), at most
// COMP_MAX_ENTRANTS. Team events: entrants carry ubTeam; at most 12 teams of
// 4. Returns 0 on bad input.
UBYTE compInit(tComp *pC, const tCompDef *pDef, const tCompEntrant *pEntrants, UBYTE ubCount);

// Who jumps next. Calling it again without applying a result returns the
// same jumper. COMP_NEXT_ROUND_DONE once per round, then the next call
// starts the next round (pC->ubRound changes).
tCompNext compNext(tComp *pC, UBYTE *pEntry);

UBYTE compIsPlayer(const tComp *pC, UBYTE ubEntry);

// The current jump's wind (per jump seed + time offset) and gate
void compJumpWind(const tComp *pC, UBYTE ubRound, UBYTE ubPos, tWindParams *pWind);
// Gate of the current jump: start distance from the inrun top
fix16_t compGateS(const tComp *pC);
// Metres lowered vs the round's base gate (gate points)
fix16_t compGateLowered(const tComp *pC);

// Fills the setup for entry ubEntry's 3D jump (the player, or a rival played
// by the perfect bot with the rival's mods: eControl = JUMP_CONTROL_BOT).
// Must be the entry compNext returned.
void compPrepareJump(tComp *pC, UBYTE ubEntry, tJumpSetup *pSetup);

// Rival jump, instant (also works for the player: his equivalent skill)
void compSimJump(tComp *pC, UBYTE ubEntry);
// Result of a 3D jump (player or watched rival). Returns 0 if ubEntry is
// not the jumper due.
UBYTE compApplyOutcome(tComp *pC, UBYTE ubEntry, const tJumpOutcome *pOut);
// Void the jump of an entry in a round (equipment DSQ found after the fact)
void compForceDsq(tComp *pC, UBYTE ubEntry, UBYTE ubRound);
// Simulate the rest of the round / of the competition (the player too)
void compSimRound(tComp *pC);
void compSimAll(tComp *pC);

// Individual ranking over the main rounds so far; entrants admitted to
// more main rounds first, then by total. Refreshed after every result.
void compUpdateStandings(tComp *pC);
// Rank (1-based) of an entry in the individual ranking, 0 if unknown
UBYTE compRankOf(const tComp *pC, UBYTE ubEntry);
// Best N jumps of the current round so far (by that round's points);
// returns how many were written
UBYTE compBestOfRound(const tComp *pC, UBYTE ubN, UBYTE *pOut);
// Leader (entry index) of the ranking, 0xFF if nobody
UBYTE compLeader(const tComp *pC);

// World Cup points for a rank (1-based): 100, 80, 60, 50, 45, 40, ... 1
UBYTE compWcPoints(UBYTE ubRank);

// Formats fix16 as "123.4" into szOut (>= 8 chars)
void compFormatPts(char *szOut, fix16_t fPts);

// Tour: raw points summed over several competitions (Four Hills)
typedef struct tTourRow {
	UWORD uwId;
	UBYTE isPlayer;
	UBYTE ubNation;
	UBYTE ubStages;
	UBYTE ubRank;
	fix16_t fTotal;
	char szName[COMP_NAME_LEN];
} tTourRow;

typedef struct tTour {
	UBYTE ubCount;
	tTourRow pRow[COMP_MAX_TOUR];
} tTour;

void tourInit(tTour *pT);
// Adds an individual competition's totals (entrants matched by id; the
// player by COMP_ID_PLAYER), then re-ranks
void tourAdd(tTour *pT, const tComp *pC);
void tourRank(tTour *pT);

#endif // _ASJ_COMP_H_
