/* ASJ - career mode, see career.h. Menu-time logic: 32-bit math is fine. */
#include "career.h"
#include "hill.h"

// ------------------------------------------------------------------ helpers

static void zeroBytes(void *pDst, UWORD uwLen) {
	UBYTE *p = (UBYTE *)pDst;
	while(uwLen--) {
		*p++ = 0;
	}
}

UBYTE careerClamp(WORD wV, WORD wMin, WORD wMax) {
	return (UBYTE)(wV < wMin ? wMin : wV > wMax ? wMax : wV);
}

#define MONEY_MAX 99999999L

void careerAddMoney(tCareer *pC, LONG lAmount) {
	LONG l = pC->sP.lMoney + lAmount;
	pC->sP.lMoney = l > MONEY_MAX ? MONEY_MAX : l < 0 ? 0 : l;
}

void careerAddFans(tCareer *pC, WORD wAmount) {
	LONG l = (LONG)pC->sP.uwFans + wAmount;
	pC->sP.uwFans = l < 0 ? 0 : l > 9999 ? 9999 : (UWORD)l;
}

void careerAddMorale(tCareer *pC, WORD wAmount) {
	pC->sP.ubMorale = careerClamp((WORD)pC->sP.ubMorale + wAmount, 0, 100);
}

void careerAddTrust(tCareer *pC, WORD wAmount) {
	pC->sP.ubCoachTrust = careerClamp((WORD)pC->sP.ubCoachTrust + wAmount, 0, 100);
}

void careerAddSponsorMood(tCareer *pC, WORD wAmount) {
	pC->sP.ubSponsorMood = careerClamp((WORD)pC->sP.ubSponsorMood + wAmount, 0, 100);
}

static WORD clampW(WORD w, WORD wMin, WORD wMax) {
	return w < wMin ? wMin : w > wMax ? wMax : w;
}

void careerRivalName(const tCareer *pC, UWORD uwRival, char *szOut) {
	if(uwRival >= CAREER_RIVALS) {
		szOut[0] = 0;
		return;
	}
	rosterNameFormat(szOut, pC->pRival[uwRival].uwFirst, pC->pRival[uwRival].uwLast);
}

static void copyStr(char *szDst, const char *szSrc, UBYTE ubMax) {
	UBYTE i = 0;
	while(szSrc[i] && i < ubMax) {
		szDst[i] = szSrc[i];
		++i;
	}
	szDst[i] = 0;
}

BYTE careerSnowTemp(const tCareer *pC, UBYTE ubEventIdx) {
	ULONG h = rngHash(pC->ulSeed ^ 0x5A0, pC->ubSeason * 64UL + ubEventIdx);
	return (BYTE)(-14 + (BYTE)((h >> 8) % 16));
}

UBYTE careerRecordKind(UBYTE ubKind) {
	return ubKind == CAL_KIND_NH ? 0 : (ubKind == CAL_KIND_LH || ubKind == CAL_KIND_TLH) ? 1 : 2;
}

UBYTE careerIdealWax(BYTE bSnowTemp) {
	return bSnowTemp < -12 ? 0 : bSnowTemp < -7 ? 1 : bSnowTemp < -3 ? 2 : 3;
}

// ------------------------------------------------------------------ rivals

static UBYTE rivalEff(const tRival *pR) {
	return careerClamp((WORD)pR->ubSkill + pR->bForm, 0, 100);
}

static void spawnRookie(tCareer *pC, tRival *pR) {
	UWORD uwTotal = 0;
	for(UBYTE n = 0; n < g_ubNationCount; ++n) {
		uwTotal += g_pNations[n].ubWeight;
	}
	UWORD uwPick = rngRange(&pC->sRng, uwTotal);
	UBYTE ubNat = 0;
	while(ubNat < g_ubNationCount - 1 && uwPick >= g_pNations[ubNat].ubWeight) {
		uwPick -= g_pNations[ubNat].ubWeight;
		++ubNat;
	}
	const tNation *pN = &g_pNations[ubNat];
	zeroBytes(pR, sizeof(*pR));
	pR->ubNation = ubNat;
	pR->uwFirst = pN->uwFirstStart + rngRange(&pC->sRng, pN->uwFirstCount);
	pR->uwLast = pN->uwLastStart + rngRange(&pC->sRng, pN->uwLastCount);
	pR->ubAge = (UBYTE)rngBetween(&pC->sRng, 16, 19);
	WORD wSkill = rngBetween(&pC->sRng, 30, 56);
	UBYTE ubTalent = rngRange(&pC->sRng, 40);
	if(ubTalent < 8) {
		wSkill = rngBetween(&pC->sRng, 55, 68);       // a talent
	}
	else if(ubTalent == 8) {
		wSkill = rngBetween(&pC->sRng, 66, 76);       // a prodigy
	}
	pR->ubSkill = (UBYTE)wSkill;
	pR->ubStatus = RIVAL_ACTIVE;
	pR->ubTier = TIER_CC;
}

// Top CAREER_WC_FIELD active rivals by skill form the World Cup tier
static void assignTiers(tCareer *pC) {
	UBYTE pIdx[CAREER_RIVALS];
	UWORD uwN = 0;
	for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
		pC->pRival[i].ubTier = TIER_CC;
		if(pC->pRival[i].ubStatus == RIVAL_ACTIVE) {
			pIdx[uwN++] = (UBYTE)i;
		}
	}
	// insertion sort by skill, higher first (stable: lower index first)
	for(UWORD i = 1; i < uwN; ++i) {
		UBYTE v = pIdx[i];
		WORD j = i - 1;
		while(j >= 0 && pC->pRival[pIdx[j]].ubSkill < pC->pRival[v].ubSkill) {
			pIdx[j + 1] = pIdx[j];
			--j;
		}
		pIdx[j + 1] = v;
	}
	for(UWORD i = 0; i < uwN && i < CAREER_WC_FIELD; ++i) {
		pC->pRival[pIdx[i]].ubTier = TIER_WC;
	}
}

static void resetSeasonPts(tCareer *pC) {
	for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
		pC->pRival[i].uwPts = 0;
		pC->pRival[i].ubWins = 0;
		pC->pRival[i].ubPodiums = 0;
	}
	pC->sP.uwPts = 0;
	pC->sP.ubWins = 0;
	pC->sP.ubPodiums = 0;
}

static void rollRivalForms(tCareer *pC) {
	for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
		tRival *pR = &pC->pRival[i];
		if(pR->ubStatus != RIVAL_ACTIVE) {
			continue;
		}
		WORD wF = (pR->bForm * 2) / 3 + rngNormal(&pC->sRng) * 5 / 256;
		pR->bForm = (BYTE)clampW(wF, -12, 10);
	}
}

static void startSeason(tCareer *pC) {
	pC->ubCalCount = calBuildSeason(pC->pCal, pC->ubSeason, pC->isShort);
	pC->ubEvent = 0;
	pC->ubEventsPlayed = 0;
	pC->eState = CST_EVENT;
	pC->sP.ubAge = (UBYTE)(CAREER_START_AGE + pC->ubSeason - 1);
	resetSeasonPts(pC);
	pC->sP.ubEvents = 0;
	pC->sP.ubNoPtsRun = 0;
	pC->sP.ubCcPodiums = 0;
	pC->sP.uwTourPts = 0;
	for(UBYTE i = 0; i < 3; ++i) {
		pC->sP.ubMedals[i] = 0;
	}
	for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
		pC->pRival[i].uwTourPts = 0;
	}
	// off-season training block
	pC->sP.ubTrainLeft = careerClamp((WORD)pC->sP.ubTrainLeft + 6, 0, CAREER_TRAIN_MAX);
	pC->sP.ubFatigue = pC->sP.ubFatigue / 3;
	pC->sP.ubIllness = 0;
	pC->sP.ubInjury = 0;
	rollRivalForms(pC);
	pC->isPlanned = 0;
}

