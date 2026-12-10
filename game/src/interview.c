/* ASJ - post-event interviews, see interview.h */
#include "interview.h"
#include "career.h"

typedef struct tCand {
	UBYTE ubSit, ubPrio, isMilestone;
} tCand;

static void add(tCand *pBest, UBYTE ubSit, UBYTE ubPrio, UBYTE isMilestone) {
	if(ubPrio > pBest->ubPrio) {
		pBest->ubSit = ubSit;
		pBest->ubPrio = ubPrio;
		pBest->isMilestone = isMilestone;
	}
}

UBYTE interviewPick(tCareer *pC, const tCareerResult *pRes) {
	if(!pRes->isStarted) {
		return INT_NONE;
	}
	tCand sBest = {INT_NONE, 0, 0};
	UBYTE ubRank = pRes->ubRank;
	UBYTE isChamp = pRes->ubChamp != CHAMP_NONE;
	// milestones: always
	if(pRes->isCallup) add(&sBest, INT_CALLUP, 100, 1);
	if(pRes->isDropped) add(&sBest, INT_DROPPED, 99, 1);
	if(pRes->ubMedal == 1) add(&sBest, INT_MEDAL_GOLD, 97, 1);
	if(pRes->ubMedal == 2) add(&sBest, INT_MEDAL_SILVER, 96, 1);
	if(pRes->ubMedal == 3) add(&sBest, INT_MEDAL_BRONZE, 95, 1);
	if(pRes->isTourWin) add(&sBest, INT_TOUR_WIN, 94, 1);
	if(pRes->isFirstWin) add(&sBest, INT_FIRST_WIN, 92, 1);
	if(pRes->isFirstWc) add(&sBest, INT_FIRST_WC, 88, 1);
	if(pRes->isHillRecord) add(&sBest, INT_HILL_RECORD, 85, 1);
	if(pRes->isFirstPoints) add(&sBest, INT_FIRST_POINTS, 80, 1);
	if(pRes->isFirstEvent) add(&sBest, INT_ROOKIE, 75, 1);
	// ordinary situations
	if(pRes->isTeam) {
		if(ubRank == 1) add(&sBest, INT_TEAM_WIN, 62, 0);
		else if(ubRank <= 3) add(&sBest, INT_TEAM_PODIUM, 58, 0);
		else if(ubRank >= 6) add(&sBest, INT_TEAM_BAD, 50, 0);
	}
	else {
		if(ubRank == 1) add(&sBest, INT_WIN, 64, 0);
		else if(ubRank <= 3) add(&sBest, INT_PODIUM, 48, 0);
		else if(ubRank <= 10) add(&sBest, INT_TOP10, 38, 0);
		else if(pRes->ubWcPoints) add(&sBest, INT_POINTS, 30, 0);
		else if(!isChamp) add(&sBest, INT_NO_POINTS, 28, 0);
		if(isChamp && ubRank == 4) add(&sBest, INT_CHAMPS_FOURTH, 66, 0);
		if(pRes->isLostLead) add(&sBest, INT_LOST_LEAD, 56, 0);
		else if(pRes->isLeadR1 && ubRank == 1 && rngChance(&pC->sRng, 30, 100)) add(&sBest, INT_LEAD_AFTER_R1, 70, 0);
		if(pRes->isTourLead) add(&sBest, INT_TOUR_LEAD, 58, 0);
		if(pRes->ubWindClass == 1 && ubRank > 12) add(&sBest, INT_BAD_WIND, 45, 0);
		if(pRes->ubWindClass == 2 && ubRank <= 10) add(&sBest, INT_GOOD_WIND, rngChance(&pC->sRng, 25, 100) ? 65 : 33, 0);
		if(pRes->isShortJump) add(&sBest, INT_SHORT_JUMP, 44, 0);
	}
	if(pRes->isFall) add(&sBest, INT_FALL, 54, 0);
	if(pRes->isDsq) add(&sBest, pRes->isDsqSuit ? INT_DSQ_SUIT : INT_DSQ_START, 68, 0);
	if(pRes->isPb) add(&sBest, INT_PERSONAL_BEST, 50, 0);
	if(pRes->isHomeCrowd) add(&sBest, INT_HOME_CROWD, 42, 0);
	if(pRes->isRivalDsq) add(&sBest, INT_RIVAL_DSQ, 35, 0);
	if(pC->sP.ubAge >= 31) add(&sBest, INT_VETERAN, 20, 0);
	if(sBest.ubSit == INT_NONE) {
		return INT_NONE;
	}
	if(sBest.isMilestone || rngChance(&pC->sRng, 60, 100)) {
		return sBest.ubSit;
	}
	return INT_NONE;
}

