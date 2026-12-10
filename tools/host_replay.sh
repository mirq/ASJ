#!/bin/sh
# ASJ - build and run the replay determinism test (tools/host_replay.c)
set -e
cd "$(dirname "$0")/.."
ACE=${ACE_DIR:-game/deps/ace}
OUT=${TMPDIR:-/tmp}/asj_host_replay
gcc -O2 -Wall -Wextra -DFIXMATH_NO_OVERFLOW -I game/src -I "$ACE/include" \
	tools/host_replay.c game/src/replay.c game/src/jump_setup.c game/src/jumper.c \
	game/src/jumper_bot.c game/src/scoring.c game/src/hill.c game/src/wind.c game/src/hill_data.c \
	game/src/hill_gates.c game/src/trig.c game/src/trig_data.c \
	"$ACE/src/fixmath/fix16.c" "$ACE/src/fixmath/fix16_sqrt.c" -o "$OUT"
"$OUT"
