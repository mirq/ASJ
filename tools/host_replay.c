/* ASJ - host test: a recorded jump, encoded to the file format, decoded
 * and replayed through the real physics must reproduce the jump exactly
 * (distance, landing, final position) - on every hill, with dynamic wind,
 * an average bot and game speed changes during the jump.
 * Build + run: tools/host_replay.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jumper.h"
#include "jumper_bot.h"
#include "hill.h"
#include "replay.h"
#include "scoring.h"

static int s_iFails;
static void check(int isOk, const char *sz) {
	if(!isOk) {
		printf("  [FAIL] %s\n", sz);
		++s_iFails;
	}
}

static tReplay s_sRec, s_sPlay;
static UBYTE s_pBuf[REPLAY_FILE_MAX];

int main(void) {
	for(UBYTE h = 0; h < g_ubHillCount; ++h) {
		hillSelect(h);
		for(UBYTE ubCase = 0; ubCase < 3; ++ubCase) {
			tJumpSetup sSetup;
			jumpSetupDefault(&sSetup);
			sSetup.ubHill = h;
			sSetup.isRandomWind = 0;
			sSetup.sWind.fMean = ubCase == 0 ? 0 : (ubCase == 1 ? F16(1.1) : -F16(0.7));
			sSetup.sWind.fVar = ubCase ? F16(1.3) : 0;
			sSetup.sWind.fCross = ubCase == 2 ? F16(1.0) : 0;
			sSetup.sWind.uwSeed = 100 + h * 7 + ubCase;
			strcpy(sSetup.szName, "TEST");
			tJumper sJ;
			jumperInitAtGate(&sJ, sSetup.sWind.fMean, g_pHillGateS[h]);
			jumperSetWind(&sJ, &sSetup.sWind);
			jumperModsNeutral(&sJ.sMods);
			sJ.sMods.fLift = F16(0.99);
			sSetup.sMods = sJ.sMods;
			tJumpBot sBot;
			jumperBotInit(&sBot, ubCase == 0 ? 0 : 1);
			replayBegin(&s_sRec, &sSetup, &sJ, g_pHillGateS[h]);
			g_uwGameSpeed = 70;
			for(int i = 0; i < 6000 && sJ.ePhase != JP_STOPPED; ++i) {
				if(ubCase == 2 && i == 300) g_uwGameSpeed = 50;  // F5 mid-jump
				if(ubCase == 2 && i == 500) g_uwGameSpeed = 90;
				tJumpInput sIn;
				jumperBotInput(&sJ, &sBot, &sIn);
				replayRecord(&s_sRec, &sIn, (UBYTE)g_uwGameSpeed);
				jumperStep(&sJ, &sIn);
			}
			tJumpScore sScore;
			scoringCompute(&sJ, 4321, 0, 0, &sScore);
			replayFinish(&s_sRec, &sJ, sScore.fTotal, 4321);
			ULONG ulSize = replayEncode(&s_sRec, s_pBuf, sizeof(s_pBuf));
			check(ulSize > 0, "encode");
			memset(&s_sPlay, 0xAA, sizeof(s_sPlay));
			check(replayDecode(&s_sPlay, s_pBuf, ulSize), "decode");
			// a flipped byte must be rejected
			s_pBuf[ulSize / 2] ^= 0x10;
			check(!replayDecode(&s_sPlay, s_pBuf, ulSize), "checksum rejects corruption");
			s_pBuf[ulSize / 2] ^= 0x10;
			replayDecode(&s_sPlay, s_pBuf, ulSize);

			tJumpSetup sPlaySetup;
			replayToSetup(&s_sPlay, &sPlaySetup);
			tJumper sP;
			jumperInitAtGate(&sP, sPlaySetup.sWind.fMean, sPlaySetup.fGateS);
			jumperSetWind(&sP, &sPlaySetup.sWind);
			sP.sMods = sPlaySetup.sMods;
			for(UWORD i = 0; i < s_sPlay.uwSteps; ++i) {
				tJumpInput sIn;
				UBYTE ubSpeed;
				replayGetStep(&s_sPlay, i, &sIn, &ubSpeed);
				g_uwGameSpeed = ubSpeed;
				jumperStep(&sP, &sIn);
			}
			tJumpScore sPScore;
			scoringCompute(&sP, s_sPlay.uwJudgeSeed, 0, 0, &sPScore);
			int isSame = sP.fDistance == sJ.fDistance && sP.eLand == sJ.eLand &&
				sPScore.fTotal == s_sPlay.fTotal &&
				sP.fX == sJ.fX && sP.fY == sJ.fY && sP.uwTick == sJ.uwTick &&
				s_sPlay.fDistance == sJ.fDistance;
			printf("%-14s case %d: %5u steps, %4lu bytes, dist %6.1f / replay %6.1f %s\n",
				g_pHills[h].szName, ubCase, s_sRec.uwSteps, (unsigned long)ulSize,
				sJ.fDistance / 65536.0, sP.fDistance / 65536.0, isSame ? "same" : "DIFFERENT");
			check(isSame, "replay reproduces the jump");
		}
	}
	printf("%s (%d failed)\n", s_iFails ? "FAILED" : "ALL OK", s_iFails);
	return s_iFails ? 1 : 0;
}