void careerNew(
	tCareer *pC, ULONG ulSeed, const char *szName, UBYTE ubNation,
	const UWORD *pKit, UBYTE isShort
) {
	zeroBytes(pC, sizeof(*pC));
	pC->ulSeed = ulSeed;
	rngSeed(&pC->sRng, ulSeed);
	pC->ubSeason = 1;
	pC->isShort = isShort;
	// player
	tPlayer *pP = &pC->sP;
	copyStr(pP->szName, szName, CAREER_NAME_LEN);
	pP->ubNation = ubNation < g_ubNationCount ? ubNation : 0;
	for(UBYTE i = 0; i < 3; ++i) {
		pP->pKit[i] = pKit ? (pKit[i] & 0xFFF) : g_pJumperKitDefault[i];
	}
	pP->ubAge = CAREER_START_AGE;
	static const UBYTE s_pStart[STAT_COUNT] = {40, 38, 42, 40, 45, 50};
	for(UBYTE i = 0; i < STAT_COUNT; ++i) {
		pP->pStat[i] = careerClamp(s_pStart[i] + rngBetween(&pC->sRng, -3, 3), 0, 100);
	}
	pP->ubTier = TIER_CC;
	pP->ubWax = 2;
	pP->lMoney = 3000;
	pP->uwFans = 5;
	pP->ubCoachTrust = 50;
	pP->ubMorale = 60;
	pP->ubSponsorMood = 50;
	pP->ubFatigue = 0;
	// rivals: the roster, then generated rookies up to the target count
	UWORD uwSlot = 0;
	for(UWORD i = 0; i < g_uwRosterCount && uwSlot < CAREER_RIVALS; ++i, ++uwSlot) {
		const tRosterEntry *pE = &g_pRoster[i];
		tRival *pR = &pC->pRival[uwSlot];
		pR->uwFirst = NAME_ROSTER;
		pR->uwLast = i;
		pR->ubNation = pE->ubNation;
		WORD wAge = CAREER_START_YEAR - (WORD)pE->uwBirth;
		pR->ubAge = (UBYTE)(wAge < 16 ? 16 : wAge);
		pR->ubSkill = careerClamp((WORD)pE->ubSkill + rngBetween(&pC->sRng, -2, 2), 1, 99);
		// later stars wait for their real debut season (activateDebutants)
		pR->ubStatus = pE->uwDebut > CAREER_START_YEAR ? RIVAL_WAITING : RIVAL_ACTIVE;
	}
	// generated jumpers fill the field up to CAREER_RIVAL_ACTIVE
	{
		UWORD uwActive = 0;
		for(UWORD i = 0; i < uwSlot; ++i) {
			uwActive += pC->pRival[i].ubStatus == RIVAL_ACTIVE;
		}
		while(uwActive < CAREER_RIVAL_ACTIVE && uwSlot < CAREER_RIVALS) {
			spawnRookie(pC, &pC->pRival[uwSlot++]);
			++uwActive;
		}
	}
	// veterans that are past retirement age at the start of the career
	for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
		if(pC->pRival[i].ubStatus == RIVAL_ACTIVE && pC->pRival[i].ubAge >= 42) {
			pC->pRival[i].ubStatus = RIVAL_RETIRED;
		}
	}
	for(UWORD i = 0; i < uwSlot; ++i) {
		if(pC->pRival[i].ubStatus == RIVAL_RETIRED) {
			spawnRookie(pC, &pC->pRival[i]);
		}
	}
	// hill records start well above what is normally jumped
	for(UBYTE v = 0; v < g_ubVenueCount && v < CAREER_VENUES; ++v) {
		for(UBYTE k = 0; k < 3; ++k) {
			BYTE bHill = g_pVenues[v].pHill[k];
			tHillRecord *pR = &pC->pRec[v][k];
			pR->uwFirst = 0xFFFF;
			pR->uwLast = 0xFFFF;
			if(bHill >= 0) {
				pR->uwDm = (UWORD)(((ULONG)g_pHills[bHill].sInfo.fHs * 10) >> 16) + 60;
			}
		}
	}
	assignTiers(pC);
	startSeason(pC);
	pP->ubTrainLeft = 6;
}

// ------------------------------------------------------------------ player numbers

// Adjustment of every stat by form, fatigue, illness (skill points)
static WORD statAdj(const tPlayer *pP) {
	WORD wForm = (WORD)pP->pStat[STAT_FORM] + pP->bHomeForm;
	WORD w = (wForm - 50) / 5 - (WORD)pP->ubFatigue / 10;
	if(pP->ubIllness) {
		w -= 6;
	}
	return w;
}

static UBYTE waxSteps(const tPlayer *pP, BYTE bSnowTemp) {
	if(bSnowTemp == CAREER_NO_TEMP) {
		return 0;
	}
	WORD wD = (WORD)pP->ubWax - careerIdealWax(bSnowTemp);
	return (UBYTE)((wD < 0 ? -wD : wD) + pP->ubWaxPenalty);
}

UBYTE careerPlayerSkill(const tCareer *pC, BYTE bSnowTemp) {
	const tPlayer *pP = &pC->sP;
	WORD wAdj = statAdj(pP);
	LONG lSum = (LONG)2 * pP->pStat[STAT_TAKEOFF] + 4 * pP->pStat[STAT_FLIGHT] +
		2 * pP->pStat[STAT_LANDING] + pP->pStat[STAT_NERVES] + pP->pStat[STAT_FITNESS];
	LONG l10 = lSum + 10 * wAdj;                 // skill x 10
	l10 += pP->pEquip[SHOP_SKIS] * 12 + pP->pEquip[SHOP_SUIT] * 17 + pP->pEquip[SHOP_BINDINGS] * 7;
	if(pP->isAggressive) {
		l10 += 33;
	}
	l10 -= (LONG)waxSteps(pP, bSnowTemp) * 20;
	return careerClamp((WORD)((l10 + 5) / 10), 0, 100);
}

void careerPlayerMods(const tCareer *pC, BYTE bSnowTemp, tJumperMods *pMods) {
	const tPlayer *pP = &pC->sP;
	WORD wAdj = statAdj(pP);
	UBYTE ubPush = careerClamp((3 * (WORD)pP->pStat[STAT_TAKEOFF] + pP->pStat[STAT_FITNESS]) / 4 + wAdj, 0, 100);
	UBYTE ubLift = careerClamp((WORD)pP->pStat[STAT_FLIGHT] + wAdj, 0, 100);
	UBYTE ubLand = careerClamp((WORD)pP->pStat[STAT_LANDING] + wAdj, 0, 100);
	UBYTE ubInst = careerClamp((WORD)pP->pStat[STAT_NERVES] + wAdj, 0, 100);
	aiPartsToMods(ubPush, ubLift, ubLand, ubInst, pMods);
	// equipment: a few tenths of a percent each
	if(pP->pEquip[SHOP_SKIS]) {
		pMods->fInrunFric = fix16_mul(pMods->fInrunFric, fix16_one - pP->pEquip[SHOP_SKIS] * F16(0.006));
	}
	UBYTE ubSteps = waxSteps(pP, bSnowTemp);
	if(ubSteps) {
		pMods->fInrunFric = fix16_mul(pMods->fInrunFric, fix16_one + ubSteps * F16(0.015));
	}
	fix16_t fLift = pP->pEquip[SHOP_SUIT] * F16(0.0015) + (pP->isAggressive ? F16(0.003) : 0);
	if(fLift) {
		pMods->fLift = fix16_mul(pMods->fLift, fix16_one + fLift);
	}
	if(pP->pEquip[SHOP_BINDINGS]) {
		pMods->fInstab = fix16_mul(pMods->fInstab, fix16_one - pP->pEquip[SHOP_BINDINGS] * F16(0.03));
	}
}

// ------------------------------------------------------------------ events

static UBYTE isRelevant(const tCareer *pC, const tCalEvent *pE) {
	return pE->ubChamp != CHAMP_NONE || pE->ubTier == pC->sP.ubTier;
}

static UBYTE nextRelevant(const tCareer *pC, UBYTE ubFrom) {
	for(UBYTE i = ubFrom; i < pC->ubCalCount; ++i) {
		if(isRelevant(pC, &pC->pCal[i])) {
			return i;
		}
	}
	return 0xFF;
}

