/* ASJ - rival jump model, see ai_model.h */
#include "ai_model.h"
#include "hill.h"

// Mod ranges at skill 0 (fraction of neutral), tuned with
// tools/make_ai_model.c so skill 0 lands ~0.8 K on large hills
#ifndef AI_LIFT_AT0
#define AI_LIFT_AT0 F16(0.910)
#endif
#ifndef AI_PUSH_AT0
#define AI_PUSH_AT0 F16(0.800)
#endif
#ifndef AI_FRIC_AT0
#define AI_FRIC_AT0 F16(1.150)   // inrun friction multiplier at skill 0 (tied to the push level)
#endif
#ifndef AI_LAND_AT0
#define AI_LAND_AT0 F16(0.850)
#endif
#ifndef AI_INSTAB_AT0
#define AI_INSTAB_AT0 F16(1.300)
#endif

// one / neutral at level 100, fAt0 at level 0, linear in between
static fix16_t lerpLevel(UBYTE ubLevel, fix16_t fAt0) {
	if(ubLevel >= 100) {
		return fix16_one;
	}
	// (fix16_one - fAt0) * (100 - level) / 100, kept in 32 bit
	LONG lDelta = (LONG)(fix16_one - fAt0) / 100;
	return fix16_one - lDelta * (100 - ubLevel);
}

void aiPartsToMods(
	UBYTE ubPush, UBYTE ubLift, UBYTE ubLand, UBYTE ubInstab, tJumperMods *pMods
) {
	jumperModsNeutral(pMods);
	pMods->fPush = lerpLevel(ubPush, AI_PUSH_AT0);
	pMods->fInrunFric = lerpLevel(ubPush, AI_FRIC_AT0);
	pMods->fLift = lerpLevel(ubLift, AI_LIFT_AT0);
	pMods->fLandTol = lerpLevel(ubLand, AI_LAND_AT0);
	pMods->fInstab = lerpLevel(ubInstab, AI_INSTAB_AT0);
}

void aiSkillToMods(UBYTE ubSkill, tJumperMods *pMods) {
	aiPartsToMods(ubSkill, ubSkill, ubSkill, ubSkill, pMods);
}

static UBYTE clampSkill(WORD wSkill) {
	return wSkill < 0 ? 0 : wSkill > 100 ? 100 : (UBYTE)wSkill;
}

// Bilinear lookup in a [skill][wind] slice; fix16 result in table units
static fix16_t lookup(
	const UWORD pTab[AI_SKILL_STEPS][AI_WIND_STEPS], UBYTE ubSkill, fix16_t fWind
) {
	UBYTE ubSi = ubSkill / 10;
	UBYTE ubSf = ubSkill - ubSi * 10;
	if(ubSi >= AI_SKILL_STEPS - 1) {
		ubSi = AI_SKILL_STEPS - 2;
		ubSf = 10;
	}
	fix16_t fW = fWind - fix16_from_int(AI_WIND_MIN);
	if(fW < 0) fW = 0;
	if(fW > fix16_from_int(AI_WIND_STEPS - 1)) fW = fix16_from_int(AI_WIND_STEPS - 1);
	UBYTE ubWi = (UBYTE)(fW >> 16);
	fix16_t fWf = fW & 0xFFFF;
	if(ubWi >= AI_WIND_STEPS - 1) {
		ubWi = AI_WIND_STEPS - 2;
		fWf = fix16_one;
	}
	fix16_t pRow[2];
	for(UBYTE r = 0; r < 2; ++r) {
		LONG lA = pTab[ubSi + r][ubWi], lB = pTab[ubSi + r][ubWi + 1];
		pRow[r] = (fix16_t)(lA * 65536) + fix16_mul((fix16_t)((lB - lA) * 65536), fWf);
	}
	fix16_t fSf = (fix16_t)ubSf * 6554;   // ~ ubSf / 10 as fix16
	if(ubSf == 10) fSf = fix16_one;
	return pRow[0] + fix16_mul(pRow[1] - pRow[0], fSf);
}

fix16_t aiExpectedDistance(UBYTE ubHill, UBYTE ubSkill, fix16_t fWind) {
	return lookup(g_pAiDist[ubHill], ubSkill, fWind) / 10;
}

