/* ASJ - competition engine, see comp.h */
#include "comp.h"
#include "hill.h"
#include "roster.h"

static const UBYTE s_pWcPts[30] = {
	100, 80, 60, 50, 45, 40, 36, 32, 29, 26,
	24, 22, 20, 18, 16, 15, 14, 13, 12, 11,
	10, 9, 8, 7, 6, 5, 4, 3, 2, 1,
};

UBYTE compWcPoints(UBYTE ubRank) {
	return (ubRank >= 1 && ubRank <= 30) ? s_pWcPts[ubRank - 1] : 0;
}

static void zeroBytes(void *pDst, UWORD uwLen) {
	UBYTE *p = (UBYTE *)pDst;
	while(uwLen--) {
		*p++ = 0;
	}
}

static void copyBytes(void *pDst, const void *pSrc, UWORD uwLen) {
	UBYTE *d = (UBYTE *)pDst;
	const UBYTE *s = (const UBYTE *)pSrc;
	while(uwLen--) {
		*d++ = *s++;
	}
}

static void copyName(char *szDst, const char *szSrc) {
	UBYTE i = 0;
	while(szSrc[i] && i < COMP_NAME_LEN - 1) {
		szDst[i] = szSrc[i];
		++i;
	}
	szDst[i] = 0;
}

void compFormatPts(char *szOut, fix16_t fPts) {
	if(fPts < 0) {
		fPts = 0;
	}
	ULONG ulInt = (ULONG)fPts >> 16;
	UBYTE ubTenth = (UBYTE)((((ULONG)fPts & 0xFFFF) * 10) >> 16);
	char szTmp[8];
	UBYTE n = 0;
	do {
		szTmp[n++] = '0' + (UBYTE)(ulInt % 10);
		ulInt /= 10;
	} while(ulInt && n < 5);
	UBYTE o = 0;
	while(n) {
		szOut[o++] = szTmp[--n];
	}
	szOut[o++] = '.';
	szOut[o++] = '0' + ubTenth;
	szOut[o] = 0;
}

// ------------------------------------------------------------------ sorting

typedef BYTE (*tCmp)(const tComp *pC, UBYTE a, UBYTE b);  // > 0: a before b

static void sortIdx(const tComp *pC, UBYTE *pIdx, UBYTE ubCount, tCmp cmp) {
	for(UBYTE i = 1; i < ubCount; ++i) {
		UBYTE ubV = pIdx[i];
		BYTE j = i - 1;
		while(j >= 0 && cmp(pC, ubV, pIdx[j]) > 0) {
			pIdx[j + 1] = pIdx[j];
			--j;
		}
		pIdx[j + 1] = ubV;
	}
}

static UBYTE mainRoundsIn(const tComp *pC, const tCompEntry *pE) {
	UBYTE n = 0;
	for(UBYTE r = pC->ubFirstMain; r < pC->ubRoundCount; ++r) {
		n += (pE->pFlags[r] & CF_IN) ? 1 : 0;
	}
	return n;
}

// individual ranking: more main rounds, higher total, higher qualification, better seed
static BYTE cmpRank(const tComp *pC, UBYTE a, UBYTE b) {
	const tCompEntry *pA = &pC->pEntry[a], *pB = &pC->pEntry[b];
	UBYTE ubA = mainRoundsIn(pC, pA), ubB = mainRoundsIn(pC, pB);
	if(ubA != ubB) return ubA > ubB ? 1 : -1;
	if(pA->fTotal != pB->fTotal) return pA->fTotal > pB->fTotal ? 1 : -1;
	if(pC->sDef.isQuali && pA->pPts[0] != pB->pPts[0]) return pA->pPts[0] > pB->pPts[0] ? 1 : -1;
	return pA->ubSeed < pB->ubSeed ? 1 : -1;
}

