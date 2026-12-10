/* ASJ - jump replays */
#include "replay.h"
#include "binio.h"
#include "hill.h"

void replayBegin(tReplay *pR, const tJumpSetup *pSetup, const tJumper *pJ, fix16_t fGateS) {
	pR->ubHill = pSetup->ubHill;
	pR->fGateS = fGateS;
	pR->fGateLowered = pSetup->fGateLowered;
	pR->sWind = pJ->sWindP;
	pR->sMods = pJ->sMods;
	for(UBYTE i = 0; i < 3; ++i) {
		pR->pKit[i] = pSetup->pKit[i];
	}
	pR->isWindComp = pSetup->isWindComp;
	UBYTE i = 0;
	for(; i < REPLAY_LABEL_LEN - 1 && pSetup->szName[i]; ++i) {
		pR->szName[i] = pSetup->szName[i];
	}
	pR->szName[i] = '\0';
	pR->fDistance = 0;
	pR->ubLand = LAND_NONE;
	pR->fTotal = 0;
	pR->uwJudgeSeed = 0;
	pR->uwSteps = 0;
	pR->isOverflow = 0;
}

void replayRecord(tReplay *pR, const tJumpInput *pIn, UBYTE ubSpeed) {
	if(pR->uwSteps >= REPLAY_MAX_STEPS) {
		pR->isOverflow = 1;
		return;
	}
	tReplayStep *pS = &pR->pSteps[pR->uwSteps++];
	pS->ubBtn = pIn->ubPressed;
	WORD wLean = pIn->wLean;
	pS->bLean = (BYTE)(wLean > 127 ? 127 : (wLean < -127 ? -127 : wLean));
	pS->ubSpeed = ubSpeed;
}

void replayFinish(tReplay *pR, const tJumper *pJ, fix16_t fTotal, UWORD uwJudgeSeed) {
	pR->fDistance = pJ->fDistance;
	pR->ubLand = (UBYTE)pJ->eLand;
	pR->fTotal = fTotal;
	pR->uwJudgeSeed = uwJudgeSeed;
}

void replayToSetup(const tReplay *pR, tJumpSetup *pSetup) {
	jumpSetupDefault(pSetup);
	pSetup->ubHill = pR->ubHill;
	pSetup->fGateS = pR->fGateS;
	pSetup->fGateLowered = pR->fGateLowered;
	pSetup->sWind = pR->sWind;
	pSetup->isRandomWind = 0;
	pSetup->isFreePlay = 0;
	pSetup->isTraining = 1;   // the recorded inputs already respect the start light
	pSetup->isWindComp = pR->isWindComp;
	pSetup->ubAssists = 0;
	pSetup->eControl = JUMP_CONTROL_REPLAY;
	pSetup->sMods = pR->sMods;
	for(UBYTE i = 0; i < 3; ++i) {
		pSetup->pKit[i] = pR->pKit[i];
	}
	UBYTE i = 0;
	for(; i < JUMP_NAME_LEN - 1 && pR->szName[i]; ++i) {
		pSetup->szName[i] = pR->szName[i];
	}
	pSetup->szName[i] = '\0';
}

UBYTE replayGetStep(const tReplay *pR, UWORD uwStep, tJumpInput *pIn, UBYTE *pSpeed) {
	if(uwStep >= pR->uwSteps) {
		pIn->ubPressed = 0;
		pIn->wLean = 0;
		return 0;
	}
	const tReplayStep *pS = &pR->pSteps[uwStep];
	pIn->ubPressed = pS->ubBtn;
	pIn->wLean = pS->bLean;
	*pSpeed = pS->ubSpeed;
	return 1;
}

//-------------------------------------------------------------------- files
// "ASJR" U16 version, header fields, U16 steps, U16 runs,
// runs: U8 count (1..255), U8 btn, S8 lean, U8 speed; U32 checksum