void aiJumpEx(
	UBYTE ubHill, UBYTE ubSkill, BYTE bForm, fix16_t fWind,
	fix16_t fGateLowered, fix16_t fBaseLowered, tRng *pRng, tAiJump *pOut
) {
	const tHillInfo *pInfo = &g_pHills[ubHill].sInfo;
	UBYTE ubEff = clampSkill((WORD)ubSkill + bForm);
	fix16_t fK = pInfo->fK;
	fix16_t fDist = lookup(g_pAiDist[ubHill], ubEff, fWind) / 10;
	pOut->fSpeed = lookup(g_pAiSpeed[ubHill], ubEff, fWind) / 10;
	pOut->fWind = fWind;
	fDist -= fix16_mul(fGateLowered, g_pAiGateSlope[ubHill]);

	// human error: sigma 2.0 .. 3.0 % of K, better jumpers are steadier
	fix16_t fSigma = fix16_mul(fK, F16(0.020) + (fix16_t)(100 - ubEff) * 7);
	fDist += (fix16_t)(((LONG)rngNormal(pRng) * (fSigma >> 4)) >> 4);
	// botched takeoff: -8 .. -15 %
	pOut->isBotched = rngChance(pRng, 40 + (100 - ubEff) / 2, 1000);
	if(pOut->isBotched) {
		fix16_t fLoss = F16(0.08) + (fix16_t)rngRange(pRng, 8) * 600;
		fDist -= fix16_mul(fDist, fLoss);
	}
	if(fDist < F16(4)) {
		fDist = F16(4);
	}
	// fall: 1.5 % at the low end, more past HS and for weak jumpers
	UWORD uwFallPerMille = 10 + (100 - ubEff) / 12;
	if(fDist > pInfo->fHs) {
		LONG lOver = (fDist - pInfo->fHs) >> 12; // 1/16 m
		LONG lAdd = lOver * 2;                   // ~32 per mille per metre
		uwFallPerMille += lAdd > 700 ? 700 : (UWORD)lAdd;
	}
	UBYTE isFall = rngChance(pRng, uwFallPerMille, 1000);
	UBYTE eLand;
	if(isFall) {
		eLand = LAND_FALL;
	}
	else {
		// telemark by skill: 20 % at skill 0 .. 90 % at skill 100
		eLand = rngChance(pRng, 20 + ubEff * 7 / 10, 100) ? LAND_TELEMARK : LAND_TWO_FOOT;
	}
	pOut->eLand = eLand;
	pOut->fDistance = fDist & ~(fix16_t)0x7FFF;   // floor to 0.5 m

	// style notes like scoring.c: deductions in half points common to all judges
	tJumpScore *pS = &pOut->sScore;
	WORD wDeduct = (100 - ubEff) / 22 + (WORD)rngRange(pRng, 3);
	if(eLand == LAND_TWO_FOOT) wDeduct += 4;
	if(eLand == LAND_FALL) wDeduct += 14;
	UBYTE ubHi = 0, ubLo = 0;
	for(UBYTE i = 0; i < JUDGE_COUNT; ++i) {
		WORD wNote = 40 - wDeduct + (WORD)rngRange(pRng, 3) - 1;
		if(wNote > 40) wNote = 40;
		if(wNote < 0) wNote = 0;
		pS->pJudgeHalf[i] = (UBYTE)wNote;
		if(wNote > pS->pJudgeHalf[ubHi]) ubHi = i;
		if(wNote < pS->pJudgeHalf[ubLo]) ubLo = i;
	}
	if(ubHi == ubLo) {
		ubLo = (ubHi + 1) % JUDGE_COUNT;
	}
	pS->ubDropHi = ubHi;
	pS->ubDropLo = ubLo;
	UWORD uwSum = 0;
	for(UBYTE i = 0; i < JUDGE_COUNT; ++i) {
		if(i != ubHi && i != ubLo) {
			uwSum += pS->pJudgeHalf[i];
		}
	}
	pS->uwStyleHalf = uwSum;

	// points as scoringCompute
	fix16_t fPts = pInfo->fKPoints + fix16_mul(pInfo->fMeterValue, pOut->fDistance - fK);
	pS->fDistPts = fPts > 0 ? fPts : 0;
	fix16_t fF = g_pHillWindPts[ubHill];
	pS->fWindPts = fWind > 0 ? -fix16_mul(fWind, fF) : fix16_mul(-fWind, fix16_mul(fF, F16(1.21)));
	// gate points relative to the round's base gate: lowered vs base
	pS->fGatePts = fix16_mul(fGateLowered - fBaseLowered, g_pHillGatePts[ubHill]);
	pS->fTotal = pS->fDistPts + fix16_from_int(uwSum) / 2 + pS->fWindPts + pS->fGatePts;
	if(pS->fTotal < 0) {
		pS->fTotal = 0;
	}
}

void aiJump(
	UBYTE ubHill, UBYTE ubSkill, BYTE bForm, fix16_t fWind,
	fix16_t fGateLowered, tRng *pRng, tAiJump *pOut
) {
	aiJumpEx(ubHill, ubSkill, bForm, fWind, fGateLowered, 0, pRng, pOut);
}