// same key, but ties are NOT broken (rank sharing)
static BYTE cmpKey(const tComp *pC, UBYTE a, UBYTE b) {
	const tCompEntry *pA = &pC->pEntry[a], *pB = &pC->pEntry[b];
	UBYTE ubA = mainRoundsIn(pC, pA), ubB = mainRoundsIn(pC, pB);
	if(ubA != ubB) return ubA > ubB ? 1 : -1;
	if(pA->fTotal != pB->fTotal) return pA->fTotal > pB->fTotal ? 1 : -1;
	if(pC->sDef.isQuali && pA->pPts[0] != pB->pPts[0]) return pA->pPts[0] > pB->pPts[0] ? 1 : -1;
	return 0;
}

static BYTE cmpSeed(const tComp *pC, UBYTE a, UBYTE b) {
	return pC->pEntry[a].ubSeed < pC->pEntry[b].ubSeed ? 1 : -1;
}

void compUpdateStandings(tComp *pC) {
	UBYTE pIdx[COMP_MAX_ENTRANTS];
	for(UBYTE i = 0; i < pC->ubEntryCount; ++i) {
		pIdx[i] = i;
	}
	sortIdx(pC, pIdx, pC->ubEntryCount, cmpRank);
	for(UBYTE i = 0; i < pC->ubEntryCount; ++i) {
		tCompStand *pS = &pC->pStand[i];
		pS->ubEntry = pIdx[i];
		pS->fTotal = pC->pEntry[pIdx[i]].fTotal;
		pS->ubRank = (i && cmpKey(pC, pIdx[i - 1], pIdx[i]) == 0) ? pC->pStand[i - 1].ubRank : i + 1;
	}
	pC->ubStandCount = pC->ubEntryCount;
	// teams: rounds admitted, total, better seed
	for(UBYTE t = 0; t < pC->ubTeamCount; ++t) {
		pC->pTeamStand[t] = t;
	}
	for(UBYTE i = 1; i < pC->ubTeamCount; ++i) {
		UBYTE ubV = pC->pTeamStand[i];
		BYTE j = i - 1;
		while(j >= 0) {
			const tCompTeam *pV = &pC->pTeam[ubV], *pJ = &pC->pTeam[pC->pTeamStand[j]];
			UBYTE isBefore = pV->ubRoundsIn != pJ->ubRoundsIn ? pV->ubRoundsIn > pJ->ubRoundsIn :
				pV->fTotal != pJ->fTotal ? pV->fTotal > pJ->fTotal : ubV < pC->pTeamStand[j];
			if(!isBefore) {
				break;
			}
			pC->pTeamStand[j + 1] = pC->pTeamStand[j];
			--j;
		}
		pC->pTeamStand[j + 1] = ubV;
	}
	for(UBYTE i = 0; i < pC->ubTeamCount; ++i) {
		tCompTeam *pT = &pC->pTeam[pC->pTeamStand[i]];
		const tCompTeam *pP = i ? &pC->pTeam[pC->pTeamStand[i - 1]] : 0;
		pT->ubRank = (pP && pP->ubRoundsIn == pT->ubRoundsIn && pP->fTotal == pT->fTotal) ? pP->ubRank : i + 1;
	}
}

UBYTE compRankOf(const tComp *pC, UBYTE ubEntry) {
	for(UBYTE i = 0; i < pC->ubStandCount; ++i) {
		if(pC->pStand[i].ubEntry == ubEntry) {
			return pC->pStand[i].ubRank;
		}
	}
	return 0;
}

UBYTE compLeader(const tComp *pC) {
	return pC->ubStandCount ? pC->pStand[0].ubEntry : 0xFF;
}

UBYTE compIsPlayer(const tComp *pC, UBYTE ubEntry) {
	return pC->pEntry[ubEntry].sE.isPlayer;
}

// ------------------------------------------------------------------ init

static fix16_t gateSFor(UBYTE ubHill, BYTE bSteps) {
	return g_pHillGateS[ubHill] - (fix16_t)bSteps * HILL_GATE_STEP;
}

