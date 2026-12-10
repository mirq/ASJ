/* ASJ - career save / load, see save.h */
#include "save.h"
#include "binio.h"
#include "hill.h"

#define MAGIC 0x41534A53UL   // "ASJS"

static UBYTE *putPlayer(UBYTE *p, const tPlayer *pP) {
	p = binPutBytes(p, pP->szName, CAREER_NAME_LEN + 1);
	p = binPutU8(p, pP->ubNation);
	for(UBYTE i = 0; i < 3; ++i) p = binPutU16(p, pP->pKit[i]);
	p = binPutU8(p, pP->ubAge);
	for(UBYTE i = 0; i < STAT_COUNT; ++i) p = binPutU8(p, pP->pStat[i]);
	p = binPutU8(p, pP->ubFatigue);
	p = binPutU8(p, pP->ubTier);
	for(UBYTE i = 0; i < SHOP_COUNT; ++i) p = binPutU8(p, pP->pEquip[i]);
	p = binPutU8(p, pP->isAggressive);
	p = binPutU8(p, pP->ubWax);
	p = binPutU8(p, pP->ubWaxPenalty);
	p = binPutU8(p, pP->ubIllness);
	p = binPutU8(p, pP->ubInjury);
	p = binPutU8(p, pP->ubTrainLeft);
	p = binPutS32(p, pP->lMoney);
	p = binPutU16(p, pP->uwFans);
	p = binPutU8(p, pP->ubCoachTrust);
	p = binPutU8(p, pP->ubMorale);
	p = binPutU8(p, pP->ubSponsor);
	p = binPutU8(p, pP->ubSponsorMood);
	p = binPutU16(p, pP->uwPts);
	p = binPutU8(p, pP->ubWins);
	p = binPutU8(p, pP->ubPodiums);
	p = binPutU8(p, pP->ubEvents);
	p = binPutU8(p, pP->ubNoPtsRun);
	p = binPutU8(p, pP->ubCcPodiums);
	p = binPutU16(p, pP->uwTourPts);
	for(UBYTE i = 0; i < 3; ++i) p = binPutU8(p, pP->ubMedals[i]);
	p = binPutU8(p, (UBYTE)pP->bHomeForm);
	for(UBYTE i = 0; i < 3; ++i) p = binPutU16(p, pP->pBest[i]);
	for(UBYTE i = 0; i < 3; ++i) p = binPutU8(p, pP->pMedals[i]);
	p = binPutU8(p, pP->ubTrophies);
	p = binPutU16(p, pP->uwWins);
	p = binPutU16(p, pP->uwPodiums);
	p = binPutU16(p, pP->uwEvents);
	p = binPutU8(p, pP->ubFlags);
	return p;
}

static void getPlayer(const UBYTE **pp, tPlayer *pP) {
	binGetBytes(pp, pP->szName, CAREER_NAME_LEN + 1);
	pP->szName[CAREER_NAME_LEN] = 0;
	pP->ubNation = binGetU8(pp);
	for(UBYTE i = 0; i < 3; ++i) pP->pKit[i] = binGetU16(pp);
	pP->ubAge = binGetU8(pp);
	for(UBYTE i = 0; i < STAT_COUNT; ++i) pP->pStat[i] = binGetU8(pp);
	pP->ubFatigue = binGetU8(pp);
	pP->ubTier = binGetU8(pp);
	for(UBYTE i = 0; i < SHOP_COUNT; ++i) pP->pEquip[i] = binGetU8(pp);
	pP->isAggressive = binGetU8(pp);
	pP->ubWax = binGetU8(pp);
	pP->ubWaxPenalty = binGetU8(pp);
	pP->ubIllness = binGetU8(pp);
	pP->ubInjury = binGetU8(pp);
	pP->ubTrainLeft = binGetU8(pp);
	pP->lMoney = binGetS32(pp);
	pP->uwFans = binGetU16(pp);
	pP->ubCoachTrust = binGetU8(pp);
	pP->ubMorale = binGetU8(pp);
	pP->ubSponsor = binGetU8(pp);
	pP->ubSponsorMood = binGetU8(pp);
	pP->uwPts = binGetU16(pp);
	pP->ubWins = binGetU8(pp);
	pP->ubPodiums = binGetU8(pp);
	pP->ubEvents = binGetU8(pp);
	pP->ubNoPtsRun = binGetU8(pp);
	pP->ubCcPodiums = binGetU8(pp);
	pP->uwTourPts = binGetU16(pp);
	for(UBYTE i = 0; i < 3; ++i) pP->ubMedals[i] = binGetU8(pp);
	pP->bHomeForm = (BYTE)binGetU8(pp);
	for(UBYTE i = 0; i < 3; ++i) pP->pBest[i] = binGetU16(pp);
	for(UBYTE i = 0; i < 3; ++i) pP->pMedals[i] = binGetU8(pp);
	pP->ubTrophies = binGetU8(pp);
	pP->uwWins = binGetU16(pp);
	pP->uwPodiums = binGetU16(pp);
	pP->uwEvents = binGetU16(pp);
	pP->ubFlags = binGetU8(pp);
}

