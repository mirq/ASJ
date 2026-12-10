# AGENTS.md - ASJ

Read these before changing anything:

1. **`docs/PLAN.md`** - the full-game plan (career, competitions, training,
   wind, replays, sound, PL/EN/DE) and its progress. It is the tracker:
   tick the boxes you finish, add a dated line to its "Log" section at the
   end of every session, and record new decisions there. Do not start work
   outside the current phase without noting it in the plan.
2. **`ai-agent-instructions.md`** - hard-won technical findings (rendering,
   copper, physics, measured costs, pitfalls). Where it disagrees with
   generic ACE advice, it wins. Add new findings there.
3. **`README.md`** - controls, build and test commands.

## Rules of thumb

- Pure logic (physics, scoring, wind, career, replays, saves) stays free of
  ACE graphics so it builds on the host; test it with tools under `tools/`
  (`tools/host_sim.sh` must print ALL OK after any physics change, then
  re-run `--write-gates` if distances moved).
- Every file the game reads or writes is big-endian, accessed byte-wise via
  `game/src/binio.h`. Never fwrite/fread whole structs.
- No floats, no libc on the Amiga side; `fastfix.h` in every module.
- Generated files (`*_data.c`, `hill_gates.c`, `data/`) are never edited by
  hand - change the generator in `tools/`.
- Verify in the emulator (`tools/emu.sh`) before calling a visual change
  done; measure frame cost with F1 for anything in the jump loop.