UBYTE compInit(tComp *pC, const tCompDef *pDef, const tCompEntrant *pEntrants, UBYTE ubCount) {
	if(!ubCount || ubCount > COMP_MAX_ENTRANTS || pDef->ubHill >= g_ubHillCount) {
		return 0;
	}
	zeroBytes(pC, sizeof(*pC));
	copyBytes(&pC->sDef, pDef, sizeof(*pDef));
	if(pC->sDef.ubRounds < 1) pC->sDef.ubRounds = 2;
	if(pC->sDef.ubRounds > COMP_MAX_ROUNDS - 1) pC->sDef.ubRounds = COMP_MAX_ROUNDS - 1;
	if(!pC->sDef.ubFieldMax) pC->sDef.ubFieldMax = 50;
	if(!pC->sDef.ubCut) pC->sDef.ubCut = 30;
	if(!pC->sDef.ubTeamFinalists) pC->sDef.ubTeamFinalists = 8;
	if(pC->sDef.eType == COMP_TEAM) {
		pC->sDef.isQuali = 0;
	}
	pC->ubEntryCount = ubCount;
	for(UBYTE i = 0; i < ubCount; ++i) {
		tCompEntry *pE = &pC->pEntry[i];
		pE->sE = pEntrants[i];
		pE->ubSeed = i;
		if(pC->sDef.eType == COMP_TEAM) {
			UBYTE ubT = pE->sE.ubTeam;
			if(ubT >= COMP_MAX_TEAMS) {
				return 0;
			}
			tCompTeam *pT = &pC->pTeam[ubT];
			if(pT->ubCount >= COMP_TEAM_SIZE) {
				return 0;
			}
			pE->ubMember = pT->ubCount;
			pT->pMember[pT->ubCount++] = i;
			pT->ubNation = pE->sE.ubNation;
			if(ubT + 1 > pC->ubTeamCount) {
				pC->ubTeamCount = ubT + 1;
			}
		}
	}
	pC->ubFirstMain = pC->sDef.isQuali ? 1 : 0;
	pC->ubRoundCount = pC->ubFirstMain + pC->sDef.ubRounds;
	pC->eState = CS_INIT;
	// gate range: stay inside the inrun
	fix16_t fMax = ((fix16_t)(g_pHills[pDef->ubHill].sInfo.uwInrunCount - 1) << HILL_STEP_SHIFT) - F16(30);
	fix16_t fDef = g_pHillGateS[pDef->ubHill];
	LONG lUp = fDef >> 16, lDown = (fMax - fDef) >> 16;
	pC->bGateMax = lUp > 8 ? 8 : (BYTE)lUp;
	pC->bGateMin = lDown > 8 ? -8 : -(BYTE)lDown;
	compUpdateStandings(pC);
	return 1;
}

// ------------------------------------------------------------------ wind

static fix16_t scaleFix(fix16_t fA, fix16_t fB) {
	return fix16_mul(fA, fB);
}

void compJumpWind(const tComp *pC, UBYTE ubRound, UBYTE ubPos, tWindParams *pWind) {
	// 30 s of world time between two jumps: each jumper meets other gusts
	ULONG ulT = ((ULONG)ubRound * COMP_MAX_ENTRANTS + ubPos) * 1500UL + 50;
	pWind->fMean = windHillAverage(&pC->sDef.sWind, ulT);
	pWind->fVar = scaleFix(pC->sDef.sWind.fVar, F16(0.6));
	pWind->fCross = pC->sDef.sWind.fCross;
	pWind->uwSeed = (UWORD)(rngHash(pC->sDef.ulSeed, 1000UL + ubRound * 256UL + ubPos) & 0xFFFF);
}

// Average headwind a rival meets in the flight of a jump with this wind
static fix16_t avgFlightWind(const tWindParams *pW) {
	fix16_t fSum = 0;
	for(UBYTE i = 0; i < 4; ++i) {
		fSum += windHillAverage(pW, 120 + i * 50UL);
	}
	return fSum / 4;
}

static BYTE juryGate(const tComp *pC, fix16_t fWind) {
	// 2 m of gate per m/s of headwind, lower for headwind (steps - = lower)
	LONG lSteps = -((fWind * 2 + (fWind >= 0 ? 0x8000 : -0x8000)) / 65536);
	if(lSteps > pC->bGateMax) lSteps = pC->bGateMax;
	if(lSteps < pC->bGateMin) lSteps = pC->bGateMin;
	return (BYTE)lSteps;
}