// Candidates of a nation, best first: rival indices; the player is
// COMP_ID_PLAYER. eff = skill + form (+ trust bonus for the player).
static WORD effOf(const tCareer *pC, UWORD uwId) {
	if(uwId == COMP_ID_PLAYER) {
		return (WORD)careerPlayerSkill(pC, CAREER_NO_TEMP) + ((WORD)pC->sP.ubCoachTrust - 50) / 10;
	}
	return rivalEff(&pC->pRival[uwId]);
}

// Fills pOut with the nation's ubMax best (rivals of any tier + the player
// when ubPlayerNation matches). Returns the count.
static UBYTE nationTop(const tCareer *pC, UBYTE ubNation, UBYTE ubMax, UWORD *pOut, UBYTE isPlayerEligible) {
	UBYTE n = 0;
	for(UWORD i = 0; i <= CAREER_RIVALS; ++i) {
		UWORD uwId = i;
		if(i == CAREER_RIVALS) {
			if(!isPlayerEligible || pC->sP.ubNation != ubNation) {
				break;
			}
			uwId = COMP_ID_PLAYER;
		}
		else if(pC->pRival[i].ubStatus != RIVAL_ACTIVE || pC->pRival[i].ubNation != ubNation) {
			continue;
		}
		WORD wE = effOf(pC, uwId);
		WORD j = n;
		if(n < ubMax) {
			++n;
		}
		else if(wE <= effOf(pC, pOut[n - 1])) {
			continue;
		}
		else {
			j = n - 1;
		}
		while(j > 0 && effOf(pC, pOut[j - 1]) < wE) {
			pOut[j] = pOut[j - 1];
			--j;
		}
		pOut[j] = uwId;
	}
	return n;
}

static UBYTE playerSelected(const tCareer *pC, UBYTE ubMax) {
	UWORD pTop[4];
	UBYTE n = nationTop(pC, pC->sP.ubNation, ubMax, pTop, 1);
	for(UBYTE i = 0; i < n; ++i) {
		if(pTop[i] == COMP_ID_PLAYER) {
			return 1;
		}
	}
	return 0;
}

static UBYTE playerStarts(const tCareer *pC, const tCalEvent *pE) {
	if(pC->sP.ubInjury) {
		return 0;
	}
	if(pE->ubChamp != CHAMP_NONE) {
		return playerSelected(pC, COMP_TEAM_SIZE);
	}
	if(pE->ubTier != pC->sP.ubTier) {
		return 0;
	}
	if(pE->isTeam) {
		return pC->sP.ubTier == TIER_WC && playerSelected(pC, COMP_TEAM_SIZE);
	}
	return 1;
}

UBYTE careerEventInfo(const tCareer *pC, tCareerEvent *pEv) {
	if(pC->eState != CST_EVENT) {
		return 0;
	}
	UBYTE ubIdx = nextRelevant(pC, pC->ubEvent);
	if(ubIdx == 0xFF) {
		return 0;
	}
	const tCalEvent *pE = &pC->pCal[ubIdx];
	pEv->sCal = *pE;
	pEv->ubIndex = ubIdx;
	pEv->szVenue = g_pVenues[pE->ubVenue].szName;
	pEv->ubVenueNation = g_pVenues[pE->ubVenue].ubNation;
	pEv->isHome = pEv->ubVenueNation == pC->sP.ubNation;
	pEv->bSnowTemp = careerSnowTemp(pC, ubIdx);
	pEv->ubIdealWax = careerIdealWax(pEv->bSnowTemp);
	pEv->isPlayerStarting = playerStarts(pC, pE);
	UBYTE ubNo = 0, ubTotal = 0, ubPrevWeek = pE->ubWeek;
	for(UBYTE i = 0; i < pC->ubCalCount; ++i) {
		if(isRelevant(pC, &pC->pCal[i])) {
			if(i < ubIdx) {
				ubPrevWeek = pC->pCal[i].ubWeek;
			}
			if(i <= ubIdx) {
				++ubNo;
			}
			++ubTotal;
		}
	}
	pEv->ubNo = ubNo;
	pEv->ubTotal = ubTotal;
	pEv->ubWeeksSince = pE->ubWeek - ubPrevWeek;
	return 1;
}

// ---- field building

static void fillEntrant(tCompEntrant *pE, const tCareer *pC, UWORD uwId, BYTE bBonus) {
	zeroBytes(pE, sizeof(*pE));
	pE->uwId = uwId;
	if(uwId == COMP_ID_PLAYER) {
		pE->isPlayer = 1;
		pE->ubNation = pC->sP.ubNation;
		pE->ubSkill = careerClamp((WORD)careerPlayerSkill(pC, careerSnowTemp(pC, nextRelevant(pC, pC->ubEvent))) + bBonus, 0, 100);
		copyStr(pE->szName, pC->sP.szName, COMP_NAME_LEN - 1);
	}
	else {
		const tRival *pR = &pC->pRival[uwId];
		pE->ubNation = pR->ubNation;
		pE->ubSkill = pR->ubSkill;
		pE->bForm = pR->bForm;
		rosterNameFormat(pE->szName, pR->uwFirst, pR->uwLast);
	}
}

// seed value of an id: season points first, skill second
static LONG seedKey(const tCareer *pC, UWORD uwId) {
	if(uwId == COMP_ID_PLAYER) {
		return (LONG)pC->sP.uwPts * 256 + careerPlayerSkill(pC, CAREER_NO_TEMP);
	}
	return (LONG)pC->pRival[uwId].uwPts * 256 + rivalEff(&pC->pRival[uwId]);
}

static void sortIds(const tCareer *pC, UWORD *pIds, UBYTE ubN, UBYTE isBySkill) {
	for(UBYTE i = 1; i < ubN; ++i) {
		UWORD v = pIds[i];
		LONG lV = isBySkill ? effOf(pC, v) : seedKey(pC, v);
		BYTE j = i - 1;
		while(j >= 0 && (isBySkill ? effOf(pC, pIds[j]) : seedKey(pC, pIds[j])) < lV) {
			pIds[j + 1] = pIds[j];
			--j;
		}
		pIds[j + 1] = v;
	}
}

static UBYTE buildIndividualField(
	tCareer *pC, const tCalEvent *pE, UBYTE isPlayerIn, BYTE bBonus, tCompEntrant *pOut
) {
	UWORD pIds[COMP_MAX_ENTRANTS + 8];
	UBYTE n = 0;
	UBYTE isChamp = pE->ubChamp != CHAMP_NONE;
	if(isChamp) {
		// every nation sends its best 4
		for(UBYTE nat = 0; nat < g_ubNationCount; ++nat) {
			UWORD pTop[COMP_TEAM_SIZE];
			UBYTE k = nationTop(pC, nat, COMP_TEAM_SIZE, pTop, isPlayerIn);
			for(UBYTE i = 0; i < k && n < COMP_MAX_ENTRANTS; ++i) {
				pIds[n++] = pTop[i];
			}
		}
		sortIds(pC, pIds, n, 1);
	}
	else {
		UWORD pCand[CAREER_RIVALS];
		UWORD uwC = 0;
		for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
			if(pC->pRival[i].ubStatus == RIVAL_ACTIVE && pC->pRival[i].ubTier == pE->ubTier) {
				pCand[uwC++] = i;
			}
		}
		if(pE->ubTier == TIER_CC) {
			// a different part of the field each time: shuffle, keep 49
			for(UWORD i = uwC; i > 1; --i) {
				UWORD j = rngRange(&pC->sRng, i);
				UWORD t = pCand[i - 1];
				pCand[i - 1] = pCand[j];
				pCand[j] = t;
			}
			if(uwC > 49) {
				uwC = 49;
			}
		}
		for(UWORD i = 0; i < uwC && n < COMP_MAX_ENTRANTS - 1; ++i) {
			pIds[n++] = pCand[i];
		}
		if(isPlayerIn) {
			pIds[n++] = COMP_ID_PLAYER;
		}
		sortIds(pC, pIds, n, 0);
	}
	for(UBYTE i = 0; i < n; ++i) {
		fillEntrant(&pOut[i], pC, pIds[i], bBonus);
	}
	return n;
}

