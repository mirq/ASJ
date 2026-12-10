/* ASJ - host test of the career: >= 1000 full 16-season careers played by
 * an auto player (weak / average / strong human), balance summary and
 * invariants (stat ranges, money, standings, championship cycle, save
 * round trip at every season boundary, determinism). Prints ALL OK at the
 * end. Build: tools/host_career.sh [careers per profile] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "career.h"
#include "save.h"
#include "hill.h"
#include "binio.h"

static int s_iFails = 0;
static void check(int isOk, const char *szWhat) {
	if(!isOk) {
		if(s_iFails < 40) printf("  [FAIL] %s\n", szWhat);
		++s_iFails;
	}
}

typedef struct tProfile {
	const char *szName;
	BYTE bBonus;          // skill bonus of the human's play in simulated events
	UBYTE ubDiligence;    // % of training sessions used for training (rest otherwise)
	UBYTE isShopper;
} tProfile;

static const tProfile s_pProfiles[] = {
	{"weak", -10, 50, 0},
	{"average", 0, 85, 1},
	{"strong", 8, 100, 1},
};
#define PROFILES 3

typedef struct tStats {
	long lCareers;
	long lCallupSeason[18];      // first season with a WC tier at its end (17 = never)
	long lRankSum[CAREER_SEASONS + 1], lRankN[CAREER_SEASONS + 1];
	long lWins, lPodiums, lMedals[3], lMoney, lTrophies;
	long lWcSeasons, lCcSeasons;
	long lTop10[CAREER_SEASONS + 1];
	long lRetired, lRookies;
	long lTop10Skill[CAREER_SEASONS + 1], lWcSkill[CAREER_SEASONS + 1], lTopSkill[CAREER_SEASONS + 1];
	long lSkillAtEnd, lBestRank1;
	long lEvents[EVT_COUNT];
	long lInterviews[INT_COUNT + 1];
	long lDsqPlayer, lEventsPlayed, lStarted;
} tStats;

static UBYTE pickFocus(const tCareer *pC, const tProfile *pP, tRng *pR) {
	if(rngRange(pR, 100) >= pP->ubDiligence) {
		return TRAIN_REST;
	}
	if(pC->sP.ubFatigue > 62) {
		return TRAIN_REST;
	}
	UBYTE ubBest = 0;
	WORD wLow = 1000;
	for(UBYTE i = 0; i < 5; ++i) {
		WORD wV = pC->sP.pStat[i] * (i == STAT_FLIGHT ? 1 : 2);
		if(wV < wLow) { wLow = wV; ubBest = i; }
	}
	return ubBest;
}

static ULONG hashBytes(const UBYTE *p, ULONG n) {
	return binChecksum(p, n);
}

static ULONG s_ulFinalHash;

static void checkInvariants(const tCareer *pC) {
	const tPlayer *pP = &pC->sP;
	for(UBYTE i = 0; i < STAT_COUNT; ++i) check(pP->pStat[i] <= 100, "stat range");
	check(pP->ubFatigue <= 100 && pP->ubMorale <= 100 && pP->ubCoachTrust <= 100 && pP->ubSponsorMood <= 100, "bar range");
	check(pP->lMoney >= 0 && pP->lMoney <= 99999999, "money range");
	check(pP->uwFans <= 9999, "fans range");
	check(pP->ubTrainLeft <= CAREER_TRAIN_MAX, "training range");
	UWORD uwActive = 0, uwWc = 0;
	for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
		const tRival *pR = &pC->pRival[i];
		if(pR->ubStatus == RIVAL_ACTIVE) {
			++uwActive;
			uwWc += pR->ubTier == TIER_WC;
			check(pR->ubSkill >= 1 && pR->ubSkill <= 99 && pR->ubAge >= 16 && pR->ubAge <= 45, "rival range");
		}
	}
	check(uwActive >= CAREER_RIVAL_ACTIVE - 2 && uwActive <= CAREER_RIVALS, "rival count");
	check(uwWc == CAREER_WC_FIELD, "WC tier size");
}

static int runCareer(ULONG ulSeed, const tProfile *pProf, tStats *pS, int isVerbose, ULONG *pHash) {
	static tCareer s_sC, s_sC2;
	static UBYTE s_pBuf[CAREER_SAVE_MAX], s_pBuf2[CAREER_SAVE_MAX];
	tRng sAuto;
	rngSeed(&sAuto, ulSeed * 7 + 1);
	UWORD pKit[3] = {0xF00, 0x0F0, 0x00F};
	careerNew(&s_sC, ulSeed, "TESTER", (UBYTE)(ulSeed % g_ubNationCount), pKit, (UBYTE)(ulSeed % 5 == 0));
	// championship cycle per season from the calendars
	for(UBYTE s = 1; s <= CAREER_SEASONS; ++s) {
		tCalEvent pCal[CAL_MAX_EVENTS];
		UBYTE n = calBuildSeason(pCal, s, 0), ubWch = 0, ubSfwc = 0, ubOly = 0;
		for(UBYTE i = 0; i < n; ++i) {
			ubWch += pCal[i].ubChamp >= CHAMP_WCH_NH && pCal[i].ubChamp <= CHAMP_WCH_TEAM;
			ubSfwc += pCal[i].ubChamp >= CHAMP_SFWC_IND && pCal[i].ubChamp <= CHAMP_SFWC_TEAM;
			ubOly += pCal[i].ubChamp >= CHAMP_OLY_NH;
		}
		check(ubWch == ((s & 1) ? 3 : 0), "WCH in odd seasons only");
		check(ubSfwc == ((s & 1) ? 0 : 2), "SFWC in even seasons only");
		check(ubOly == ((s % 4 == 2) ? 3 : 0), "Olympics in 2002, 2006, 2010, 2014");
		for(UBYTE i = 1; i < n; ++i) check(pCal[i - 1].ubWeek <= pCal[i].ubWeek, "calendar sorted");
		for(UBYTE i = 0; i < n; ++i) check(pCal[i].ubHill < g_ubHillCount, "calendar hill");
	}
	UBYTE ubCallup = 17;
	int iLastTier = TIER_CC;
	long lMed[3] = {0};
	for(UBYTE ubSeason = 1; ubSeason <= CAREER_SEASONS; ++ubSeason) {
		check(s_sC.ubSeason == ubSeason, "season counter");
		UBYTE ubTierChanges = 0;
		UWORD uwIndividualDone = 0;
		UBYTE ubChampsSeen = 0, ubChampsExpected = (ubSeason & 1 ? 3 : 2) + (ubSeason % 4 == 2 ? 3 : 0);
		UBYTE ubTier0 = s_sC.sP.ubTier;
		// off-season training
		for(;;) {
			tCareerEvent sEv;
			if(!careerEventInfo(&s_sC, &sEv)) break;
			// between events: random event, training, shop
			tEventRes sRes;
			eventsRollWeek(&s_sC, &sRes);
			if(sRes.ubId != EVT_NONE) {
				pS->lEvents[sRes.ubId]++;
				if(sRes.hasChoice) {
					UBYTE ubAcc = rngRange(&sAuto, 100) < 70;
					eventChoose(&s_sC, &sRes, ubAcc);
					UBYTE ubI = interviewPickEvent(&s_sC, sRes.ubId, ubAcc);
					if(ubI != INT_NONE) {
						interviewApply(&s_sC, ubI, rngRange(&sAuto, 3), 0);
						pS->lInterviews[ubI]++;
					}
				}
			}
			while(s_sC.sP.ubTrainLeft) {
				BYTE bGain;
				careerTrain(&s_sC, pickFocus(&s_sC, pProf, &sAuto), &bGain);
			}
			if(pProf->isShopper) {
				for(UBYTE it = 0; it < SHOP_COUNT; ++it) {
					if(careerShopPrice(&s_sC, it) && s_sC.sP.lMoney >= careerShopPrice(&s_sC, it) + 1500 && rngRange(&sAuto, 3) == 0) {
						careerShopBuy(&s_sC, it);
					}
				}
			}
			if(pProf->bBonus >= 0) {
				careerSetWax(&s_sC, sEv.ubIdealWax);
			}
			else {
				careerSetWax(&s_sC, rngRange(&sAuto, 4));
			}
			careerSetAggressive(&s_sC, pProf->bBonus > 5 && rngRange(&sAuto, 4) == 0);
			// the event
			tCareerResult sR;
			careerSimulateEvent(&s_sC, pProf->bBonus, &sR);
			if(sEv.sCal.ubChamp != CHAMP_NONE) ++ubChampsSeen;
			uwIndividualDone += (!sEv.sCal.isTeam && sEv.sCal.ubChamp == CHAMP_NONE);
			if(s_sC.sP.ubTier != ubTier0) ++ubTierChanges;
			pS->lEventsPlayed++;
			pS->lStarted += sR.isStarted;
			pS->lDsqPlayer += sR.isDsq;
			check(!sR.isStarted || sR.ubRank >= 1, "started: rank set");
			check(sR.ubMedal <= 3, "medal");
			UBYTE ubI = interviewPick(&s_sC, &sR);
			if(ubI != INT_NONE) {
				check(ubI < INT_COUNT, "interview sit range");
				interviewApply(&s_sC, ubI, rngRange(&sAuto, 3), 0);
				pS->lInterviews[ubI]++;
			}
			checkInvariants(&s_sC);
			// the cycle: the championship events show up for the player
		}
		check(s_sC.eState == CST_SEASON_END, "season ends in SEASON_END");
		check(ubChampsSeen == ubChampsExpected, "every championship of the cycle was offered");
		// standings sanity before closing the season
		{
			static tCareerStand s_pSt[CAREER_RIVALS + 1];
			UWORD n = careerStandings(&s_sC, s_pSt, CAREER_RIVALS + 1);
			long lWins = 0;
			for(UWORD i = 0; i < n; ++i) {
				if(i) check(s_pSt[i - 1].uwPts >= s_pSt[i].uwPts, "standings sorted");
				lWins += s_pSt[i].ubWins;
			}
			if(!ubTierChanges) {
				check(lWins == uwIndividualDone, "standings: one winner per individual event");
			}
		}
		tSeasonSummary sSum;
		UBYTE ubTierEnd = s_sC.sP.ubTier;
		(void)ubTierEnd;
		careerEndSeason(&s_sC, &sSum);
		pS->lWins += sSum.ubWins;
		pS->lPodiums += sSum.ubPodiums;
		if(sSum.ubRank) { pS->lRankSum[ubSeason] += sSum.ubRank; pS->lRankN[ubSeason]++; }
		(void)lMed;
		if(sSum.ubTier == TIER_WC) pS->lWcSeasons++; else pS->lCcSeasons++;
		if(sSum.ubTier == TIER_WC || sSum.isCallup) { if(ubCallup == 17 && (s_sC.sP.ubTier == TIER_WC || sSum.ubTier == TIER_WC)) ubCallup = ubSeason; }
		iLastTier = s_sC.sP.ubTier;
		if(sSum.ubTier == TIER_WC && sSum.ubRank && sSum.ubRank <= 10) pS->lTop10[ubSeason]++;
		UBYTE ubI = interviewPickSeason(&s_sC, &sSum);
		if(ubI != INT_NONE) pS->lInterviews[ubI]++;
		if(sSum.ubTrophies) pS->lTrophies++;
		{
			UBYTE pTop[10] = {0};
			long lWc = 0;
			for(UWORD i = 0; i < CAREER_RIVALS; ++i) {
				const tRival *pR = &s_sC.pRival[i];
				if(pR->ubStatus != RIVAL_ACTIVE) continue;
				if(pR->ubTier == TIER_WC) lWc += pR->ubSkill;
				UBYTE v = pR->ubSkill;
				for(UBYTE j = 0; j < 10; ++j) if(v > pTop[j]) { UBYTE t = pTop[j]; pTop[j] = v; v = t; }
			}
			long lT = 0; for(UBYTE j = 0; j < 10; ++j) lT += pTop[j];
			pS->lTop10Skill[ubSeason] += lT / 10;
			pS->lWcSkill[ubSeason] += lWc / CAREER_WC_FIELD;
			pS->lTopSkill[ubSeason] += pTop[0];
		}
		checkInvariants(&s_sC);
		// save round trip at every season boundary
		s_sC.ulSeq++;
		ULONG ulLen = careerSave(&s_sC, s_pBuf, sizeof(s_pBuf));
		check(ulLen == CAREER_SAVE_SIZE, "save size is CAREER_SAVE_SIZE");
		check(careerSaveSeq(s_pBuf, ulLen) == s_sC.ulSeq, "save seq readable");
		check(careerLoad(&s_sC2, s_pBuf, ulLen) == 1, "load ok");
		ULONG ulLen2 = careerSave(&s_sC2, s_pBuf2, sizeof(s_pBuf2));
		check(ulLen2 == ulLen && !memcmp(s_pBuf, s_pBuf2, ulLen), "save -> load -> save identical");
		// the loaded career continues identically: compare the next event's field
		if(ubSeason == 1 || ubSeason == CAREER_SEASONS / 2) {
			static tComp sA, sB;
			if(s_sC.eState == CST_EVENT) {
				tCareer *pCopy = &s_sC2;
				UBYTE ea = careerBuildComp(&s_sC, &sA), eb = careerBuildComp(pCopy, &sB);
				check(ea == eb && sA.ubEntryCount == sB.ubEntryCount && sA.sDef.ulSeed == sB.sDef.ulSeed, "loaded career builds the same competition");
				// undo: rebuild from the save so the main career is unchanged
				careerLoad(&s_sC, s_pBuf, ulLen);
			}
		}
		// corrupt copy must be rejected
		if(ubSeason == 3) {
			s_pBuf2[100] ^= 0x55;
			check(careerLoad(&s_sC2, s_pBuf2, ulLen) == 0, "corrupt save rejected");
			check(careerLoad(&s_sC2, s_pBuf, ulLen - 1) == 0, "short save rejected");
		}
		if(s_sC.eState == CST_RETIRED) {
			check(ubSeason == CAREER_SEASONS, "retired only after season 16");
			break;
		}
	}
	check(s_sC.eState == CST_RETIRED, "career retired after 16 seasons");
	tCareerSummary sCs;
	careerSummary(&s_sC, &sCs);
	check(sCs.ubSeasons == CAREER_SEASONS, "16 seasons in the summary");
	pS->lCareers++;
	pS->lCallupSeason[ubCallup]++;
	for(UBYTE i = 0; i < 3; ++i) { pS->lMedals[i] += sCs.pMedals[i]; }
	pS->lMoney += sCs.lMoney;
	pS->lSkillAtEnd += careerPlayerSkill(&s_sC, CAREER_NO_TEMP);
	if(sCs.ubBestTier == TIER_WC && sCs.ubBestRank == 1) pS->lBestRank1++;
	(void)iLastTier;
	// determinism hash: the final save
	s_sC.ulSeq = 0;
	ULONG ulLen = careerSave(&s_sC, s_pBuf, sizeof(s_pBuf));
	*pHash = hashBytes(s_pBuf, ulLen);
	s_ulFinalHash ^= *pHash;
	if(isVerbose) {
		printf("  seed %lu: callup season %d, medals %d/%d/%d, wins %d, money %ld, trophies %02X, final skill %d, age %d\n",
			(unsigned long)ulSeed, ubCallup, sCs.pMedals[0], sCs.pMedals[1], sCs.pMedals[2], sCs.uwWins,
			(long)sCs.lMoney, sCs.ubTrophies, careerPlayerSkill(&s_sC, CAREER_NO_TEMP), sCs.ubAge);
	}
	return 0;
}

int main(int argc, char **argv) {
	long lPer = argc > 1 ? atol(argv[1]) : 340;
	printf("career save size: %d bytes (max buffer %d); sizeof(tCareer) = %lu, tComp = %lu\n",
		CAREER_SAVE_SIZE, CAREER_SAVE_MAX, (unsigned long)sizeof(tCareer), (unsigned long)sizeof(tComp));
	long lTotal = 0;
	for(int p = 0; p < PROFILES; ++p) {
		tStats *pS = calloc(1, sizeof(tStats));
		for(long i = 0; i < lPer; ++i) {
			ULONG ulHash, ulHash2;
			ULONG ulSeed = 1000 + p * 100000 + i;
			runCareer(ulSeed, &s_pProfiles[p], pS, i < 2, &ulHash);
			lTotal++;
			if(i < 3) {
				tStats sDummy;
				memset(&sDummy, 0, sizeof(sDummy));
				runCareer(ulSeed, &s_pProfiles[p], &sDummy, 0, &ulHash2);
				check(ulHash == ulHash2, "deterministic: same seed, same career");
			}
		}
		printf("== profile %s: %ld careers\n", s_pProfiles[p].szName, pS->lCareers);
		printf("   call-up season:");
		for(int s = 1; s <= 17; ++s) if(pS->lCallupSeason[s]) printf(" %s%d:%ld%%", s == 17 ? "never=" : "", s, pS->lCallupSeason[s] * 100 / pS->lCareers);
		printf("\n   overall rank by season (mean, tier played):");
		for(int s = 1; s <= CAREER_SEASONS; ++s) printf(" %.0f", pS->lRankN[s] ? (double)pS->lRankSum[s] / pS->lRankN[s] : 0);
		printf("\n   WC top-10 finishes by season (%%):");
		for(int s = 1; s <= CAREER_SEASONS; ++s) printf(" %ld", pS->lTop10[s] * 100 / pS->lCareers);
		printf("\n   per career: WC seasons %.1f, wins %.1f, podiums %.1f, medals %.2f/%.2f/%.2f, trophies %.1f, money %.0f, final skill %.0f, best rank 1 in WC: %ld%%\n",
			(double)pS->lWcSeasons / pS->lCareers, (double)pS->lWins / pS->lCareers, (double)pS->lPodiums / pS->lCareers,
			(double)pS->lMedals[0] / pS->lCareers, (double)pS->lMedals[1] / pS->lCareers, (double)pS->lMedals[2] / pS->lCareers,
			(double)pS->lTrophies / pS->lCareers, (double)pS->lMoney / pS->lCareers, (double)pS->lSkillAtEnd / pS->lCareers,
			pS->lBestRank1 * 100 / pS->lCareers);
		printf("   rivals after season: top-10 mean skill");
		for(int s = 1; s <= CAREER_SEASONS; ++s) printf(" %ld", pS->lTop10Skill[s] / pS->lCareers);
		printf("; best %ld; WC tier mean", pS->lTopSkill[CAREER_SEASONS] / pS->lCareers);
		for(int s = 1; s <= CAREER_SEASONS; s += 5) printf(" %ld", pS->lWcSkill[s] / pS->lCareers);
		printf("\n   player DSQ rate %.2f%% of started events\n", pS->lStarted ? pS->lDsqPlayer * 100.0 / pS->lStarted : 0);
		if(p == 1) {
			printf("   random events (all careers of this profile):");
			for(int e = 0; e < EVT_COUNT; ++e) printf(" %d:%ld", e, pS->lEvents[e]);
			printf("\n   interviews by situation:");
			for(int e = 0; e < INT_COUNT; ++e) printf(" %d:%ld", e, pS->lInterviews[e]);
			printf("\n");
		}
		free(pS);
	}
	printf("%ld careers played\n", lTotal);
	printf("%s (%d failed)\n", s_iFails ? "FAILED" : "ALL OK", s_iFails);
	return s_iFails ? 1 : 0;
}
