/* ASJ - host test of the competition engine (comp.c) on every hill:
 * simulates many competitions from the real roster, prints result spreads
 * and checks invariants. Prints ALL OK at the end. Build: tools/host_comp.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "comp.h"
#include "roster.h"
#include "hill.h"
#include "jumper_bot.h"
#include "scoring.h"

static int s_iFails = 0;
static void check(int isOk, const char *szWhat) {
	if(!isOk) {
		if(s_iFails < 40) printf("  [FAIL] %s\n", szWhat);
		++s_iFails;
	}
}
static double F(fix16_t v) { return v / 65536.0; }

static int cmpSkill(const void *a, const void *b) {
	return g_pRoster[*(const UWORD *)b].ubSkill - g_pRoster[*(const UWORD *)a].ubSkill;
}

// entrants: the roster sorted by skill, optionally a player in the list
static UBYTE buildEntrants(tCompEntrant *pOut, UBYTE ubMax, int iPlayerSkill, tRng *pRng) {
	UWORD pIdx[256];
	for(UWORD i = 0; i < g_uwRosterCount; ++i) pIdx[i] = i;
	qsort(pIdx, g_uwRosterCount, sizeof(UWORD), cmpSkill);
	UBYTE n = 0;
	int isPlayerIn = iPlayerSkill < 0;
	for(UWORD i = 0; i < g_uwRosterCount && n < ubMax; ++i) {
		const tRosterEntry *pR = &g_pRoster[pIdx[i]];
		if(!isPlayerIn && iPlayerSkill >= pR->ubSkill) {
			tCompEntrant *pP = &pOut[n++];
			memset(pP, 0, sizeof(*pP));
			pP->uwId = COMP_ID_PLAYER; pP->isPlayer = 1; pP->ubSkill = iPlayerSkill;
			pP->ubNation = 0; strcpy(pP->szName, "PLAYER");
			isPlayerIn = 1;
			if(n >= ubMax) break;
		}
		tCompEntrant *pE = &pOut[n++];
		memset(pE, 0, sizeof(*pE));
		pE->uwId = pIdx[i];
		pE->ubNation = pR->ubNation;
		pE->ubSkill = pR->ubSkill;
		pE->bForm = (BYTE)(rngBetween(pRng, -8, 6));
		strncpy(pE->szName, pR->szName, COMP_NAME_LEN - 1);
	}
	return n;
}

static void defaultDef(tCompDef *pD, UBYTE ubHill, ULONG ulSeed, int isTeam) {
	memset(pD, 0, sizeof(*pD));
	pD->eType = isTeam ? COMP_TEAM : COMP_INDIVIDUAL;
	pD->ubHill = ubHill;
	pD->ubRounds = 2;
	pD->ubFieldMax = 50;
	pD->ubCut = 30;
	pD->ubTeamFinalists = 8;
	pD->ubDsqPermille = 4;
	pD->isWindComp = 1;
	pD->ulSeed = ulSeed;
	pD->sWind.fMean = F16(0.3);
	pD->sWind.fVar = F16(0.8);
	pD->sWind.fCross = F16(0.3);
	pD->sWind.uwSeed = (UWORD)ulSeed;
	jumperModsNeutral(&pD->sPlayerMods);
}

static fix16_t s_fTotalsHash;

// invariants after a finished individual competition
static void checkIndividual(const tComp *pC, int iExpectMain) {
	// ranking sorted, ranks non-decreasing, ties share
	for(UBYTE i = 1; i < pC->ubStandCount; ++i) {
		check(pC->pStand[i - 1].ubRank <= pC->pStand[i].ubRank, "ranks not sorted");
		if(pC->pStand[i - 1].ubRank == pC->pStand[i].ubRank) {
			check(pC->pEntry[pC->pStand[i - 1].ubEntry].fTotal == pC->pEntry[pC->pStand[i].ubEntry].fTotal ||
				pC->pEntry[pC->pStand[i - 1].ubEntry].fTotal == 0, "tie with different totals");
		}
	}
	UBYTE ubMain = pC->ubFirstMain;
	// round counts
	UBYTE pCnt[COMP_MAX_ROUNDS] = {0};
	for(UBYTE e = 0; e < pC->ubEntryCount; ++e) {
		for(UBYTE r = 0; r < pC->ubRoundCount; ++r) {
			if(pC->pEntry[e].pFlags[r] & CF_JUMPED) ++pCnt[r];
			if(!(pC->pEntry[e].pFlags[r] & CF_IN)) {
				check(!(pC->pEntry[e].pFlags[r] & CF_JUMPED), "jumped without admission");
			}
		}
	}
	check(pCnt[ubMain] <= pC->sDef.ubFieldMax && pCnt[ubMain] >= 1, "round 1 size");
	if(!iExpectMain) return;
	for(UBYTE r = ubMain + 1; r < pC->ubRoundCount; ++r) {
		// at least 30 (or all), at most 30 + ties
		UBYTE ubWant = pCnt[r - 1] < pC->sDef.ubCut ? pCnt[r - 1] : pC->sDef.ubCut;
		check(pCnt[r] >= ubWant, "final round has fewer than the cut");
		check(pCnt[r] <= ubWant + 3, "final round far above the cut");
		// the admitted are the best after the previous round: nobody outside beats the worst inside
		fix16_t fWorstIn = 0x7FFFFFFF, fBestOut = -1;
		fix16_t pTot[COMP_MAX_ENTRANTS];
		for(UBYTE e = 0; e < pC->ubEntryCount; ++e) {
			const tCompEntry *pE = &pC->pEntry[e];
			fix16_t fT = 0;
			for(UBYTE q = ubMain; q < r; ++q) fT += pE->pPts[q];
			pTot[e] = fT;
			if(!(pE->pFlags[r - 1] & CF_IN)) continue;
			if(pE->pFlags[r] & CF_IN) { if(fT < fWorstIn) fWorstIn = fT; }
			else if(fT > fBestOut) fBestOut = fT;
		}
		check(fBestOut <= fWorstIn, "a cut jumper beats a finalist");
		// reverse order: the start order is by ascending total (before the round)
		UBYTE pOrd[COMP_MAX_ENTRANTS], n = 0;
		for(UBYTE e = 0; e < pC->ubEntryCount; ++e) if(pC->pEntry[e].pFlags[r] & CF_IN) pOrd[n++] = e;
		// recover order via jump time is not stored; check via the rank key instead
		(void)pOrd;
	}
}

static void checkOrder(const tComp *pC, UBYTE ubRound, const UBYTE *pOrder, UBYTE ubCount, int iQuali) {
	// reverse order of the previous standings: totals before the round non-decreasing
	if(ubRound == pC->ubFirstMain || iQuali) return;
	for(UBYTE i = 1; i < ubCount; ++i) {
		fix16_t fA = 0, fB = 0;
		for(UBYTE q = pC->ubFirstMain; q < ubRound; ++q) {
			fA += pC->pEntry[pOrder[i - 1]].pPts[q];
			fB += pC->pEntry[pOrder[i]].pPts[q];
		}
		check(fA <= fB, "final round not in reverse order");
	}
}

int main(void) {
	printf("roster: %d jumpers, %d nations\n", g_uwRosterCount, g_ubNationCount);
	// ---- individual competitions per hill
	for(UBYTE h = 0; h < g_ubHillCount; ++h) {
		const tHillInfo *pI = &g_pHills[h].sInfo;
		double fK = F(pI->fK), fHs = F(pI->fHs);
		double dWin = 0, d30 = 0, dAvgDist = 0, dDsq = 0, dFall = 0, dMaxD = 0, dMinWin = 1e9, dMaxWin = 0;
		double dPts30 = 0, dPtsWin = 0, dGate = 0;
		long lJumps = 0, lN = 40;
		for(long s = 0; s < lN; ++s) {
			tRng sRng; rngSeed(&sRng, 1000 + s);
			tCompEntrant pE[COMP_MAX_ENTRANTS];
			UBYTE n = buildEntrants(pE, 64, -1, &sRng);
			tCompDef sDef;
			defaultDef(&sDef, h, 77 + s * 13, 0);
			sDef.isQuali = 1; sDef.ubPreQual = 10;
			sDef.sWind.fMean = (fix16_t)(rngBetween(&sRng, -150, 150) * 655);
			static tComp sC;
			if(!compInit(&sC, &sDef, pE, n)) { check(0, "compInit"); continue; }
			UBYTE e; tCompNext nx; UBYTE ubLastRound = 0;
			for(;;) {
				nx = compNext(&sC, &e);
				if(nx == COMP_NEXT_DONE) break;
				if(nx == COMP_NEXT_ROUND_DONE) {
					check(sC.ubRoundsDone == sC.ubRound + 1, "rounds done");
					continue;
				}
				if(sC.ubPos == 0) {
					checkOrder(&sC, sC.ubRound, sC.pOrder, sC.ubOrderCount, sC.sDef.isQuali && sC.ubRound == 0);
					ubLastRound = sC.ubRound;
					check(sC.ubRound == 0 ? sC.ubOrderCount == n - 10 : 1, "quali size");
				}
				UBYTE e2; compNext(&sC, &e2);
				check(e2 == e, "compNext not idempotent");
				compSimJump(&sC, e);
			}
			(void)ubLastRound;
			checkIndividual(&sC, 1);
			// stats from the ranking
			UBYTE ubW = sC.pStand[0].ubEntry;
			double dW = F(sC.pEntry[ubW].pDist[1] > sC.pEntry[ubW].pDist[2] ? sC.pEntry[ubW].pDist[1] : sC.pEntry[ubW].pDist[2]);
			dWin += dW; if(dW < dMinWin) dMinWin = dW; if(dW > dMaxWin) dMaxWin = dW;
			dPtsWin += F(sC.pStand[0].fTotal);
			dPts30 += F(sC.pStand[29].fTotal);
			double dSum30 = 0; int c30 = 0;
			for(UBYTE r = 1; r <= 2; ++r) {
				for(UBYTE q = 0; q < sC.ubEntryCount; ++q) {
					const tCompEntry *pQ = &sC.pEntry[q];
					if(!(pQ->pFlags[r] & CF_JUMPED)) continue;
					++lJumps;
					if(pQ->pFlags[r] & CF_DSQ) dDsq += 1;
					if(pQ->pFlags[r] & CF_FALL) dFall += 1;
					dAvgDist += F(pQ->pDist[r]);
					if(F(pQ->pDist[r]) > dMaxD) dMaxD = F(pQ->pDist[r]);
					dGate += pQ->pGate[r];
				}
			}
			for(UBYTE i = 29; i < 30; ++i) {
				const tCompEntry *pQ = &sC.pEntry[sC.pStand[i].ubEntry];
				dSum30 += F(pQ->pDist[1]) + F(pQ->pDist[2]); c30 += 2;
			}
			d30 += dSum30 / c30;
			// determinism: re-run the same competition
			if(s == 0) {
				static tComp sC2;
				compInit(&sC2, &sDef, pE, n);
				compSimAll(&sC2);
				check(!memcmp(sC.pStand, sC2.pStand, sizeof(sC.pStand)), "same seed, same standings");
				s_fTotalsHash += sC.pStand[0].fTotal;
				// compSimAll must give the identical result as the stepwise sim
				check(sC2.eState == CS_DONE, "compSimAll done");
			}
		}
		printf("%-14s K%3.0f HS%3.0f: winner %.1f m (%.2f HS, %.1f..%.1f), 30th %.1f m (%.2f K), "
			"avg %.1f m, max %.1f, winner pts %.1f / 30th %.1f, DSQ %.2f%% fall %.2f%%, mean gate %+.1f\n",
			g_pHills[h].szName, fK, fHs, dWin / lN, dWin / lN / fHs, dMinWin, dMaxWin, d30 / lN, d30 / lN / fK,
			dAvgDist / lJumps, dMaxD, dPtsWin / lN, dPts30 / lN, dDsq * 100 / lJumps, dFall * 100 / lJumps, dGate / lJumps);
	}
	// ---- flying championships: 4 rounds, no quali
	{
		tRng sRng; rngSeed(&sRng, 5);
		tCompEntrant pE[COMP_MAX_ENTRANTS];
		UBYTE n = buildEntrants(pE, 60, -1, &sRng);
		tCompDef sDef; defaultDef(&sDef, 7, 4242, 0);
		sDef.ubRounds = 4; sDef.isQuali = 1; sDef.ubPreQual = 10;
		static tComp sC;
		compInit(&sC, &sDef, pE, n);
		compSimAll(&sC);
		UBYTE pCnt[5] = {0};
		for(UBYTE e = 0; e < sC.ubEntryCount; ++e) for(UBYTE r = 0; r < 5; ++r) pCnt[r] += (sC.pEntry[e].pFlags[r] & CF_JUMPED) ? 1 : 0;
		printf("flying champs: jumps per round %d/%d/%d/%d/%d\n", pCnt[0], pCnt[1], pCnt[2], pCnt[3], pCnt[4]);
		check(pCnt[0] == n - 10 && pCnt[1] == 50 && pCnt[2] >= 30 && pCnt[3] >= 30 && pCnt[4] >= 30 && pCnt[4] <= 33, "flying champs rounds");
		check(sC.ubRoundsDone == 5, "flying champs finished 5 rounds");
		// total = sum of the 4 main rounds
		const tCompEntry *pW = &sC.pEntry[sC.pStand[0].ubEntry];
		check(pW->fTotal == pW->pPts[1] + pW->pPts[2] + pW->pPts[3] + pW->pPts[4], "flying total");
	}
	// ---- no qualification, 60 entrants: field cut to 50
	{
		tRng sRng; rngSeed(&sRng, 6);
		tCompEntrant pE[COMP_MAX_ENTRANTS];
		UBYTE n = buildEntrants(pE, 64, -1, &sRng);
		tCompDef sDef; defaultDef(&sDef, 3, 9, 0);
		static tComp sC;
		compInit(&sC, &sDef, pE, n);
		compSimAll(&sC);
		checkIndividual(&sC, 1);
		UBYTE c1 = 0;
		for(UBYTE e = 0; e < sC.ubEntryCount; ++e) c1 += (sC.pEntry[e].pFlags[0] & CF_JUMPED) ? 1 : 0;
		check(c1 == 50, "no quali: round 1 has 50");
		// reverse order check with the real order
		static tComp sD; compInit(&sD, &sDef, pE, n);
		UBYTE e;
		while(compNext(&sD, &e) != COMP_NEXT_DONE) {
			if(sD.ubPos == 0) checkOrder(&sD, sD.ubRound, sD.pOrder, sD.ubOrderCount, 0);
			if(sD.eState == CS_JUMPING) compSimJump(&sD, e);
		}
		check(sD.ubRoundsDone == 2, "two rounds");
	}
	// ---- DSQ: forced DSQ voids a jump, before and after the jump
	{
		tRng sRng; rngSeed(&sRng, 7);
		tCompEntrant pE[COMP_MAX_ENTRANTS];
		UBYTE n = buildEntrants(pE, 40, -1, &sRng);
		tCompDef sDef; defaultDef(&sDef, 3, 31, 0); sDef.ubDsqPermille = 0;
		static tComp sC; compInit(&sC, &sDef, pE, n);
		compForceDsq(&sC, 0, 0);
		compSimRound(&sC);
		check(sC.pEntry[0].pFlags[0] & CF_DSQ && sC.pEntry[0].pPts[0] == 0 && sC.pEntry[0].fTotal == 0, "forced DSQ before the jump");
		fix16_t fBefore = sC.pEntry[1].fTotal;
		check(fBefore > 0, "entry 1 scored");
		compForceDsq(&sC, 1, 0);
		check(sC.pEntry[1].fTotal == 0 && (sC.pEntry[1].pFlags[0] & CF_DSQ), "DSQ after the jump");
		compSimAll(&sC);
	}
	// ---- cancelled final round
	{
		tRng sRng; rngSeed(&sRng, 8);
		tCompEntrant pE[COMP_MAX_ENTRANTS];
		UBYTE n = buildEntrants(pE, 40, -1, &sRng);
		tCompDef sDef; defaultDef(&sDef, 3, 32, 0); sDef.ubCancelRound = 2;
		static tComp sC; compInit(&sC, &sDef, pE, n);
		compSimAll(&sC);
		check(sC.isCancelled && sC.ubRoundsDone == 1, "cancelled round 2");
	}
	// ---- team competitions
	{
		double dWin = 0; long lN = 30;
		for(long s = 0; s < lN; ++s) {
			tRng sRng; rngSeed(&sRng, 500 + s);
			// nations with >= 4 jumpers, best 12 by skill sum
			tCompEntrant pE[COMP_MAX_ENTRANTS];
			UBYTE ubCnt[40] = {0}; UWORD uwSum[40] = {0};
			UWORD pIdx[256];
			for(UWORD i = 0; i < g_uwRosterCount; ++i) pIdx[i] = i;
			qsort(pIdx, g_uwRosterCount, sizeof(UWORD), cmpSkill);
			UBYTE pTeamOf[40]; memset(pTeamOf, 0xFF, sizeof(pTeamOf));
			UBYTE pSel[256]; UWORD uwSel = 0;
			for(UWORD i = 0; i < g_uwRosterCount; ++i) {
				const tRosterEntry *pR = &g_pRoster[pIdx[i]];
				if(ubCnt[pR->ubNation] < 4) { ++ubCnt[pR->ubNation]; uwSum[pR->ubNation] += pR->ubSkill; pSel[uwSel++] = i; }
			}
			// rank nations
			UBYTE pNat[40], nn = 0;
			for(UBYTE a = 0; a < g_ubNationCount; ++a) if(ubCnt[a] == 4) pNat[nn++] = a;
			for(UBYTE i = 1; i < nn; ++i) { UBYTE v = pNat[i]; int j = i - 1; while(j >= 0 && uwSum[pNat[j]] < uwSum[v]) { pNat[j + 1] = pNat[j]; --j; } pNat[j + 1] = v; }
			if(nn > 12) nn = 12;
			UBYTE ne = 0;
			for(UBYTE t = 0; t < nn; ++t) {
				for(UWORD i = 0; i < g_uwRosterCount; ++i) {
					const tRosterEntry *pR = &g_pRoster[pIdx[i]];
					if(pR->ubNation != pNat[t] || pTeamOf[pNat[t]] == 4) continue;
					UBYTE ubMem = 0; for(UBYTE q = 0; q < ne; ++q) if(pE[q].ubTeam == t) ++ubMem;
					if(ubMem >= 4) break;
					tCompEntrant *p = &pE[ne++]; memset(p, 0, sizeof(*p));
					p->uwId = pIdx[i]; p->ubNation = pR->ubNation; p->ubSkill = pR->ubSkill; p->ubTeam = t;
					p->bForm = rngBetween(&sRng, -6, 5);
					strncpy(p->szName, pR->szName, COMP_NAME_LEN - 1);
				}
			}
			tCompDef sDef; defaultDef(&sDef, s % 2 ? 7 : 3, 900 + s, 1);
			static tComp sC; check(compInit(&sC, &sDef, pE, ne), "team init");
			// start order: 4 groups of the first jumpers... verify the group structure on round 1
			UBYTE e; UBYTE ubIdx = 0;
			while(compNext(&sC, &e) != COMP_NEXT_DONE) {
				if(sC.eState != CS_JUMPING) continue;
				if(sC.ubPos == 0) {
					UBYTE ubTeamsIn = 0;
					for(UBYTE t = 0; t < sC.ubTeamCount; ++t) ubTeamsIn += sC.pTeam[t].ubRoundsIn >= sC.ubRound + 1;
					check(sC.ubOrderCount == ubTeamsIn * 4, "team round size");
					for(UBYTE i = 0; i < sC.ubOrderCount; ++i) check(sC.pEntry[sC.pOrder[i]].ubMember == i / ubTeamsIn, "team group order");
					check(sC.ubRound == 0 || ubTeamsIn >= 8, "round 2 teams");
				}
				compSimJump(&sC, e); ++ubIdx;
			}
			check(sC.ubRoundsDone == 2, "team two rounds");
			UBYTE ubIn2 = 0;
			for(UBYTE t = 0; t < sC.ubTeamCount; ++t) {
				fix16_t fSum = 0;
				for(UBYTE m = 0; m < sC.pTeam[t].ubCount; ++m) fSum += sC.pEntry[sC.pTeam[t].pMember[m]].fTotal;
				check(fSum == sC.pTeam[t].fTotal, "team total = sum of members");
				fix16_t fR = sC.pTeam[t].pRoundPts[0] + sC.pTeam[t].pRoundPts[1];
				check(fR == sC.pTeam[t].fTotal, "team total = sum of rounds");
				ubIn2 += sC.pTeam[t].ubRoundsIn == 2;
			}
			check(ubIn2 >= 8 && ubIn2 <= 10 && ubIn2 <= sC.ubTeamCount, "8 teams in round 2");
			for(UBYTE i = 1; i < sC.ubTeamCount; ++i) {
				const tCompTeam *a = &sC.pTeam[sC.pTeamStand[i - 1]], *b = &sC.pTeam[sC.pTeamStand[i]];
				check(a->ubRoundsIn > b->ubRoundsIn || (a->ubRoundsIn == b->ubRoundsIn && a->fTotal >= b->fTotal), "team ranking sorted");
			}
			dWin += F(sC.pTeam[sC.pTeamStand[0]].fTotal);
			if(s == 0) printf("team: %d teams, %d jumpers, winner %s total %.1f, round 2 teams %d\n",
				sC.ubTeamCount, ne, g_pNations[sC.pTeam[sC.pTeamStand[0]].ubNation].szCode, F(sC.pTeam[sC.pTeamStand[0]].fTotal), ubIn2);
		}
		printf("team: mean winning total %.1f\n", dWin / lN);
	}
	// ---- tour of 4 events
	{
		tRng sRng; rngSeed(&sRng, 9);
		tCompEntrant pE[COMP_MAX_ENTRANTS];
		UBYTE n = buildEntrants(pE, 50, -1, &sRng);
		tTour sT; tourInit(&sT);
		fix16_t fSum0 = 0;
		for(UBYTE st = 0; st < 4; ++st) {
			tCompDef sDef; defaultDef(&sDef, 6, 300 + st, 0);
			static tComp sC; compInit(&sC, &sDef, pE, n);
			compSimAll(&sC);
			fSum0 += sC.pEntry[0].fTotal;
			tourAdd(&sT, &sC);
		}
		UWORD uwId0 = pE[0].uwId; fix16_t fT0 = 0;
		for(UBYTE i = 0; i < sT.ubCount; ++i) if(sT.pRow[i].uwId == uwId0) fT0 = sT.pRow[i].fTotal;
		check(fT0 == fSum0, "tour total = sum of stage totals");
		for(UBYTE i = 1; i < sT.ubCount; ++i) check(sT.pRow[i - 1].fTotal >= sT.pRow[i].fTotal, "tour sorted");
		printf("tour: leader %s %.1f pts after 4 stages (%d rows)\n", sT.pRow[0].szName, F(sT.pRow[0].fTotal), sT.ubCount);
	}
	// ---- the player's 3D jump through the real physics, applied to the competition
	{
		tRng sRng; rngSeed(&sRng, 10);
		tCompEntrant pE[COMP_MAX_ENTRANTS];
		UBYTE n = buildEntrants(pE, 50, 80, &sRng);
		tCompDef sDef; defaultDef(&sDef, 3, 4711, 0);
		aiSkillToMods(80, &sDef.sPlayerMods);
		static tComp sC; compInit(&sC, &sDef, pE, n);
		UBYTE e; int iPlayerJumps = 0; double dSimDelta = 0; int iDelta = 0;
		while(compNext(&sC, &e) != COMP_NEXT_DONE) {
			if(sC.eState != CS_JUMPING) continue;
			if(sC.pEntry[e].sE.isPlayer || (iPlayerJumps < 3 && e % 7 == 0)) {
				tJumpSetup sSet; compPrepareJump(&sC, e, &sSet);
				hillSelect(sSet.ubHill);
				tJumper sJ; tJumpBot sBot; tJumpInput sIn;
				jumperInitAtGate(&sJ, 0, sSet.fGateS);
				sJ.sMods = sSet.sMods;
				jumperSetWind(&sJ, &sSet.sWind);
				jumperBotInit(&sBot, 0);
				for(int i = 0; i < 4500 && sJ.ePhase != JP_STOPPED; ++i) { jumperBotInput(&sJ, &sBot, &sIn); jumperStep(&sJ, &sIn); }
				tJumpOutcome sOut; memset(&sOut, 0, sizeof(sOut));
				sOut.isDone = 1; sOut.fDistance = sJ.fDistance; sOut.eLand = sJ.eLand; sOut.fWind = sJ.fWindAvg;
				sOut.fTakeoffSpeed = sJ.fTakeoffSpeed; sOut.fGateS = sSet.fGateS;
				scoringCompute(&sJ, 1234, sSet.fGateLowered, sSet.isWindComp, &sOut.sScore);
				check(compApplyOutcome(&sC, e, &sOut) == 1, "applyOutcome");
				check(compApplyOutcome(&sC, e, &sOut) == 0, "applyOutcome twice rejected");
				// compare with the model for the same wind
				tAiJump sAi; tRng r2; rngSeed(&r2, 1);
				double dExp = F(aiExpectedDistance(sSet.ubHill, sC.pEntry[e].sE.isPlayer ? 80 : sC.pEntry[e].sE.ubSkill + sC.pEntry[e].sE.bForm, sJ.fWindAvg)) - F(fix16_mul(fix16_from_int(sC.bGateBase - sC.bGateNow) * -1, g_pAiGateSlope[sSet.ubHill])) * 0;
				(void)sAi; (void)r2;
				dSimDelta += F(sJ.fDistance) - dExp; ++iDelta;
				++iPlayerJumps;
				if(iPlayerJumps == 1) printf("3D jump check: player %s gate %.1f m info '%s' -> %.1f m %.1f pts\n", sSet.szName, F(sSet.fGateS), sSet.szInfo, F(sJ.fDistance), F(sOut.sScore.fTotal));
			}
			else compSimJump(&sC, e);
		}
		check(iPlayerJumps >= 3, "player jumped in the 3D check");
		printf("3D vs model: mean difference %.2f m over %d jumps (physics - table at the measured wind)\n", dSimDelta / iDelta, iDelta);
		check(fabs(dSimDelta / iDelta) < 6.0, "3D result close to the model");
	}
	printf("%s (%d failed)\n", s_iFails ? "FAILED" : "ALL OK", s_iFails);
	return s_iFails ? 1 : 0;
}