ULONG careerSave(const tCareer *pC, UBYTE *pBuf, ULONG ulMax) {
	if(ulMax < CAREER_SAVE_SIZE) {
		return 0;
	}
	UBYTE *p = pBuf;
	p = binPutU32(p, MAGIC);
	p = binPutU16(p, SAVE_VERSION);
	p = binPutU32(p, pC->ulSeq);
	p = binPutU32(p, pC->ulSeed);
	p = binPutU32(p, pC->sRng.ulState);
	p = binPutU8(p, pC->ubSeason);
	p = binPutU8(p, pC->ubEvent);
	p = binPutU8(p, pC->eState);
	p = binPutU8(p, pC->isShort);
	p = binPutU8(p, pC->ubEventsPlayed);
	p = putPlayer(p, &pC->sP);
	for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
		const tRival *pR = &pC->pRival[i];
		p = binPutU16(p, pR->uwFirst);
		p = binPutU16(p, pR->uwLast);
		p = binPutU8(p, pR->ubNation);
		p = binPutU8(p, pR->ubSkill);
		p = binPutU8(p, pR->ubAge);
		p = binPutU8(p, (UBYTE)pR->bForm);
		p = binPutU8(p, pR->ubStatus);
		p = binPutU8(p, pR->ubTier);
		p = binPutU16(p, pR->uwPts);
		p = binPutU16(p, pR->uwTourPts);
		p = binPutU8(p, pR->ubWins);
		p = binPutU8(p, pR->ubPodiums);
	}
	for(UBYTE v = 0; v < CAREER_VENUES; ++v) {
		for(UBYTE k = 0; k < 3; ++k) {
			const tHillRecord *pR = &pC->pRec[v][k];
			p = binPutU16(p, pR->uwDm);
			p = binPutU16(p, pR->uwFirst);
			p = binPutU16(p, pR->uwLast);
			p = binPutU8(p, pR->ubSeason);
		}
	}
	for(UBYTE i = 0; i < CAREER_SEASONS; ++i) {
		const tSeasonRec *pH = &pC->pHist[i];
		p = binPutU8(p, pH->ubTier);
		p = binPutU8(p, pH->ubRank);
		p = binPutU16(p, pH->uwPts);
		p = binPutU8(p, pH->ubWins);
		p = binPutU8(p, pH->ubPodiums);
		p = binPutU8(p, pH->ubEvents);
		p = binPutU8(p, pH->ubTourRank);
		p = binPutU8(p, pH->ubTrophies);
		for(UBYTE m = 0; m < 3; ++m) p = binPutU8(p, pH->ubMedals[m]);
	}
	p = binPutU32(p, binChecksum(pBuf, (ULONG)(p - pBuf)));
	return (ULONG)(p - pBuf);
}

ULONG careerSaveSeq(const UBYTE *pBuf, ULONG ulLen) {
	if(ulLen != CAREER_SAVE_SIZE) {
		return 0;
	}
	const UBYTE *p = pBuf;
	if(binGetU32(&p) != MAGIC || binGetU16(&p) != SAVE_VERSION) {
		return 0;
	}
	ULONG ulSeq = binGetU32(&p);
	const UBYTE *pSum = pBuf + CAREER_SAVE_SIZE - 4;
	if(binChecksum(pBuf, CAREER_SAVE_SIZE - 4) != binGetU32(&pSum)) {
		return 0;
	}
	return ulSeq;
}

