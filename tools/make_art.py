#!/usr/bin/env python3
"""ASJ - deterministic art generator (PIL). Outputs into game/res/:
  landscape/landscape.png + .gpl : 1bpp far-landscape panorama for plane P0.
      Index 0 = sky (transparent), 1 = land. Its colour comes from a copper
      gradient at runtime (render.c), so the PNG colours are placeholders.
  trees/trees.png + .gpl + game/src/trees_data.h : pre-scaled snowy pines
      for the chase view, 2bpp, frames stacked (32 px wide). Index bit 0 =
      body (plane P3 at runtime, also the mask), bit 1 = snow on the
      branches (plane P1). PNG colours are placeholders: on screen the body
      is palette 8/9 (P3), snow 10/11 (P1+P3), see render.c.
Regenerate with: python3 tools/make_art.py  (never hand-edit the output)"""
import os, random, math
from PIL import Image

ROOT = os.path.join(os.path.dirname(__file__), '..', 'game', 'res')

# Panorama: wide enough for the horizontal parallax range (camera x range
# ~400 m * 10 px/m * 0.1) + 320 visible + one spare word for the shifted copy
LAND_W = 768
LAND_H = 96

def write_gpl(path, name, colors):
	with open(path, 'w') as f:
		f.write(f'GIMP Palette\nName: {name}\nColumns: 0\n#\n')
		for i, (r, g, b) in enumerate(colors):
			f.write(f'{r:3d} {g:3d} {b:3d}\tIndex {i}\n')

