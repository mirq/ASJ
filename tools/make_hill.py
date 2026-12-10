#!/usr/bin/env python3
"""ASJ - hill set generator -> game/src/hill_data.c

World space per hill: metres, x right, y UP, origin at the takeoff edge.
Each hill is built FIS-style from a few parameters, lengths scaled by K:
  inrun   - top -> straight at INRUN_DEG -> transition arc -> table at TABLE_DEG
            (longer than needed: the start GATE is tuned by tools/host_sim.c
            so a perfect jump lands near HS; gates live in hill_gates.c)
  landing - knoll start S below the edge -> arc from KNOLL_DEG to BETA_DEG ->
            straight through K and HS -> transition arc -> flat outrun ->
            counter slope -> flat run-out
  terrain - uniform heightfield every 0.5 m (physics)
  dist    - distance along the landing profile every 0.5 m of x >= 0
  verts   - render polyline (vertex every 4 deg of slope change or 16 m)
Hill names and parameters are our own.
Regenerate with: python3 tools/make_hill.py  (never hand-edit the output)"""
import math, os

OUT = os.path.join(os.path.dirname(__file__), '..', 'game', 'src', 'hill_data.c')
STEP = 0.5

HILLS = [
	# name,            K,   HS,  inrun, table, beta, knoll
	('PINE HOLLOW',    50,  56,  33.0,  10.0,  33.0, 11.0),
	('BIRCH VALLEY',   75,  84,  34.0,  10.5,  34.5, 11.5),
	('NORTH CREST',    95, 106,  34.5,  10.5,  35.0, 12.0),
	('GRANITE RIDGE', 120, 134,  35.0,  11.0,  36.0, 12.0),
	('ICE FALLS',     185, 213,  36.0,  11.0,  37.0, 12.5),
	('THUNDER PEAK',  250, 280,  37.0,  11.5,  38.0, 13.0),
	('SILVER BASIN',  125, 140,  35.0,  11.0,  36.5, 12.0),
	('FROST ARENA',   200, 240,  36.5,  11.0,  37.5, 12.5),
]

def meter_value(k):
	# FIS distance points per metre by hill size class
	for kmax, mv in ((29, 4.8), (34, 4.4), (39, 4.0), (49, 3.6), (59, 3.2),
			(69, 2.8), (79, 2.4), (99, 2.0), (169, 1.8)):
		if k <= kmax:
			return mv
	return 1.2

def rad(d):
	return d * math.pi / 180

def f16(v):
	return int(round(v * 65536))

def ang(deg):
	return int(round(deg * 4096 / 360))

