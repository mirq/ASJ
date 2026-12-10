/* ASJ - autoplay bot */
#include "jumper_bot.h"
#include "hill.h"

void jumperBotInit(tJumpBot *pBot, UBYTE ubSkill) {
	tJumpBot sZero = {0};
	*pBot = sZero;
	if(ubSkill == 0) {
		pBot->fTakeoffDist = F16(0.5);
		pBot->wAlphaTarget = JUMPER_ALPHA_OPT;
		pBot->ubLeanGainDiv = 3;
		pBot->fLandHeight = F16(2.0);
		pBot->ubLandDelay = 6;
	}
	else {
		pBot->fTakeoffDist = F16(2.4);
		pBot->wAlphaTarget = JUMPER_ALPHA_OPT + ANGLE_DEG(7);
		pBot->ubLeanGainDiv = 5;
		pBot->fLandHeight = F16(3.0);
		pBot->ubLandDelay = 7;
	}
}

void jumperBotInput(const tJumper *pJ, tJumpBot *pBot, tJumpInput *pIn) {
	pIn->ubPressed = 0;
	pIn->wLean = 0;
	switch(pJ->ePhase) {
		case JP_GATE:
			if(pJ->uwTick >= 10) {
				pIn->ubPressed = JUMP_BTN_L;
			}
			break;
		case JP_INRUN: {
			fix16_t fToEdge = ((fix16_t)(g_sHillInfo.uwInrunCount - 1) << HILL_STEP_SHIFT) - pJ->fS;
			if(
				pBot->fTakeoffDist >= 0 && pJ->eTakeoffBtns == TAKEOFF_NONE &&
				// one step of travel early, or fast hills skip the window
				fToEdge <= pBot->fTakeoffDist + fix16_mul(pJ->fSpeed, jumperStepDt())
			) {
				pIn->ubPressed = pBot->isOneButton ? JUMP_BTN_L : (JUMP_BTN_L | JUMP_BTN_R);
			}
		} break;
		case JP_FLIGHT: {
			if(pBot->ubLeanGainDiv && pJ->uwPhaseTick > 12) {
				WORD wErr = jumperFlightAlpha(pJ) - pBot->wAlphaTarget;
				WORD wLean = -(wErr / pBot->ubLeanGainDiv);
				if(wLean > 20) wLean = 20;
				if(wLean < -20) wLean = -20;
				pIn->wLean = wLean;
			}
			// over the landing slope only (the flight is ~3-4 m above the knoll)
			if(pBot->fLandHeight >= 0 && pJ->fX > g_sHillInfo.fKx / 2) {
				fix16_t fH = jumperHeightAboveGround(pJ);
				if(pBot->ubLandStage == 0 && fH <= pBot->fLandHeight) {
					pBot->ubLandStage = 1;
					pBot->uwLandTick = pJ->uwTick;
					pIn->ubPressed = pBot->ubLandDelay ? JUMP_BTN_L : (JUMP_BTN_L | JUMP_BTN_R);
				}
				else if(
					pBot->ubLandStage == 1 && pBot->ubLandDelay &&
					pJ->uwTick - pBot->uwLandTick >= pBot->ubLandDelay
				) {
					pBot->ubLandStage = 2;
					pIn->ubPressed = JUMP_BTN_R;
				}
			}
		} break;
		default:
			break;
	}
}
