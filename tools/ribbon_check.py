#!/usr/bin/env python3
"""ASJ - host check of the track ribbon fill (render.c addRibbonPolygon /
addStrip / clipFrustum + vecfill.c polygon edges) with a software XOR fill,
at every physics step of a bot jump on every hill. Fails when the spot just
under the grounded jumper is not filled (the outrun "white track vanishes"
bug, 2026-12-09). The ribbon / clip / edge code is cut straight out of
game/src, so it checks the SAME code. Re-run after touching render.c
clipping or vecfill.c edges.

Usage: python3 tools/ribbon_check.py [build dir]   (default /tmp/asj_ribbon)"""
import os, shutil, re, sys, subprocess

SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game', 'src')
OUT = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else '/tmp/asj_ribbon')
os.makedirs(OUT, exist_ok=True)
for f in ['camera.c', 'camera.h', 'trig.c', 'trig.h', 'trig_data.c', 'hill.c', 'hill.h',
		'hill_data.c', 'hill_gates.c', 'jumper.c', 'jumper.h', 'jumper_bot.c', 'wind.c', 'wind.h',
		'jumper_bot.h', 'jumper_pose.h', 'fastfix.h']:
	shutil.copy(os.path.join(SRC, f), os.path.join(OUT, f))
open(os.path.join(OUT, 'game.h'), 'w').write('''#ifndef _GAME_SHIM_H_
#define _GAME_SHIM_H_
#include <ace/types.h>
#define GAME_WIDTH 320
#define GAME_HEIGHT 224
#define GAME_MARGIN 16
#endif
''')

r = open(os.path.join(SRC, 'render.c')).read()
consts = r[r.index('// Track width (half, 1/32 m)'):r.index('// Triple buffering (2026-12-09)')]
ribbon = r[r.index('//----------------------------------------------------------------- track ribbon'):
	r.index('//------------------------------------------------------------ hillside (P1)')]
v = open(os.path.join(SRC, 'vecfill.c')).read()
edges = v[v.index('typedef struct tEdgeLine'):v.index('static tBitMap *s_pEdge;')]
edgefns = v[v.index('// Adds an edge, top to bottom'):v.index('// Fills screen rows uwTop..uwBottom-1')]
poly = v[v.index('static LONG s_lPolyMinY, s_lPolyMaxY;'):v.index('// D-only clear of screen rows')]