fix16_t compGateS(const tComp *pC) {
	return gateSFor(pC->sDef.ubHill, pC->bGateNow);
}

fix16_t compGateLowered(const tComp *pC) {
	return fix16_from_int(pC->bGateBase - pC->bGateNow);
}

// ------------------------------------------------------------------ rounds

static void clearRoundFlags(tComp *pC, UBYTE ubRound) {
	for(UBYTE i = 0; i < pC->ubEntryCount; ++i) {
		pC->pEntry[i].pFlags[ubRound] = 0;
	}
}

static void admit(tComp *pC, UBYTE ubRound, UBYTE ubEntry) {
	pC->pEntry[ubEntry].pFlags[ubRound] |= CF_IN;
}

static void setupIndividual(tComp *pC, UBYTE r) {
	UBYTE pIdx[COMP_MAX_ENTRANTS], pCand[COMP_MAX_ENTRANTS];
	UBYTE ubN = pC->ubEntryCount, ubCand = 0;
	pC->ubOrderCount = 0;
	if(pC->sDef.isQuali && r == 0) {
		for(UBYTE i = 0; i < ubN; ++i) {
			if(pC->pEntry[i].ubSeed >= pC->sDef.ubPreQual) {
				pCand[ubCand++] = i;
			}
		}
		sortIdx(pC, pCand, ubCand, cmpSeed);      // best seed first
	}
	else if(r == pC->ubFirstMain) {
		if(pC->sDef.isQuali) {
			UBYTE ubPre = pC->sDef.ubPreQual < ubN ? pC->sDef.ubPreQual : ubN;
			UBYTE ubRoom = pC->sDef.ubFieldMax > ubPre ? pC->sDef.ubFieldMax - ubPre : 0;
			UBYTE ubQ = 0;
			for(UBYTE i = 0; i < ubN; ++i) {
				if(pC->pEntry[i].ubSeed < ubPre) {
					pCand[ubCand++] = i;
				}
				else {
					pIdx[ubQ++] = i;
				}
			}
			// best qualification points first
			for(UBYTE i = 1; i < ubQ; ++i) {
				UBYTE v = pIdx[i];
				BYTE j = i - 1;
				while(j >= 0 && (pC->pEntry[v].pPts[0] > pC->pEntry[pIdx[j]].pPts[0] ||
					(pC->pEntry[v].pPts[0] == pC->pEntry[pIdx[j]].pPts[0] && v < pIdx[j]))) {
					pIdx[j + 1] = pIdx[j];
					--j;
				}
				pIdx[j + 1] = v;
			}
			for(UBYTE i = 0; i < ubQ && i < ubRoom; ++i) {
				pCand[ubCand++] = pIdx[i];
			}
			sortIdx(pC, pCand, ubCand, cmpSeed);
		}
		else {
			for(UBYTE i = 0; i < ubN && i < pC->sDef.ubFieldMax; ++i) {
				pCand[ubCand++] = i;
			}
		}
	}
	else {
		// the best N after the previous round, ties jump too
		for(UBYTE i = 0; i < ubN; ++i) {
			if(pC->pEntry[i].pFlags[r - 1] & CF_IN) {
				pIdx[ubCand++] = i;
			}
		}
		sortIdx(pC, pIdx, ubCand, cmpRank);
		UBYTE ubTake = ubCand < pC->sDef.ubCut ? ubCand : pC->sDef.ubCut;
		while(ubTake < ubCand && ubTake && cmpKey(pC, pIdx[ubTake - 1], pIdx[ubTake]) == 0) {
			++ubTake;
		}
		for(UBYTE i = 0; i < ubTake; ++i) {
			pCand[i] = pIdx[i];
		}
		ubCand = ubTake;
	}
	// reverse order: the worst of the list jumps first
	for(UBYTE i = 0; i < ubCand; ++i) {
		UBYTE e = pCand[ubCand - 1 - i];
		pC->pOrder[i] = e;
		admit(pC, r, e);
	}
	pC->ubOrderCount = ubCand;
}

