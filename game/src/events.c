/* ASJ - random career events, see events.h */
#include "events.h"
#include "career.h"

static void clearRes(tEventRes *pRes) {
	pRes->ubId = EVT_NONE;
	pRes->hasChoice = 0;
	pRes->lArg0 = 0;
	pRes->lArg1 = 0;
}

static UBYTE anyItemBelowMax(const tCareer *pC) {
	return pC->sP.pEquip[SHOP_SKIS] < SHOP_MAX_LEVEL || pC->sP.pEquip[SHOP_SUIT] < SHOP_MAX_LEVEL ||
		pC->sP.pEquip[SHOP_BINDINGS] < SHOP_MAX_LEVEL;
}

void eventsRollWeek(tCareer *pC, tEventRes *pOut) {
	tPlayer *pP = &pC->sP;
	clearRes(pOut);
	if(!rngChance(&pC->sRng, 30, 100)) {
		return;
	}
	UBYTE pW[EVT_COUNT] = {0};
	pW[EVT_ILLNESS] = pP->ubIllness ? 0 : 5 + pP->ubFatigue / 8;
	pW[EVT_LOST_LUGGAGE] = 6;
	pW[EVT_SPONSOR_OFFER] = (pP->ubSponsor < SHOP_MAX_LEVEL && pP->uwFans >= 30 && (pP->ubSponsor < 1 || pP->ubTier == TIER_WC)) ? 7 : 0;
	pW[EVT_NEW_COACH] = (pP->ubCoachTrust < 45 || pP->pEquip[SHOP_COACH] < 2) ? 4 : 0;
	pW[EVT_PRESS_RUMOUR] = 8;
	pW[EVT_FAN_CLUB] = pP->uwFans >= 20 ? 6 : 0;
	pW[EVT_EQUIPMENT_GIFT] = anyItemBelowMax(pC) ? 3 : 1;
	pW[EVT_BAD_WAX] = 6;
	pW[EVT_MINOR_INJURY] = pP->ubInjury ? 0 : 2 + pP->ubFatigue / 15;
	pW[EVT_TV_SHOW] = pP->uwFans >= 25 ? 4 : 0;
	pW[EVT_TRAINING_CAMP] = pP->lMoney >= 1500 ? 5 : 0;
	UWORD uwTotal = 0;
	for(UBYTE i = 0; i < EVT_COUNT; ++i) {
		uwTotal += pW[i];
	}
	UWORD uwPick = rngRange(&pC->sRng, uwTotal);
	UBYTE ubId = 0;
	while(ubId < EVT_COUNT - 1 && (uwPick >= pW[ubId])) {
		uwPick -= pW[ubId];
		++ubId;
	}
	pOut->ubId = ubId;
	switch(ubId) {
		case EVT_ILLNESS:
			pP->ubIllness = 2;
			pP->ubFatigue = careerClamp((WORD)pP->ubFatigue + 10, 0, 100);
			careerAddMorale(pC, -3);
			pOut->lArg0 = 2;
			break;
		case EVT_LOST_LUGGAGE: {
			LONG lCost = pP->lMoney >= 300 ? 300 : pP->lMoney;
			careerAddMoney(pC, -lCost);
			careerAddMorale(pC, -3);
			pOut->lArg0 = lCost;
		} break;
		case EVT_SPONSOR_OFFER:
			pOut->hasChoice = 1;
			pOut->lArg0 = pP->ubSponsor + 1;
			pOut->lArg1 = 1500 * (pP->ubSponsor + 1);
			break;
		case EVT_NEW_COACH:
			pOut->hasChoice = 1;
			pOut->lArg0 = pP->pEquip[SHOP_COACH] < 3 ? pP->pEquip[SHOP_COACH] + 1 : 3;
			break;
		case EVT_PRESS_RUMOUR:
			if(pP->ubMorale >= 50 || rngChance(&pC->sRng, 1, 2)) {
				pOut->lArg0 = 1;
				careerAddFans(pC, 4);
				careerAddMorale(pC, 2);
			}
			else {
				pOut->lArg0 = -1;
				careerAddFans(pC, -2);
				careerAddMorale(pC, -3);
			}
			break;
		case EVT_FAN_CLUB:
			pOut->lArg0 = 6 + rngRange(&pC->sRng, 8);
			pOut->lArg1 = 300;
			careerAddFans(pC, (WORD)pOut->lArg0);
			careerAddMoney(pC, pOut->lArg1);
			break;
		case EVT_EQUIPMENT_GIFT: {
			UBYTE pItems[3], n = 0;
			for(UBYTE i = 0; i < SHOP_COACH; ++i) {
				if(pP->pEquip[i] < SHOP_MAX_LEVEL) {
					pItems[n++] = i;
				}
			}
			if(n) {
				UBYTE ubItem = pItems[rngRange(&pC->sRng, n)];
				pP->pEquip[ubItem]++;
				pOut->lArg0 = ubItem;
				pOut->lArg1 = pP->pEquip[ubItem];
			}
			else {
				pOut->lArg0 = SHOP_COUNT;     // everything maxed: money instead
				pOut->lArg1 = -1;
				careerAddMoney(pC, 1500);
			}
			careerAddMorale(pC, 2);
		} break;
		case EVT_BAD_WAX:
			pP->ubWaxPenalty = 1;
			pOut->lArg0 = 1;
			break;
		case EVT_MINOR_INJURY:
			pP->ubInjury = 1;
			pP->ubFatigue = careerClamp((WORD)pP->ubFatigue + 5, 0, 100);
			careerAddMorale(pC, -4);
			pOut->lArg0 = 1;
			break;
		case EVT_TV_SHOW:
			pOut->hasChoice = 1;
			pOut->lArg0 = 1500;
			pOut->lArg1 = 10;
			break;
		case EVT_TRAINING_CAMP:
			pOut->hasChoice = 1;
			pOut->lArg0 = 1500;
			pOut->lArg1 = 2;
			break;
		default:
			break;
	}
}