def make_landscape():
	rnd = random.Random(1911)
	h = [0.0] * LAND_W
	# far mountain range: overlapping peaks with jagged midpoint noise
	peaks = []
	x = -40
	while x < LAND_W + 40:
		peaks.append((x, rnd.uniform(48, 88), rnd.uniform(0.55, 1.1)))
		x += rnd.randint(70, 150)
	for px, ph, slope in peaks:
		for x in range(LAND_W):
			v = ph - abs(x - px) * slope
			if v > h[x]:
				h[x] = v
	# jagged ridgeline detail
	noise = [0.0] * LAND_W
	step = 32
	pts = {i: rnd.uniform(-5, 5) for i in range(0, LAND_W + step, step)}
	while step > 1:
		half = step // 2
		for i in range(0, LAND_W, step):
			a, b = pts[i], pts.get(i + step, pts[i])
			pts[i + half] = (a + b) / 2 + rnd.uniform(-1, 1) * step * 0.18
		step = half
	for x in range(LAND_W):
		h[x] += pts.get(x, 0.0)
	# forested foothills in front: low rolling base + conifer spikes
	for x in range(LAND_W):
		base = 24 + 6 * math.sin(x / 57.0) + 4 * math.sin(x / 23.0 + 1.3)
		h[x] = max(h[x], base)
	x = 0
	while x < LAND_W:
		w = rnd.randint(5, 9)
		tall = rnd.uniform(7, 15)
		base = 24 + 6 * math.sin(x / 57.0) + 4 * math.sin(x / 23.0 + 1.3)
		for dx in range(w):
			xx = x + dx
			if xx < LAND_W:
				v = base + tall * (1 - abs(dx - (w - 1) / 2) / ((w + 1) / 2))
				h[xx] = max(h[xx], v)
		x += rnd.randint(3, 7)
	# a village in the valleys: houses with gable roofs and a church tower
	# (own simple shapes) standing on the foothills
	for vx in (150, 410, 640):
		# clear a flat valley floor first, the foothill forest slopes into it
		base = 18.0
		for x in range(max(0, vx - 90), min(LAND_W, vx + 90)):
			h[x] = min(h[x], base + max(0, abs(x - vx) - 28) * 1.1)
		x = vx - 26
		while x < vx + 26:
			w = rnd.randint(5, 8)
			wall = rnd.randint(3, 5)
			for dx in range(w):
				roof = (w / 2) - abs(dx - (w - 1) / 2)
				h[x + dx] = max(h[x + dx], base + wall + roof * 0.8)
			x += w + rnd.randint(1, 3)
		# church tower with a spire
		for dx in range(3):
			h[vx + dx] = max(h[vx + dx], base + 13)
		h[vx + 1] = max(h[vx + 1], base + 18)

	img = Image.new('P', (LAND_W, LAND_H), 0)
	img.putpalette([0x11, 0x33, 0x66, 0x66, 0x77, 0x88] + [0] * (254 * 3))
	px = img.load()
	for x in range(LAND_W):
		top = LAND_H - int(round(min(h[x], LAND_H - 1)))
		for y in range(top, LAND_H):
			px[x, y] = 1
	# snow-cap hint: thin sky-coloured streaks on the highest slopes
	for x in range(LAND_W):
		top = LAND_H - int(round(min(h[x], LAND_H - 1)))
		if h[x] > 62:
			for y in range(top + 3, min(top + 3 + int((h[x] - 62) / 3), LAND_H)):
				if (x + y) % 4 == 0:
					px[x, y] = 0
	# clouds: flat-bottomed puffy bands high in the sky rows (the copper
	# makes the strip's top rows near white); only where the sky is free
	cx = 20
	while cx < LAND_W - 120:
		cw = rnd.randint(40, 90)
		cy = rnd.randint(16, 24)
		puffs = []
		for _ in range(5):
			r = rnd.randint(5, 11)
			puffs.append((cx + rnd.randint(0, cw), cy - rnd.randint(0, 4), min(r, cy - 5)))
		for x in range(cx - 14, min(cx + cw + 14, LAND_W)):
			for y in range(0, cy + 2):
				inside = any(((x - px_) / (r * 1.8)) ** 2 + ((y - py) / r) ** 2 < 1 for px_, py, r in puffs)
				if inside and px[x, y] == 0 and y <= cy + 1:
					px[x, y] = 1
		cx += cw + rnd.randint(60, 140)
	out = os.path.join(ROOT, 'landscape')
	img.save(os.path.join(out, 'landscape.png'))
	write_gpl(os.path.join(out, 'landscape.gpl'), 'landscape', [(0x11, 0x33, 0x66), (0x66, 0x77, 0x88)])
	print('landscape', LAND_W, 'x', LAND_H)

TREE_W = 32
# 16 sizes, ~15 % apart (8 -> 62 px): the frame switch while the camera
# moves stays small. Every frame is sampled from ONE master tree, so the
# shape and snow pattern keep their place between sizes (no popping).
TREE_HEIGHTS = [8, 9, 10, 12, 14, 16, 18, 21, 24, 27, 31, 36, 41, 47, 54, 62]
MASTER_H, MASTER_W = 248, 128