static void setupTeam(tComp *pC, UBYTE r) {
	UBYTE pTeams[COMP_MAX_TEAMS], ubT = 0;
	pC->ubOrderCount = 0;
	if(r == 0) {
		for(UBYTE t = 0; t < pC->ubTeamCount; ++t) {
			if(pC->pTeam[t].ubCount) {
				pTeams[ubT++] = t;      // seed order, best first
			}
		}
	}
	else {
		UBYTE ubTake = 0;
		for(UBYTE i = 0; i < pC->ubTeamCount; ++i) {
			UBYTE t = pC->pTeamStand[i];
			if(pC->pTeam[t].ubRoundsIn == r) {
				pTeams[ubT++] = t;
			}
		}
		ubTake = ubT < pC->sDef.ubTeamFinalists ? ubT : pC->sDef.ubTeamFinalists;
		while(ubTake < ubT && ubTake &&
			pC->pTeam[pTeams[ubTake]].fTotal == pC->pTeam[pTeams[ubTake - 1]].fTotal) {
			++ubTake;
		}
		ubT = ubTake;
	}
	for(UBYTE i = 0; i < ubT; ++i) {
		pC->pTeam[pTeams[i]].ubRoundsIn = r + 1;
	}
	// group g = all g-th jumpers, the weakest team first
	for(UBYTE g = 0; g < COMP_TEAM_SIZE; ++g) {
		for(BYTE i = (BYTE)ubT - 1; i >= 0; --i) {
			const tCompTeam *pT = &pC->pTeam[pTeams[i]];
			if(g < pT->ubCount) {
				pC->pOrder[pC->ubOrderCount++] = pT->pMember[g];
				admit(pC, r, pT->pMember[g]);
			}
		}
	}
}

static void setupRound(tComp *pC, UBYTE r) {
	pC->ubRound = r;
	clearRoundFlags(pC, r);
	if(pC->sDef.eType == COMP_TEAM) {
		setupTeam(pC, r);
	}
	else {
		setupIndividual(pC, r);
	}
	pC->ubPos = 0;
	pC->isSlotReady = 0;
	pC->isGateChanged = 0;
	pC->ubSinceGate = 0;
	// jury: base gate from the wind of the first jumpers
	fix16_t fSum = 0;
	UBYTE ubN = pC->ubOrderCount < 3 ? pC->ubOrderCount : 3;
	for(UBYTE i = 0; i < ubN; ++i) {
		tWindParams sW;
		compJumpWind(pC, r, i, &sW);
		fSum += sW.fMean;
	}
	fix16_t fAvg = ubN ? fSum / ubN : 0;
	pC->bGateBase = pC->bGateNow = juryGate(pC, fAvg);
	pC->fGateWind = fAvg;
	compUpdateStandings(pC);
}

static void prepareSlot(tComp *pC) {
	if(pC->isSlotReady) {
		return;
	}
	pC->isSlotReady = 1;
	pC->isGateChanged = 0;
	if(pC->ubPos == 0) {
		return;
	}
	tWindParams sW;
	compJumpWind(pC, pC->ubRound, pC->ubPos, &sW);
	fix16_t fDiff = sW.fMean - pC->fGateWind;
	if(fDiff < 0) fDiff = -fDiff;
	BYTE bWant = juryGate(pC, sW.fMean);
	if(pC->ubSinceGate >= 4 && fDiff >= F16(1.2) && bWant != pC->bGateNow) {
		pC->bGateNow = bWant;
		pC->fGateWind = sW.fMean;
		pC->isGateChanged = 1;
		pC->ubSinceGate = 0;
	}
	else if(
		pC->sDef.isForceGateChange && !pC->isForcedDone && pC->ubRound == pC->ubFirstMain &&
		pC->ubPos >= pC->ubOrderCount / 3
	) {
		pC->isForcedDone = 1;
		BYTE bNew = pC->bGateNow + (sW.fMean > 0 ? -2 : 2);
		if(bNew > pC->bGateMax) bNew = pC->bGateMax;
		if(bNew < pC->bGateMin) bNew = pC->bGateMin;
		if(bNew != pC->bGateNow) {
			pC->bGateNow = bNew;
			pC->fGateWind = sW.fMean;
			pC->isGateChanged = 1;
			pC->ubSinceGate = 0;
		}
	}
}

