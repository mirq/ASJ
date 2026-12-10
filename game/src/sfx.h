/* ASJ - sound effects (ptplayer). Samples: data/sfx/<name>.sfx, generated
 * by tools/make_sfx.py. Missing files just stay silent.
 * Channels: 0 / 1 one-shots (alternating), 2 = wind loop, 3 = ski loop.
 * The loops start once and never stop (ptplayer's stop leaves a channel
 * retriggering forever, see ace-dev): silence = volume 0. */
#ifndef _ASJ_SFX_H_
#define _ASJ_SFX_H_

#include <ace/types.h>

typedef enum tSfxId {
	SFX_TICK,          // menu move
	SFX_CONFIRM,       // menu ok
	SFX_BACK,          // menu back
	SFX_BEEP,          // start light: get ready
	SFX_GO,            // start light: green
	SFX_TAKEOFF,       // push off the table
	SFX_LAND,          // clean landing
	SFX_LAND_HARD,     // heavy landing
	SFX_FALL,          // crash
	SFX_CHEER,         // crowd, normal jump
	SFX_CHEER_BIG,     // crowd, long jump / win
	SFX_GASP,          // crowd, fall / short
	SFX_DING,          // judges' scores
	SFX_JINGLE_TITLE,
	SFX_JINGLE_WIN,
	SFX_JINGLE_PODIUM,
	SFX_LOOP_WIND,     // looped, channel 2
	SFX_LOOP_SKI,      // looped, channel 3
	SFX_COUNT
} tSfxId;

void sfxCreate(void);   // OS on (file loads)
void sfxDestroy(void);
void sfxPlay(tSfxId eId);
void sfxPlayVol(tSfxId eId, UBYTE ubVolume);  // 0..64
// Loop volumes 0..64 (scaled by the master volume)
void sfxSetWind(UBYTE ubVolume);
void sfxSetSki(UBYTE ubVolume);
void sfxLoopsOff(void);
// Master volume 0..10 (options)
void sfxSetMaster(UBYTE ubLevel);
UBYTE sfxGetMaster(void);

#endif // _ASJ_SFX_H_