static UBYTE *putMods(UBYTE *p, const tJumperMods *pM) {
	p = binPutS32(p, pM->fInrunFric);
	p = binPutS32(p, pM->fPush);
	p = binPutS32(p, pM->fLift);
	p = binPutS32(p, pM->fDrag);
	p = binPutS32(p, pM->fInstab);
	p = binPutS32(p, pM->fLandTol);
	return p;
}

static void getMods(const UBYTE **pp, tJumperMods *pM) {
	pM->fInrunFric = binGetS32(pp);
	pM->fPush = binGetS32(pp);
	pM->fLift = binGetS32(pp);
	pM->fDrag = binGetS32(pp);
	pM->fInstab = binGetS32(pp);
	pM->fLandTol = binGetS32(pp);
}

#define HEADER_BYTES (4 + 2 + 1 + 4 + 4 + 14 + 24 + 6 + 1 + REPLAY_LABEL_LEN + 4 + 1 + 4 + 2 + 2 + 2)

ULONG replayEncode(const tReplay *pR, UBYTE *pBuf, ULONG ulMax) {
	if(pR->isOverflow || ulMax < HEADER_BYTES + 4) {
		return 0;
	}
	UBYTE *p = pBuf;
	p = binPutBytes(p, "ASJR", 4);
	p = binPutU16(p, REPLAY_VERSION);
	p = binPutU8(p, pR->ubHill);
	p = binPutS32(p, pR->fGateS);
	p = binPutS32(p, pR->fGateLowered);
	p = binPutS32(p, pR->sWind.fMean);
	p = binPutS32(p, pR->sWind.fVar);
	p = binPutS32(p, pR->sWind.fCross);
	p = binPutU16(p, pR->sWind.uwSeed);
	p = putMods(p, &pR->sMods);
	for(UBYTE i = 0; i < 3; ++i) {
		p = binPutU16(p, pR->pKit[i]);
	}
	p = binPutU8(p, pR->isWindComp);
	p = binPutBytes(p, pR->szName, REPLAY_LABEL_LEN);
	p = binPutS32(p, pR->fDistance);
	p = binPutU8(p, pR->ubLand);
	p = binPutS32(p, pR->fTotal);
	p = binPutU16(p, pR->uwJudgeSeed);
	p = binPutU16(p, pR->uwSteps);
	UBYTE *pRuns = p;
	p = binPutU16(p, 0);
	UWORD uwRuns = 0;
	UWORD i = 0;
	while(i < pR->uwSteps) {
		const tReplayStep *pS = &pR->pSteps[i];
		UBYTE ubCount = 1;
		while(
			i + ubCount < pR->uwSteps && ubCount < 255 &&
			pR->pSteps[i + ubCount].ubBtn == pS->ubBtn &&
			pR->pSteps[i + ubCount].bLean == pS->bLean &&
			pR->pSteps[i + ubCount].ubSpeed == pS->ubSpeed
		) {
			++ubCount;
		}
		if((ULONG)(p - pBuf) + 4 + 4 > ulMax) {
			return 0;
		}
		p = binPutU8(p, ubCount);
		p = binPutU8(p, pS->ubBtn);
		p = binPutU8(p, (UBYTE)pS->bLean);
		p = binPutU8(p, pS->ubSpeed);
		++uwRuns;
		i += ubCount;
	}
	binPutU16(pRuns, uwRuns);
	p = binPutU32(p, binChecksum(pBuf, p - pBuf));
	return p - pBuf;
}

static UBYTE modOk(fix16_t f) {
	return f >= F16(0.5) && f <= F16(1.5);
}

static UBYTE replayIsSane(const tReplay *pR) {
	if(pR->ubHill >= g_ubHillCount || pR->ubLand > LAND_FALL) {
		return 0;
	}
	const tHill *pH = &g_pHills[pR->ubHill];
	fix16_t fInrun = (fix16_t)(pH->sInfo.uwInrunCount - 1) << HILL_STEP_SHIFT;
	if(pR->fGateS < 0 || pR->fGateS > fInrun - F16(20)) {
		return 0;
	}
	const tWindParams *pW = &pR->sWind;
	if(
		pW->fMean < -F16(10) || pW->fMean > F16(10) || pW->fVar < 0 || pW->fVar > F16(10) ||
		pW->fCross < 0 || pW->fCross > F16(10)
	) {
		return 0;
	}
	const tJumperMods *pM = &pR->sMods;
	return modOk(pM->fInrunFric) && modOk(pM->fPush) && modOk(pM->fLift) &&
		modOk(pM->fDrag) && modOk(pM->fInstab) && modOk(pM->fLandTol);
}