tCompNext compNext(tComp *pC, UBYTE *pEntry) {
	for(;;) {
		switch(pC->eState) {
			case CS_INIT:
				setupRound(pC, 0);
				pC->eState = CS_JUMPING;
				break;
			case CS_JUMPING:
				if(pC->ubPos < pC->ubOrderCount) {
					prepareSlot(pC);
					*pEntry = pC->pOrder[pC->ubPos];
					return COMP_NEXT_JUMP;
				}
				pC->ubRoundsDone = pC->ubRound + 1;
				pC->eState = CS_ROUND_END;
				compUpdateStandings(pC);
				return COMP_NEXT_ROUND_DONE;
			case CS_ROUND_END: {
				UBYTE ubNext = pC->ubRound + 1;
				UBYTE ubMainNo = ubNext - pC->ubFirstMain + 1;   // 1-based main round
				if(ubNext >= pC->ubRoundCount) {
					pC->eState = CS_DONE;
				}
				else if(pC->sDef.ubCancelRound >= 2 && ubMainNo >= pC->sDef.ubCancelRound) {
					pC->isCancelled = 1;
					pC->eState = CS_DONE;
				}
				else {
					setupRound(pC, ubNext);
					if(!pC->ubOrderCount) {
						pC->eState = CS_DONE;
					}
					else {
						pC->eState = CS_JUMPING;
					}
				}
			} break;
			default:
				return COMP_NEXT_DONE;
		}
	}
}

// ------------------------------------------------------------------ results

static void storeResult(
	tComp *pC, UBYTE ubEntry, fix16_t fDist, UBYTE eLand, fix16_t fWind,
	const tJumpScore *pScore, UBYTE isDsq
) {
	UBYTE r = pC->ubRound;
	tCompEntry *pE = &pC->pEntry[ubEntry];
	if(pE->ubForceDsq & (1 << r)) {
		isDsq = 1;
	}
	UBYTE ubFlags = pE->pFlags[r] | CF_JUMPED;
	if(isDsq) {
		ubFlags |= CF_DSQ;
	}
	if(eLand == LAND_FALL) {
		ubFlags |= CF_FALL;
	}
	pE->pFlags[r] = ubFlags;
	pE->pLand[r] = eLand;
	pE->pGate[r] = pC->bGateNow;
	pE->pWind[r] = fWind;
	pE->pDist[r] = isDsq ? 0 : fDist;
	pE->pPts[r] = isDsq ? 0 : pScore->fTotal;
	pE->pWindPts[r] = isDsq ? 0 : pScore->fWindPts;
	pE->pGatePts[r] = isDsq ? 0 : pScore->fGatePts;
	pE->pStyleHalf[r] = isDsq ? 0 : pScore->uwStyleHalf;
	if(r >= pC->ubFirstMain) {
		pE->fTotal += pE->pPts[r];
		if(pC->sDef.eType == COMP_TEAM) {
			tCompTeam *pT = &pC->pTeam[pE->sE.ubTeam];
			pT->fTotal += pE->pPts[r];
			pT->pRoundPts[r] += pE->pPts[r];
		}
	}
	++pC->ubPos;
	pC->isSlotReady = 0;
	++pC->ubSinceGate;
	compUpdateStandings(pC);
}

static UBYTE isDue(tComp *pC, UBYTE ubEntry) {
	if(pC->eState != CS_JUMPING || pC->ubPos >= pC->ubOrderCount || pC->pOrder[pC->ubPos] != ubEntry) {
		return 0;
	}
	prepareSlot(pC);
	return 1;
}

static UBYTE effSkill(const tCompEntry *pE) {
	WORD w = (WORD)pE->sE.ubSkill + pE->sE.bForm;
	return w < 0 ? 0 : w > 100 ? 100 : (UBYTE)w;
}

