/* ASJ - season calendar: venues, event templates, championship cycle.
 * Data in calendar_data.c (generated from tools/data/venues.txt). Pure
 * logic, host-buildable. */
#ifndef _ASJ_CALENDAR_H_
#define _ASJ_CALENDAR_H_

#include <ace/types.h>

#define CAREER_SEASONS 16

typedef enum tTier {
	TIER_CC = 0,   // Continental Cup
	TIER_WC = 1,   // World Cup
} tTier;

typedef enum tCalKind {
	CAL_KIND_NH,   // individual, normal hill
	CAL_KIND_LH,   // individual, large hill
	CAL_KIND_FH,   // individual, flying hill
	CAL_KIND_TLH,  // team, large hill
	CAL_KIND_TFH,  // team, flying hill
} tCalKind;

typedef enum tChamp {
	CHAMP_NONE,
	CHAMP_WCH_NH,    // World Championships, normal hill
	CHAMP_WCH_LH,
	CHAMP_WCH_TEAM,
	CHAMP_SFWC_IND,  // Ski Flying World Championships, 4 rounds
	CHAMP_SFWC_TEAM,
	CHAMP_OLY_NH,    // Olympics
	CHAMP_OLY_LH,
	CHAMP_OLY_TEAM,
} tChamp;

typedef struct tVenue {
	const char *szName;   // upper case Latin-2
	UBYTE ubNation;       // index into g_pNations
	BYTE pHill[3];        // hill profile index for NH, LH, FH (-1 = none)
} tVenue;

typedef struct tCalTemplate {
	UBYTE ubWeek, ubKind, ubVenueCount;
	UBYTE pVenue[3];      // alternatives, picked by season number
	UBYTE ubTour;         // 0, or 1..4 = Four Hills Tour stage
	UBYTE isShort;        // kept in the short season option
} tCalTemplate;

extern const UBYTE g_ubVenueCount;
extern const tVenue g_pVenues[];
extern const UBYTE g_ubWcTemplateCount, g_ubCcTemplateCount;
extern const tCalTemplate g_pWcTemplate[];
extern const tCalTemplate g_pCcTemplate[];
extern const UBYTE g_pHostWch[8], g_pHostSfwc[8], g_pHostOly[4];

#define CAL_MAX_EVENTS 40
#define CAL_TOUR_STAGES 4

typedef struct tCalEvent {
	UBYTE ubWeek;      // sorted by week; training sessions fill the gaps
	UBYTE ubVenue;     // index into g_pVenues
	UBYTE ubHill;      // index into g_pHills
	UBYTE ubKind;      // tCalKind
	UBYTE ubTier;      // tTier the event belongs to (championships: TIER_WC)
	UBYTE ubChamp;     // tChamp
	UBYTE ubTour;      // 0 or Four Hills stage 1..4
	UBYTE ubRounds;    // rounds of the main competition (2, 4 for flying champs)
	UBYTE isTeam;
	UBYTE isQuali;     // qualification round before round 1
} tCalEvent;

// All events of a season (both tiers + championships) sorted by week
// (stable). ubSeason 1..16. isShort: about 8 World Cup events (the
// championships always stay). Returns the count (<= CAL_MAX_EVENTS).
UBYTE calBuildSeason(tCalEvent *pOut, UBYTE ubSeason, UBYTE isShort);

// Championship cycle (user decision 2026-12-10): odd seasons World
// Championships, even seasons Ski Flying World Championships, every 4th
// season the Olympics in addition (seasons 2, 6, 10, 14 = 2002 .. 2014).
UBYTE calSeasonHasWch(UBYTE ubSeason);
UBYTE calSeasonHasSfwc(UBYTE ubSeason);
UBYTE calSeasonHasOly(UBYTE ubSeason);

// Hill profile of a venue for a kind (falls back to any hill it has)
UBYTE calVenueHill(UBYTE ubVenue, UBYTE ubKind);

#endif // _ASJ_CALENDAR_H_