#define NATIONS_MAX 40

static UBYTE buildTeamField(tCareer *pC, UBYTE isPlayerIn, BYTE bBonus, tCompEntrant *pOut) {
	// nations with four jumpers, the best 12 by the sum of their four
	static UWORD s_pTeam[NATIONS_MAX][COMP_TEAM_SIZE];
	UWORD pSum[NATIONS_MAX];
	UBYTE pNat[NATIONS_MAX], ubNat = 0;
	for(UBYTE nat = 0; nat < g_ubNationCount && nat < NATIONS_MAX; ++nat) {
		UBYTE k = nationTop(pC, nat, COMP_TEAM_SIZE, s_pTeam[nat], isPlayerIn);
		if(k == COMP_TEAM_SIZE) {
			UWORD uwSum = 0;
			for(UBYTE i = 0; i < k; ++i) {
				uwSum += effOf(pC, s_pTeam[nat][i]);
			}
			pSum[nat] = uwSum;
			pNat[ubNat++] = nat;
		}
	}
	for(UBYTE i = 1; i < ubNat; ++i) {
		UBYTE v = pNat[i];
		BYTE j = i - 1;
		while(j >= 0 && pSum[pNat[j]] < pSum[v]) {
			pNat[j + 1] = pNat[j];
			--j;
		}
		pNat[j + 1] = v;
	}
	if(ubNat > COMP_MAX_TEAMS) {
		ubNat = COMP_MAX_TEAMS;
	}
	UBYTE n = 0;
	for(UBYTE t = 0; t < ubNat; ++t) {
		for(UBYTE m = 0; m < COMP_TEAM_SIZE; ++m) {
			fillEntrant(&pOut[n], pC, s_pTeam[pNat[t]][m], bBonus);
			pOut[n].ubTeam = t;
			++n;
		}
	}
	return n;
}

static UBYTE buildComp(tCareer *pC, tComp *pComp, BYTE bBonus) {
	tCareerEvent sEv;
	if(!careerEventInfo(pC, &sEv)) {
		return 0xFF;
	}
	const tCalEvent *pE = &sEv.sCal;
	// contest events FIRST: the home-crowd form bonus (bHomeForm) must be
	// in the player's skill / mods computed below
	eventsRollContest(pC, &sEv, &pC->sPlan);
	pC->isPlanned = 1;
	static tCompEntrant s_pEnt[COMP_MAX_ENTRANTS];
	UBYTE n;
	if(pE->isTeam) {
		n = buildTeamField(pC, sEv.isPlayerStarting, bBonus, s_pEnt);
	}
	else {
		n = buildIndividualField(pC, pE, sEv.isPlayerStarting, bBonus, s_pEnt);
	}
	tCompDef sDef;
	zeroBytes(&sDef, sizeof(sDef));
	sDef.eType = pE->isTeam ? COMP_TEAM : COMP_INDIVIDUAL;
	sDef.ubHill = pE->ubHill;
	sDef.ubRounds = pE->ubRounds;
	sDef.isQuali = pE->isQuali;
	sDef.ubPreQual = pE->isQuali ? 10 : 0;
	sDef.ubFieldMax = 50;
	sDef.ubCut = 30;
	sDef.ubTeamFinalists = 8;
	sDef.ubDsqPermille = 3;
	sDef.isWindComp = 1;
	sDef.ulSeed = rngNext(&pC->sRng);
	sDef.sWind.fMean = (fix16_t)rngBetween(&pC->sRng, -120, 140) * 655;
	sDef.sWind.fVar = F16(0.5) + (fix16_t)rngRange(&pC->sRng, 61) * 655;
	sDef.sWind.fCross = (fix16_t)rngRange(&pC->sRng, 81) * 655;
	sDef.sWind.uwSeed = (UWORD)rngNext(&pC->sRng);
	careerPlayerMods(pC, sEv.bSnowTemp, &sDef.sPlayerMods);
	for(UBYTE i = 0; i < 3; ++i) {
		sDef.pKit[i] = pC->sP.pKit[i];
	}
	tEventPlan *pPlan = &pC->sPlan;
	sDef.ubCancelRound = pPlan->ubCancelRound;
	sDef.isForceGateChange = pPlan->isForceGateChange;
	if(pPlan->isWeatherDelay) {
		sDef.sWind.fVar += F16(0.4);
	}
	if(!n || !compInit(pComp, &sDef, s_pEnt, n)) {
		return 0xFF;
	}
	UBYTE ubPlayer = 0xFF;
	for(UBYTE i = 0; i < pComp->ubEntryCount; ++i) {
		if(pComp->pEntry[i].sE.isPlayer) {
			ubPlayer = i;
		}
	}
	// a rival's suit is found illegal
	if(pPlan->ulMask & (1UL << EVT_DSQ_RIVAL_SUIT)) {
		UBYTE ubTop = pComp->ubEntryCount / 2;
		UBYTE ubPick = 0xFF;
		for(UBYTE tries = 0; tries < 8 && ubTop; ++tries) {
			UBYTE e = rngRange(&pC->sRng, ubTop);
			if(!pComp->pEntry[e].sE.isPlayer) {
				ubPick = e;
				break;
			}
		}
		if(ubPick != 0xFF) {
			pPlan->uwDsqRival = pComp->pEntry[ubPick].sE.uwId;
			compForceDsq(pComp, ubPick, pComp->ubFirstMain + pPlan->ubDsqRivalRound - 1);
			for(UBYTE i = 0; i < pPlan->ubCount; ++i) {
				if(pPlan->pRes[i].ubId == EVT_DSQ_RIVAL_SUIT) {
					pPlan->pRes[i].lArg0 = pPlan->uwDsqRival;
					pPlan->pRes[i].lArg1 = pPlan->ubDsqRivalRound;
				}
			}
		}
		else {
			pPlan->ulMask &= ~(1UL << EVT_DSQ_RIVAL_SUIT);
		}
	}
	if(pPlan->ubDsqPlayerRound && ubPlayer != 0xFF) {
		compForceDsq(pComp, ubPlayer, pComp->ubFirstMain + pPlan->ubDsqPlayerRound - 1);
	}
	return ubPlayer;
}

UBYTE careerBuildComp(tCareer *pC, tComp *pComp) {
	return buildComp(pC, pComp, 0);
}

// ------------------------------------------------------------------ finishing an event

static const UWORD s_pPrizeWc[30] = {
	6000, 4500, 3500, 2750, 2250, 2000, 1750, 1500, 1350, 1200,
	1100, 1000, 900, 800, 750, 700, 650, 600, 550, 500,
	450, 400, 350, 300, 250, 225, 200, 175, 150, 125,
};

static LONG prizeFor(UBYTE ubRank, UBYTE ubTier, UBYTE isChamp, UBYTE isTeam) {
	LONG l = ubRank >= 1 && ubRank <= 30 ? s_pPrizeWc[ubRank - 1] : 50;
	if(ubTier == TIER_CC) {
		l = l / 6;
	}
	if(isChamp) {
		l *= 2;
	}
	if(isTeam) {
		l /= 4;
	}
	return l;
}

static UWORD dmOf(fix16_t fDist) {
	return (UWORD)(((ULONG)fDist * 10) >> 16);
}