UBYTE careerLoad(tCareer *pC, const UBYTE *pBuf, ULONG ulLen) {
	if(ulLen != CAREER_SAVE_SIZE) {
		return 0;
	}
	const UBYTE *p = pBuf;
	if(binGetU32(&p) != MAGIC || binGetU16(&p) != SAVE_VERSION) {
		return 0;
	}
	const UBYTE *pSum = pBuf + CAREER_SAVE_SIZE - 4;
	if(binChecksum(pBuf, CAREER_SAVE_SIZE - 4) != binGetU32(&pSum)) {
		return 0;
	}
	static tCareer s_sTmp;     // validate before touching pC
	tCareer *pT = &s_sTmp;
	UBYTE *pZ = (UBYTE *)pT;
	for(UWORD i = 0; i < sizeof(*pT); ++i) {
		pZ[i] = 0;
	}
	pT->ulSeq = binGetU32(&p);
	pT->ulSeed = binGetU32(&p);
	pT->sRng.ulState = binGetU32(&p);
	pT->ubSeason = binGetU8(&p);
	pT->ubEvent = binGetU8(&p);
	pT->eState = binGetU8(&p);
	pT->isShort = binGetU8(&p);
	pT->ubEventsPlayed = binGetU8(&p);
	getPlayer(&p, &pT->sP);
	for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
		tRival *pR = &pT->pRival[i];
		pR->uwFirst = binGetU16(&p);
		pR->uwLast = binGetU16(&p);
		pR->ubNation = binGetU8(&p);
		pR->ubSkill = binGetU8(&p);
		pR->ubAge = binGetU8(&p);
		pR->bForm = (BYTE)binGetU8(&p);
		pR->ubStatus = binGetU8(&p);
		pR->ubTier = binGetU8(&p);
		pR->uwPts = binGetU16(&p);
		pR->uwTourPts = binGetU16(&p);
		pR->ubWins = binGetU8(&p);
		pR->ubPodiums = binGetU8(&p);
		// names must refer to real tables
		if(pR->ubStatus == RIVAL_ACTIVE || pR->ubStatus == RIVAL_RETIRED || pR->ubStatus == RIVAL_WAITING) {
			UBYTE isOk = pR->ubNation < g_ubNationCount && pR->ubSkill <= 100;
			if(pR->uwFirst == NAME_ROSTER) {
				isOk = isOk && pR->uwLast < g_uwRosterCount;
			}
			else {
				isOk = isOk && pR->uwFirst < g_uwFirstNameCount && pR->uwLast < g_uwLastNameCount;
			}
			if(!isOk) {
				return 0;
			}
		}
		else if(pR->ubStatus != RIVAL_FREE) {
			return 0;
		}
	}
	for(UBYTE v = 0; v < CAREER_VENUES; ++v) {
		for(UBYTE k = 0; k < 3; ++k) {
			tHillRecord *pR = &pT->pRec[v][k];
			pR->uwDm = binGetU16(&p);
			pR->uwFirst = binGetU16(&p);
			pR->uwLast = binGetU16(&p);
			pR->ubSeason = binGetU8(&p);
		}
	}
	for(UBYTE i = 0; i < CAREER_SEASONS; ++i) {
		tSeasonRec *pH = &pT->pHist[i];
		pH->ubTier = binGetU8(&p);
		pH->ubRank = binGetU8(&p);
		pH->uwPts = binGetU16(&p);
		pH->ubWins = binGetU8(&p);
		pH->ubPodiums = binGetU8(&p);
		pH->ubEvents = binGetU8(&p);
		pH->ubTourRank = binGetU8(&p);
		pH->ubTrophies = binGetU8(&p);
		for(UBYTE m = 0; m < 3; ++m) pH->ubMedals[m] = binGetU8(&p);
	}
	if(p != pBuf + CAREER_SAVE_SIZE - 4) {
		return 0;
	}
	// field ranges
	const tPlayer *pP = &pT->sP;
	if(
		pT->ubSeason < 1 || pT->ubSeason > CAREER_SEASONS || pT->eState > CST_RETIRED ||
		pP->ubNation >= g_ubNationCount || pP->ubTier > TIER_WC || pP->ubWax > 3 ||
		pP->ubSponsor > SHOP_MAX_LEVEL || pP->lMoney < 0
	) {
		return 0;
	}
	for(UBYTE i = 0; i < STAT_COUNT; ++i) {
		if(pP->pStat[i] > 100) return 0;
	}
	for(UBYTE i = 0; i < SHOP_COUNT; ++i) {
		if(pP->pEquip[i] > SHOP_MAX_LEVEL) return 0;
	}
	// derived state
	pT->ubCalCount = calBuildSeason(pT->pCal, pT->ubSeason, pT->isShort);
	if(pT->ubEvent > pT->ubCalCount) {
		return 0;
	}
	pT->isPlanned = 0;
	{
		const UBYTE *pS = (const UBYTE *)pT;
		UBYTE *pD = (UBYTE *)pC;
		for(UWORD i = 0; i < sizeof(*pT); ++i) {
			pD[i] = pS[i];
		}
	}
	return 1;
}
