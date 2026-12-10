#!/usr/bin/env python3
"""ASJ sound effect generator (pure Python, deterministic).

Writes game/res/sfx/<name>.wav: 8-bit unsigned mono PCM, one file per entry
in game/src/sfx.c s_pNames[]. ACE's audio_conv turns them into
data/sfx/<name>.sfx (CMake convertAudio ... PTPLAYER NORMALIZE): -fpt makes
the first word zero and the length even, -n re-scales to full amplitude.
Peak-normalizing HERE to +-127 is still required (ace-dev audio.md): writing
int(s + 128) from floats would give a +-1 LSB buzz after NORMALIZE.

NOTE on NORMALIZE and loops: audio_conv -n lifts every .sfx to full scale,
so the lower loop peak (~100) only lives in these WAVs; in-game loop level
is set by sfxSetWind()/sfxSetSki() volumes.

Sample rates: 11025 Hz effects/jingles, 8000 Hz wind/ski loops. Loops are
seamless: the render runs loop_len + crossfade samples and the tail is
crossfaded into the material just before the loop start, so the DMA wrap
continues smoothly into sample 0.

Durations: the original sound-design spec (1.2 s / 1.6 s crowds, 0.8 s
fall/gasp, 2.5 s title/podium jingles) at 11025 Hz sums to ~158.8 KB, which
fits the 160 KB budget the project targets on a 1 MB chip machine - so all
sounds run at 11025 Hz (loops at 8000 Hz). If a future duration bump pushes
the total over budget, render crowds and jingles at 8000 Hz rather than
shortening them.

No numpy needed: pure Python only, one code path, fixed per-sound seeds.
"""

import math
import os
import random
import sys
import wave

TAU = 2.0 * math.pi

RATE = 11025          # one-shots and jingles
RATE_LOOP = 8000      # wind / ski loops
PEAK_ONESHOT = 127.0  # int(round(s * 127)) + 128 -> 1..255, no DC
PEAK_LOOP = 100.0     # loops mix under one-shots (ch 2 / 3)
BUDGET_BYTES = 160 * 1024  # 1 MB chip machine: caller-raised budget

HERE = os.path.dirname(os.path.abspath(__file__))
OUT_DIR = os.path.normpath(os.path.join(HERE, "..", "game", "res", "sfx"))

# NOTE frequencies (equal temperament, A4 = 440)
C3 = 130.81
C4, F4, G4, A3 = 261.63, 349.23, 392.00, 220.00
C5, E5, F5, G5, A5 = 523.25, 659.26, 698.46, 783.99, 880.00
C6, E6 = 1046.50, 1318.51


def frames(ms, rate):
	return int(round(ms * rate / 1000.0))


# ---------------------------------------------------------------------------
# small DSP kit (pure Python)
# ---------------------------------------------------------------------------

def lp1(xs, cutoff, rate):
	"""One-pole low-pass."""
	a = 1.0 - math.exp(-TAU * cutoff / rate)
	y = 0.0
	out = []
	for x in xs:
		y += a * (x - y)
		out.append(y)
	return out


def lp1_mod(xs, cutoffs, rate):
	"""One-pole low-pass with per-sample cutoff."""
	y = 0.0
	out = []
	for x, fc in zip(xs, cutoffs):
		a = 1.0 - math.exp(-TAU * fc / rate)
		y += a * (x - y)
		out.append(y)
	return out


def hp1(xs, cutoff, rate):
	"""One-pole high-pass (complement of lp1)."""
	low = lp1(xs, cutoff, rate)
	return [x - y for x, y in zip(xs, low)]


def biquad_bp(xs, fc, q, rate):
	"""RBJ band-pass, constant 0 dB peak gain."""
	w = TAU * fc / rate
	alpha = math.sin(w) / (2.0 * q)
	a0 = 1.0 + alpha
	b0 = alpha / a0
	b2 = -alpha / a0
	a1 = -2.0 * math.cos(w) / a0
	a2 = (1.0 - alpha) / a0
	x1 = x2 = y1 = y2 = 0.0
	out = []
	for x in xs:
		y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2
		x2 = x1
		x1 = x
		y2 = y1
		y1 = y
		out.append(y)
	return out