void compSimJump(tComp *pC, UBYTE ubEntry) {
	if(!isDue(pC, ubEntry)) {
		return;
	}
	tCompEntry *pE = &pC->pEntry[ubEntry];
	tRng sRng;
	rngSeed(&sRng, rngHash(pC->sDef.ulSeed, pC->ubRound * 256UL + pC->ubPos));
	tWindParams sW;
	compJumpWind(pC, pC->ubRound, pC->ubPos, &sW);
	fix16_t fWind = avgFlightWind(&sW);
	tAiJump sAi;
	aiJumpEx(
		pC->sDef.ubHill, pE->sE.ubSkill, pE->sE.bForm, fWind,
		fix16_from_int(-pC->bGateNow), fix16_from_int(-pC->bGateBase), &sRng, &sAi
	);
	UBYTE isDsq = pC->sDef.ubDsqPermille && !pE->sE.isPlayer &&
		rngChance(&sRng, pC->sDef.ubDsqPermille, 1000);
	storeResult(pC, ubEntry, sAi.fDistance, sAi.eLand, fWind, &sAi.sScore, isDsq);
}

UBYTE compApplyOutcome(tComp *pC, UBYTE ubEntry, const tJumpOutcome *pOut) {
	if(!isDue(pC, ubEntry) || pOut->isAborted) {
		return 0;
	}
	storeResult(
		pC, ubEntry, pOut->fDistance, pOut->eLand, pOut->fWind, &pOut->sScore, pOut->isDsq
	);
	return 1;
}

void compForceDsq(tComp *pC, UBYTE ubEntry, UBYTE ubRound) {
	if(ubEntry >= pC->ubEntryCount || ubRound >= COMP_MAX_ROUNDS) {
		return;
	}
	tCompEntry *pE = &pC->pEntry[ubEntry];
	pE->ubForceDsq |= 1 << ubRound;
	if(pE->pFlags[ubRound] & CF_JUMPED) {
		// already jumped: void it now
		if(!(pE->pFlags[ubRound] & CF_DSQ)) {
			pE->pFlags[ubRound] |= CF_DSQ;
			if(ubRound >= pC->ubFirstMain) {
				pE->fTotal -= pE->pPts[ubRound];
				if(pC->sDef.eType == COMP_TEAM) {
					pC->pTeam[pE->sE.ubTeam].fTotal -= pE->pPts[ubRound];
					pC->pTeam[pE->sE.ubTeam].pRoundPts[ubRound] -= pE->pPts[ubRound];
				}
			}
			pE->pDist[ubRound] = 0;
			pE->pPts[ubRound] = 0;
			pE->pWindPts[ubRound] = 0;
			pE->pGatePts[ubRound] = 0;
			pE->pStyleHalf[ubRound] = 0;
			compUpdateStandings(pC);
		}
	}
}

void compSimRound(tComp *pC) {
	UBYTE ubEntry;
	for(;;) {
		tCompNext eNext = compNext(pC, &ubEntry);
		if(eNext != COMP_NEXT_JUMP) {
			return;
		}
		compSimJump(pC, ubEntry);
	}
}

void compSimAll(tComp *pC) {
	UBYTE ubEntry;
	for(;;) {
		tCompNext eNext = compNext(pC, &ubEntry);
		if(eNext == COMP_NEXT_DONE) {
			return;
		}
		if(eNext == COMP_NEXT_JUMP) {
			compSimJump(pC, ubEntry);
		}
	}
}

UBYTE compBestOfRound(const tComp *pC, UBYTE ubN, UBYTE *pOut) {
	UBYTE ubCount = 0;
	UBYTE r = pC->ubRound;
	for(UBYTE i = 0; i < pC->ubEntryCount; ++i) {
		const tCompEntry *pE = &pC->pEntry[i];
		if(!(pE->pFlags[r] & CF_JUMPED)) {
			continue;
		}
		BYTE j = ubCount - 1;
		while(j >= 0 && pE->pPts[r] > pC->pEntry[pOut[j]].pPts[r]) {
			if(j + 1 < ubN) {
				pOut[j + 1] = pOut[j];
			}
			--j;
		}
		if(j + 1 < ubN) {
			pOut[j + 1] = i;
			if(ubCount < ubN) {
				++ubCount;
			}
		}
	}
	return ubCount;
}

// ------------------------------------------------------------------ 3D jump

