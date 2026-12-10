#!/usr/bin/env python3
"""ASJ - precomputed fall animations ("ragdoll") -> game/src/falls_data.c

A 2D Verlet ragdoll (side plane) is dropped onto a 36 deg slope in the
SLOPE frame (x along the slope downhill, y = height above it) with a few
different entry conditions. The skis are separate rigid sticks fixed to the
ankles until they come off. Positions are stored every 2 physics steps
(25 per second, 3 s) relative to (hip x, slope surface), in px at 16 px/m.
At runtime (jumper_gfx.c jumperGfxDrawFall) the frames are drawn as limbs
over the physics' own sliding position, rotated by the slope's screen
angle. Landing slopes are all 33-38 deg, so one set serves every hill.

Variants (index = FALL_* in falls_data.h):
  0 FORWARD  nose dives in, head-over-heels tumble, both skis come off
  1 BACKWARD lands on the tails, sits back, slides on the back, one ski off
  2 SLIDE    flat, hard impact, slides head first with limbs flailing

Regenerate: python3 tools/make_falls.py  (never hand-edit the output)"""
import math, os

OUT_C = os.path.join(os.path.dirname(__file__), '..', 'game', 'src', 'falls_data.c')
OUT_H = os.path.join(os.path.dirname(__file__), '..', 'game', 'src', 'falls_data.h')
DT = 0.02
STEPS = 150            # 3 s
STORE_EVERY = 2
SLOPE = math.radians(36)
G = 9.81
PX = 16.0
MU = 0.35              # snow friction on contact (per step velocity loss)

# point ids (also the order in the data)
NAMES = ['head', 'sho', 'hip', 'kneeR', 'kneeL', 'ankR', 'ankL', 'handR', 'handL',
	'skiRtail', 'skiRtip', 'skiLtail', 'skiLtip']
IDX = {n: i for i, n in enumerate(NAMES)}
# lateral z (px) per point: + = his right = towards the camera
ZOFF = [0, 0, 0, 2, -2, 2, -2, 3, -3, 2, 2, -2, -2]

BODY = [('head', 'sho', 0.32), ('sho', 'hip', 0.58), ('hip', 'kneeR', 0.46),
	('hip', 'kneeL', 0.46), ('kneeR', 'ankR', 0.5), ('kneeL', 'ankL', 0.5),
	('sho', 'handR', 0.62), ('sho', 'handL', 0.62), ('head', 'hip', 0.88)]
# minimum distances (joint limits, roughly): legs and spine never fold flat
MINS = [('head', 'kneeR', 0.75), ('head', 'kneeL', 0.75), ('hip', 'ankR', 0.62),
	('hip', 'ankL', 0.62), ('sho', 'ankR', 0.95), ('sho', 'ankL', 0.95),
	('handR', 'hip', 0.35), ('handL', 'hip', 0.35), ('kneeR', 'kneeL', 0.08)]
BOUNCE = 0.3           # normal velocity kept (reversed) on hitting the snow
SKI = {'R': ('ankR', 'skiRtail', 'skiRtip'), 'L': ('ankL', 'skiLtail', 'skiLtip')}
SKI_BACK, SKI_FRONT = 1.06, 1.38


def rot(v, a):
	c, s = math.cos(a), math.sin(a)
	return (v[0] * c - v[1] * s, v[0] * s + v[1] * c)


def posture(kind):
	"""Joint positions (m) in a body frame: x forward along the skis, y up."""
	if kind == 'flight':
		ang = dict(shank=18, thigh=16, torso=13, arm=192)
	elif kind == 'land':
		ang = dict(shank=64, thigh=128, torso=62, arm=-8)
	else:
		ang = dict(shank=40, thigh=80, torso=40, arm=200)
	def add(p, deg, l):
		r = math.radians(deg)
		return (p[0] + math.cos(r) * l, p[1] + math.sin(r) * l)
	P = {}
	P['ankR'] = P['ankL'] = (0.0, 0.0)
	P['kneeR'] = P['kneeL'] = add((0, 0), ang['shank'], 0.5)
	P['hip'] = add(P['kneeR'], ang['thigh'], 0.46)
	P['sho'] = add(P['hip'], ang['torso'], 0.58)
	P['head'] = add(P['sho'], ang['torso'], 0.32)
	P['handR'] = P['handL'] = add(P['sho'], ang['arm'], 0.62)
	for s in 'RL':
		P['ski%stail' % s] = (-SKI_BACK, -0.04)
		P['ski%stip' % s] = (SKI_FRONT, -0.04)
	return P


