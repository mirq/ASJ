#!/usr/bin/env python3
"""ASJ - host prototype of the fake-3D chase camera (Stage 0 of the visual
overhaul). Renders 320x224 stills of the game viewport from the REAL hill
data (make_hill.py) and a real flight path (host_sim -v), composed exactly
like the Amiga will: four bitplanes, index = P0 | P1<<1 | P2<<2 | P3<<3,
colours from PALETTE plus per-8-line copper bands for sky / land / snow.

Plane contract (see ai-agent-instructions.md, to be rewritten in Stage 6):
  P0 far mountains panorama (landscape.png), bottom at the horizon row
  P1 ground snow: everything below the terrain silhouette
  P2 track ribbon (inrun deck, knoll, landing, outrun) + structures
  P3 trees (P3 only, P2 cleared under them), fences / marks / structure
     faces (P2 + P3)

Order = Amiga order (not a depth sort): ground, track, structures, trees
far -> near, fences, marks, shadow, jumper (hardware sprites, own colours).

Usage: python3 tools/proto_chase.py [outdir]   (default: /tmp/asj-proto)
Prints per-shot counts (projected vertices, edges, fill rows) and a rough
beam-line estimate from the measured costs in ai-agent-instructions.md 5.
Float maths: this stage locks the LOOK; the Amiga does it in fix16."""
import math, os, random, re, subprocess, sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..')
sys.path.insert(0, HERE)
import make_hill  # noqa: E402

W, H = 320, 224
FOCAL = 200.0           # px: ~77 deg horizontal field of view
NEAR = 1.0

# Camera framing per phase (metres, relative to the jumper; z = lateral,
# camera on the +z side looking across and down the hill)
CAM_BACK, CAM_UP, CAM_SIDE, CAM_LEAD = 0.0, 2.348, 9.0, 1.6  # 2026-12-09 (user): 9 m, ~80 deg side view

# Track width (m) per section: narrow inrun deck, wide landing, outrun
W_INRUN, W_LAND, W_OUT = 4.0, 26.0, 34.0
SIDE_DROP_DEG = 18.0    # ground beside the inrun: gentler than the inrun
DECK_FACE = 1.6         # inrun deck side face height (m)
FENCE_H = 1.1
TREE_SEED = 7
TREE_CAP = 10
LOD_PX = 10.0
RAIL_FAR = 140.0   # m: fence rails / marks beyond this are not drawn

# ---------------------------------------------------------------- palette
# (name, 12-bit colour). Index = planes P3P2P1P0. Copper bands override
# 0 (sky), 1 (mountains) and 2/3 (snow) per 8 lines.
PALETTE = [
	('sky', 0x47B),        # 0  copper gradient
	('mountain', 0x89A),   # 1  copper gradient
	('snow', 0xDEF),       # 2  copper gradient
	('snow_m', 0xDEF),     # 3  = 2
	('track', 0xFFF),      # 4  track / deck (P2) over anything
	('track_m', 0xFFF),    # 5
	('track_g', 0xFFF),    # 6
	('track_gm', 0xFFF),   # 7
	('tree', 0x243),       # 8  P3 only: pine green
	('tree_m', 0x243),     # 9
	('tree_g', 0x243),     # 10
	('tree_gm', 0x243),    # 11
	('slate', 0x567),      # 12 P2+P3: slate (inrun, fences, marks)
	('slate_m', 0x567),    # 13
	('slate_g', 0x567),    # 14
	('slate_gm', 0x567),   # 15
]
# jumper sprite colours (sprites 0..3, colours 17..19 = 21..23)
SPR = {1: 0x25C, 2: 0x222, 3: 0xFC4}   # helmet/gloves, skis, suit


def c12(v):
	return ((v >> 8 & 15) * 17, (v >> 4 & 15) * 17, (v & 15) * 17)


def lerp12(a, b, t):
	t = min(max(t, 0.0), 1.0)
	out = 0
	for sh in (8, 4, 0):
		ca, cb = a >> sh & 15, b >> sh & 15
		out = out << 4 | int(round(ca + (cb - ca) * t))
	return out


