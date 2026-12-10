#!/bin/sh
# ASJ - build and run the host simulation (args go to host_sim, e.g.
# --write-gates or -v 3). Run from anywhere.
set -e
cd "$(dirname "$0")/.."
ACE=${ACE_DIR:-game/deps/ace}
OUT=${TMPDIR:-/tmp}/asj_host_sim
gcc -O2 -Wall -Wextra -DFIXMATH_NO_OVERFLOW -I game/src -I "$ACE/include" \
	tools/host_sim.c game/src/jumper.c game/src/jumper_bot.c game/src/scoring.c \
	game/src/hill.c game/src/wind.c game/src/hill_data.c game/src/hill_gates.c game/src/trig.c \
	game/src/trig_data.c game/src/ai_model.c game/src/ai_model_data.c game/src/rng.c \
	"$ACE/src/fixmath/fix16.c" "$ACE/src/fixmath/fix16_sqrt.c" -lm \
	-o "$OUT"
"$OUT" "$@"