harness = '''#include <stdio.h>
#include <string.h>
#include "camera.h"
#include "hill.h"
#include "trig.h"
#include "jumper.h"
#include "jumper_bot.h"
#include <ace/macros.h>
typedef struct tVecPoint { WORD wX, wY; } tVecPoint;
#define VECFILL_MAX_LINES 192
UWORD g_uwVecFillDropped;
static UWORD s_uwWidth = GAME_WIDTH, s_uwHeight = GAME_HEIGHT;
static WORD s_wEdgeMinX, s_wEdgeMaxX;
''' + edges + '''
static tEdgeLine s_pLines[VECFILL_MAX_LINES];
static UWORD s_uwLineCount;
''' + edgefns + poly + consts + ribbon + r'''
// ---- software blitter: one-dot XOR edges (first pixel skipped), fill R->L
static unsigned char s_pEdge[GAME_HEIGHT + 2][GAME_WIDTH];
static void rasterEdges(void) {
	memset(s_pEdge, 0, sizeof(s_pEdge));
	for(UWORD i = 0; i < s_uwLineCount; ++i) {
		tEdgeLine *p = &s_pLines[i];
		// one pixel per row, rows y1+1..y2 (top pixel skipped)
		for(int y = p->wY1 + 1; y <= p->wY2; ++y) {
			int x = p->wX1 + (int)((long)(p->wX2 - p->wX1) * (y - p->wY1) / (p->wY2 - p->wY1));
			if(x >= 0 && x < GAME_WIDTH && y >= 0 && y <= GAME_HEIGHT) s_pEdge[y][x] ^= 1;
		}
	}
}
static unsigned char s_pFill[GAME_HEIGHT][GAME_WIDTH];
static void fillRows(void) {
	for(int y = 0; y < GAME_HEIGHT; ++y) {
		int in = 0;
		for(int x = GAME_WIDTH - 1; x >= 0; --x) {
			if(s_pEdge[y + 1][x]) in ^= 1;
			s_pFill[y][x] = in || s_pEdge[y + 1][x];
		}
	}
}
static void savePgm(const char *sz) {
	FILE *f = fopen(sz, "wb");
	fprintf(f, "P5 %d %d 255\n", GAME_WIDTH, GAME_HEIGHT);
	for(int y = 0; y < GAME_HEIGHT; ++y) for(int x = 0; x < GAME_WIDTH; ++x) fputc(s_pFill[y][x] ? 255 : 60, f);
	fclose(f);
}

int main(int argc, char **argv) {
	int iHill = argc > 1 ? atoi(argv[1]) : 3;
	int iEvery = argc > 2 ? atoi(argv[2]) : 2;
	hillSelect(iHill);
	tJumper sJ; tJumpBot sBot; tJumpInput sIn;
	jumperInit(&sJ, 0);
	jumperBotInit(&sBot, 0);
	cameraFollow(sJ.fX, sJ.fY, sJ.wSki, 1);
	int iBad = 0;
	for(int i = 0; i < 50 * 60 && sJ.ePhase != JP_STOPPED; ++i) {
		jumperBotInput(&sJ, &sBot, &sIn);
		jumperStep(&sJ, &sIn);
		if(i % iEvery) continue;
		cameraFollow(sJ.fX, sJ.fY, sJ.wSki, 0);
		buildRibbon();
		vecFillPolyBegin();
		findSplit();
		if(s_uwSplit) addRibbonPolygon(s_uwSplit + 1, s_uwRibbon - 1);
		else addRibbonPolygon(0, s_uwRibbon - 1);
		rasterEdges();
		fillRows();
		// the jumper stands / flies on the track: the pixel 12 rows under his
		// binding must be track
		WORD wSx, wSy;
		UBYTE isOn = cameraWorldToScreen(sJ.fX, sJ.fY - F16(0.3), 0, &wSx, &wSy);
		int isTrack = 1;
		if(isOn && wSx >= 0 && wSx < GAME_WIDTH && wSy + 12 >= 0 && wSy + 12 < GAME_HEIGHT && !sJ.isAirborne && sJ.fX > F16(20)) {
			isTrack = s_pFill[wSy + 12][wSx];
		}
		// bottom-centre must be track once on the ground near the camera
		if(!isTrack) {
			char sz[256];
			sprintf(sz, "%s/bad_%04d.pgm", OUT_DIR, i);
			if(iBad < 6) savePgm(sz);
			printf("tick %4d phase %d x %6.1f y %6.1f horizon %4d ribbon %2d edges %3d  -> NOT FILLED under the jumper (%d,%d) %s\n",
				i, sJ.ePhase, sJ.fX / 65536.0, sJ.fY / 65536.0, g_sCamera.wHorizon, s_uwRibbon,
				s_uwLineCount, wSx, wSy + 12, iBad < 6 ? sz : "");
			if(iBad == 0) {
				UWORD n = s_uwRibbon;
				printf("ribbon centre (cam) / half / vx:\n");
				for(UWORD k = 0; k < n; ++k) printf("  %2d c(%6d %6d %6d) half %4d vx %7.1f\n", k, s_pCenter[k].wX, s_pCenter[k].wY, s_pCenter[k].wZ, s_pHalf[k], s_pVx[k] / 65536.0);
				UWORD uwClip = clipFrustum(s_pPoly, 2 * n, s_pClipped);
				printf("poly (cam) %d -> clipped %d:\n", 2 * n, uwClip);
				for(UWORD k = 0; k < 2 * n; ++k) printf("  p%2d (%6d %6d %6d) out %02x\n", k, s_pPoly[k].wX, s_pPoly[k].wY, s_pPoly[k].wZ, outCode(&s_pPoly[k]));
				for(UWORD k = 0; k < uwClip; ++k) { WORD x, y; cameraProject(&s_pClipped[k], &x, &y); printf("  c%2d (%6d %6d %6d) -> %5d %5d\n", k, s_pClipped[k].wX, s_pClipped[k].wY, s_pClipped[k].wZ, x, y); }
				printf("edges:\n");
				for(UWORD k = 0; k < s_uwLineCount; ++k) printf("  e%2d (%d,%d)-(%d,%d)\n", k, s_pLines[k].wX1, s_pLines[k].wY1, s_pLines[k].wX2, s_pLines[k].wY2);
			}
			++iBad;
		}
	}
	printf("bad frames: %d\n", iBad);
	return 0;
}
'''
harness = harness.replace('OUT_DIR', '"' + OUT + '"')
harness = harness.replace('''	vecFillPolyAdd(s_pScreen, uwClip);
}''', '''	if(g_isDbg) {
		printf("  poly in %d:", uwCount);
		for(UWORD i = 0; i < uwCount; ++i) printf(" (%d %d %d)", pPts[i].wX, pPts[i].wY, pPts[i].wZ);
		printf("\\n    -> screen %d:", uwClip);
		for(UWORD i = 0; i < uwClip; ++i) printf(" (%d,%d)", s_pScreen[i].wX, s_pScreen[i].wY);
		printf("\\n");
	}
	vecFillPolyAdd(s_pScreen, uwClip);
}''', 1)
harness = harness.replace('UWORD g_uwVecFillDropped;', 'UWORD g_uwVecFillDropped; static int g_isDbg;')
harness = harness.replace('''			if(iBad == 0) {''', '''			if(iBad == 0) {
				g_isDbg = 1; vecFillPolyBegin(); addRibbonPolygon(0, s_uwRibbon - 1); g_isDbg = 0;''')
open(os.path.join(OUT, 'harness.c'), 'w').write(harness)
ACE = os.environ.get('ACE_DIR', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game', 'deps', 'ace'))
srcs = ['harness.c', 'camera.c', 'trig.c', 'trig_data.c', 'hill.c', 'hill_data.c',
	'hill_gates.c', 'jumper.c', 'jumper_bot.c', 'wind.c']
subprocess.check_call(['gcc', '-O1', '-w', '-DFIXMATH_NO_OVERFLOW', '-I', OUT, '-I',
	os.path.join(ACE, 'include')] + [os.path.join(OUT, f) for f in srcs] +
	[os.path.join(ACE, 'src/fixmath/fix16.c'), os.path.join(ACE, 'src/fixmath/fix16_sqrt.c'),
	'-o', os.path.join(OUT, 'harness')])
iFail = 0
import re
HILLS = len(re.findall(r'\.szName = ', open(os.path.join(SRC, 'hill_data.c')).read()))
for h in range(HILLS):
	out = subprocess.run([os.path.join(OUT, 'harness'), str(h), '1'], capture_output=True,
		text=True).stdout.strip().splitlines()
	last = out[-1] if out else 'no output'
	print('hill %d: %s' % (h, last))
	if last != 'bad frames: 0':
		iFail += 1
		for l in out[:3]:
			print('   ', l[:160])
print('ALL OK' if not iFail else 'FAILED (%d hills)' % iFail)
sys.exit(1 if iFail else 0)
