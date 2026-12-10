#!/usr/bin/env python3
"""ASJ language tables: tools/lang/<lang>/*.txt -> game/res/lang/<lang>.dat
plus the key enum game/src/lang_keys.h. Never hand-edit the outputs.

Source format (UTF-8), one entry per line:

    # comment
    KEY = Text shown in the game
    KEY [w=160] = Text that must fit 160 px (small font)
    KEY [big,w=300] = Title text in the big font
    KEY [big,arg=40] = Place {0}   (arg= px counted per {n}; default 48 /
                                    96 in the big font)
    KEY = Line one\\nline two          (\\n = new line)
    KEY = {0} jumped {1} m              ({0}..{3} = arguments, see lang.h)
    KEY [wrap,max=120] = Long text the game word-wraps (each word must fit
                         w=, default 304 px; at most max= characters)

English (tools/lang/en) is the master: its files (sorted by name) define the
keys and their order. pl and de must have exactly the same keys. All text
is upper-cased (the font has capitals only), typographic quotes / dashes
become ASCII, characters outside ISO-8859-2 are transliterated (O with
stroke -> O, A with ring -> A, AE -> AE). Every byte must have a glyph in
game/res/font_small (tools/make_font.py), and every line must fit its width
(default 304 px; an argument counts as ARG_PX).

.dat layout (big-endian): "ASJL", U16 version, U16 count, U32 blob size,
U16 offset[count] into the blob, blob = NUL-terminated Latin-2 strings.

Run: python3 tools/make_lang.py   (exit code 1 on any error)
"""
import os, re, sys
from PIL import Image

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
LANG_DIR = os.path.join(ROOT, 'tools', 'lang')
FONT_SMALL = os.path.join(ROOT, 'game', 'res', 'font_small')
FONT_BIG = os.path.join(ROOT, 'game', 'res', 'font_big')
OUT_DIR = os.path.join(ROOT, 'game', 'res', 'lang')
OUT_H = os.path.join(ROOT, 'game', 'src', 'lang_keys.h')
LANGS = ['en', 'pl', 'de']   # order = tLang in lang.h
VERSION = 1
DEFAULT_W = 304
ARG_PX = 48

LINE_RE = re.compile(r'^([A-Z][A-Z0-9_]*)\s*(?:\[([^\]]*)\])?\s*=\s?(.*)$')
REPL = {
	'‘': "'", '’': "'", '‚': "'", '“': '"', '”': '"',
	'„': '"', '«': '"', '»': '"', '–': '-', '—': '-',
	'…': '...', 'Ø': 'O', 'Å': 'A', 'Æ': 'AE', 'Œ': 'OE',
	'Ñ': 'N', 'È': 'E', 'À': 'A', 'Ê': 'E', 'Ù': 'U',
	'Ò': 'O', 'Ì': 'I', 'Ã': 'A', 'Õ': 'O', 'Ç': 'C',
	' ': ' ',
}

def glyph_widths(d):
	w = {}
	for f in os.listdir(d):
		if f.endswith('.png'):
			w[int(f[:-4])] = Image.open(os.path.join(d, f)).size[0]
	return w

W_SMALL = glyph_widths(FONT_SMALL)
W_BIG = glyph_widths(FONT_BIG)

def encode(text):
	"""UTF-8 source text -> upper case Latin-2 bytes (game text)"""
	t = text.upper()
	t = ''.join(REPL.get(c, c) for c in t)
	return t.encode('iso-8859-2')

def text_width(b, widths):
	return sum(widths.get(c, 0) + 1 for c in b) - 1 if b else 0

def parse(path):
	entries = []
	with open(path, encoding='utf-8') as f:
		for n, line in enumerate(f, 1):
			line = line.rstrip('\n')
			if not line.strip() or line.lstrip().startswith('#'):
				continue
			m = LINE_RE.match(line)
			if not m:
				raise SyntaxError(f'{path}:{n}: cannot parse: {line!r}')
			key, opts, text = m.group(1), m.group(2) or '', m.group(3).strip()
			o = {}
			for part in opts.split(','):
				part = part.strip()
				if not part:
					continue
				if '=' in part:
					k, v = part.split('=', 1)
					o[k.strip()] = v.strip()
				else:
					o[part] = True
			entries.append((key, o, text, f'{os.path.basename(path)}:{n}'))
	return entries

def load_lang(lang):
	d = os.path.join(LANG_DIR, lang)
	out = []
	for name in sorted(os.listdir(d)):
		if name.endswith('.txt'):
			out += parse(os.path.join(d, name))
	return out

