#!/bin/sh
# ASJ - build and run the career host test (arg: careers per profile, default 340)
set -e
cd "$(dirname "$0")/.."
ACE=${ACE_DIR:-game/deps/ace}
OUT=${TMPDIR:-/tmp}/asj_host_career
gcc -O2 -Wall -Wextra -DFIXMATH_NO_OVERFLOW -I game/src -I "$ACE/include" \
	tools/host_career.c game/src/career.c game/src/events.c game/src/interview.c \
	game/src/save.c game/src/calendar.c game/src/calendar_data.c game/src/comp.c \
	game/src/ai_model.c game/src/ai_model_data.c game/src/rng.c game/src/roster.c \
	game/src/roster_data.c game/src/jump_setup.c game/src/jumper.c game/src/scoring.c \
	game/src/hill.c game/src/wind.c game/src/hill_data.c game/src/hill_gates.c \
	game/src/trig.c game/src/trig_data.c \
	"$ACE/src/fixmath/fix16.c" "$ACE/src/fixmath/fix16_sqrt.c" -o "$OUT"
"$OUT" "$@"