// Season standings of the player's tier, best first
UWORD careerStandings(const tCareer *pC, tCareerStand *pOut, UWORD uwMax) {
	UWORD n = 0;
	for(UWORD i = 0; i <= CAREER_RIVALS && n < uwMax; ++i) {
		tCareerStand *pS = &pOut[n];
		if(i == CAREER_RIVALS) {
			pS->uwId = COMP_ID_PLAYER;
			pS->uwPts = pC->sP.uwPts;
			pS->ubWins = pC->sP.ubWins;
			pS->ubPodiums = pC->sP.ubPodiums;
		}
		else {
			const tRival *pR = &pC->pRival[i];
			if(pR->ubStatus != RIVAL_ACTIVE || pR->ubTier != pC->sP.ubTier || !pR->uwPts) {
				continue;
			}
			pS->uwId = i;
			pS->uwPts = pR->uwPts;
			pS->ubWins = pR->ubWins;
			pS->ubPodiums = pR->ubPodiums;
		}
		if(i == CAREER_RIVALS && !pC->sP.uwPts && !pC->sP.ubEvents) {
			continue;
		}
		++n;
	}
	for(UWORD i = 1; i < n; ++i) {
		tCareerStand sV = pOut[i];
		WORD j = i - 1;
		while(j >= 0 && (pOut[j].uwPts < sV.uwPts || (pOut[j].uwPts == sV.uwPts && pOut[j].ubWins < sV.ubWins))) {
			pOut[j + 1] = pOut[j];
			--j;
		}
		pOut[j + 1] = sV;
	}
	for(UWORD i = 0; i < n; ++i) {
		pOut[i].ubRank = (i && pOut[i - 1].uwPts == pOut[i].uwPts && pOut[i - 1].ubWins == pOut[i].ubWins) ?
			pOut[i - 1].ubRank : (UBYTE)(i + 1 > 255 ? 255 : i + 1);
	}
	return n;
}

static UBYTE playerStandRank(const tCareer *pC) {
	static tCareerStand s_pSt[CAREER_RIVALS + 1];
	UWORD n = careerStandings(pC, s_pSt, CAREER_RIVALS + 1);
	for(UWORD i = 0; i < n; ++i) {
		if(s_pSt[i].uwId == COMP_ID_PLAYER) {
			return s_pSt[i].ubRank;
		}
	}
	return 0;
}

static UBYTE tourRankOfPlayer(const tCareer *pC) {
	UBYTE ubRank = 1;
	for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
		if(pC->pRival[i].uwTourPts > pC->sP.uwTourPts) {
			++ubRank;
		}
	}
	return ubRank;
}

static void setRecord(tCareer *pC, UBYTE ubVenue, UBYTE ubKind, UWORD uwDm, UWORD uwFirst, UWORD uwLast, UBYTE isPlayer, tCareerResult *pRes) {
	if(ubVenue >= CAREER_VENUES) {
		return;
	}
	tHillRecord *pR = &pC->pRec[ubVenue][ubKind];
	if(uwDm <= pR->uwDm) {
		return;
	}
	pR->uwDm = uwDm;
	pR->uwFirst = uwFirst;
	pR->uwLast = uwLast;
	pR->ubSeason = pC->ubSeason;
	if(isPlayer) {
		pRes->isHillRecord = 1;
	}
	else {
		pRes->isRivalRecord = 1;
	}
}

static void callUp(tCareer *pC, tCareerResult *pRes) {
	pC->sP.ubTier = TIER_WC;
	pC->sP.ubNoPtsRun = 0;
	pC->sP.ubCoachTrust = careerClamp((WORD)pC->sP.ubCoachTrust + 5, 0, 100);
	pC->sP.ubMorale = careerClamp((WORD)pC->sP.ubMorale + 10, 0, 100);
	resetSeasonPts(pC);
	pC->sP.ubEvents = 0;
	pRes->isCallup = 1;
}

static UBYTE ccEventsTotal(const tCareer *pC) {
	UBYTE n = 0;
	for(UBYTE i = 0; i < pC->ubCalCount; ++i) {
		n += (pC->pCal[i].ubTier == TIER_CC && pC->pCal[i].ubChamp == CHAMP_NONE) ? 1 : 0;
	}
	return n;
}

static WORD fansForRank(UBYTE ubRank) {
	return ubRank == 1 ? 8 : ubRank <= 3 ? 4 : ubRank <= 10 ? 2 : ubRank <= 30 ? 1 : 0;
}