void eventChoose(tCareer *pC, const tEventRes *pRes, UBYTE ubAccept) {
	tPlayer *pP = &pC->sP;
	switch(pRes->ubId) {
		case EVT_SPONSOR_OFFER:
			if(ubAccept) {
				pP->ubSponsor = careerClamp((WORD)pRes->lArg0, 0, SHOP_MAX_LEVEL);
				pP->ubSponsorMood = 60;
				careerAddMoney(pC, pRes->lArg1);
				careerAddMorale(pC, 3);
			}
			else {
				careerAddSponsorMood(pC, -3);
			}
			break;
		case EVT_NEW_COACH:
			if(ubAccept) {
				pP->pEquip[SHOP_COACH] = careerClamp((WORD)pRes->lArg0, 0, SHOP_MAX_LEVEL);
				pP->ubCoachTrust = 45;
			}
			else {
				careerAddTrust(pC, 3);
			}
			break;
		case EVT_TV_SHOW:
			if(ubAccept) {
				careerAddMoney(pC, pRes->lArg0);
				careerAddFans(pC, (WORD)pRes->lArg1);
				careerAddMorale(pC, 3);
				pP->ubFatigue = careerClamp((WORD)pP->ubFatigue + 15, 0, 100);
			}
			else {
				careerAddTrust(pC, 3);
			}
			break;
		case EVT_TRAINING_CAMP:
			if(ubAccept && pP->lMoney >= pRes->lArg0) {
				careerAddMoney(pC, -pRes->lArg0);
				pP->ubTrainLeft = careerClamp((WORD)pP->ubTrainLeft + (WORD)pRes->lArg1, 0, CAREER_TRAIN_MAX);
				careerAddTrust(pC, 2);
			}
			break;
		default:
			break;
	}
}

static void addPlan(tEventPlan *pPlan, UBYTE ubId, LONG lA0, LONG lA1) {
	pPlan->ulMask |= 1UL << ubId;
	if(pPlan->ubCount < EVENT_PLAN_MAX) {
		tEventRes *pR = &pPlan->pRes[pPlan->ubCount++];
		pR->ubId = ubId;
		pR->hasChoice = 0;
		pR->lArg0 = lA0;
		pR->lArg1 = lA1;
	}
}

void eventsRollContest(tCareer *pC, const tCareerEvent *pEv, tEventPlan *pPlan) {
	tPlayer *pP = &pC->sP;
	UBYTE *pB = (UBYTE *)pPlan;
	for(UWORD i = 0; i < sizeof(*pPlan); ++i) {
		pB[i] = 0;
	}
	pPlan->uwDsqRival = 0xFFFF;
	UBYTE ubRounds = pEv->sCal.ubRounds;
	// a rival's suit fails the check (the rival is picked when the field exists)
	if(rngChance(&pC->sRng, 6, 100)) {
		pPlan->ubDsqRivalRound = (UBYTE)rngBetween(&pC->sRng, 1, ubRounds > 2 ? 2 : ubRounds);
		addPlan(pPlan, EVT_DSQ_RIVAL_SUIT, 0xFFFF, pPlan->ubDsqRivalRound);
	}
	if(pEv->isPlayerStarting) {
		UWORD uwSuit = pP->isAggressive ? 12 : 1;
		if(rngChance(&pC->sRng, uwSuit, 100)) {
			pPlan->ubDsqPlayerRound = (UBYTE)rngBetween(&pC->sRng, 1, ubRounds);
			addPlan(pPlan, EVT_DSQ_PLAYER_SUIT, pPlan->ubDsqPlayerRound, 0);
		}
		else if(rngChance(&pC->sRng, 15, 1000)) {
			pPlan->ubDsqPlayerRound = (UBYTE)rngBetween(&pC->sRng, 1, ubRounds);
			addPlan(pPlan, EVT_DSQ_PLAYER_SKIS, pPlan->ubDsqPlayerRound, 0);
		}
	}
	if(rngChance(&pC->sRng, 20, 100)) {
		pPlan->isForceGateChange = 1;
		addPlan(pPlan, EVT_GATE_CHANGE, 0, 0);
	}
	if(ubRounds >= 2 && rngChance(&pC->sRng, 3, 100)) {
		pPlan->ubCancelRound = (UBYTE)rngBetween(&pC->sRng, 2, ubRounds);
		addPlan(pPlan, EVT_ROUND_CANCELLED, pPlan->ubCancelRound, 0);
	}
	if(rngChance(&pC->sRng, 10, 100)) {
		pPlan->isWeatherDelay = 1;
		addPlan(pPlan, EVT_WEATHER_DELAY, 0, 0);
		if(pEv->isPlayerStarting) {
			careerAddMorale(pC, -1);
		}
	}
	if(pEv->isHome && pEv->isPlayerStarting) {
		pPlan->isHomeCrowd = 1;
		addPlan(pPlan, EVT_HOME_CROWD, 0, 0);
		careerAddFans(pC, 3);
		careerAddMorale(pC, 4);
		pP->bHomeForm = 4;
	}
}