def check_text(lang, key, opts, text, where, errors):
	try:
		b = encode(text.replace('\\n', '\n'))
	except UnicodeEncodeError as e:
		errors.append(f'{lang} {where} {key}: character not in Latin-2: {e.object[e.start:e.end]!r}')
		return None
	if len(b) > 255:   # lang.h LANG_STR_MAX: the game rejects longer strings
		errors.append(f'{lang} {where} {key}: {len(b)} bytes > 255')
	is_big = 'big' in opts
	widths = W_BIG if is_big else W_SMALL
	for c in re.sub(rb'\{[0-3]\}', b'', b):
		if c != 10 and c not in widths:
			errors.append(f'{lang} {where} {key}: no glyph for {bytes([c]).decode("iso-8859-2")!r} ({c})')
	limit = int(opts.get('w', DEFAULT_W))
	if 'wrap' in opts:
		# word-wrapped at run time (ui.c uiTextWrap): every word must fit
		# the box, the whole text at most max= characters (default 200)
		max_chars = int(opts.get('max', 200))
		if len(b) > max_chars:
			errors.append(f'{lang} {where} {key}: {len(b)} chars > {max_chars}')
		for word in re.split(rb'[ \n]', b):
			if text_width(re.sub(rb'\{[0-3]\}', b'', word), widths) > limit:
				errors.append(f'{lang} {where} {key}: word too wide: {word!r}')
		return b
	for line in b.split(b'\n'):
		args = re.findall(rb'\{[0-3]\}', line)
		bare = re.sub(rb'\{[0-3]\}', b'', line)
		arg_px = int(opts.get('arg', ARG_PX * (2 if is_big else 1)))
		px = text_width(bare, widths) + len(args) * arg_px
		if px > limit:
			errors.append(f'{lang} {where} {key}: {px} px > {limit} px: {line.decode("iso-8859-2")!r}')
	return b

def main():
	errors = []
	master = load_lang('en')
	keys = []
	seen = set()
	for key, opts, text, where in master:
		if key in seen:
			errors.append(f'en {where}: duplicate key {key}')
		seen.add(key)
		keys.append((key, opts))
	data = {}
	for lang in LANGS:
		entries = load_lang(lang)
		by_key = {}
		for key, opts, text, where in entries:
			if key in by_key:
				errors.append(f'{lang} {where}: duplicate key {key}')
			by_key[key] = (text, where)
		for key, _ in keys:
			if key not in by_key:
				errors.append(f'{lang}: missing key {key}')
		for key in by_key:
			if key not in seen:
				errors.append(f'{lang} {by_key[key][1]}: key {key} not in en')
		strings = []
		for key, opts in keys:
			text, where = by_key.get(key, ('?', '-'))
			b = check_text(lang, key, opts, text, where, errors)
			strings.append(b if b is not None else b'?')
		data[lang] = strings
	if errors:
		for e in errors:
			print('ERROR', e)
		print(f'{len(errors)} error(s); nothing written')
		return 1
	os.makedirs(OUT_DIR, exist_ok=True)
	for lang, strings in data.items():
		blob = b''
		offs = []
		for s in strings:
			offs.append(len(blob))
			blob += s + b'\0'
		if len(blob) > 65535:
			print(f'ERROR {lang}: blob {len(blob)} bytes > 64 KB (U16 offsets)')
			return 1
		out = b'ASJL' + VERSION.to_bytes(2, 'big') + len(strings).to_bytes(2, 'big')
		out += len(blob).to_bytes(4, 'big')
		out += b''.join(o.to_bytes(2, 'big') for o in offs) + blob
		with open(os.path.join(OUT_DIR, f'{lang}.dat'), 'wb') as f:
			f.write(out)
		print(f'{lang}: {len(strings)} strings, {len(out)} bytes')
	h = ['/* GENERATED by tools/make_lang.py from tools/lang/en - do not edit */',
		'#ifndef _ASJ_LANG_KEYS_H_', '#define _ASJ_LANG_KEYS_H_', '',
		f'#define LANG_FILE_VERSION {VERSION}', '', 'typedef enum tStrId {']
	for key, _ in keys:
		h.append(f'\tSTR_{key},')
	h += ['\tSTR_COUNT', '} tStrId;', '', '#endif // _ASJ_LANG_KEYS_H_', '']
	new = '\n'.join(h)
	old = open(OUT_H).read() if os.path.exists(OUT_H) else ''
	if new != old:   # keep the mtime: every C file includes it
		with open(OUT_H, 'w') as f:
			f.write(new)
	return 0

if __name__ == '__main__':
	sys.exit(main())
