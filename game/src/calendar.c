/* ASJ - season calendar */
#include "calendar.h"

UBYTE calSeasonHasWch(UBYTE ubSeason) { return (ubSeason & 1) != 0; }
UBYTE calSeasonHasSfwc(UBYTE ubSeason) { return (ubSeason & 1) == 0; }
// season 1 = 2000/01: the Olympics in 2002, 2006, 2010, 2014 = seasons 2, 6, 10, 14
UBYTE calSeasonHasOly(UBYTE ubSeason) { return (ubSeason & 3) == 2; }

UBYTE calVenueHill(UBYTE ubVenue, UBYTE ubKind) {
	const tVenue *pV = &g_pVenues[ubVenue];
	UBYTE ubSlot = ubKind == CAL_KIND_NH ? 0 : (ubKind == CAL_KIND_LH || ubKind == CAL_KIND_TLH) ? 1 : 2;
	if(pV->pHill[ubSlot] >= 0) {
		return (UBYTE)pV->pHill[ubSlot];
	}
	// flying team / flying individual use the flying hill; otherwise any
	for(UBYTE i = 0; i < 3; ++i) {
		UBYTE ubTry = ubSlot == 2 ? 2 - i : i;
		if(pV->pHill[ubTry] >= 0) {
			return (UBYTE)pV->pHill[ubTry];
		}
	}
	return 3;
}

static void addEvent(
	tCalEvent *pOut, UBYTE *pCount, UBYTE ubWeek, UBYTE ubVenue, UBYTE ubKind,
	UBYTE ubTier, UBYTE ubChamp, UBYTE ubTour, UBYTE ubRounds, UBYTE isQuali
) {
	if(*pCount >= CAL_MAX_EVENTS) {
		return;
	}
	tCalEvent *pE = &pOut[*pCount];
	pE->ubWeek = ubWeek;
	pE->ubVenue = ubVenue;
	pE->ubHill = calVenueHill(ubVenue, ubKind);
	pE->ubKind = ubKind;
	pE->ubTier = ubTier;
	pE->ubChamp = ubChamp;
	pE->ubTour = ubTour;
	pE->ubRounds = ubRounds;
	pE->isTeam = ubKind == CAL_KIND_TLH || ubKind == CAL_KIND_TFH;
	pE->isQuali = isQuali;
	++*pCount;
}

UBYTE calBuildSeason(tCalEvent *pOut, UBYTE ubSeason, UBYTE isShort) {
	UBYTE ubCount = 0;
	for(UBYTE i = 0; i < g_ubWcTemplateCount; ++i) {
		const tCalTemplate *pT = &g_pWcTemplate[i];
		if(isShort && !pT->isShort) {
			continue;
		}
		UBYTE ubVenue = pT->pVenue[ubSeason % pT->ubVenueCount];
		UBYTE isFlyInd = pT->ubKind == CAL_KIND_FH;
		addEvent(pOut, &ubCount, pT->ubWeek, ubVenue, pT->ubKind, TIER_WC, CHAMP_NONE, pT->ubTour, 2, isFlyInd);
	}
	UBYTE ubCcNo = 0;
	for(UBYTE i = 0; i < g_ubCcTemplateCount; ++i) {
		const tCalTemplate *pT = &g_pCcTemplate[i];
		if(isShort && (i & 1)) {
			continue;
		}
		UBYTE ubVenue = pT->pVenue[ubSeason % pT->ubVenueCount];
		addEvent(pOut, &ubCount, pT->ubWeek, ubVenue, pT->ubKind, TIER_CC, CHAMP_NONE, 0, 2, 0);
		++ubCcNo;
	}
	if(calSeasonHasOly(ubSeason)) {
		UBYTE ubVenue = g_pHostOly[((ubSeason - 2) / 4) & 3];
		addEvent(pOut, &ubCount, 11, ubVenue, CAL_KIND_NH, TIER_WC, CHAMP_OLY_NH, 0, 2, 1);
		addEvent(pOut, &ubCount, 12, ubVenue, CAL_KIND_LH, TIER_WC, CHAMP_OLY_LH, 0, 2, 1);
		addEvent(pOut, &ubCount, 13, ubVenue, CAL_KIND_TLH, TIER_WC, CHAMP_OLY_TEAM, 0, 2, 0);
	}
	if(calSeasonHasWch(ubSeason)) {
		UBYTE ubVenue = g_pHostWch[((ubSeason - 1) / 2) & 7];
		addEvent(pOut, &ubCount, 11, ubVenue, CAL_KIND_NH, TIER_WC, CHAMP_WCH_NH, 0, 2, 1);
		addEvent(pOut, &ubCount, 12, ubVenue, CAL_KIND_LH, TIER_WC, CHAMP_WCH_LH, 0, 2, 1);
		addEvent(pOut, &ubCount, 13, ubVenue, CAL_KIND_TLH, TIER_WC, CHAMP_WCH_TEAM, 0, 2, 0);
	}
	if(calSeasonHasSfwc(ubSeason)) {
		UBYTE ubVenue = g_pHostSfwc[((ubSeason - 2) / 2) & 7];
		addEvent(pOut, &ubCount, 14, ubVenue, CAL_KIND_FH, TIER_WC, CHAMP_SFWC_IND, 0, 4, 1);
		addEvent(pOut, &ubCount, 15, ubVenue, CAL_KIND_TFH, TIER_WC, CHAMP_SFWC_TEAM, 0, 2, 0);
	}
	// stable insertion sort by week
	for(UBYTE i = 1; i < ubCount; ++i) {
		tCalEvent sE = pOut[i];
		BYTE j = i - 1;
		while(j >= 0 && pOut[j].ubWeek > sE.ubWeek) {
			pOut[j + 1] = pOut[j];
			--j;
		}
		pOut[j + 1] = sE;
	}
	return ubCount;
}