void careerFinishEvent(tCareer *pC, tComp *pComp, tCareerResult *pRes) {
	tCareerEvent sEv;
	zeroBytes(pRes, sizeof(*pRes));
	if(!careerEventInfo(pC, &sEv)) {
		return;
	}
	if(pComp->eState != CS_DONE) {
		compSimAll(pComp);
	}
	const tCalEvent *pE = &sEv.sCal;
	tPlayer *pP = &pC->sP;
	UBYTE ubFm = pComp->ubFirstMain;
	UBYTE isChamp = pE->ubChamp != CHAMP_NONE;
	UBYTE isTeam = pE->isTeam;
	pRes->ubChamp = pE->ubChamp;
	pRes->isTeam = isTeam;
	pRes->isCancelled = pComp->isCancelled;
	pRes->isHomeCrowd = (pC->sPlan.ulMask & (1UL << EVT_HOME_CROWD)) != 0;
	pRes->isRivalDsq = (pC->sPlan.ulMask & (1UL << EVT_DSQ_RIVAL_SUIT)) != 0;
	UBYTE ubKind = careerRecordKind(pE->ubKind);
	UBYTE ubPlayer = 0xFF;
	for(UBYTE i = 0; i < pComp->ubEntryCount; ++i) {
		if(pComp->pEntry[i].sE.isPlayer) {
			ubPlayer = i;
		}
	}
	pRes->isStarted = ubPlayer != 0xFF;
	pRes->uwWinner = RIVAL_NONE;
	if(isTeam && pComp->ubTeamCount) {
		pRes->uwWinner = pComp->pEntry[pComp->pTeam[pComp->pTeamStand[0]].pMember[0]].sE.uwId;
	}
	else if(pComp->ubStandCount) {
		pRes->uwWinner = pComp->pEntry[pComp->pStand[0].ubEntry].sE.uwId;
	}
	for(UBYTE i = 0; i < pComp->ubEntryCount; ++i) {
		pRes->ubFieldSize += (pComp->pEntry[i].pFlags[ubFm] & CF_JUMPED) ? 1 : 0;
	}

	// ---- records (every jump of the event)
	for(UBYTE i = 0; i < pComp->ubEntryCount; ++i) {
		const tCompEntry *pEn = &pComp->pEntry[i];
		for(UBYTE r = 0; r < pComp->ubRoundCount; ++r) {
			if((pEn->pFlags[r] & (CF_JUMPED | CF_DSQ)) != CF_JUMPED) {
				continue;
			}
			UWORD uwDm = dmOf(pEn->pDist[r]);
			if(pEn->sE.isPlayer) {
				setRecord(pC, pE->ubVenue, ubKind, uwDm, NAME_PLAYER, 0, 1, pRes);
				if(pEn->pDist[r] > pRes->fBestDist) {
					pRes->fBestDist = pEn->pDist[r];
				}
				if(uwDm > pP->pBest[ubKind]) {
					if(pP->pBest[ubKind]) {
						pRes->isPb = 1;
					}
					pP->pBest[ubKind] = uwDm;
				}
			}
			else if(pEn->sE.uwId < CAREER_RIVALS) {
				const tRival *pR = &pC->pRival[pEn->sE.uwId];
				setRecord(pC, pE->ubVenue, ubKind, uwDm, pR->uwFirst, pR->uwLast, 0, pRes);
			}
		}
	}

	// ---- rivals: season points, tour points
	if(!isTeam) {
		for(UBYTE i = 0; i < pComp->ubStandCount; ++i) {
			const tCompStand *pS = &pComp->pStand[i];
			const tCompEntry *pEn = &pComp->pEntry[pS->ubEntry];
			if(pEn->sE.isPlayer || pEn->sE.uwId >= CAREER_RIVALS) {
				continue;
			}
			tRival *pR = &pC->pRival[pEn->sE.uwId];
			if(!isChamp) {
				UWORD uwPts = compWcPoints(pS->ubRank);
				pR->uwPts += uwPts;
				if(pS->ubRank == 1) pR->ubWins++;
				if(pS->ubRank <= 3) pR->ubPodiums++;
			}
			if(pE->ubTour) {
				pR->uwTourPts += (UWORD)(pEn->fTotal >> 16);
			}
		}
	}

	// ---- the player
	WORD wMoraleDelta = 0, wTrustDelta = 0, wFans = 0, wMood = 0;
	if(pRes->isStarted) {
		const tCompEntry *pEn = &pComp->pEntry[ubPlayer];
		fix16_t fWindSum = 0;
		UBYTE ubJumps = 0;
		for(UBYTE r = 0; r < pComp->ubRoundCount; ++r) {
			if(pEn->pFlags[r] & CF_JUMPED) {
				++ubJumps;
				fWindSum += pEn->pWind[r];
				pRes->isFall |= (pEn->pFlags[r] & CF_FALL) != 0;
				pRes->isDsq |= (pEn->pFlags[r] & CF_DSQ) != 0;
			}
		}
		pRes->isDsqSuit = pRes->isDsq && pC->sPlan.ubDsqPlayerRound;
		pRes->fTotal = pEn->fTotal;
		if(ubJumps) {
			fix16_t fAvg = fWindSum / ubJumps;
			pRes->ubWindClass = fAvg < -F16(0.5) ? 1 : fAvg > F16(0.7) ? 2 : 0;
		}
		pRes->isShortJump = pRes->fBestDist && pRes->fBestDist < fix16_mul(pComp->sDef.ubHill < g_ubHillCount ?
			g_pHills[pComp->sDef.ubHill].sInfo.fK : 0, F16(0.9));
		WORD wExpectedDiff;
		if(!isTeam) {
			pRes->ubRank = compRankOf(pComp, ubPlayer);
			if(pEn->pFlags[ubFm] & CF_JUMPED) {
				UBYTE ubR1 = 1;
				for(UBYTE i = 0; i < pComp->ubEntryCount; ++i) {
					if((pComp->pEntry[i].pFlags[ubFm] & CF_JUMPED) && pComp->pEntry[i].pPts[ubFm] > pEn->pPts[ubFm]) {
						++ubR1;
					}
				}
				pRes->ubRankR1 = ubR1;
				pRes->isLeadR1 = ubR1 == 1 && pComp->ubRoundCount - ubFm >= 2;
				pRes->isLostLead = pRes->isLeadR1 && pRes->ubRank > 1;
			}
			UBYTE ubExpected = 1;
			WORD wMine = pEn->sE.ubSkill;
			for(UBYTE i = 0; i < pComp->ubEntryCount; ++i) {
				if(!pComp->pEntry[i].sE.isPlayer &&
					careerClamp((WORD)pComp->pEntry[i].sE.ubSkill + pComp->pEntry[i].sE.bForm, 0, 100) > wMine) {
					++ubExpected;
				}
			}
			wExpectedDiff = (WORD)ubExpected - pRes->ubRank;
			pRes->bExpected = (BYTE)clampW(wExpectedDiff, -100, 100);
		}
		else {
			pRes->ubRank = pComp->pTeam[pEn->sE.ubTeam].ubRank;
			wExpectedDiff = 5 - (WORD)pRes->ubRank;
		}
		if(pRes->isDsq) {
			wExpectedDiff = wExpectedDiff < -3 ? wExpectedDiff : -3;
		}
		UBYTE ubRank = pRes->ubRank;
		UBYTE isWc = pE->ubTier == TIER_WC;
		// season points (World Cup / Continental Cup events only)
		if(!isChamp && !isTeam) {
			pRes->ubWcPoints = compWcPoints(ubRank);
			pP->uwPts += pRes->ubWcPoints;
			if(ubRank == 1) { pP->ubWins++; pP->uwWins++; }
			if(ubRank <= 3) { pP->ubPodiums++; pP->uwPodiums++; if(!isWc) pP->ubCcPodiums++; }
		}
		pP->ubEvents++;
		pP->uwEvents++;
		if(!isChamp && !isTeam && ubRank == 1) {
			pRes->isFirstWin = !(pP->ubFlags & PF_FIRST_WIN);
			pP->ubFlags |= PF_FIRST_WIN;
		}
		if(pRes->ubWcPoints && !(pP->ubFlags & PF_FIRST_POINTS)) {
			pRes->isFirstPoints = 1;
			pP->ubFlags |= PF_FIRST_POINTS;
		}
		if(isWc && !isChamp && !isTeam && !(pP->ubFlags & PF_FIRST_WC)) {
			pRes->isFirstWc = 1;
			pP->ubFlags |= PF_FIRST_WC;
		}
		// medals
		if(isChamp && ubRank >= 1 && ubRank <= 3 && !pRes->isDsq) {
			pRes->ubMedal = ubRank;
			pP->ubMedals[ubRank - 1]++;
			if(pP->pMedals[ubRank - 1] < 255) pP->pMedals[ubRank - 1]++;
			if(ubRank == 1) {
				UBYTE ubT = (pE->ubChamp >= CHAMP_OLY_NH) ? TROPHY_OLY :
					(pE->ubChamp >= CHAMP_SFWC_IND && pE->ubChamp <= CHAMP_SFWC_TEAM) ? TROPHY_SFWC : TROPHY_WCH;
				pP->ubTrophies |= ubT;
				pC->pHist[pC->ubSeason - 1].ubTrophies |= ubT;
			}
		}
		// tour
		if(pE->ubTour) {
			pP->uwTourPts += (UWORD)(pEn->fTotal >> 16);
			pRes->ubTourRank = tourRankOfPlayer(pC);
			pRes->isTourLead = pRes->ubTourRank == 1 && pE->ubTour < CAL_TOUR_STAGES;
			pRes->isTourWin = pRes->ubTourRank == 1 && pE->ubTour == CAL_TOUR_STAGES;
			if(pRes->isTourWin) {
				pP->ubTrophies |= TROPHY_TOUR;
				pC->pHist[pC->ubSeason - 1].ubTrophies |= TROPHY_TOUR;
			}
		}
		// money
		LONG lPrize = prizeFor(ubRank, pE->ubTier, isChamp, isTeam);
		if(pRes->isDsq) {
			lPrize = 0;
		}
		pRes->lPrize = lPrize;
		pRes->lSponsor = (LONG)pP->ubSponsor * 200 * pP->ubSponsorMood / 100;
		careerAddMoney(pC, lPrize + pRes->lSponsor);
		// fans, morale, coach, sponsor
		wFans = fansForRank(isTeam ? (ubRank + 1) / 2 : ubRank);
		if(!isWc && wFans) {
			wFans = wFans > 4 ? wFans / 2 : 1;
		}
		if(isChamp) {
			wFans *= 2;
		}
		if(pRes->isDsq) wFans = -3;
		if(pRes->isFall) wFans -= 1;
		wMoraleDelta = clampW(wExpectedDiff / 3, -6, 6) + (ubRank == 1 ? 6 : ubRank <= 3 ? 3 : 0);
		wTrustDelta = clampW(wExpectedDiff / 4, -4, 4);
		wMood = ubRank <= 10 ? 2 : ubRank > 30 ? -2 : 0;
		if(pRes->isDsqSuit) {
			wTrustDelta -= 4;
			wMood -= 3;
		}
		// tier changes
		if(pE->ubTier == TIER_CC && !isChamp) {
			UBYTE ubTotal = ccEventsTotal(pC);
			UBYTE ubStand = playerStandRank(pC);
			if(
				pP->ubCoachTrust + wTrustDelta >= 35 && pP->ubEvents >= 3 &&
				((pP->ubEvents * 2 >= ubTotal && ubStand >= 1 && ubStand <= 3) || pP->ubCcPodiums >= 3)
			) {
				callUp(pC, pRes);
			}
		}
		else if(isWc && !isChamp && !isTeam) {
			pP->ubNoPtsRun = pRes->ubWcPoints ? 0 : pP->ubNoPtsRun + 1;
			if(pP->ubNoPtsRun >= (pC->isShort ? 4 : CAREER_NOPTS_LIMIT)) {
				pP->ubTier = TIER_CC;
				pP->ubNoPtsRun = 0;
				resetSeasonPts(pC);
				pP->ubEvents = 0;
				wTrustDelta -= 8;
				wMoraleDelta -= 8;
				pRes->isDropped = 1;
			}
		}
		pP->ubFatigue = careerClamp((WORD)pP->ubFatigue + 5, 0, 100);
	}
	if(pRes->isStarted && !(pP->ubFlags & PF_ROOKIE_DONE)) {
		pRes->isFirstEvent = 1;
		pP->ubFlags |= PF_ROOKIE_DONE;
	}
	// between-event bookkeeping (also when the player sat out)
	careerAddFans(pC, wFans);
	careerAddMorale(pC, wMoraleDelta);
	careerAddTrust(pC, wTrustDelta);
	careerAddSponsorMood(pC, wMood);
	pP->ubFatigue = careerClamp((WORD)pP->ubFatigue - 4 - pP->pStat[STAT_FITNESS] / 25, 0, 100);
	if(pP->ubIllness) pP->ubIllness--;
	if(pP->ubInjury) pP->ubInjury--;
	pP->ubWaxPenalty = 0;
	pP->bHomeForm = 0;
	// form: a random walk towards a target set by morale, fatigue and trust
	{
		WORD wTarget = 56 + ((WORD)pP->ubMorale - 50) / 5 - (WORD)pP->ubFatigue / 5 + ((WORD)pP->ubCoachTrust - 50) / 10;
		WORD wNoise = rngBetween(&pC->sRng, -9, 9);
		pP->pStat[STAT_FORM] = careerClamp(((WORD)pP->pStat[STAT_FORM] * 2 + wTarget + wNoise) / 3, 10, 95);
	}
	pP->ubTrainLeft = careerClamp((WORD)pP->ubTrainLeft + 1, 0, CAREER_TRAIN_MAX);
	rollRivalForms(pC);
	pC->isPlanned = 0;
	// next event
	pC->ubEvent = sEv.ubIndex + 1;
	++pC->ubEventsPlayed;
	if(nextRelevant(pC, pC->ubEvent) == 0xFF) {
		pC->eState = CST_SEASON_END;
	}
}