def biquad_bp_mod(xs, fcs, q, rate):
	"""Band-pass with per-sample center frequency (formant sweeps)."""
	x1 = x2 = y1 = y2 = 0.0
	out = []
	for x, fc in zip(xs, fcs):
		w = TAU * fc / rate
		alpha = math.sin(w) / (2.0 * q)
		a0 = 1.0 + alpha
		b0 = alpha / a0
		b2 = -alpha / a0
		a1 = -2.0 * math.cos(w) / a0
		a2 = (1.0 - alpha) / a0
		y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2
		x2 = x1
		x1 = x
		y2 = y1
		y1 = y
		out.append(y)
	return out


def noise(rng, n):
	return [rng.uniform(-1.0, 1.0) for _ in range(n)]


def sweep_fc(n, rate, f_start, f_mid, t_mid, f_end):
	"""Per-sample cutoff list: log interpolation up to t_mid, then back down."""
	out = []
	lg0, lg1, lg2 = math.log(f_start), math.log(f_mid), math.log(f_end)
	for i in range(n):
		t = i / rate
		if t < t_mid:
			u = t / t_mid
			lg = lg0 + (lg1 - lg0) * u
		else:
			u = (t - t_mid) / max(1e-9, (n / rate - t_mid))
			lg = lg1 + (lg2 - lg1) * u
		out.append(math.exp(lg))
	return out


def env_attack_decay(n, rate, attack, tau, t0=0.0, tau_pre=1e9):
	"""Linear attack `attack`, exp decay tau after t0 (rises 1->tau_pre before)."""
	out = []
	for i in range(n):
		t = i / rate - t0
		if t < 0.0:
			out.append(0.0)
			continue
		e = min(1.0, t / attack) if attack > 0.0 else 1.0
		e *= math.exp(-t / tau) if t >= t0 + attack else 1.0
		out.append(e)
	return out


def env_swell(n, rate, humps, base):
	"""Murmur base + raised-cosine humps: (center_s, width_s, height)."""
	out = []
	for i in range(n):
		t = i / rate
		e = base
		for c, w, h in humps:
			half = w * 0.5
			if abs(t - c) < half:
				e += h * math.sin(math.pi * (t - c) / w) ** 2
		out.append(e)
	return out


