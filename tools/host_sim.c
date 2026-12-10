/* ASJ - host-side deterministic simulation of the jumper physics + scoring
 * for every hill. Compiles the REAL game sources natively (no ACE graphics).
 *
 *   host_sim               run all scenarios on all hills with the current
 *                          gates (game/src/hill_gates.c), check targets
 *   host_sim --write-gates tune each hill's start gate so a perfect jump
 *                          lands at HS - 2 m and rewrite hill_gates.c
 *   host_sim -v N          trace the perfect jump on hill N
 *
 * Build & run from the repo root (see tools/host_sim.sh):
 *   ACE=game/deps/ace; gcc -O2 -Wall -Wextra -DFIXMATH_NO_OVERFLOW \
 *     -I game/src -I $ACE/include tools/host_sim.c game/src/jumper.c \
 *     game/src/jumper_bot.c game/src/scoring.c game/src/hill.c \
 *     game/src/hill_data.c game/src/hill_gates.c game/src/trig.c \
 *     game/src/trig_data.c $ACE/src/fixmath/fix16.c \
 *     $ACE/src/fixmath/fix16_sqrt.c -o /tmp/asj_host_sim
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "jumper.h"
#include "jumper_bot.h"
#include "scoring.h"
#include "hill.h"
#include "binio.h"
#include "ai_model.h"

static double F(fix16_t v) { return v / 65536.0; }
static fix16_t s_fGate;
static int s_iVerbose = 0;
static const tJumperMods *s_pMods = 0; // non-0: applied after jumperInitAtGate

static const char *landName(tLandType e) {
	switch(e) {
		case LAND_TELEMARK: return "telemark";
		case LAND_TWO_FOOT: return "two-foot";
		case LAND_FALL: return "FALL";
		default: return "-";
	}
}

typedef struct tResult {
	double fDist, fSpeed, fTotal;
	tLandType eLand;
} tResult;

static tResult run(const char *szName, tJumpBot *pBot, fix16_t fWind, int isPrint) {
	tJumper sJ;
	jumperInitAtGate(&sJ, fWind, s_fGate);
	if(s_pMods) {
		sJ.sMods = *s_pMods;
	}
	tJumpInput sIn;
	for(int i = 0; i < 50 * 90 && sJ.ePhase != JP_STOPPED; ++i) {
		jumperBotInput(&sJ, pBot, &sIn);
		jumperStep(&sJ, &sIn);
		if(s_iVerbose && isPrint && sJ.ePhase == JP_FLIGHT && sJ.uwPhaseTick % 10 == 0) {
			printf("   t%4d x %6.1f y %6.1f h %5.1f alpha %5.1f\n",
				sJ.uwPhaseTick, F(sJ.fX), F(sJ.fY), F(jumperHeightAboveGround(&sJ)),
				jumperFlightAlpha(&sJ) * 360.0 / 4096);
		}
	}
	tJumpScore sScore;
	memset(&sScore, 0, sizeof(sScore));
	scoringCompute(&sJ, 1234, 0, 0, &sScore);
	tResult r = {F(sJ.fDistance), F(sJ.fTakeoffSpeed), F(sScore.fTotal), sJ.eLand};
	if(isPrint) {
		printf("  %-22s wind %+4.1f v0 %5.1f km/h dist %6.1f m %-9s style %4.1f pts %6.1f impact %4.1f%s\n",
			szName, F(fWind), r.fSpeed, r.fDist, landName(sJ.eLand),
			sScore.uwStyleHalf / 2.0, r.fTotal, F(sJ.fImpact),
			sJ.ePhase == JP_STOPPED ? "" : " (not stopped)");
	}
	return r;
}

static int s_iFails = 0;
static void check(int isOk, const char *szWhat) {
	if(!isOk) {
		printf("  [FAIL] %s\n", szWhat);
		++s_iFails;
	}
}

static fix16_t tuneGate(void) {
	// larger gate distance = lower start = shorter jump; bisection
	fix16_t fLo = 0;
	fix16_t fHi = ((fix16_t)(g_sHillInfo.uwInrunCount - 1) << HILL_STEP_SHIFT) - F16(30);
	double fTarget = F(g_sHillInfo.fHs) - 2.0;
	tJumpBot sBot;
	for(int i = 0; i < 24; ++i) {
		s_fGate = ((fLo + fHi) / 2) & ~(fix16_t)0x7FFF; // whole 0.5 m
		jumperBotInit(&sBot, 0);
		tResult r = run("", &sBot, 0, 0);
		if(r.fDist > fTarget) {
			fLo = s_fGate + F16(0.5);
		}
		else {
			fHi = s_fGate;
		}
		if(fHi - fLo <= F16(0.5)) {
			break;
		}
	}
	return fHi;
}

// binio.h: big-endian layout and round trip, independent of the host
static void testBinio(void) {
	UBYTE pBuf[32];
	UBYTE *p = pBuf;
	p = binPutU8(p, 0xA5);
	p = binPutU16(p, 0x1234);
	p = binPutU32(p, 0xDEADBEEF);
	p = binPutS16(p, -2);
	p = binPutS32(p, -100000);
	static const UBYTE pExpect[] = {
		0xA5, 0x12, 0x34, 0xDE, 0xAD, 0xBE, 0xEF, 0xFF, 0xFE, 0xFF, 0xFE, 0x79, 0x60
	};
	check(p - pBuf == sizeof(pExpect) && !memcmp(pBuf, pExpect, sizeof(pExpect)), "binio: big-endian layout");
	const UBYTE *q = pBuf;
	int isOk = binGetU8(&q) == 0xA5;
	isOk &= binGetU16(&q) == 0x1234;
	isOk &= binGetU32(&q) == 0xDEADBEEF;
	isOk &= binGetS16(&q) == -2;
	isOk &= binGetS32(&q) == -100000;
	check(isOk && q == p, "binio: round trip");
	check(binChecksum(pBuf, 13) != binChecksum(pBuf, 12), "binio: checksum length");
}

int main(int argc, char **argv) {
	testBinio();
	int isWrite = argc > 1 && !strcmp(argv[1], "--write-gates");
	int iOnly = -1;
	if(argc > 2 && !strcmp(argv[1], "-v")) {
		s_iVerbose = 1;
		iOnly = atoi(argv[2]);
	}
	fix16_t pGates[16], pWindPts[16], pGatePts[16];
	for(UBYTE h = 0; h < g_ubHillCount; ++h) {
		if(iOnly >= 0 && h != iOnly) {
			continue;
		}
		hillSelect(h);
		s_fGate = isWrite ? tuneGate() : g_pHillGateS[h];
		pGates[h] = s_fGate;
		{
			// compensation: points per m/s of headwind and per metre of gate
			tJumpBot sB;
			jumperBotInit(&sB, 0); tResult rH = run("", &sB, F16(1.0), 0);
			jumperBotInit(&sB, 0); tResult rT = run("", &sB, -F16(1.0), 0);
			fix16_t fKeep = s_fGate;
			s_fGate = fKeep - F16(2); jumperBotInit(&sB, 0); tResult rUp = run("", &sB, 0, 0);
			s_fGate = fKeep + F16(2); jumperBotInit(&sB, 0); tResult rDn = run("", &sB, 0, 0);
			s_fGate = fKeep;
			double fMv = F(g_sHillInfo.fMeterValue);
			double fWp = (rH.fDist - rT.fDist) / 2.0 * fMv;
			double fGp = (rUp.fDist - rDn.fDist) / 4.0 * fMv;
			pWindPts[h] = (fix16_t)(fWp * 65536);
			pGatePts[h] = (fix16_t)(fGp * 65536);
			printf("  compensation: %.2f pts per m/s, %.2f pts per m of gate\n", fWp, fGp);
			check(fWp > 0 && fGp > 0, "compensation factors positive");
		}
		double fK = F(g_sHillInfo.fK), fHs = F(g_sHillInfo.fHs);
		printf("%s K%.0f HS%.0f gate %.1f m\n", g_szHillName, fK, fHs, F(s_fGate));
		tJumpBot sBot;
		char szMsg[96];

		jumperBotInit(&sBot, 0);
		tResult rPerfect = run("perfect", &sBot, 0, 1);
		jumperBotInit(&sBot, 1);
		tResult rAverage = run("average", &sBot, 0, 1);
		jumperBotInit(&sBot, 0); sBot.fTakeoffDist = F16(4.0);
		tResult rEarly = run("early 4 m", &sBot, 0, 1);
		jumperBotInit(&sBot, 0); sBot.fTakeoffDist = -1;
		tResult rNoPush = run("no takeoff", &sBot, 0, 1);
		jumperBotInit(&sBot, 0); sBot.isOneButton = 1;
		tResult rOne = run("one button", &sBot, 0, 1);
		jumperBotInit(&sBot, 0); sBot.ubLeanGainDiv = 0;
		tResult rNoBal = run("no balancing", &sBot, 0, 1);
		jumperBotInit(&sBot, 0); sBot.fLandHeight = -1;
		tResult rNoLand = run("no landing", &sBot, 0, 1);
		jumperBotInit(&sBot, 0); sBot.ubLandDelay = 0;
		tResult rTwo = run("two-foot", &sBot, 0, 1);
		jumperBotInit(&sBot, 0); sBot.fLandHeight = F16(0.1);
		tResult rLateOne = run("late one button", &sBot, 0, 1);
		jumperBotInit(&sBot, 0); sBot.fLandHeight = F16(0.1); sBot.ubLandDelay = 0;
		tResult rLateTwo = run("late both", &sBot, 0, 1);
		jumperBotInit(&sBot, 0);
		tResult rHead = run("headwind 2", &sBot, F16(2.0), 1);
		jumperBotInit(&sBot, 0);
		tResult rTail = run("tailwind 2", &sBot, F16(-2.0), 1);

		snprintf(szMsg, sizeof(szMsg), "perfect near HS (%.0f..%.0f)", fHs - 8, fHs + 4);
		check(rPerfect.fDist >= fHs - 8 && rPerfect.fDist <= fHs + 4, szMsg);
		check(rPerfect.eLand == LAND_TELEMARK, "perfect lands telemark");
		// 0.80 K: balance made harder on purpose (2026-12-09, was 0.85)
		snprintf(szMsg, sizeof(szMsg), "average near K (%.0f..%.0f)", fK - 0.20 * fK, fK + 0.08 * fK);
		check(rAverage.fDist >= fK * 0.80 && rAverage.fDist <= fK * 1.08 && rAverage.eLand != LAND_FALL, szMsg);
		check(rEarly.fDist < rPerfect.fDist, "early takeoff shorter");
		check(rNoPush.fDist < rEarly.fDist, "no takeoff shortest");
		check(rOne.fDist < rPerfect.fDist, "one button shorter");
		// no mid-flight fall exists any more; a FALL here = touched down before
		// K/2, where the bot never presses the landing button
		check(rNoBal.fDist < rPerfect.fDist - 1, "no balancing: shorter");
		check(rNoLand.eLand == LAND_FALL, "no landing = fall");
		check(rTwo.eLand == LAND_TWO_FOOT, "both at once = two-foot");
		// user 2026-12-10: one button < 0.2 s before the snow = crash
		check(rLateOne.eLand == LAND_FALL, "late one button = fall");
		// both buttons late: two-footed, or a fall where the skis had no time
		// to turn to the steep slope (the 20 deg rule) - never a telemark
		check(rLateTwo.eLand != LAND_TELEMARK, "late both buttons: no telemark");
		check(rHead.fDist >= rPerfect.fDist && rTail.fDist <= rPerfect.fDist, "headwind longer, tailwind shorter");

		// dynamic wind: deterministic, constant when var = 0, varies otherwise
		{
			tWindParams sW = {F16(0.5), F16(1.2), 0, 77};
			fix16_t fA = windAt(&sW, 100, F16(20)), fB = windAt(&sW, 100, F16(20));
			fix16_t fMin = F16(99), fMax = -F16(99);
			for(ULONG t = 0; t < 3000; t += 7) {
				fix16_t f = windAt(&sW, t, F16(30));
				if(f < fMin) fMin = f;
				if(f > fMax) fMax = f;
			}
			check(fA == fB, "wind: deterministic");
			check(fMax - fMin > F16(0.8) && fMin > -F16(2.5) && fMax < F16(3.5), "wind: varies within bounds");
			tWindParams sC = {F16(1.0), 0, 0, 5};
			check(windAt(&sC, 1234, F16(50)) == F16(1.0), "wind: var 0 = constant");
		}

		// stat / equipment modifiers (tJumperMods): direction checks
		tJumperMods sMods;
		jumperModsNeutral(&sMods); sMods.fLift = F16(1.03);
		s_pMods = &sMods; jumperBotInit(&sBot, 1);
		tResult rLift = run("average, lift +3%", &sBot, 0, 1);
		jumperModsNeutral(&sMods); sMods.fInrunFric = F16(0.8);
		jumperBotInit(&sBot, 1);
		tResult rFast = run("average, fast skis", &sBot, 0, 1);
		jumperModsNeutral(&sMods); sMods.fPush = F16(0.8);
		jumperBotInit(&sBot, 1);
		tResult rWeak = run("average, weak push", &sBot, 0, 1);
		s_pMods = 0;
		// rival model: skill 100 = neutral mods, table matches the physics, skill 0 ~ 0.8 K
		if(h < AI_HILLS) {
			aiSkillToMods(100, &sMods);
			check(sMods.fInrunFric == fix16_one && sMods.fPush == fix16_one && sMods.fLift == fix16_one &&
				sMods.fDrag == fix16_one && sMods.fInstab == fix16_one && sMods.fLandTol == fix16_one,
				"ai: skill 100 = neutral mods");
			fix16_t fKeepGate = s_fGate;
			s_fGate = g_pHillGateS[h];
			static const UBYTE pSk[3] = {0, 50, 100};
			for(UBYTE q = 0; q < 3; ++q) {
				aiSkillToMods(pSk[q], &sMods);
				s_pMods = &sMods; jumperBotInit(&sBot, 0);
				tResult rAi = run("ai model", &sBot, 0, 0);
				s_pMods = 0;
				snprintf(szMsg, sizeof(szMsg), "ai_model_data.c up to date (skill %d: %.1f vs table %.1f; run make_ai_model.sh)",
					pSk[q], rAi.fDist, g_pAiDist[h][pSk[q] / 10][3] / 10.0);
				check(fabs(rAi.fDist - g_pAiDist[h][pSk[q] / 10][3] / 10.0) < 0.6, szMsg);
				if(q == 0 && fK >= 95 && fK <= 200) {
					snprintf(szMsg, sizeof(szMsg), "ai: skill 0 near 0.8 K (%.1f of K %.0f)", rAi.fDist, fK);
					check(rAi.fDist >= 0.74 * fK && rAi.fDist <= 0.92 * fK, szMsg);
				}
			}
			s_fGate = fKeepGate;
		}
		check(rLift.fDist > rAverage.fDist, "mods: more lift = longer");
		check(rFast.fSpeed > rAverage.fSpeed, "mods: less inrun friction = faster");
		check(rWeak.fDist < rAverage.fDist, "mods: weaker push = shorter");
	}
	if(isWrite) {
		FILE *pOut = fopen("game/src/hill_gates.c", "w");
		fprintf(pOut, "/* GENERATED by tools/host_sim.c --write-gates - do not edit */\n");
		fprintf(pOut, "#include \"hill.h\"\n\nconst fix16_t g_pHillGateS[] = {\n");
		for(UBYTE h = 0; h < g_ubHillCount; ++h) {
			fprintf(pOut, "\t%d, // %s, %.1f m below the inrun top\n",
				(int)pGates[h], g_pHills[h].szName, F(pGates[h]));
		}
		fprintf(pOut, "};\n\n// points per m/s of average headwind (FIS-like wind compensation)\n");
		fprintf(pOut, "const fix16_t g_pHillWindPts[] = {\n");
		for(UBYTE h = 0; h < g_ubHillCount; ++h) {
			fprintf(pOut, "\t%d, // %s, %.2f\n", (int)pWindPts[h], g_pHills[h].szName, F(pWindPts[h]));
		}
		fprintf(pOut, "};\n\n// points per metre the start is lowered\n");
		fprintf(pOut, "const fix16_t g_pHillGatePts[] = {\n");
		for(UBYTE h = 0; h < g_ubHillCount; ++h) {
			fprintf(pOut, "\t%d, // %s, %.2f\n", (int)pGatePts[h], g_pHills[h].szName, F(pGatePts[h]));
		}
		fprintf(pOut, "};\n");
		fclose(pOut);
		printf("wrote game/src/hill_gates.c\n");
	}
	printf("%s (%d failed)\n", s_iFails ? "FAILED" : "ALL OK", s_iFails);
	return s_iFails ? 1 : 0;
}