void careerSimulateEvent(tCareer *pC, BYTE bSkillBonus, tCareerResult *pRes) {
	static tComp s_sComp;
	if(buildComp(pC, &s_sComp, bSkillBonus) == 0xFF && !s_sComp.ubEntryCount) {
		zeroBytes(pRes, sizeof(*pRes));
		return;
	}
	compSimAll(&s_sComp);
	careerFinishEvent(pC, &s_sComp, pRes);
}

// ------------------------------------------------------------------ between events

UBYTE careerTrain(tCareer *pC, UBYTE ubFocus, BYTE *pGain) {
	tPlayer *pP = &pC->sP;
	if(!pP->ubTrainLeft || ubFocus >= TRAIN_COUNT) {
		return 0;
	}
	--pP->ubTrainLeft;
	if(ubFocus == TRAIN_REST) {
		UBYTE ubOld = pP->ubFatigue;
		pP->ubFatigue = careerClamp((WORD)pP->ubFatigue - 25 - pP->pStat[STAT_FITNESS] / 10, 0, 100);
		careerAddMorale(pC, 1);
		if(pGain) {
			*pGain = (BYTE)((WORD)pP->ubFatigue - ubOld);
		}
		return 1;
	}
	LONG lGap = 100 - pP->pStat[ubFocus];
	LONG lCoach = 100 + 15 * pP->pEquip[SHOP_COACH];
	LONG lAge = pP->ubAge <= 24 ? 100 : pP->ubAge <= 28 ? 80 : pP->ubAge <= 31 ? 55 : 35;
	LONG lFat = 100 - pP->ubFatigue / 2;
	// gain in 1/100 stat points: 5.5 % of the gap per session
	LONG lVal = lGap * 55 / 10 * lCoach / 100 * lAge / 100 * lFat / 100 ;
	LONG lGain = lVal / 100;
	if((LONG)rngRange(&pC->sRng, 100) < lVal % 100) {
		++lGain;
	}
	pP->pStat[ubFocus] = careerClamp((WORD)(pP->pStat[ubFocus] + lGain), 0, 100);
	pP->ubFatigue = careerClamp((WORD)pP->ubFatigue + 8 - pP->pStat[STAT_FITNESS] / 20, 0, 100);
	careerAddTrust(pC, 1);
	if(pGain) {
		*pGain = (BYTE)lGain;
	}
	return 1;
}

UBYTE careerSetWax(tCareer *pC, UBYTE ubWax) {
	if(ubWax > 3) {
		return 0;
	}
	pC->sP.ubWax = ubWax;
	return 1;
}

void careerSetAggressive(tCareer *pC, UBYTE isOn) {
	pC->sP.isAggressive = isOn ? 1 : 0;
}

static const ULONG s_pShopPrice[SHOP_COUNT][SHOP_MAX_LEVEL] = {
	{8000, 24000, 60000},   // skis
	{6000, 20000, 52000},   // suit
	{5000, 16000, 40000},   // bindings
	{10000, 30000, 80000},  // coach
};

LONG careerShopPrice(const tCareer *pC, UBYTE ubItem) {
	if(ubItem >= SHOP_COUNT || pC->sP.pEquip[ubItem] >= SHOP_MAX_LEVEL) {
		return 0;
	}
	return s_pShopPrice[ubItem][pC->sP.pEquip[ubItem]];
}

UBYTE careerShopBuy(tCareer *pC, UBYTE ubItem) {
	LONG lPrice = careerShopPrice(pC, ubItem);
	if(!lPrice || pC->sP.lMoney < lPrice) {
		return 0;
	}
	pC->sP.lMoney -= lPrice;
	pC->sP.pEquip[ubItem]++;
	return 1;
}

// ------------------------------------------------------------------ season end

static const UWORD s_pOverallPrizeWc[3] = {15000, 8000, 4000};

static void evolveRivals(tCareer *pC) {
	for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
		tRival *pR = &pC->pRival[i];
		if(pR->ubStatus != RIVAL_ACTIVE) {
			continue;
		}
		++pR->ubAge;
		WORD wD;
		// real jumpers grow towards their peak (roster.txt), so the legends
		// of the 2000s become what they were
		UBYTE ubPeak = pR->uwFirst == NAME_ROSTER && pR->uwLast < g_uwRosterCount ?
			g_pRoster[pR->uwLast].ubPeak : 0;
		if(ubPeak > pR->ubSkill && pR->ubAge <= 28) {
			wD = (ubPeak - pR->ubSkill + 3) / 4 + rngBetween(&pC->sRng, -1, 1);
			if(wD < 1) wD = 1;
		}
		else if(pR->ubAge <= 22) wD = rngBetween(&pC->sRng, 1, 5);
		else if(pR->ubAge <= 26) wD = rngBetween(&pC->sRng, -1, 3);
		else if(pR->ubAge <= 29) wD = rngBetween(&pC->sRng, -2, 1);
		else if(pR->ubAge <= 32) wD = rngBetween(&pC->sRng, -3, 0);
		else wD = -rngBetween(&pC->sRng, 1, 4);
		pR->ubSkill = careerClamp((WORD)pR->ubSkill + wD, 5, 99);
		// retirement
		UBYTE isRetire = 0;
		if(pR->ubAge >= 38) isRetire = 1;
		else if(pR->ubAge >= 33) isRetire = rngChance(&pC->sRng, 25 + (pR->ubAge - 33) * 15, 100);
		else if(pR->ubAge >= 27 && pR->ubSkill < 40) isRetire = rngChance(&pC->sRng, 25, 100);
		else isRetire = rngChance(&pC->sRng, 1, 100);
		if(isRetire) {
			pR->ubStatus = RIVAL_RETIRED;
		}
	}
	// the world's best stay strong: keep the mean of the top 10 near 90
	for(UBYTE ubTry = 0; ubTry < 4; ++ubTry) {
		UBYTE pTop[10] = {0};
		UBYTE n = 0;
		UWORD uwSum = 0;
		for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
			if(pC->pRival[i].ubStatus != RIVAL_ACTIVE) continue;
			UBYTE s = pC->pRival[i].ubSkill;
			UBYTE j = n < 10 ? n : 9;
			if(n >= 10 && s <= pTop[9]) continue;
			if(n < 10) ++n;
			while(j > 0 && pTop[j - 1] < s) { pTop[j] = pTop[j - 1]; --j; }
			pTop[j] = s;
		}
		for(UBYTE j = 0; j < n; ++j) uwSum += pTop[j];
		if(!n || uwSum / n >= 90) break;
		// lift the 12 best young / prime jumpers by one point
		UBYTE ubLifted = 0;
		for(UBYTE s = 99; s > 70 && ubLifted < 12; --s) {
			for(UWORD i = 0; i < CAREER_RIVALS && ubLifted < 12; ++i) {
				tRival *pR = &pC->pRival[i];
				if(pR->ubStatus == RIVAL_ACTIVE && pR->ubSkill == s && pR->ubAge <= 29 && s < 99) {
					pR->ubSkill++;
					++ubLifted;
				}
			}
		}
	}
	// real jumpers whose debut season comes next join the field
	UWORD uwYear = CAREER_START_YEAR + pC->ubSeason;   // the coming season
	for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
		tRival *pR = &pC->pRival[i];
		if(pR->ubStatus != RIVAL_WAITING || pR->uwLast >= g_uwRosterCount) {
			continue;
		}
		const tRosterEntry *pE = &g_pRoster[pR->uwLast];
		if(pE->uwDebut <= uwYear) {
			WORD wAge = (WORD)uwYear - (WORD)pE->uwBirth;
			pR->ubAge = (UBYTE)(wAge < 16 ? 16 : wAge);
			pR->ubSkill = careerClamp((WORD)pE->ubSkill + rngBetween(&pC->sRng, -2, 2), 1, 99);
			pR->ubStatus = RIVAL_ACTIVE;
		}
	}
	// generated rookies replace the retired (never a waiting star's slot)
	UWORD uwActive = 0;
	for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
		uwActive += pC->pRival[i].ubStatus == RIVAL_ACTIVE;
	}
	for(UWORD i = 0; i < CAREER_RIVALS && uwActive < CAREER_RIVAL_ACTIVE; ++i) {
		if(pC->pRival[i].ubStatus == RIVAL_FREE || pC->pRival[i].ubStatus == RIVAL_RETIRED) {
			spawnRookie(pC, &pC->pRival[i]);
			++uwActive;
		}
	}
	assignTiers(pC);
}