def edge_fades(xs, rate, fin, fout):
	"""Cosine fade-in/out (one-shots only - never on loops)."""
	n = len(xs)
	n_in = min(n // 2, frames(fin, rate))
	n_out = min(n - n_in, frames(fout, rate))
	out = list(xs)
	for i in range(n_in):
		w = 0.5 - 0.5 * math.cos(math.pi * (i + 0.5) / n_in)
		out[i] *= w
	for i in range(n_out):
		w = 0.5 - 0.5 * math.cos(math.pi * (i + 0.5) / n_out)
		out[n - 1 - i] *= w
	return out


def make_loop(render, length, fade_n):
	"""Seamless loop: tail of the loop crossfades into the pre-start material.

	render holds length + fade_n samples. B[i] = R[fade_n + i] for the head;
	the last fade_n samples blend (1-w)*R[length + k] -> w*R[k], ending exactly
	on R[fade_n - 1], which is adjacent to B[0] = R[fade_n]. No wrap click.
	"""
	out = render[fade_n:fade_n + length - fade_n]
	for k in range(fade_n):
		w = k / (fade_n - 1.0)
		w = w * w * (3.0 - 2.0 * w)  # smoothstep
		out.append((1.0 - w) * render[length + k] + w * render[k])
	return out


def finish(xs, rate, peak, fin=0.003, fout=0.003, fades=True):
	"""DC-block, edge-fade, peak-normalize; quantize to unsigned 8-bit bytes."""
	mean = sum(xs) / len(xs)
	xs = [x - mean for x in xs]
	if fades:
		xs = edge_fades(xs, rate, fin, fout)
	m = max(abs(v) for v in xs) or 1.0
	g = peak / m
	data = bytearray()
	for v in xs:
		i = int(round(v * g))
		if i > 127:
			i = 127
		elif i < -127:
			i = -127
		data.append(i + 128)
	return bytes(data)


# ---------------------------------------------------------------------------
# one-shots
# ---------------------------------------------------------------------------

def harmonics(freq, rate, kind):
	"""Additive partials below 0.42*rate: sq = odd 1/h, tri = odd 1/h^2."""
	hs = []
	h = 1
	while freq * h < rate * 0.42:
		if h % 2 == 1:
			amp = (1.0 / h) if kind == "sq" else (1.0 / (h * h))
			if amp > 0.02:
				hs.append((h, amp))
		h += 1
	return hs


def blip(rng, tone_a, tone_b, dur_each_ms):
	"""Two-tone menu blip: square-ish voice, each tone decaying."""
	n = frames(dur_each_ms * 2, RATE)
	out = [0.0] * n
	for idx, freq in enumerate((tone_a, tone_b)):
		hs = harmonics(freq, RATE, "sq")
		off = frames(dur_each_ms, RATE) * idx
		seg = frames(dur_each_ms, RATE)
		for i in range(seg):
			j = off + i
			if j >= n:
				break
			t = i / RATE
			s = 0.0
			for h, amp in hs:
				s += amp * math.sin(TAU * freq * h * t)
			e = math.exp(-t / 0.045)
			if t < 0.002:
				e *= t / 0.002
			out[j] += s * e
	return out


def s_tick():
	n = frames(25, RATE)
	rng = random.Random(11)
	out = []
	for i in range(n):
		t = i / RATE
		s = math.sin(TAU * 1200.0 * t) * math.exp(-t / 0.006)
		if t < 0.0015:  # the actual "click" transient
			s += rng.uniform(-1.0, 1.0) * 0.5 * (1.0 - t / 0.0015)
		out.append(s)
	return out


def s_confirm():
	return blip(random.Random(12), 660.0, 990.0, 60)


def s_back():
	return blip(random.Random(13), 990.0, 660.0, 60)


def s_beep():
	n = frames(120, RATE)
	out = []
	for i in range(n):
		t = i / RATE
		s = math.sin(TAU * 880.0 * t) + 0.12 * math.sin(TAU * 880.0 * 3.0 * t)
		e = 1.0
		if t < 0.002:
			e = t / 0.002
		elif t > 0.100:
			e = math.exp(-(t - 0.100) / 0.015)
		out.append(s * e)
	return out


def s_go():
	n = frames(250, RATE)
	out = []
	for i in range(n):
		t = i / RATE
		s = (math.sin(TAU * 1320.0 * t)
			+ 0.10 * math.sin(TAU * 1320.0 * 2.0 * t)
			+ 0.10 * math.sin(TAU * 1320.0 * 3.0 * t))
		e = 1.0
		if t < 0.015:  # slight attack
			e = t / 0.015
		elif t > 0.200:
			e = math.exp(-(t - 0.200) / 0.045)
		out.append(s * e)
	return out


def s_takeoff():
	n = frames(350, RATE)
	rng = random.Random(16)
	src = noise(rng, n)
	fcs = sweep_fc(n, RATE, 260.0, 2700.0, 0.200, 520.0)
	band = hp1(lp1_mod(src, fcs, RATE), 170.0, RATE)
	env = env_attack_decay(n, RATE, 0.055, 0.120)
	out = [0.0] * n
	for i in range(n):
		out[i] = band[i] * env[i]
	# low thump: 85 -> 55 Hz over 70 ms
	phase = 0.0
	for i in range(frames(70, RATE)):
		t = i / RATE
		f = 85.0 - 30.0 * (t / 0.070)
		phase += TAU * f / RATE
		out[i] += 0.9 * math.sin(phase) * math.exp(-t / 0.025)
	return out


def s_land():
	n = frames(300, RATE)
	rng = random.Random(17)
	out = [0.0] * n
	# thud: 72 -> 60 Hz decaying sine, ~80 ms
	phase = 0.0
	for i in range(frames(95, RATE)):
		t = i / RATE
		phase += TAU * (72.0 - 12.0 * t / 0.095) / RATE
		out[i] += math.sin(phase) * math.exp(-t / 0.022)
	# snow crunch: bright noise burst
	crunch = hp1(noise(rng, n), 900.0, RATE)
	env = env_attack_decay(n, RATE, 0.001, 0.018, t0=0.002)
	for i in range(n):
		out[i] += 0.7 * crunch[i] * env[i]
	# soft body
	body = lp1(noise(rng, n), 500.0, RATE)
	envb = env_attack_decay(n, RATE, 0.002, 0.030)
	for i in range(n):
		out[i] += 0.35 * body[i] * envb[i]
	return out


def s_land_hard():
	n = frames(330, RATE)
	rng = random.Random(18)
	out = [0.0] * n
	# deeper, louder thud
	phase = 0.0
	for i in range(frames(125, RATE)):
		t = i / RATE
		phase += TAU * (62.0 - 14.0 * t / 0.125) / RATE
		out[i] += math.sin(phase) * math.exp(-t / 0.030)
	# longer, louder crunch + a second burst
	crunch = hp1(noise(rng, n), 700.0, RATE)
	for t0, tau, gain in ((0.002, 0.025, 0.95), (0.055, 0.030, 0.60)):
		env = env_attack_decay(n, RATE, 0.001, tau, t0=t0)
		for i in range(n):
			out[i] += gain * crunch[i] * env[i]
	body = lp1(noise(rng, n), 400.0, RATE)
	envb = env_attack_decay(n, RATE, 0.002, 0.035)
	for i in range(n):
		out[i] += 0.4 * body[i] * envb[i]
	return out


def s_fall():
	n = frames(800, RATE)
	rng = random.Random(19)
	out = [0.0] * n
	# tumbling crunches, decreasing level
	for t0, fc, gain in ((0.000, 820.0, 1.00), (0.180, 1050.0, 0.75),
			(0.360, 760.0, 0.55), (0.520, 920.0, 0.40)):
		seg = frames(140, RATE)
		off = frames(t0 * 1000.0, RATE)
		burst = biquad_bp(noise(rng, seg), fc, 1.1, RATE)
		env = env_attack_decay(seg, RATE, 0.004, 0.055)
		for i in range(seg):
			j = off + i
			if j < n:
				out[j] += gain * burst[i] * env[i]
	# low thump near the end
	seg = frames(130, RATE)
	phase = 0.0
	for i in range(seg):
		t = i / RATE
		phase += TAU * 56.0 / RATE
		j = frames(580, RATE) + i
		if j < n:
			out[j] += 0.85 * math.sin(phase) * math.exp(-t / 0.035)
	return out


def crowd(rng, n, voices, base, hump_lo, hump_hi):
	"""Many band-limited noise 'voices' with staggered swells."""
	dur = n / RATE
	acc = [0.0] * n
	for _ in range(voices):
		fc = rng.uniform(320.0, 1900.0)
		q = rng.uniform(2.0, 6.0)
		vdat = biquad_bp(noise(rng, n), fc, q, RATE)
		humps = []
		for _ in range(rng.randint(1, 2)):
			c = rng.uniform(0.12, 0.92) * dur
			w = rng.uniform(hump_lo, hump_hi) * dur
			humps.append((c, w, rng.uniform(0.5, 1.0)))
		env = env_swell(n, RATE, humps, base)
		gain = rng.uniform(0.5, 1.0)
		for i in range(n):
			acc[i] += gain * vdat[i] * env[i]
	return acc


def s_cheer():
	n = frames(1200, RATE)
	rng = random.Random(20)
	out = crowd(rng, n, 16, 0.25, 0.18, 0.45)
	# overall fade-in / fade-out
	return edge_fades(out, RATE, 0.100, 0.120)


def s_cheer_big():
	n = frames(1600, RATE)
	rng = random.Random(21)
	out = crowd(rng, n, 20, 0.32, 0.20, 0.50)
	dur = n / RATE
	# whistles: short sine glides 2-3 kHz, staggered over the swell
	for u in (0.08, 0.32, 0.55, 0.78):
		t0 = u * dur + rng.uniform(-0.02, 0.02)
		wlen = frames(rng.uniform(0.17, 0.24), RATE)
		off = frames(t0 * 1000.0, RATE)
		f0 = rng.uniform(2000.0, 2400.0)
		f1 = rng.uniform(2600.0, 3000.0)
		phase = 0.0
		for i in range(wlen):
			j = off + i
			if j >= n:
				break
			t = i / RATE
			u = t / (wlen / RATE)
			f = f0 + (f1 - f0) * math.sin(math.pi * u)  # up then part-way down
			f *= 1.0 + 0.02 * math.sin(TAU * 25.0 * t)  # vibrato
			phase += TAU * f / RATE
			e = min(1.0, t / 0.020) * math.exp(-max(0.0, t - wlen / RATE + 0.04) / 0.03)
			out[j] += 0.30 * math.sin(phase) * e
	# rhythmic clap texture: 2 claps per group, ~115 ms apart
	g = 0.06
	while g < dur - 0.16:
		for add in (0.0, 0.055):
			tc = g + add + rng.uniform(-0.010, 0.010)
			off = frames(tc * 1000.0, RATE)
			seg = frames(14, RATE)
			clap = hp1(noise(rng, seg), 1400.0, RATE)
			for i in range(seg):
				t = i / RATE
				j = off + i
				if j < n:
					out[j] += 0.45 * clap[i] * math.exp(-t / 0.0035)
		g += 0.115
	return edge_fades(out, RATE, 0.100, 0.120)


def s_gasp():
	n = frames(800, RATE)
	rng = random.Random(22)
	src = noise(rng, n)
	dur = n / RATE
	# falling "oooh" formant: 620 -> 360 Hz, plus a quieter 950 -> 650 Hz
	f_low = [620.0 - 260.0 * (i / n) for i in range(n)]
	f_hi = [950.0 - 300.0 * (i / n) for i in range(n)]
	a = biquad_bp_mod(src, f_low, 4.5, RATE)
	b = biquad_bp_mod(src, f_hi, 6.0, RATE)
	out = []
	for i in range(n):
		t = i / RATE
		e = min(1.0, t / 0.060)
		if t > 0.55 * dur:
			e *= math.exp(-(t - 0.55 * dur) / 0.090)
		e *= 1.0 + 0.12 * math.sin(TAU * 5.5 * t)  # crowd wobble
		out.append((a[i] + 0.35 * b[i]) * e)
	return out


def s_ding():
	n = frames(500, RATE)
	rng = random.Random(23)
	out = [0.0] * n
	f0 = 990.0
	# inharmonic bell partials, higher ones die faster
	for ratio, gain, tau in ((1.0, 1.0, 0.150), (2.76, 0.55, 0.100), (5.4, 0.30, 0.060)):
		for i in range(n):
			t = i / RATE
			e = min(1.0, t / 0.001) * math.exp(-t / tau)
			out[i] += gain * math.sin(TAU * f0 * ratio * t) * e
	# strike transient
	click = hp1(noise(rng, frames(3, RATE)), 2500.0, RATE)
	for i, v in enumerate(click):
		out[i] += 0.25 * v
	return out


# ---------------------------------------------------------------------------
# jingles: square melody + triangle bass, simple ADSR-ish notes
# ---------------------------------------------------------------------------

REL_S = 0.09  # release tail per note


def note_wave(freq, dur_s, kind):
	n = frames((dur_s + REL_S) * 1000.0, RATE)
	rel = frames(dur_s * 1000.0, RATE)
	hs = harmonics(freq, RATE, kind)
	out = []
	for i in range(n):
		t = i / RATE
		s = 0.0
		for h, amp in hs:
			s += amp * math.sin(TAU * freq * h * t)
		e = min(1.0, t / 0.006)  # attack
		e *= 0.72 + 0.28 * math.exp(-t / 0.11)  # decay to sustain
		if i >= rel:
			e *= math.exp(-(t - dur_s) / 0.04)  # release
		out.append(s * e)
	return out


def render_jingle(total_ms, notes):
	"""notes: (freq, start_s, dur_s, gain, kind)."""
	n = frames(total_ms, RATE)
	acc = [0.0] * n
	for freq, start_s, dur_s, gain, kind in notes:
		w = note_wave(freq, dur_s, kind)
		off = frames(start_s * 1000.0, RATE)
		for i, v in enumerate(w):
			j = off + i
			if j >= n:
				break
			acc[j] += gain * v
	acc = hp1(acc, 70.0, RATE)
	acc = lp1(acc, 4700.0, RATE)  # be gentle on the A500
	return acc


def s_jingle_title():
	# signature: rising alpine fanfare (C-E-G-C), answered by a descent, then
	# a IV-V lift into the held C6+E6 chord; bass walks I - I - vi - IV - V - I
	return render_jingle(2500, [
		(C5, 0.00, 0.14, 1.00, "sq"),
		(E5, 0.16, 0.14, 1.00, "sq"),
		(G5, 0.32, 0.14, 1.00, "sq"),
		(C6, 0.48, 0.30, 1.00, "sq"),
		(A5, 0.82, 0.14, 0.95, "sq"),
		(G5, 0.98, 0.14, 0.95, "sq"),
		(E5, 1.14, 0.22, 0.95, "sq"),
		(F5, 1.40, 0.14, 1.00, "sq"),
		(G5, 1.56, 0.14, 1.00, "sq"),
		(A5, 1.72, 0.14, 1.00, "sq"),
		(C6, 1.88, 0.50, 1.00, "sq"),
		(E6, 1.88, 0.50, 0.40, "sq"),  # sparkle third on the top note
		(C4, 0.00, 0.46, 0.50, "tri"),
		(C4, 0.48, 0.30, 0.45, "tri"),
		(A3, 0.82, 0.50, 0.45, "tri"),  # under the descent
		(F4, 1.40, 0.15, 0.45, "tri"),
		(G4, 1.56, 0.30, 0.45, "tri"),
		(C4, 1.88, 0.50, 0.50, "tri"),
	])


def s_jingle_win():
	# short and triumphant: C5 G5 C6(+E6) motto, restated, then the big chord
	return render_jingle(1800, [
		(C5, 0.00, 0.12, 1.00, "sq"),
		(G5, 0.14, 0.12, 1.00, "sq"),
		(C6, 0.28, 0.24, 1.00, "sq"),
		(E6, 0.28, 0.24, 0.45, "sq"),
		(G5, 0.56, 0.12, 0.95, "sq"),
		(A5, 0.70, 0.12, 0.95, "sq"),
		(C6, 0.84, 0.80, 1.00, "sq"),
		(E6, 0.84, 0.80, 0.45, "sq"),
		(C4, 0.00, 0.52, 0.50, "tri"),
		(G4, 0.56, 0.26, 0.45, "tri"),
		(C4, 0.84, 0.80, 0.50, "tri"),
		(C3, 0.84, 0.80, 0.35, "tri"),  # weight under the final chord
	])


def s_jingle_podium():
	# ceremonial: dotted motto twice (I then V), stepwise bridge over IV,
	# then V-I into the held C6+E6 chord
	return render_jingle(2500, [
		(C5, 0.00, 0.09, 1.00, "sq"),
		(C5, 0.11, 0.09, 1.00, "sq"),
		(E5, 0.22, 0.20, 1.00, "sq"),
		(G5, 0.48, 0.09, 1.00, "sq"),
		(G5, 0.59, 0.09, 1.00, "sq"),
		(C6, 0.70, 0.30, 1.00, "sq"),
		(A5, 1.06, 0.12, 0.95, "sq"),
		(G5, 1.20, 0.12, 0.95, "sq"),
		(F5, 1.34, 0.12, 0.95, "sq"),
		(E5, 1.48, 0.12, 0.95, "sq"),
		(F5, 1.66, 0.10, 1.00, "sq"),
		(G5, 1.78, 0.10, 1.00, "sq"),
		(C6, 1.90, 0.50, 1.00, "sq"),
		(E6, 1.90, 0.50, 0.40, "sq"),
		(C4, 0.00, 0.44, 0.50, "tri"),
		(G4, 0.48, 0.52, 0.45, "tri"),
		(F4, 1.06, 0.54, 0.45, "tri"),
		(G4, 1.66, 0.12, 0.40, "tri"),
		(C4, 1.80, 0.60, 0.50, "tri"),
	])


# ---------------------------------------------------------------------------
# loops (8000 Hz, seamless)
# ---------------------------------------------------------------------------

def s_wind():
	length = frames(1000, RATE_LOOP)
	fade_n = frames(100, RATE_LOOP)
	n = length + fade_n
	rng = random.Random(26)
	src = noise(rng, n)
	# slow amplitude / filter modulation: integer LFO cycles per loop, so the
	# modulation itself is seamless even before the crossfade
	dur = n / RATE_LOOP
	cutoffs = [520.0 + 240.0 * math.sin(TAU * 2.0 * (i / RATE_LOOP)) for i in range(n)]
	band = hp1(lp1_mod(src, cutoffs, RATE_LOOP), 110.0, RATE_LOOP)
	out = []
	for i in range(n):
		amp = 1.0 + 0.18 * math.sin(TAU * 3.0 * (i / RATE_LOOP) + 1.7)
		out.append(band[i] * amp)
	return make_loop(out, length, fade_n)


def s_ski():
	length = frames(500, RATE_LOOP)
	fade_n = frames(80, RATE_LOOP)
	n = length + fade_n
	rng = random.Random(27)
	hiss = hp1(lp1(noise(rng, n), 3800.0, RATE_LOOP), 1500.0, RATE_LOOP)
	out = list(hiss)
	# subtle snow grain: tiny amplitude bumps on a jittered grid
	dur = n / RATE_LOOP
	g = 0.005
	while g < dur - 0.03:
		g += rng.uniform(0.030, 0.060)
		off = frames(g * 1000.0, RATE_LOOP)
		seg = frames(8, RATE_LOOP)
		height = rng.uniform(0.12, 0.30)
		for i in range(seg):
			t = i / RATE
			j = off + i
			if j < n:
				out[j] *= 1.0 + height * math.sin(math.pi * t / (seg / RATE)) ** 2
	for i in range(n):  # gentle slow swell, 2 cycles per loop
		out[i] *= 1.0 + 0.10 * math.sin(TAU * 4.0 * (i / RATE_LOOP))
	return make_loop(out, length, fade_n)


# ---------------------------------------------------------------------------
# manifest, output, checks
# ---------------------------------------------------------------------------

# (name, duration_ms, rate, peak, builder) - names match sfx.c s_pNames[].
SPECS = [
	("tick", 25, RATE, PEAK_ONESHOT, s_tick),
	("confirm", 120, RATE, PEAK_ONESHOT, s_confirm),
	("back", 120, RATE, PEAK_ONESHOT, s_back),
	("beep", 120, RATE, PEAK_ONESHOT, s_beep),
	("go", 250, RATE, PEAK_ONESHOT, s_go),
	("takeoff", 350, RATE, PEAK_ONESHOT, s_takeoff),
	("land", 300, RATE, PEAK_ONESHOT, s_land),
	("land_hard", 330, RATE, PEAK_ONESHOT, s_land_hard),
	("fall", 800, RATE, PEAK_ONESHOT, s_fall),
	("cheer", 1200, RATE, PEAK_ONESHOT, s_cheer),
	("cheer_big", 1600, RATE, PEAK_ONESHOT, s_cheer_big),
	("gasp", 800, RATE, PEAK_ONESHOT, s_gasp),
	("ding", 500, RATE, PEAK_ONESHOT, s_ding),
	("jingle_title", 2500, RATE, PEAK_ONESHOT, s_jingle_title),
	("jingle_win", 1800, RATE, PEAK_ONESHOT, s_jingle_win),
	("jingle_podium", 2500, RATE, PEAK_ONESHOT, s_jingle_podium),
	("wind", 1000, RATE_LOOP, PEAK_LOOP, s_wind),
	("ski", 500, RATE_LOOP, PEAK_LOOP, s_ski),
]


def write_wav(path, pcm, rate):
	with wave.open(path, "wb") as w:
		w.setnchannels(1)
		w.setsampwidth(1)
		w.setframerate(rate)
		w.writeframes(pcm)


def read_wav(path):
	with wave.open(path, "rb") as w:
		rate = w.getframerate()
		data = w.readframes(w.getnframes())
	return rate, list(data)


def main():
	os.makedirs(OUT_DIR, exist_ok=True)

	# budget check first - bytes are known from the duration table alone
	total = 0
	rows = []
	for name, ms, rate, _peak, _fn in SPECS:
		n = frames(ms, rate)
		total += n
		rows.append((name, ms, rate, n))
	print("name           ms   rate  bytes")
	print("-" * 34)
	for name, ms, rate, n in rows:
		print("%-13s %5d %6d %6d" % (name, ms, rate, n))
	print("-" * 34)
	print("total sample data: %d bytes (budget %d)" % (total, BUDGET_BYTES))
	if total > BUDGET_BYTES:
		print("OVER BUDGET by %d bytes" % (total - BUDGET_BYTES))
		sys.exit(1)

	for (name, ms, rate, peak, fn), (_n2, _ms2, _r2, _b2) in zip(SPECS, rows):
		xs = fn()
		want = frames(ms, rate)
		if len(xs) != want:
			print("INTERNAL ERROR: %s built %d samples, expected %d" % (name, len(xs), want))
			sys.exit(1)
		pcm = finish(xs, rate, peak, fades=(rate != RATE_LOOP))
		write_wav(os.path.join(OUT_DIR, name + ".wav"), pcm, rate)

	# sanity check: re-read what landed on disk
	print()
	print("check: peak / DC mean (want ~128) / loop seam |last-first|")
	print("name           peak    dc   seam")
	print("-" * 34)
	ok = True
	for name, _ms, rate, _n, _fn in SPECS:
		r2, data = read_wav(os.path.join(OUT_DIR, name + ".wav"))
		peak = max(abs(b - 128) for b in data)
		dc = sum(data) / len(data)
		seam = abs(data[-1] - data[0])
		is_loop = rate == RATE_LOOP
		if abs(dc - 128.0) > 1.0:
			ok = False
			print("%-13s DC mean %.1f out of range!" % (name, dc))
		if is_loop and seam > 24:
			ok = False
			print("%-13s loop seam %d too big!" % (name, seam))
		print("%-13s %4d  %6.2f %5d%s" % (
			name, peak, dc, seam, "  (loop)" if is_loop else ""))
	if not ok:
		sys.exit(1)


if __name__ == "__main__":
	main()