void compPrepareJump(tComp *pC, UBYTE ubEntry, tJumpSetup *pSetup) {
	const tCompEntry *pE = &pC->pEntry[ubEntry];
	UBYTE r = pC->ubRound;
	jumpSetupDefault(pSetup);
	pSetup->ubHill = pC->sDef.ubHill;
	pSetup->fGateS = compGateS(pC);
	compJumpWind(pC, r, pC->ubPos, &pSetup->sWind);
	pSetup->isRandomWind = 0;
	pSetup->fRandomWindMax = 0;
	pSetup->isFreePlay = 0;
	pSetup->isTraining = 0;
	pSetup->isWindComp = pC->sDef.isWindComp;
	pSetup->fGateLowered = compGateLowered(pC);
	pSetup->ubAssists = 0;
	if(pE->sE.isPlayer) {
		pSetup->eControl = JUMP_CONTROL_PLAYER;
		pSetup->ubBotSkill = 0;
		pSetup->sMods = pC->sDef.sPlayerMods;
		for(UBYTE i = 0; i < 3; ++i) {
			pSetup->pKit[i] = pC->sDef.pKit[i];
		}
	}
	else {
		pSetup->eControl = JUMP_CONTROL_BOT;
		pSetup->ubBotSkill = 0;       // the perfect bot, weakened by the mods
		aiSkillToMods(effSkill(pE), &pSetup->sMods);
	}
	copyName(pSetup->szName, pE->sE.szName);
	pSetup->szName[JUMP_NAME_LEN - 1] = 0;
	// info: points the jumper still needs to take the lead (digits only)
	pSetup->szInfo[0] = 0;
	fix16_t fBest = -1;
	for(UBYTE i = 0; i < pC->ubEntryCount; ++i) {
		const tCompEntry *pO = &pC->pEntry[i];
		if(i != ubEntry && (pO->pFlags[r] & CF_JUMPED)) {
			fix16_t fT = r >= pC->ubFirstMain ? pO->fTotal : pO->pPts[r];
			if(fT > fBest) {
				fBest = fT;
			}
		}
	}
	if(fBest > 0) {
		fix16_t fOwn = r >= pC->ubFirstMain ? pE->fTotal : 0;
		if(fBest > fOwn) {
			compFormatPts(pSetup->szInfo, fBest - fOwn);
		}
	}
}

// ------------------------------------------------------------------ tour

void tourInit(tTour *pT) {
	zeroBytes(pT, sizeof(*pT));
}

void tourRank(tTour *pT) {
	for(UBYTE i = 1; i < pT->ubCount; ++i) {
		tTourRow sV = pT->pRow[i];
		BYTE j = i - 1;
		while(j >= 0 && sV.fTotal > pT->pRow[j].fTotal) {
			pT->pRow[j + 1] = pT->pRow[j];
			--j;
		}
		pT->pRow[j + 1] = sV;
	}
	for(UBYTE i = 0; i < pT->ubCount; ++i) {
		pT->pRow[i].ubRank = (i && pT->pRow[i - 1].fTotal == pT->pRow[i].fTotal) ?
			pT->pRow[i - 1].ubRank : i + 1;
	}
}

void tourAdd(tTour *pT, const tComp *pC) {
	for(UBYTE e = 0; e < pC->ubEntryCount; ++e) {
		const tCompEntry *pE = &pC->pEntry[e];
		if(!mainRoundsIn(pC, pE)) {
			continue;
		}
		UBYTE j = 0;
		while(j < pT->ubCount && pT->pRow[j].uwId != pE->sE.uwId) {
			++j;
		}
		if(j == pT->ubCount) {
			if(pT->ubCount >= COMP_MAX_TOUR) {
				continue;
			}
			tTourRow *pR = &pT->pRow[pT->ubCount++];
			zeroBytes(pR, sizeof(*pR));
			pR->uwId = pE->sE.uwId;
			pR->isPlayer = pE->sE.isPlayer;
			pR->ubNation = pE->sE.ubNation;
			copyName(pR->szName, pE->sE.szName);
		}
		pT->pRow[j].fTotal += pE->fTotal;
		++pT->pRow[j].ubStages;
	}
	tourRank(pT);
}