static UBYTE decode(tReplay *pR, const UBYTE *pBuf, ULONG ulSize, UBYTE isSteps) {
	if(ulSize < HEADER_BYTES + 4 || pBuf[0] != 'A' || pBuf[1] != 'S' || pBuf[2] != 'J' || pBuf[3] != 'R') {
		return 0;
	}
	const UBYTE *pSum = pBuf + ulSize - 4;
	if(binGetU32(&pSum) != binChecksum(pBuf, ulSize - 4)) {
		return 0;
	}
	const UBYTE *p = pBuf + 4;
	if(binGetU16(&p) != REPLAY_VERSION) {
		return 0;
	}
	pR->ubHill = binGetU8(&p);
	pR->fGateS = binGetS32(&p);
	pR->fGateLowered = binGetS32(&p);
	pR->sWind.fMean = binGetS32(&p);
	pR->sWind.fVar = binGetS32(&p);
	pR->sWind.fCross = binGetS32(&p);
	pR->sWind.uwSeed = binGetU16(&p);
	getMods(&p, &pR->sMods);
	for(UBYTE i = 0; i < 3; ++i) {
		pR->pKit[i] = binGetU16(&p);
	}
	pR->isWindComp = binGetU8(&p);
	binGetBytes(&p, pR->szName, REPLAY_LABEL_LEN);
	pR->szName[REPLAY_LABEL_LEN - 1] = '\0';
	pR->fDistance = binGetS32(&p);
	pR->ubLand = binGetU8(&p);
	pR->fTotal = binGetS32(&p);
	pR->uwJudgeSeed = binGetU16(&p);
	UWORD uwSteps = binGetU16(&p);
	UWORD uwRuns = binGetU16(&p);
	pR->isOverflow = 0;
	if(!uwSteps || uwSteps > REPLAY_MAX_STEPS || (ULONG)(p - pBuf) + (ULONG)uwRuns * 4 + 4 != ulSize) {
		return 0;
	}
	// a checksum only proves the file is intact, not that it is sane:
	// everything that indexes a table or drives the physics is checked
	if(!replayIsSane(pR)) {
		return 0;
	}
	pR->uwSteps = uwSteps;
	if(!isSteps) {
		return 1;
	}
	tReplayStep *pSteps = pR->pSteps;
	UWORD uwPos = 0;
	for(UWORD r = 0; r < uwRuns; ++r) {
		UBYTE ubCount = binGetU8(&p);
		tReplayStep sS;
		sS.ubBtn = binGetU8(&p);
		sS.bLean = (BYTE)binGetU8(&p);
		sS.ubSpeed = binGetU8(&p);
		if(
			!ubCount || uwPos + ubCount > uwSteps || sS.ubBtn > (JUMP_BTN_L | JUMP_BTN_R) ||
			sS.ubSpeed < GAME_SPEED_MIN || sS.ubSpeed > GAME_SPEED_MAX ||
			sS.bLean > 64 || sS.bLean < -64
		) {
			return 0;
		}
		while(ubCount--) {
			pSteps[uwPos++] = sS;
		}
	}
	return uwPos == uwSteps;
}

UBYTE replayDecode(tReplay *pR, const UBYTE *pBuf, ULONG ulSize) {
	return decode(pR, pBuf, ulSize, 1);
}

UBYTE replayDecodeHeader(tReplay *pR, const UBYTE *pBuf, ULONG ulSize) {
	return decode(pR, pBuf, ulSize, 0);
}
