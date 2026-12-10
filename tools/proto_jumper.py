#!/usr/bin/env python3
"""ASJ - host prototype of the 3D jumper figure (sprite 64x64, 3 colours).

Same maths as game/src/jumper_gfx.c renderFigure(): a skeleton in the
jumper's local frame (x along the skis, y up from them, z lateral, +z = his
right side = towards the chase camera), rotated by the figure angle in the
x-y plane and projected orthographically from a fixed side camera
(yaw 80 deg, pitch -14.4 deg = the chase camera's typical view). Limbs are
thick lines drawn far side first, every colour OVERWRITES (the C side does
an OR/ERASE line per plane).

Usage: python3 tools/proto_jumper.py [out.png]
Keep POSES / lengths in sync with jumper_gfx.c."""
import math, sys
from PIL import Image, ImageDraw

S = 64
C = 26                      # binding point in the sprite (jumper_gfx.c JGFX_CX)
YAW, PITCH = math.radians(80), math.radians(-14.4)  # camera.c 2026-12-09
SY, CY = math.sin(YAW), math.cos(YAW)
SP, CP = math.sin(PITCH), math.cos(PITCH)

# px at 16 px/m
# 2026-12-09: proportions from the user's sketch (Untitled.xcf)
L_SHANK, L_THIGH, L_TORSO, L_ARM, L_NECK, L_HEAD = 8.0, 7.4, 9.9, 8.6, 1.0, 4.0
HEAD_TILT = -10.0
SKI_FRONT, SKI_BACK = 22.5, 11.5
SCALE = 1.215               # jumper_gfx.c JGFX_SCALE (9 m camera)
CY_SPR = 38                 # jumper_gfx.c JGFX_CY
FOOT_Z, HIP_Z, SHOULDER_Z = 2.0, 1.8, 2.8
SPLIT_BACK = 9.0            # telemark: rear foot this far back

COL = {1: (0x99, 0xEE, 0x22), 2: (0x33, 0x66, 0xDD), 3: (0xDD, 0x33, 0x11)}  # lime gear, blue torso, red legs + head (2026-12-10)
LIGHT, DARK, SUIT = 1, 2, 3

# angles in degrees, relative to the ski direction (0 = forward, 90 = up)
# shank/thigh: lead leg; rshank/rthigh: rear leg (telemark split only)
# arm: in the side plane; armout: sideways from the body; spread: V yaw
POSES = {
	'stand':    dict(shank=80, thigh=97, torso=86, arm=262, armout=8, spread=0),
	'sit':      dict(shank=105, thigh=200, torso=105, arm=300, armout=25, spread=0),  # start bench
	'crouch':   dict(shank=55, thigh=168, torso=12, arm=196, armout=4, spread=0),
	'takeoff':  dict(shank=42, thigh=52, torso=22, arm=200, armout=4, spread=0),  # forward-low extension
	'flight':   dict(shank=10, thigh=10, torso=-5, arm=180, armout=7, spread=17),
	'preland':  dict(shank=40, thigh=60, torso=38, arm=212, armout=22, spread=8),
	'twofoot':  dict(shank=64, thigh=128, torso=62, arm=-8, armout=42, spread=0),
	'telemark': dict(shank=95, thigh=160, torso=95, arm=-5, armout=72, spread=0,
		rshank=50, rthigh=120),   # 2026-12-10: rear knee low but off the ski
	'absorb':   dict(shank=85, thigh=175, torso=75, arm=-12, armout=66, spread=0,
		rshank=40, rthigh=125),   # 2026-12-09: deep telemark absorb (rear leg kneels, was folded flat)
}


def rot2(a, l):
	r = math.radians(a)
	return (math.cos(r) * l, math.sin(r) * l)