UBYTE interviewPickSeason(tCareer *pC, const tSeasonSummary *pSum) {
	(void)pC;
	if(pSum->isLastSeason) {
		return INT_RETIRE;
	}
	if(pSum->ubRank == 1 && pSum->ubEvents >= 3) {
		return INT_SEASON_WIN;
	}
	return INT_NONE;
}

UBYTE interviewPickEvent(tCareer *pC, UBYTE ubEventId, UBYTE ubAccepted) {
	(void)pC;
	return (ubEventId == EVT_SPONSOR_OFFER && ubAccepted) ? INT_NEW_SPONSOR : INT_NONE;
}

static UBYTE isBadSit(UBYTE ubSit) {
	switch(ubSit) {
		case INT_NO_POINTS: case INT_FALL: case INT_DSQ_SUIT: case INT_DSQ_START:
		case INT_BAD_WIND: case INT_SHORT_JUMP: case INT_LOST_LEAD: case INT_DROPPED:
		case INT_TEAM_BAD: case INT_CHAMPS_FOURTH:
			return 1;
		default:
			return 0;
	}
}

void interviewApply(tCareer *pC, UBYTE ubSit, UBYTE ubAnswer, tInterviewEffect *pEff) {
	WORD wMorale = 0, wFans = 0, wSponsor = 0, wCoach = 0;
	UBYTE isBad = isBadSit(ubSit);
	switch(ubAnswer) {
		case ANSWER_MODEST:
			// safe: the coach likes it; after a bad day it even helps the morale
			wCoach = 2;
			wMorale = isBad ? 2 : 1;
			wFans = isBad ? 0 : 1;
			break;
		case ANSWER_COCKY:
			if(isBad) {
				// arrogance after a failure backfires
				wFans = -3; wCoach = -4; wMorale = -2; wSponsor = -2;
			}
			else {
				wFans = 3; wMorale = 3; wCoach = -1; wSponsor = 1;
			}
			break;
		default:
			// absurd: the fans love it, the coach and the sponsors do not
			wFans = isBad ? 4 : 5;
			wCoach = isBad ? -2 : -3;
			wMorale = isBad ? 3 : 2;
			wSponsor = rngChance(&pC->sRng, 1, 2) ? 2 : -3;
			wFans += (WORD)rngRange(&pC->sRng, 3);
			break;
	}
	if(ubSit == INT_NEW_SPONSOR && ubAnswer == ANSWER_ABSURD) {
		wSponsor = -6;
	}
	if(ubSit == INT_NEW_SPONSOR && ubAnswer == ANSWER_COCKY) {
		wSponsor = 3;
	}
	if((ubSit == INT_DSQ_SUIT || ubSit == INT_DSQ_START) && ubAnswer == ANSWER_MODEST) {
		wCoach += 2;
	}
	if(ubSit == INT_RETIRE) {
		wCoach = 0;
		wSponsor = 0;
	}
	if(ubSit == INT_RIVAL_DSQ && ubAnswer == ANSWER_COCKY) {
		wFans = -2;
	}
	careerAddMorale(pC, wMorale);
	careerAddFans(pC, wFans);
	careerAddSponsorMood(pC, wSponsor);
	careerAddTrust(pC, wCoach);
	if(pEff) {
		pEff->bMorale = (BYTE)wMorale;
		pEff->bFans = (BYTE)wFans;
		pEff->bSponsor = (BYTE)wSponsor;
		pEff->bCoach = (BYTE)wCoach;
	}
}
