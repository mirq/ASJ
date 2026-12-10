#!/usr/bin/env python3
"""ASJ font generator.

Source: tools/font_src/silkscreen/<code>.png (Silkscreen, 6 rows: caps in
rows 0..4, row 5 = descender). Output (never hand-edit):
  game/res/font_small/<code>.png  9 rows: rows 0..1 accents, row 2 gap,
                                  rows 3..7 caps, row 8 descender / ogonek
  game/res/font_big/<code>.png    the small font scaled 2x (+1 px spacing)

Codes are ISO-8859-2 (Latin-2): the game text is upper case, so only the
upper case accented letters 0xA1..0xDE are made (ACE fonts must stay below
code 253: font_conv's char count is a byte). Missing punctuation (, ? ' "
; % = *) is drawn here. Run: python3 tools/make_font.py
"""
import os, sys, unicodedata
from PIL import Image

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
SRC = os.path.join(ROOT, 'tools', 'font_src', 'silkscreen')
OUT_SMALL = os.path.join(ROOT, 'game', 'res', 'font_small')
OUT_BIG = os.path.join(ROOT, 'game', 'res', 'font_big')
TOP = 3      # cap row 0 lands on cell row 3
H = 9

def load(code):
	im = Image.open(os.path.join(SRC, f'{code}.png')).convert('L')
	w, h = im.size
	return [[1 if im.getpixel((x, y)) else 0 for x in range(w)] for y in range(h)]

def from_rows(rows):
	return [[1 if c == '#' else 0 for c in r] for r in rows]

# extra glyphs in source coordinates (6 rows: 0..4 caps, 5 descender)
EXTRA = {
	44: ['..', '..', '..', '..', '.#', '#.'],                 # ,
	63: ['.##.', '#..#', '..#.', '....', '..#.', '....'],     # ?
	39: ['#', '#', '.', '.', '.', '.'],                       # '
	34: ['#.#', '#.#', '...', '...', '...', '...'],           # "
	59: ['..', '.#', '..', '..', '.#', '#.'],                 # ;
	37: ['#..#', '...#', '..#.', '.#..', '#..#', '....'],     # %
	61: ['...', '###', '...', '###', '...', '...'],           # =
	42: ['...', '#.#', '.#.', '#.#', '...', '...'],           # *
	38: ['.#..', '#.#.', '.#.#', '#.#.', '.#.#', '....'],     # &
}

def place(src):
	"""6-row source glyph -> 9-row cell"""
	w = len(src[0])
	cell = [[0] * w for _ in range(H)]
	for y, row in enumerate(src):
		for x, v in enumerate(row):
			cell[y + TOP][x] = v
	return cell

def put(cell, x, y):
	if 0 <= x < len(cell[0]) and 0 <= y < H:
		cell[y][x] = 1

MARKS = {
	'0301': 'acute', '030C': 'caron', '0307': 'dot', '0308': 'umlaut',
	'030A': 'ring', '0328': 'ogonek', '0327': 'cedilla', '0302': 'circ',
	'0306': 'breve', '030B': 'dacute',
}

def add_mark(cell, mark):
	w = len(cell[0])
	c = (w - 1) // 2          # centre column (left of centre on even widths)
	if mark == 'acute':
		put(cell, c + 1, 0); put(cell, c, 1)
	elif mark == 'dacute':
		put(cell, c, 0); put(cell, c - 1, 1); put(cell, c + 2, 0); put(cell, c + 1, 1)
	elif mark == 'caron':
		put(cell, c - 1, 0); put(cell, c + 1, 0); put(cell, c, 1)
	elif mark in ('breve',):
		put(cell, c - 1, 0); put(cell, c + 1, 0); put(cell, c - 1, 1); put(cell, c, 1); put(cell, c + 1, 1)
	elif mark == 'circ':
		put(cell, c, 0); put(cell, c - 1, 1); put(cell, c + 1, 1)
	elif mark == 'dot':
		put(cell, c, 1)
	elif mark == 'umlaut':
		put(cell, 0, 1); put(cell, w - 1, 1)
	elif mark == 'ring':
		put(cell, c, 0); put(cell, c - 1, 1); put(cell, c + 1, 1); put(cell, c, 1)
		cell[1][c] = 0; cell[0][c] = 1
	elif mark == 'ogonek':
		put(cell, w - 1, 8)
	elif mark == 'cedilla':
		put(cell, c, 8)
	else:
		raise ValueError(mark)

def save(cell, path, scale=1, pad=0):
	w = len(cell[0]); h = len(cell)
	im = Image.new('RGB', (w * scale + pad, h * scale), (0, 0, 0))
	for y in range(h):
		for x in range(w):
			if cell[y][x]:
				for dy in range(scale):
					for dx in range(scale):
						im.putpixel((x * scale + dx, y * scale + dy), (255, 255, 255))
	im.save(path)

def main():
	glyphs = {}
	for name in os.listdir(SRC):
		if name.endswith('.png'):
			code = int(name[:-4])
			glyphs[code] = place(load(code))
	for code, rows in EXTRA.items():
		glyphs[code] = place(from_rows(rows))
	# Latin-2 upper case accented letters
	for code in range(0xA1, 0xDF):
		ch = bytes([code]).decode('iso-8859-2')
		if not ch.isalpha() or not ch.isupper():
			continue
		if ch == 'Ł':      # Ł: L with a slash through the stem
			cell = [r[:] for r in glyphs[ord('L')]]
			put(cell, 1, TOP + 2); put(cell, 2, TOP + 1)
			glyphs[code] = cell
			continue
		if ch == 'Đ':      # Đ: D with a bar
			cell = [[0] + r for r in glyphs[ord('D')]]
			for y in range(H):
				cell[y][0] = 0
			cell[TOP + 2][0] = 1
			glyphs[code] = cell
			continue
		dec = unicodedata.decomposition(ch).split()
		if len(dec) != 2 or dec[1] not in MARKS:
			print(f'skip {code:#x} {ch} ({unicodedata.name(ch)})')
			continue
		base = chr(int(dec[0], 16))
		cell = [r[:] for r in glyphs[ord(base)]]
		add_mark(cell, MARKS[dec[1]])
		glyphs[code] = cell
	assert max(glyphs) <= 0xDE, 'ACE font_conv: codes must stay below 253'
	for d in (OUT_SMALL, OUT_BIG):
		os.makedirs(d, exist_ok=True)
		for f in os.listdir(d):
			if f.endswith('.png'):
				os.remove(os.path.join(d, f))
	for code, cell in glyphs.items():
		save(cell, os.path.join(OUT_SMALL, f'{code}.png'))
		# big: 2x, plus one blank column so the 1 px letter gap reads as 2-3 px
		save(cell, os.path.join(OUT_BIG, f'{code}.png'), scale=2, pad=1)
	print(f'{len(glyphs)} glyphs -> game/res/font_small, game/res/font_big')

if __name__ == '__main__':
	main()