def tree_master():
	"""Own pine design at 4x the largest frame: stacked drooping tiers, snow
	on each tier's top, more on the lit (upper left) side. 0 empty, 1 body,
	3 snow."""
	rnd = random.Random(4242)
	h = MASTER_H
	grid = [[0] * MASTER_W for _ in range(h)]
	cx = MASTER_W / 2 - 0.5
	crown = int(h * 0.9)
	tiers = 5
	max_hw = h * 0.235
	jitter = [rnd.uniform(-0.04, 0.04) for _ in range(64)]
	snow_cell = {}
	for y in range(crown):
		f = y / (crown - 1)
		tier = min(int(f * tiers), tiers - 1)
		tf = f * tiers - tier
		cone = 0.25 + 0.75 * (tier + 1) / tiers
		hw = max_hw * cone * (0.3 + 0.7 * tf) * (1 + jitter[y * 64 // crown])
		for x in range(MASTER_W):
			d = x - cx
			if abs(d) <= max(hw, 2):
				grid[y][x] = 1
				# snow in 8x8 master cells (= ~2 px in the biggest frame)
				key = (y // 8, x // 8)
				if key not in snow_cell:
					snow_cell[key] = rnd.random()
				lim = 0.85 if d < 0 else 0.4
				if tf < 0.45 and d < hw * 0.55 and snow_cell[key] < lim:
					grid[y][x] = 3
	for y in range(crown, h):
		for x in range(MASTER_W):
			if abs(x - cx) <= 4:
				grid[y][x] = 1
	return grid

def tree_frame(h, master):
	"""Area-sample the master down to h rows (width scales the same)."""
	grid = [[0] * TREE_W for _ in range(h)]
	sc = MASTER_H / h
	scx = MASTER_H / (h + 3)       # a bit wider: small frames keep their mass
	mcx = MASTER_W / 2
	for y in range(h):
		y0, y1 = int(y * sc), max(int((y + 1) * sc), int(y * sc) + 1)
		for x in range(TREE_W):
			xm0 = mcx + (x - TREE_W / 2) * scx
			x0, x1 = int(xm0), max(int(xm0 + scx), int(xm0) + 1)
			if x1 <= 0 or x0 >= MASTER_W:
				continue
			body = snow = n = 0
			for yy in range(y0, min(y1, MASTER_H)):
				row = master[yy]
				for xx in range(max(x0, 0), min(x1, MASTER_W)):
					n += 1
					v = row[xx]
					if v:
						body += 1
						if v == 3:
							snow += 1
			if n and body > n * (0.42 if h >= 24 else 0.22):
				grid[y][x] = 3 if snow > body * 0.4 else 1
	# trunk never vanishes, tip pixel always there
	cx = TREE_W // 2
	trunk = max(1, round(h * 0.1))
	for y in range(h - trunk, h):
		grid[y][cx - 1] = grid[y][cx - 1] or 1
	if not any(grid[0]):
		grid[0][cx - 1] = 1
	return grid

def make_trees():
	master = tree_master()
	total = sum(TREE_HEIGHTS)
	img = Image.new('P', (TREE_W, total), 0)
	img.putpalette([0x88, 0x99, 0xAA, 0x22, 0x44, 0x33, 0x55, 0x55, 0x55, 0xCC, 0xDD, 0xEE] + [0] * (252 * 3))
	px = img.load()
	offs = []
	y0 = 0
	for h in TREE_HEIGHTS:
		g = tree_frame(h, master)
		for y in range(h):
			for x in range(TREE_W):
				px[x, y0 + y] = g[y][x]
		offs.append(y0)
		y0 += h
	out = os.path.join(ROOT, 'trees')
	os.makedirs(out, exist_ok=True)
	img.save(os.path.join(out, 'trees.png'))
	write_gpl(os.path.join(out, 'trees.gpl'), 'trees',
		[(0x88, 0x99, 0xAA), (0x22, 0x44, 0x33), (0x55, 0x55, 0x55), (0xCC, 0xDD, 0xEE)])
	hdr = os.path.join(os.path.dirname(__file__), '..', 'game', 'src', 'trees_data.h')
	with open(hdr, 'w') as f:
		f.write('/* GENERATED by tools/make_art.py - do not edit */\n')
		f.write('#ifndef _ASJ_TREES_DATA_H_\n#define _ASJ_TREES_DATA_H_\n\n')
		f.write(f'#define TREE_W {TREE_W}\n#define TREE_FRAMES {len(TREE_HEIGHTS)}\n')
		f.write('static const UBYTE s_pTreeH[TREE_FRAMES] = {' + ', '.join(map(str, TREE_HEIGHTS)) + '};\n')
		f.write('static const UWORD s_pTreeY[TREE_FRAMES] = {' + ', '.join(map(str, offs)) + '};\n')
		f.write('\n#endif\n')
	print('trees', TREE_W, 'x', total)

make_landscape()
make_trees()
