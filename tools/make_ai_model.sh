#!/bin/sh
# ASJ - build and run tools/make_ai_model.c (args: --print = table only)
set -e
cd "$(dirname "$0")/.."
ACE=${ACE_DIR:-game/deps/ace}
OUT=${TMPDIR:-/tmp}/asj_make_ai_model
gcc -O2 -Wall -Wextra -DFIXMATH_NO_OVERFLOW -I game/src -I "$ACE/include" \
	tools/make_ai_model.c game/src/ai_model.c game/src/rng.c game/src/jumper.c \
	game/src/jumper_bot.c game/src/hill.c game/src/wind.c game/src/hill_data.c \
	game/src/hill_gates.c game/src/trig.c game/src/trig_data.c \
	"$ACE/src/fixmath/fix16.c" "$ACE/src/fixmath/fix16_sqrt.c" -o "$OUT"
"$OUT" "$@"