def build(name, K, HS, INRUN_DEG, TABLE_DEG, BETA_DEG, KNOLL_DEG):
	s = K / 120.0
	si = math.sqrt(s)                   # inrun scale: speed^2 ~ inrun length
	TABLE_LEN = 6.5 * si
	R1 = 105.0 * si
	INRUN_LEN = 98.0 * si * 1.5 + 10.0      # extra length for the start gates
	S_TABLE = 3.0 * math.sqrt(s)
	P_DIST = 62.0 * s
	L_DIST = HS + 6.0 * s
	R2 = 105.0 * s
	OUTRUN_FLAT = 45.0 + 60.0 * s            # braking needs room on big hills
	COUNTER_DEG, COUNTER_LEN, RUNOUT_FLAT = 7.0, 30.0, 80.0
	BEHIND = 40.0

	def inrun_angle_at(sb):
		if sb <= TABLE_LEN:
			return TABLE_DEG
		arc_len = R1 * rad(INRUN_DEG - TABLE_DEG)
		if sb <= TABLE_LEN + arc_len:
			return TABLE_DEG + (sb - TABLE_LEN) / R1 * 180 / math.pi
		return INRUN_DEG

	back = [(0.0, 0.0, TABLE_DEG)]
	x = y = 0.0
	for i in range(1, int(round(INRUN_LEN / STEP)) + 1):
		a = rad(inrun_angle_at((i - 0.5) * STEP))
		x -= STEP * math.cos(a)
		y += STEP * math.sin(a)
		back.append((x, y, inrun_angle_at(i * STEP)))
	inrun = list(reversed(back))
	TOP_X, TOP_Y = inrun[0][0], inrun[0][1]

	RK = P_DIST / rad(BETA_DEG - KNOLL_DEG)
	trans_len = R2 * rad(BETA_DEG)
	counter_arc = 20.0 * rad(COUNTER_DEG)
	seg_flat = L_DIST + trans_len + OUTRUN_FLAT
	def land_angle(d):
		if d <= P_DIST:
			return KNOLL_DEG + d / RK * 180 / math.pi
		if d <= L_DIST:
			return BETA_DEG
		if d <= L_DIST + trans_len:
			return BETA_DEG - (d - L_DIST) / R2 * 180 / math.pi
		if d <= seg_flat:
			return 0.0
		if d <= seg_flat + counter_arc:
			return -(d - seg_flat) / 20.0 * 180 / math.pi
		if d <= seg_flat + counter_arc + COUNTER_LEN:
			return -COUNTER_DEG
		return 0.0
	LAND_LEN = seg_flat + counter_arc + COUNTER_LEN + RUNOUT_FLAT
	land = [(0.0, -S_TABLE, 0.0)]
	x, y, d = 0.0, -S_TABLE, 0.0
	DSTEP = 0.05
	while d < LAND_LEN:
		a = rad(land_angle(d + DSTEP / 2))
		x += DSTEP * math.cos(a)
		y -= DSTEP * math.sin(a)
		d += DSTEP
		land.append((x, y, d))
	lx = [p[0] for p in land]

	import bisect
	def land_at_x(xq):
		i = max(1, min(bisect.bisect_left(lx, xq), len(land) - 1))
		x0, y0, d0 = land[i - 1]
		x1, y1, d1 = land[i]
		t = (xq - x0) / (x1 - x0) if x1 != x0 else 0
		return y0 + (y1 - y0) * t, d0 + (d1 - d0) * t
	def land_at_d(dq):
		for p in land:
			if p[2] >= dq:
				return p[0], p[1]
		return land[-1][0], land[-1][1]
	ix = [p[0] for p in inrun]
	def inrun_y(xq):
		i = max(1, min(bisect.bisect_left(ix, xq), len(inrun) - 1))
		x0, y0, _ = inrun[i - 1]
		x1, y1, _ = inrun[i]
		return y0 + (y1 - y0) * (xq - x0) / (x1 - x0)

	PLATEAU_X = TOP_X - 18.0
	def terrain_y(xq):
		if xq >= 0:
			return land_at_x(xq)[0]
		if xq >= TOP_X:
			return inrun_y(xq)
		if xq >= PLATEAU_X:
			return TOP_Y + (TOP_X - xq) * math.tan(rad(INRUN_DEG))
		return TOP_Y + (TOP_X - PLATEAU_X) * math.tan(rad(INRUN_DEG))

	X0 = math.floor((TOP_X - BEHIND) / STEP) * STEP
	X1 = math.floor(land[-1][0] / STEP) * STEP
	terrain = [terrain_y(X0 + i * STEP) for i in range(int(round((X1 - X0) / STEP)) + 1)]
	dist = [land_at_x(i * STEP)[1] for i in range(int(round(X1 / STEP)) + 1)]

	verts = []
	def emit(xv, yv):
		if not verts or abs(verts[-1][0] - xv) > 1e-6 or abs(verts[-1][1] - yv) > 1e-6:
			verts.append((xv, yv))
	emit(X0, terrain_y(X0))
	emit(PLATEAU_X, terrain_y(PLATEAU_X))
	last_a = last_x = None
	for (xv, yv, a) in inrun:
		if last_a is None or abs(a - last_a) > 4.0 or xv - last_x > 16.0:
			emit(xv, yv)
			last_a, last_x = a, xv
	emit(0.0, 0.0)
	emit(0.0, -S_TABLE)
	last_a = last_x = None
	for (xv, yv, dv) in land[::10]:
		a = land_angle(dv)
		if last_a is None or abs(a - last_a) > 4.0 or xv - last_x > 16.0:
			emit(xv, yv)
			last_a, last_x = a, xv
	emit(land[-1][0], land[-1][1])

	KX, KY = land_at_d(K)
	HSX, HSY = land_at_d(HS)
	# Track marks (across the track, show speed and distance): every 5 m of
	# landing distance from 10 m to HS + 10, K and HS thick; inrun every 5 m
	marks = []
	for dm in range(10, int(HS) + 11, 5):
		mx, my = land_at_d(dm)
		marks.append((mx, my, 1 if dm % 10 == 0 else 0))
	for kd, kind in ((K, 2), (HS, 3)):
		mx, my = land_at_d(kd)
		marks.append((mx, my, kind))
	for i in range(len(inrun) - 1, 0, -10):   # every 5 m of track
		marks.append((inrun[i][0], inrun[i][1], 0))
	marks.sort()
	return dict(marks=marks, name=name, K=K, HS=HS, KX=KX, KY=KY, HSX=HSX, HSY=HSY,
		TOP_X=TOP_X, TOP_Y=TOP_Y, X0=X0, X1=X1, S_TABLE=S_TABLE,
		inrun=inrun, terrain=terrain, dist=dist, verts=verts,
		low_y=min(terrain), mv=meter_value(K), kpts=120.0 if K >= 170 else 60.0)

