/* ASJ - sound effects */
#include "sfx.h"
#include "game.h"
#include <ace/managers/ptplayer.h>
#include <ace/managers/system.h>
#include <ace/utils/custom.h>
#include <ace/utils/disk_file.h>

#define CH_WIND 2
#define CH_SKI 3

static const char *s_pNames[SFX_COUNT] = {
	"tick", "confirm", "back", "beep", "go", "takeoff", "land", "land_hard",
	"fall", "cheer", "cheer_big", "gasp", "ding", "jingle_title", "jingle_win",
	"jingle_podium", "wind", "ski",
};

static tPtplayerSfx *s_pSfx[SFX_COUNT];
static UBYTE s_isCreated;
static UBYTE s_ubMaster = 8;
static UBYTE s_ubNextCh;
static UBYTE s_isLoops;

void sfxCreate(void) {
	ptplayerCreate(systemIsPal());
	ptplayerSetChannelsForPlayer(0); // no music (yet): every channel for sfx
	for(UBYTE i = 0; i < SFX_COUNT; ++i) {
		char szPath[40];
		char *p = szPath;
		for(const char *s = "data/sfx/"; *s; ++s) *p++ = *s;
		for(const char *s = s_pNames[i]; *s; ++s) *p++ = *s;
		for(const char *s = ".sfx"; *s; ++s) *p++ = *s;
		*p = '\0';
		// chip-only machines: the jingles and the biggest crowd / fall
		// samples (~110 KB) stay on disk - the jump view needs the room
		UBYTE isBig = (i >= SFX_JINGLE_TITLE && i <= SFX_JINGLE_PODIUM) ||
			i == SFX_CHEER_BIG || i == SFX_GASP || i == SFX_FALL;
		s_pSfx[i] = (diskFileExists(szPath) && !(isBig && g_isLowMem)) ?
			ptplayerSfxCreateFromPath(szPath, 0) : 0;
	}
	s_isCreated = 1;
	s_isLoops = 0;
}

void sfxDestroy(void) {
	if(!s_isCreated) {
		return;
	}
	ptplayerStop();
	ptplayerDestroy();
	for(UBYTE i = 0; i < SFX_COUNT; ++i) {
		if(s_pSfx[i]) {
			ptplayerSfxDestroy(s_pSfx[i]);
			s_pSfx[i] = 0;
		}
	}
	s_isCreated = 0;
}

static UBYTE scaled(UBYTE ubVolume) {
	UWORD uwV = (UWORD)ubVolume * s_ubMaster / 10;
	return uwV > 64 ? 64 : (UBYTE)uwV;
}

void sfxPlayVol(tSfxId eId, UBYTE ubVolume) {
	if(eId == SFX_CHEER_BIG && s_isCreated && !s_pSfx[eId]) {
		eId = SFX_CHEER;   // low memory: the small crowd instead
	}
	if(!s_isCreated || eId >= SFX_LOOP_WIND || !s_pSfx[eId] || !s_ubMaster) {
		return;
	}
	// one-shots alternate between channels 0 and 1 (2 / 3 run the loops)
	ptplayerSfxPlay(s_pSfx[eId], s_ubNextCh, scaled(ubVolume), 10);
	s_ubNextCh ^= 1;
}

void sfxPlay(tSfxId eId) {
	sfxPlayVol(eId, 64);
}

static void startLoops(void) {
	if(s_isLoops) {
		return;
	}
	s_isLoops = 1;
	if(s_pSfx[SFX_LOOP_WIND]) {
		ptplayerSfxPlayLooped(s_pSfx[SFX_LOOP_WIND], CH_WIND, 0);
	}
	if(s_pSfx[SFX_LOOP_SKI]) {
		ptplayerSfxPlayLooped(s_pSfx[SFX_LOOP_SKI], CH_SKI, 0);
	}
}

void sfxSetWind(UBYTE ubVolume) {
	if(!s_isCreated || !s_pSfx[SFX_LOOP_WIND]) {
		return;
	}
	startLoops();
	g_pCustom->aud[CH_WIND].ac_vol = scaled(ubVolume);
}

void sfxSetSki(UBYTE ubVolume) {
	if(!s_isCreated || !s_pSfx[SFX_LOOP_SKI]) {
		return;
	}
	startLoops();
	g_pCustom->aud[CH_SKI].ac_vol = scaled(ubVolume);
}

void sfxLoopsOff(void) {
	if(!s_isCreated || !s_isLoops) {
		return;
	}
	g_pCustom->aud[CH_WIND].ac_vol = 0;
	g_pCustom->aud[CH_SKI].ac_vol = 0;
}

void sfxSetMaster(UBYTE ubLevel) {
	s_ubMaster = ubLevel > 10 ? 10 : ubLevel;
}

UBYTE sfxGetMaster(void) {
	return s_ubMaster;
}