static void ageStats(tCareer *pC) {
	tPlayer *pP = &pC->sP;
	for(UBYTE i = 0; i < STAT_FORM; ++i) {
		WORD wD = 0;
		if(pP->ubAge <= 24) wD = rngBetween(&pC->sRng, 1, 3);
		else if(pP->ubAge <= 28) wD = rngBetween(&pC->sRng, 0, 1);
		else if(pP->ubAge <= 30) wD = 0;
		else wD = -rngBetween(&pC->sRng, 0, 2) - (i == STAT_FITNESS ? 1 : 0);
		pP->pStat[i] = careerClamp((WORD)pP->pStat[i] + wD, 5, 100);
	}
}

void careerEndSeason(tCareer *pC, tSeasonSummary *pSum) {
	tPlayer *pP = &pC->sP;
	zeroBytes(pSum, sizeof(*pSum));
	pSum->ubSeason = pC->ubSeason;
	pSum->ubTier = pP->ubTier;
	pSum->uwPts = pP->uwPts;
	pSum->ubWins = pP->ubWins;
	pSum->ubPodiums = pP->ubPodiums;
	pSum->ubEvents = pP->ubEvents;
	for(UBYTE i = 0; i < 3; ++i) {
		pSum->ubMedals[i] = pP->ubMedals[i];
	}
	static tCareerStand s_pSt[CAREER_RIVALS + 1];
	UWORD n = careerStandings(pC, s_pSt, CAREER_RIVALS + 1);
	pSum->ubFieldSize = n > 255 ? 255 : (UBYTE)n;
	for(UWORD i = 0; i < n; ++i) {
		if(i < 3) {
			pSum->pTop[i] = s_pSt[i].uwId;
		}
		if(s_pSt[i].uwId == COMP_ID_PLAYER && pP->ubEvents) {
			pSum->ubRank = s_pSt[i].ubRank;
		}
	}
	for(UWORD i = n; i < 3; ++i) {
		pSum->pTop[i] = RIVAL_NONE;
	}
	LONG lPrize = 0;
	UBYTE ubTrophies = pC->pHist[pC->ubSeason - 1].ubTrophies;
	if(pSum->ubRank >= 1 && pSum->ubRank <= 3 && pP->ubEvents >= 3) {
		lPrize = s_pOverallPrizeWc[pSum->ubRank - 1] / (pP->ubTier == TIER_WC ? 1 : 5);
		if(pSum->ubRank == 1) {
			ubTrophies |= pP->ubTier == TIER_WC ? TROPHY_OVERALL : TROPHY_CC;
			pP->ubTrophies |= pP->ubTier == TIER_WC ? TROPHY_OVERALL : TROPHY_CC;
			pC->pHist[pC->ubSeason - 1].ubTrophies |= pP->ubTier == TIER_WC ? TROPHY_OVERALL : TROPHY_CC;
		}
	}
	careerAddMoney(pC, lPrize);
	pSum->lSeasonPrize = lPrize;
	pSum->ubTrophies = pC->pHist[pC->ubSeason - 1].ubTrophies;
	if(pP->uwTourPts) {
		pSum->ubTourRank = tourRankOfPlayer(pC);
	}
	// call-up at the end of the season
	if(pP->ubTier == TIER_CC && pSum->ubRank >= 1 && pSum->ubRank <= 3 && pP->ubCoachTrust >= 35 && pP->ubEvents >= 3) {
		pP->ubTier = TIER_WC;
		pSum->isCallup = 1;
		pP->ubNoPtsRun = 0;
	}
	tSeasonRec *pH = &pC->pHist[pC->ubSeason - 1];
	pH->ubTier = pSum->ubTier;
	pH->ubRank = pSum->ubRank;
	pH->uwPts = pSum->uwPts;
	pH->ubWins = pSum->ubWins;
	pH->ubPodiums = pSum->ubPodiums;
	pH->ubEvents = pSum->ubEvents;
	pH->ubTourRank = pSum->ubTourRank;
	for(UBYTE i = 0; i < 3; ++i) {
		pH->ubMedals[i] = pSum->ubMedals[i];
	}
	pSum->isLastSeason = pC->ubSeason >= CAREER_SEASONS;
	// ageing and the next season
	pP->ubAge = (UBYTE)(CAREER_START_AGE + pC->ubSeason);
	UBYTE ubOldAge = pP->ubAge - 1;
	{
		UBYTE ubKeep = pP->ubAge;
		pP->ubAge = ubOldAge;
		ageStats(pC);
		pP->ubAge = ubKeep;
	}
	evolveRivals(pC);
	pSum->lMoney = pP->lMoney;
	if(pSum->isLastSeason) {
		pC->eState = CST_RETIRED;
		return;
	}
	++pC->ubSeason;
	startSeason(pC);
}

void careerSummary(const tCareer *pC, tCareerSummary *pSum) {
	zeroBytes(pSum, sizeof(*pSum));
	const tPlayer *pP = &pC->sP;
	UBYTE ubDone = pC->eState == CST_RETIRED ? pC->ubSeason : pC->ubSeason - 1;
	pSum->ubSeasons = ubDone;
	pSum->uwWins = pP->uwWins;
	pSum->uwPodiums = pP->uwPodiums;
	pSum->uwEvents = pP->uwEvents;
	for(UBYTE i = 0; i < 3; ++i) {
		pSum->pMedals[i] = pP->pMedals[i];
		pSum->pBest[i] = pP->pBest[i];
	}
	pSum->ubTrophies = pP->ubTrophies;
	pSum->ubBestRank = 0;
	pSum->ubBestTier = TIER_CC;
	for(UBYTE i = 0; i < ubDone && i < CAREER_SEASONS; ++i) {
		const tSeasonRec *pH = &pC->pHist[i];
		if(pH->ubRank && (!pSum->ubBestRank || (pH->ubTier > pSum->ubBestTier) ||
			(pH->ubTier == pSum->ubBestTier && pH->ubRank < pSum->ubBestRank))) {
			pSum->ubBestRank = pH->ubRank;
			pSum->ubBestTier = pH->ubTier;
		}
	}
	pSum->lMoney = pP->lMoney;
	pSum->uwFans = pP->uwFans;
	pSum->ubAge = pP->ubAge;
}