def band_colours(horizon):
	"""Copper bands (8 lines): colours 0..3 per band from the horizon row."""
	bands = []
	for b in range(H // 8):
		y = b * 8 + 4
		d = y - horizon  # >0 below the horizon (snow: darker far away)
		sky = lerp12(0x36A, 0xACE, (y - (horizon - 160)) / 160.0)
		mount = lerp12(0x9AC, 0x89B, (y - (horizon - 60)) / 90.0)
		snow = lerp12(0x9AC, 0xDEF, d / 200.0)  # = render.c buildColourTables
		bands.append((sky, mount, snow))
	return bands


# ------------------------------------------------------------------ world
class World:
	def __init__(self, idx):
		h = make_hill.build(*make_hill.HILLS[idx])
		self.h = h
		self.name = h['name']
		self.X0, self.X1 = h['X0'], h['X1']
		self.terr = h['terrain']
		self.verts = h['verts']
		self.S_TABLE = h['S_TABLE']
		self.kx, self.hsx = h['KX'], h['HSX']
		self.marks = h['marks']
		self.top_x = h['TOP_X']

	def track_y(self, x):
		x = min(max(x, self.X0), self.X1)
		i = (x - self.X0) / make_hill.STEP
		i0 = min(int(i), len(self.terr) - 2)
		t = i - i0
		return self.terr[i0] * (1 - t) + self.terr[i0 + 1] * t

	def ground_y(self, x):
		"""Ground beside the track: the landing hill is cut into the slope
		(same height); beside the inrun the ground falls away gentler, so
		the inrun deck stands on pillars."""
		if x >= 0:
			return self.track_y(x)
		side = -self.S_TABLE + (-x) * math.tan(math.radians(SIDE_DROP_DEG))
		return min(self.track_y(x), side)

	def width(self, x):
		if x < 0:
			return W_INRUN
		kn = self.kx * 0.5
		if x < kn:
			return W_INRUN + (W_LAND - W_INRUN) * x / kn
		if x < self.hsx:
			return W_LAND
		t = min((x - self.hsx) / (self.hsx * 0.5), 1.0)
		return W_LAND + (W_OUT - W_LAND) * t

	def trees(self):
		rnd = random.Random(TREE_SEED)
		out = []
		x = self.X0
		while x < self.X1 + 100:
			x += rnd.uniform(4, 14)
			for side in (-1, 1):
				if rnd.random() < 0.55:
					zoff = self.width(x) / 2 + 6 + rnd.expovariate(1 / 28.0)
					if zoff > 160:
						continue
					hgt = rnd.uniform(9, 17)
					out.append((x, side * zoff, hgt))
		return out


# ----------------------------------------------------------------- camera
def norm(v):
	l = math.sqrt(sum(c * c for c in v))
	return tuple(c / l for c in v)


def cross(a, b):
	return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


class Cam:
	def __init__(self, pos, target):
		self.pos = pos
		f = norm(tuple(t - p for t, p in zip(target, pos)))
		r = norm(cross(f, (0, 1, 0)))
		u = cross(r, f)
		self.f, self.r, self.u = f, r, u
		self.count = 0

	def to_cam(self, p):
		d = (p[0] - self.pos[0], p[1] - self.pos[1], p[2] - self.pos[2])
		return (dot(d, self.r), dot(d, self.u), dot(d, self.f))

	def proj_c(self, c):
		self.count += 1
		return (W / 2 + FOCAL * c[0] / c[2], H / 2 - FOCAL * c[1] / c[2])

	def proj(self, p):
		c = self.to_cam(p)
		if c[2] < NEAR:
			return None
		return self.proj_c(c)

	def horizon(self):
		# row of the horizontal direction straight ahead (no roll)
		fh = norm((self.f[0], 0, self.f[2]))
		c = (dot(fh, self.r), dot(fh, self.u), dot(fh, self.f))
		return H / 2 - FOCAL * c[1] / c[2]

	def clip_poly(self, pts):
		"""Near-plane clip of a world polygon -> screen points (or [])."""
		cs = [self.to_cam(p) for p in pts]
		out = []
		for i in range(len(cs)):
			a, b = cs[i], cs[(i + 1) % len(cs)]
			if a[2] >= NEAR:
				out.append(a)
			if (a[2] >= NEAR) != (b[2] >= NEAR):
				t = (NEAR - a[2]) / (b[2] - a[2])
				out.append(tuple(a[k] + (b[k] - a[k]) * t for k in range(3)))
		return [self.proj_c(c) for c in out]


# --------------------------------------------------------------- renderer
class Frame:
	def __init__(self):
		self.planes = [Image.new('1', (W, H), 0) for _ in range(4)]
		self.d = [ImageDraw.Draw(p) for p in self.planes]
		self.stats = dict(edges=0, lines=0, rows=[0, 0, 0, 0], trees=0, full=0, derived=0, p3band=0)
		self.p3fill = Image.new('1', (W, H), 0)
		self.dp3 = ImageDraw.Draw(self.p3fill)

	def poly(self, pts, set_planes, clr_planes=()):
		if len(pts) < 3:
			return
		xs = [p[0] for p in pts]
		ys = [p[1] for p in pts]
		if max(xs) < 0 or min(xs) >= W or max(ys) < 0 or min(ys) >= H:
			return
		for i in range(len(pts)):
			a, b = pts[i], pts[(i + 1) % len(pts)]
			if a[1] != b[1]:   # horizontal edges are never drawn for a fill
				self.stats['edges'] += edge_cost(a, b)
		pts = [(max(-4000, min(4000, x)), max(-4000, min(4000, y))) for x, y in pts]
		for p in set_planes:
			self.d[p].polygon(pts, fill=1)
		if set_planes == [2, 3]:
			self.dp3.polygon(pts, fill=1)   # structure faces: P3 fill band
		for p in clr_planes:
			self.d[p].polygon(pts, fill=0)

	def line(self, a, b, planes, width=1):
		if max(a[0], b[0]) < 0 or min(a[0], b[0]) >= W or max(a[1], b[1]) < 0 or min(a[1], b[1]) >= H:
			return
		for p in planes:
			self.d[p].line([a, b], fill=1, width=width)
		self.stats['lines'] += edge_cost(a, b, False)


def clip_len(a, b):
	"""Length of segment a-b inside the screen (Liang-Barsky)."""
	x0, y0 = a
	dx, dy = b[0] - x0, b[1] - y0
	t0, t1 = 0.0, 1.0
	for p, q in ((-dx, x0), (dx, W - 1 - x0), (-dy, y0), (dy, H - 1 - y0)):
		if p == 0:
			if q < 0:
				return 0.0
			continue
		r = q / p
		if p < 0:
			t0 = max(t0, r)
		else:
			t1 = min(t1, r)
		if t0 > t1:
			return 0.0
	return (t1 - t0) * math.hypot(dx, dy)


def edge_cost(a, b, fill=True):
	"""Beam lines: fill edges are drawn + XOR-erased, object lines once."""
	l = clip_len(a, b)
	if l <= 0:
		return 0.0
	return 1.0 + 0.035 * l if fill else 0.6 + 0.017 * l


def tree_shape(hpx):
	"""Pine silhouette, pixel offsets from the base (own design: 4 ragged
	tiers + trunk), 1 plane."""
	pts = []
	hpx = max(hpx, 3)
	wpx = hpx * 0.42
	trunk = max(1, int(hpx * 0.12))
	tiers = 4 if hpx > 14 else (3 if hpx > 7 else 1)
	top = -hpx
	polys = [[(-max(0.5, wpx * 0.08), 0), (max(0.5, wpx * 0.08), 0),
		(max(0.5, wpx * 0.08), -trunk - 1), (-max(0.5, wpx * 0.08), -trunk - 1)]]
	for t in range(tiers):
		f0 = t / tiers
		ty = top + (hpx - trunk) * f0 * 0.85
		by = top + (hpx - trunk) * (f0 + 1.0 / tiers * 1.25)
		hw = wpx * (0.35 + 0.65 * (t + 1) / tiers) / 2
		polys.append([(0, ty), (hw, by), (hw * 0.45, by - 1), (-hw * 0.45, by - 1), (-hw, by)])
	return polys


def render(world, cam, jumper, landscape):
	fr = Frame()
	hz = cam.horizon()

	# P0: mountains, strip bottom at the horizon, x parallax from the yaw
	strip = landscape
	sx0 = int(((math.atan2(cam.f[2], cam.f[0]) * 400) + cam.pos[0] * 0.05) % (strip.width - W))
	top = int(round(hz)) - strip.height
	arr = np.zeros((H, W), dtype=np.uint8)
	src = np.array(strip)[:, sx0:sx0 + W]
	for y in range(H):
		sy = y - top
		if sy >= strip.height:
			arr[y, :] = 0
		elif sy >= 0:
			arr[y, :] = src[sy] != 0
	fr.planes[0] = Image.fromarray(arr * 255).convert('1')
	fr.d[0] = ImageDraw.Draw(fr.planes[0])

	cat = {}
	def mark(name, _e=[0], _v=[0]):
		t = fr.stats['edges'] + fr.stats['lines']
		cat[name] = (t - _e[0], 0)
		_e[0] = t
	mark('start')
	# P1: ground = below the terrain silhouette (far lateral profile line)
	# Below the horizon row the copper switches colours 0/1 to the snow
	# gradient: the far valley meets the horizon, no fill needed. P1 only
	# fills the hillside that rises ABOVE the horizon (heightfield of the
	# far lateral profile, hill vertices only).
	sil = []
	for x in [world.X0 - 3000] + [v[0] for v in world.verts] + [world.X1 + 3000]:
		p = cam.proj((x, world.ground_y(x), -400.0))
		if p:
			sil.append(p)
	sil.sort()
	hzr = int(round(hz))
	if sil and min(p[1] for p in sil) < hzr:
		poly = [(-50, sil[0][1])] + sil + [(W + 50, sil[-1][1]), (W + 50, hzr), (-50, hzr)]
		fr.poly(poly, [1])
		fr.d[1].rectangle([0, max(hzr, 0), W, H], fill=0)
	# Amiga: ribbon vertices shifted to z = -400 in camera space = derived
	fr.stats['derived'] += sum(1 for p in sil if 0 <= p[0] < W)
	fr.stats['p1band'] = max(0, min(hzr, H) - max(0, int(min([p[1] for p in sil] + [H]))))
	mark('ground')
	# P2: track ribbon, quads far -> near (Amiga: floating-horizon cull +
	# one polygon; same picture for a track seen from above)
	# segments = render vertices (+ width ramp breakpoints): straight 3D
	# edges stay straight in perspective, no subdivision needed
	xs = sorted(set([v[0] for v in world.verts] + [0.0, world.kx * 0.5, world.hsx, world.hsx * 1.5]))
	# screen-space LOD: drop a vertex whose centre point lands within
	# LOD_PX of the last kept one (far parts of the hill collapse)
	kept = []
	for i, x in enumerate(xs):
		p = cam.proj((x, world.track_y(x), 0))
		if kept and p and kept[-1][1] and i < len(xs) - 1 and \
				math.hypot(p[0] - kept[-1][1][0], p[1] - kept[-1][1][1]) < LOD_PX:
			continue
		kept.append((x, p))
	xs = [k[0] for k in kept]
	segs = [(xs[i], xs[i + 1]) for i in range(len(xs) - 1) if xs[i + 1] - xs[i] > 1e-3]
	quads = []
	for a, b in segs:
		ya, yb = world.track_y(a), world.track_y(b)
		wa, wb = world.width(a) / 2, world.width(b) / 2
		q = [(a, ya, -wa), (b, yb, -wb), (b, yb, wb), (a, ya, wa)]
		dist = cam.to_cam(((a + b) / 2, (ya + yb) / 2, 0))[2]
		quads.append((dist, q, a, b))
	quads.sort(key=lambda t: -t[0])
	amiga_edges = 0
	# Amiga projection model: one full projection per ribbon x vertex in
	# the view window, edges/rails/face bottoms/mark ends derived from it
	# in camera space (adds + one 1/Z multiply)
	for x in xs:
		c = cam.to_cam((x, world.track_y(x), 0))
		if NEAR <= c[2] < 450 and abs(FOCAL * c[0] / c[2]) < W:
			fr.stats['full'] += 1
			fr.stats['derived'] += 4
	for _, q, a, b in quads:
		s = cam.clip_poly(q)
		e = fr.stats['edges']
		fr.poly(s, [2])
		if fr.stats['edges'] != e and len(s) >= 4:
			# Amiga: one ribbon polygon, only the 2 long sides per segment
			for i, j in ((0, 1), (2, 3)):
				amiga_edges += edge_cost(s[i], s[j])
		fr.stats['edges'] = e
		# inrun: deck side faces (near side visible) = structure
		if b <= 0.01:
			ya, yb = world.track_y(a), world.track_y(b)
			wa = world.width(a) / 2
			face = [(a, ya, wa), (b, yb, wa), (b, yb - DECK_FACE, wa), (a, ya - DECK_FACE, wa)]
			fr.poly(cam.clip_poly(face), [2, 3])
	fr.stats['edges'] += amiga_edges

	mark('ribbon')
	# inrun pillars: from the deck down to the ground beside it
	x = -6.0
	while x > world.top_x + 4:
		ty, gy = world.track_y(x) - DECK_FACE, world.ground_y(x)
		if ty - gy > 1.5:
			for z in (-1.3, 1.3):
				pw = 0.7
				col = [(x - pw, ty, z), (x + pw, ty, z), (x + pw, gy, z), (x - pw, gy, z)]
				fr.poly(cam.clip_poly(col), [2, 3])
		x -= 22.0

	mark('pillars')
	# trees far -> near: P3 set, P2 cleared (never structure colour)
	tl = []
	for (tx, tz, th) in world.trees():
		gy = world.ground_y(tx)
		c = cam.to_cam((tx, gy, tz))
		if c[2] < 4:
			continue
		base = cam.proj_c(c)
		hpx = FOCAL * th / c[2]
		if base[0] < -hpx or base[0] > W + hpx or base[1] < 0 or base[1] - hpx > H:
			continue
		tl.append((c[2], base, hpx, tz))
	tl.sort(key=lambda t: -t[0])
	tl = tl[-TREE_CAP:]                                 # cap: nearest N
	fr.stats['trees'] = len(tl)
	fr.stats['full'] += len(tl)
	# far side (beyond the track): D3 = P3 | (tree & ~P2) - hidden by the
	# deck/track; near side: P3 set and P2 cleared (in front of the track)
	p2 = np.array(fr.planes[2])
	for _, base, hpx, tz in tl:
		hq = [3, 4, 6, 9, 13, 18, 25, 34, 46, 62][min(9, max(0, int(math.log(max(hpx, 3) / 3, 1.36))))]
		if tz < 0:
			m = Image.new('1', (W, H), 0)
			dm = ImageDraw.Draw(m)
			for pp in tree_shape(hq):
				dm.polygon([(base[0] + px, base[1] + py) for px, py in pp], fill=1)
			a = np.array(m) & ~p2
			fr.planes[3] = Image.fromarray((np.array(fr.planes[3]) | a).astype(np.uint8) * 255).convert('1')
			fr.d[3] = ImageDraw.Draw(fr.planes[3])
			continue
		for pp in tree_shape(hq):
			e = fr.stats['edges']
			fr.poly([(base[0] + px, base[1] + py) for px, py in pp], [3], [2])
			fr.stats['edges'] = e

	mark('trees')
	# fences along the landing slope + outrun edges (rails per render
	# segment), posts every 5 m only within 70 m of the camera
	fx = [x for x in xs if x >= 2.0]
	for side in (-1, 1):
		prev = None
		for x in fx:
			p = cam.proj((x, world.track_y(x) + FENCE_H, side * (world.width(x) / 2 + 0.5)))
			if p and cam.to_cam((x, world.track_y(x), 0))[2] > RAIL_FAR:
				p = None
			if p and prev:
				fr.line(prev, p, [2, 3])
			prev = p
		x = 5.0
		while x < world.X1 - 20:
			c = cam.to_cam((x, world.track_y(x), 0))
			if 2 < c[2] < 40:
				w = side * (world.width(x) / 2 + 0.5)
				p, q = cam.proj((x, world.track_y(x) + FENCE_H, w)), cam.proj((x, world.track_y(x), w))
				if p and q:
					fr.line(q, p, [2, 3])
			x += 5.0
		# inrun rails
		prev = None
		for v in [v for v in world.verts if world.top_x <= v[0] <= 0]:
			p = cam.proj((v[0], v[1] + 0.9, side * (W_INRUN / 2)))
			if p and prev:
				fr.line(prev, p, [2, 3])
			prev = p

	mark('fences')
	# distance marks across the landing track (every 5 m, K/HS thicker)
	for (mx, my, kind) in world.marks:
		if mx <= 0 or cam.to_cam((mx, my, 0))[2] > RAIL_FAR:
			continue
		w = world.width(mx) / 2 * 0.92
		a, b = cam.proj((mx, my, -w)), cam.proj((mx, my, w))
		if a and b:
			fr.line(a, b, [2, 3], 1 if kind < 2 else 2)
			fr.stats['derived'] += 3

	mark('marks')
	# shadow under the airborne jumper: P3 over the track
	jx, jy = jumper['pos']
	if jy - world.track_y(jx) > 0.6:
		sy = world.track_y(jx)
		ring = [cam.proj((jx + 1.2 * math.cos(t), sy + 0.05, 0.5 * math.sin(t))) for t in np.linspace(0, 2 * math.pi, 9)]
		if all(ring):
			fr.poly(ring, [3])

	# compose
	idx = sum((np.array(fr.planes[p], dtype=np.uint8) & 1) << p for p in range(4))
	bands = band_colours(hz)
	pal = np.zeros((H, 16, 3), dtype=np.uint8)
	for y in range(H):
		sky, mount, snow = bands[y // 8]
		for i, (_, v) in enumerate(PALETTE):
			pal[y, i] = c12(v)
		if y >= hz:
			sky = mount = snow
		pal[y, 0], pal[y, 1], pal[y, 2], pal[y, 3] = c12(sky), c12(mount), c12(snow), c12(snow)
	rgb = pal[np.arange(H)[:, None], idx]
	img = Image.fromarray(rgb, 'RGB')
	draw_jumper(img, cam, jumper)

	for p in range(4):
		rows = np.any(np.array(fr.planes[p]), axis=1)
		fr.stats['rows'][p] = int(rows.sum())
	fr.stats['verts'] = cam.count
	fr.stats['p3band'] = int(np.any(np.array(fr.p3fill), axis=1).sum())
	fr.stats['cat'] = {k: v for k, v in cat.items() if k != 'start'}
	return img, fr.stats


def draw_jumper(img, cam, j):
	"""3/4-rear jumper from 3D segments (sprite colours). The skis keep the
	flight attack to the path, and the camera pitch follows the path, so
	they stay steady on screen."""
	d = ImageDraw.Draw(img)
	(x, y), ang = j['pos'], j['ski']
	ca, sa = math.cos(ang), math.sin(ang)
	pose = j['pose']

	def P(u, v, z):  # u along the skis, v up from them, z lateral
		return cam.proj((x + u * ca - v * sa, y + u * sa + v * ca, z))

	def seg(a, b, col, w=2):
		if a and b:
			d.line([a, b], fill=c12(SPR[col]), width=w)

	spread = 0.35 if pose == 'flight' else 0.0
	for z in (0.12, -0.12):
		zt = z + (spread if z > 0 else -spread) * (1 if pose == 'flight' else 0)
		seg(P(-1.0, 0, z), P(1.3, 0, zt), 2, 2)
	if pose == 'flight':
		seg(P(0, 0.05, 0), P(0.9, 0.55, 0), 3, 4)     # body nearly flat
		seg(P(0.9, 0.55, 0), P(1.25, 0.7, 0), 1, 4)   # helmet
		seg(P(0.4, 0.3, 0.25), P(-0.3, 0.2, 0.3), 3, 2)  # arms back
		seg(P(0.4, 0.3, -0.25), P(-0.3, 0.2, -0.3), 3, 2)
	else:
		seg(P(0, 0.1, 0), P(-0.25, 0.55, 0), 3, 4)    # crouch
		seg(P(-0.25, 0.55, 0), P(0.35, 0.8, 0), 3, 4)
		seg(P(0.35, 0.8, 0), P(0.6, 0.85, 0), 1, 4)


# ------------------------------------------------------------------ shots
def flight_path(idx):
	out = subprocess.run([os.path.join(HERE, 'host_sim.sh'), '-v', str(idx)],
		capture_output=True, text=True, check=True).stdout
	pts = []
	for line in out.splitlines():
		m = re.match(r'\s+t\s+(\d+) x\s+(-?[\d.]+) y\s+(-?[\d.]+)', line)
		if m:
			pts.append((int(m.group(1)), float(m.group(2)), float(m.group(3))))
		elif pts and 'perfect' in line:
			break
	return pts


def shot(world, path, kind, landscape):
	if kind in ('gate', 'inrun'):
		inr = world.h['inrun']
		i = int(len(inr) * (0.25 if kind == 'gate' else 0.8))
		(x, y, a), (x2, y2, _) = inr[i], inr[i + 1]
		vdir = norm((x2 - x, y2 - y, 0))
		j = dict(pos=(x, y + 0.1), ski=math.atan2(vdir[1], vdir[0]), pose='crouch')
	elif kind == 'outrun':
		x = world.hsx + 60
		y = world.track_y(x)
		vdir = norm((1, world.track_y(x + 1) - y, 0))
		j = dict(pos=(x, y + 0.1), ski=math.atan2(vdir[1], vdir[0]), pose='crouch')
	else:
		f = {'table': 0.03, 'early': 0.2, 'mid': 0.55, 'landing': 0.95}[kind]
		i = min(int(len(path) * f), len(path) - 2)
		_, x, y = path[i]
		_, x2, y2 = path[i + 1]
		vdir = norm((x2 - x, y2 - y, 0))
		j = dict(pos=(x, y), ski=math.atan2(vdir[1], vdir[0]) + math.radians(30), pose='flight')
	pos = (j['pos'][0] - CAM_BACK * vdir[0], j['pos'][1] + CAM_UP - CAM_BACK * vdir[1], CAM_SIDE)
	tgt = (j['pos'][0] + CAM_LEAD * vdir[0], j['pos'][1] + CAM_LEAD * vdir[1], 0)
	cam = Cam(pos, tgt)
	return render(world, cam, j, landscape)


def main():
	outdir = sys.argv[1] if len(sys.argv) > 1 else '/tmp/asj-proto'
	os.makedirs(outdir, exist_ok=True)
	landscape = Image.open(os.path.join(ROOT, 'game/res/landscape/landscape.png'))
	kinds = ['gate', 'inrun', 'early', 'mid', 'landing', 'outrun']
	sheet = Image.new('RGB', (W * len(kinds), H * 2))
	for row, idx in enumerate((1, 5)):
		world = World(idx)
		path = flight_path(idx)
		for col, k in enumerate(kinds):
			img, st = shot(world, path, k, landscape)
			img.save(os.path.join(outdir, f'{world.name.replace(" ", "_")}_{k}.png'))
			sheet.paste(img, (col * W, row * H))
			est = dict(
				fills=(st['p1band'] + st['rows'][2] + st['p3band']) * 0.5,
				p3clear=st['rows'][3] * 0.25,
				fill_edges=st['edges'],
				lines=st['lines'],
				trees=st['trees'] * 6,
				proj=st['full'] * 2 + st['derived'] * 0.6,
				fixed=150)
			tot = sum(est.values())
			print(f'{world.name:13s} {k:8s} ~{tot:4.0f} lines  ' + ' '.join(f'{n} {v:.0f}' for n, v in est.items()))
			print('      ', '  '.join(f'{c} {e:.0f}' for c, (e, v) in st['cat'].items()))
	sheet.paste(Image.new('RGB', (1, 1)), (0, 0))
	sheet.save(os.path.join(outdir, 'sheet.png'))
	print(os.path.join(outdir, 'sheet.png'))


if __name__ == '__main__':
	main()