def table(L, ctype, name, vals):
	L.append(f'static const {ctype} {name}[{len(vals)}] = {{')
	for i in range(0, len(vals), 8):
		L.append('\t' + ', '.join(str(f16(v)) for v in vals[i:i + 8]) + ',')
	L.append('};')
	L.append('')

LAND_STRIP_RANGE = 768 - 352   # landscape panorama scroll range (px)
LAND_PARALLAX_X = 0.3          # px per metre: moves rarely = strip copy skipped
LAND_STRIP_RISE = 100          # px the panorama rises from top to bottom

L = ['/* GENERATED by tools/make_hill.py - do not edit */', '#include "hill.h"', '']
hills = [build(*h) for h in HILLS]
for n, h in enumerate(hills):
	L.append(f'static const tHillInrunPoint s_pInrun{n}[{len(h["inrun"])}] = {{')
	for (xv, yv, a) in h['inrun']:
		L.append(f'\t{{{f16(xv)}, {f16(yv)}, {ang(a)}}},')
	L.append('};')
	L.append('')
	table(L, 'fix16_t', f's_pTerrain{n}', h['terrain'])
	table(L, 'fix16_t', f's_pDist{n}', h['dist'])
	L.append(f'static const tHillMark s_pMarks{n}[{len(h["marks"])}] = {{')
	for (xv, yv, kind) in h['marks']:
		L.append(f'\t{{{f16(xv)}, {f16(yv)}, {kind}}},')
	L.append('};')
	L.append('')
	L.append(f'static const tHillVertex s_pVerts{n}[{len(h["verts"])}] = {{')
	for (xv, yv) in h['verts']:
		L.append(f'\t{{{f16(xv)}, {f16(yv)}}},')
	L.append('};')
	L.append('')

L.append(f'const UBYTE g_ubHillCount = {len(hills)};')
L.append(f'const tHill g_pHills[{len(hills)}] = {{')
for n, h in enumerate(hills):
	px = min(LAND_PARALLAX_X, LAND_STRIP_RANGE / (h['X1'] - h['X0']))
	py = LAND_STRIP_RISE / (h['TOP_Y'] - h['low_y'])
	L.append('\t{')
	L.append(f'\t\t.szName = "{h["name"]}",')
	L.append(f'\t\t.sInfo = {{')
	L.append(f'\t\t\t.fK = {f16(h["K"])}, .fHs = {f16(h["HS"])},')
	L.append(f'\t\t\t.fKx = {f16(h["KX"])}, .fKy = {f16(h["KY"])}, .fHsX = {f16(h["HSX"])}, .fHsY = {f16(h["HSY"])},')
	L.append(f'\t\t\t.fTopX = {f16(h["TOP_X"])}, .fTopY = {f16(h["TOP_Y"])},')
	L.append(f'\t\t\t.fTerrainX0 = {f16(h["X0"])}, .uwTerrainCount = {len(h["terrain"])},')
	L.append(f'\t\t\t.uwDistCount = {len(h["dist"])}, .uwInrunCount = {len(h["inrun"])}, .uwVertCount = {len(h["verts"])},')
	L.append(f'\t\t\t.fTableHeight = {f16(h["S_TABLE"])},')
	L.append(f'\t\t\t.fMeterValue = {f16(h["mv"])}, .fKPoints = {f16(h["kpts"])},')
	L.append(f'\t\t\t.fParallaxX = {f16(px)}, .fParallaxY = {f16(py)},')
	L.append('\t\t},')
	L.append(f'\t\t.pInrun = s_pInrun{n}, .pTerrainY = s_pTerrain{n}, .pDist = s_pDist{n}, .pVerts = s_pVerts{n},')
	L.append(f'\t\t.pMarks = s_pMarks{n}, .uwMarkCount = {len(h["marks"])},')
	L.append('\t},')
L.append('};')
open(OUT, 'w').write('\n'.join(L) + '\n')
for h in hills:
	print(f'{h["name"]:14s} K{h["K"]:3d} HS{h["HS"]:3d}  K at ({h["KX"]:6.1f},{h["KY"]:6.1f}) h/n {-h["KY"]/h["KX"]:.3f}  '
		f'top ({h["TOP_X"]:6.1f},{h["TOP_Y"]:5.1f})  terrain {len(h["terrain"])} verts {len(h["verts"])}')