def simulate(kind, pitch_deg, height, vn, vt, spin, detach):
	"""pitch: body x axis vs the slope (+ = nose up); spin: rad/s (+ = nose
	up); detach: {'R': t, 'L': t} seconds when a ski comes off (None = never)."""
	P0 = posture(kind)
	pitch = math.radians(pitch_deg)
	pos, prev = [], []
	# rotate about the hip, place the lowest point at `height`
	hip = P0['hip']
	pts = []
	for n in NAMES:
		v = rot((P0[n][0] - hip[0], P0[n][1] - hip[1]), pitch)
		pts.append([v[0], v[1]])
	low = min(p[1] for p in pts)
	for p in pts:
		p[1] += height - low
	for p in pts:
		# rigid-body velocity: translation + spin about the hip
		vx = vt - spin * p[1]
		vy = -vn + spin * p[0]
		pos.append(p[:])
		prev.append([p[0] - vx * DT, p[1] - vy * DT])
	sticks = [(IDX[a], IDX[b], l) for a, b, l in BODY]
	ski_sticks = {}
	for s, (ank, tail, tip) in SKI.items():
		ski_sticks[s] = [(IDX[ank], IDX[tail], SKI_BACK), (IDX[ank], IDX[tip], SKI_FRONT)]
		sticks.append((IDX[tail], IDX[tip], SKI_BACK + SKI_FRONT))
	mins = [(IDX[a], IDX[b], l) for a, b, l in MINS]
	gx, gy = G * math.sin(SLOPE), -G * math.cos(SLOPE)
	frames = []
	kicked = set()
	t = 0.0
	for step in range(STEPS):
		active = list(sticks)
		for s in 'RL':
			if detach.get(s) is None or t < detach[s]:
				active += ski_sticks[s]
			elif s not in kicked:
				# a ski coming off gets flicked: tips over and spins
				kicked.add(s)
				ank, tail, tip = SKI[s]
				prev[IDX[tip]][1] -= 0.09 if s == 'R' else 0.06
				prev[IDX[tip]][0] += 0.05
				prev[IDX[tail]][1] += 0.03
		for i in range(len(pos)):
			x, y = pos[i]
			px_, py_ = prev[i]
			vx, vy = x - px_, y - py_
			prev[i] = [x, y]
			pos[i] = [x + vx * 0.999 + gx * DT * DT, y + vy * 0.999 + gy * DT * DT]
		for _ in range(6):
			for a, b, l in active:
				ax, ay = pos[a]
				bx, by = pos[b]
				dx, dy = bx - ax, by - ay
				d = math.hypot(dx, dy) or 1e-6
				k = (d - l) / d * 0.5
				pos[a] = [ax + dx * k, ay + dy * k]
				pos[b] = [bx - dx * k, by - dy * k]
			for a, b, l in mins:
				ax, ay = pos[a]
				bx, by = pos[b]
				dx, dy = bx - ax, by - ay
				d = math.hypot(dx, dy) or 1e-6
				if d < l:
					k = (d - l) / d * 0.5
					pos[a] = [ax + dx * k, ay + dy * k]
					pos[b] = [bx - dx * k, by - dy * k]
			for i in range(len(pos)):
				if pos[i][1] < 0:
					vy = pos[i][1] - prev[i][1]
					pos[i][1] = 0.0
					# bounce a little, friction drags the previous position along
					vx = pos[i][0] - prev[i][0]
					prev[i][0] = pos[i][0] - vx * (1 - MU)
					prev[i][1] = vy * BOUNCE if vy < 0 else 0.0
		t += DT
		if step % STORE_EVERY == 0:
			hx = pos[IDX['hip']][0]
			fr = []
			for i, (x, y) in enumerate(pos):
				fx = max(-60, min(60, round((x - hx) * PX)))
				fy = max(-60, min(60, round(y * PX)))
				fr.append((fx, fy))
			frames.append(fr)
	return frames


VARIANTS = [
	('FORWARD', simulate('flight', -30, 0.4, 5.0, 2.0, -9.0, {'R': 0.16, 'L': 0.3})),
	('BACKWARD', simulate('land', 32, 0.05, 3.0, 1.0, 5.5, {'L': 0.4})),
	('SLIDE', simulate('flight', -10, 0.15, 6.0, 3.0, 3.5, {'R': 0.06, 'L': 0.2})),
]


def main():
	n_fr = len(VARIANTS[0][1])
	with open(OUT_H, 'w') as f:
		f.write('/* GENERATED by tools/make_falls.py - do not edit */\n')
		f.write('#ifndef _ASJ_FALLS_DATA_H_\n#define _ASJ_FALLS_DATA_H_\n\n#include <ace/types.h>\n\n')
		for i, (name, _) in enumerate(VARIANTS):
			f.write(f'#define FALL_{name} {i}\n')
		f.write(f'#define FALL_VARIANTS {len(VARIANTS)}\n#define FALL_FRAMES {n_fr}\n')
		f.write(f'#define FALL_POINTS {len(NAMES)}\n\n')
		f.write('// point ids: ' + ', '.join(NAMES) + '\n')
		for i, n in enumerate(NAMES):
			f.write(f'#define FP_{n.upper()} {i}\n')
		f.write('\n// [variant][frame][point] = {x along the slope, y above it} px, 16 px/m,\n')
		f.write('// relative to (hip x, slope surface); 25 frames per second\n')
		f.write('extern const BYTE g_pFallFrames[FALL_VARIANTS][FALL_FRAMES][FALL_POINTS][2];\n')
		f.write('extern const BYTE g_pFallZ[FALL_POINTS];\n\n#endif\n')
	with open(OUT_C, 'w') as f:
		f.write('/* GENERATED by tools/make_falls.py - do not edit */\n#include "falls_data.h"\n\n')
		f.write('const BYTE g_pFallZ[FALL_POINTS] = {' + ', '.join(map(str, ZOFF)) + '};\n\n')
		f.write('const BYTE g_pFallFrames[FALL_VARIANTS][FALL_FRAMES][FALL_POINTS][2] = {\n')
		for name, frames in VARIANTS:
			f.write(f'\t{{ // {name}\n')
			for fr in frames:
				f.write('\t\t{' + ','.join(f'{{{x},{y}}}' for x, y in fr) + '},\n')
			f.write('\t},\n')
		f.write('};\n')
	print(f'falls: {len(VARIANTS)} variants x {n_fr} frames x {len(NAMES)} points')


if __name__ == '__main__':
	main()