def skeleton(p, lean=0.0, lead_right=True, split=False):
	"""Joint segments [(p3a, p3b, colour, thickness, depth)] in local px."""
	segs = []
	t = lean
	for side in (1, -1):          # +1 right (near), -1 left (far)
		is_rear = split and ((side == 1) != lead_right)
		fx = -SPLIT_BACK if is_rear else 0.0
		ankle = (fx, 0.0, side * FOOT_Z)
		sh = (p['rshank'] if is_rear else p['shank']) + t
		th = (p['rthigh'] if is_rear else p['thigh']) + t
		k = rot2(sh, L_SHANK)
		knee = (ankle[0] + k[0], ankle[1] + k[1], side * FOOT_Z)
		h = rot2(th, L_THIGH)
		hip = (knee[0] + h[0], knee[1] + h[1], side * HIP_Z)
		col = SUIT  # legs red (both)
		segs.append((ankle, knee, col, 3, side))
		segs.append((knee, hip, col, 3, side))
		# ski: V-style yaw outwards around the binding
		s = math.radians(p['spread'])
		spl = s * 2 / 3      # V also splayed in the side plane: near tip down
		d = (math.cos(s) * math.cos(spl), -side * math.sin(spl), side * math.sin(s))
		tail = (fx - d[0] * SKI_BACK, -0.6 - d[1] * SKI_BACK, side * FOOT_Z - d[2] * SKI_BACK)
		tip = (fx + d[0] * SKI_FRONT, -0.6 + d[1] * SKI_FRONT, side * FOOT_Z + d[2] * SKI_FRONT)
		segs.append((tail, tip, LIGHT, 2, side - 0.5))  # skis blue
		if side == 1:
			hip_r = hip
		else:
			hip_l = hip
	hc = ((hip_r[0] + hip_l[0]) / 2, (hip_r[1] + hip_l[1]) / 2, 0.0)
	tv = rot2(p['torso'] + t, L_TORSO)
	shc = (hc[0] + tv[0], hc[1] + tv[1], 0.0)
	segs.append((hc, shc, DARK, 5, 1.2))  # torso: purple, over both legs
	nv = rot2(p['torso'] + t + HEAD_TILT, L_NECK + L_HEAD)
	head = (shc[0] + nv[0], shc[1] + nv[1], 0.0)
	segs.append(((shc[0] + nv[0] * 0.35, shc[1] + nv[1] * 0.35, 0.0), head, SUIT, 4, 1.3))  # head red
	for side in (1, -1):
		sho = (shc[0], shc[1], side * SHOULDER_Z)
		a = math.radians(p['arm'] + t)
		o = math.radians(p['armout'])
		d = (math.cos(a) * math.cos(o), math.sin(a) * math.cos(o), side * math.sin(o))
		hand = (sho[0] + d[0] * L_ARM, sho[1] + d[1] * L_ARM, sho[2] + d[2] * L_ARM)
		glove = (hand[0] + d[0] * 2.0, hand[1] + d[1] * 2.0, hand[2] + d[2] * 2.0)
		segs.append((sho, hand, LIGHT, 2, side * 1.5))  # arms blue: read apart from the legs
		segs.append((hand, glove, LIGHT, 2, side * 1.6))
	return segs


def project(pt, ang):
	ca, sa = math.cos(ang), math.sin(ang)
	x = (pt[0] * ca - pt[1] * sa) * SCALE
	y = (pt[0] * sa + pt[1] * ca) * SCALE
	z = pt[2] * SCALE
	X = x * SY + z * CY
	Yup = -x * CY * SP + y * CP + z * SY * SP
	return (C + X, CY_SPR - Yup)


def figure_angle(screen_deg):
	s = math.radians(screen_deg)
	return math.atan2(math.sin(s) * SY + math.cos(s) * CY * SP, math.cos(s) * CP)


def render(pose, screen_deg, lean=0.0, lead_right=True, split=False):
	img = Image.new('RGB', (S, S), (0xB8, 0xC4, 0xDD))
	d = ImageDraw.Draw(img)
	ang = figure_angle(screen_deg)
	segs = skeleton(POSES[pose], lean, lead_right, split)
	segs.sort(key=lambda s: s[4])        # far (negative z) first
	for a, b, col, th, _ in segs:
		pa, pb = project(a, ang), project(b, ang)
		d.line([pa, pb], fill=COL[col], width=th)
	return img


def main():
	out = sys.argv[1] if len(sys.argv) > 1 else '/tmp/proto_jumper.png'
	rows = [
		('crouch', -28, 0, True, False),
		('takeoff', -12, 0, True, False),
		('flight', 22, 0, True, False),
		('flight', 22, -12, True, False),
		('flight', 22, 12, True, False),
		('preland', 5, 0, True, False),
		('twofoot', -30, 0, True, False),
		('telemark', -30, 0, True, True),
		('telemark', -30, 0, False, True),
		('absorb', -30, 0, True, False),
		('stand', -5, 0, True, False),
		('sit', -35, 0, True, False),
	]
	Z = 4
	sheet = Image.new('RGB', (S * Z * 4, S * Z * ((len(rows) + 3) // 4)), (0, 0, 0))
	for i, (pose, ang, lean, lr, split) in enumerate(rows):
		im = render(pose, ang, lean, lr, split).resize((S * Z, S * Z), Image.NEAREST)
		ImageDraw.Draw(im).text((4, 4), f'{pose} {ang} {lean:+} {"R" if lr else "L"}', fill=(0, 0, 0))
		sheet.paste(im, ((i % 4) * S * Z, (i // 4) * S * Z))
	sheet.save(out)
	print(out)


if __name__ == '__main__':
	main()
