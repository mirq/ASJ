# ASJ - full game plan and progress tracker

This file is the single place where the full-game plan and its progress are
kept. Update the checkboxes and the "Log" section at the end of every work
session (agents: see AGENTS.md).

Status legend: `[ ]` open, `[~]` in progress, `[x]` done (verified as noted).

## Decisions (user, 2026-12-10)

- **Target machine:** accelerated A500 - OCS/ECS, 1 MB chip + fast RAM,
  68020/030 (test config `tools/a500-xephyr.fs-uae`). The exe stays a 68000
  build. Code + logic data in fast RAM; chip for pages, jumper cache, menu
  screen, samples. 25 fps locked in the jump.
- **Big events:** FIS World Cup every season, plus a 4-season cycle:
  odd seasons World Championships, even seasons Ski Flying World
  Championships, every 4th season the Olympics.
  16 seasons = 4 Olympics, 8 World Championships, 8 Flying Championships.
- **Names:** real jumpers and real event names (fan project, ~30 people,
  non-commercial). They live in an editable data file, not in code.
  Negative random events (DSQ etc.) never target named real people with
  anything worse than equipment / illness.
- **Rival jumps:** computed instantly and skippable; the player can choose
  to watch the best ones in 3D (bot-played, same physics, official result).
- **Audio:** sound effects + short jingles; a menu .mod may be added later
  (user supplies it, "TBA").
- **Open (defaults assumed until the user says otherwise):**
  - roster era: current World Cup field (draft, user corrects);
  - venues: real town names mapped onto the nearest hill profile, plus two
    new profiles (second large hill, K200 flying hill);
  - season length: 16 World Cup events, shorter option in the career setup.

## Architecture

| Layer | Files | Rule |
|---|---|---|
| Pure logic (host-buildable) | `jumper.c`, `scoring.c`, `binio.h`, `wind.c`, `rules.c`, `career.c`, `roster.c`, `calendar.c`, `events.c`, `ai_sim.c`, `replay.c`, `save.c`, `rng.c` | no ACE graphics; tested by host tools like `tools/host_sim.c` |
| Jump session | `jump.c` | takes a `tJumpSetup`, returns a `tJumpOutcome` |
| Front end | `menu.c`, `ui.c`, `screens_*.c`, `lang.c`, `sfx.c` | own view (320x256, dark palette) |

- Menu view and jump view are both created once and switched with
  `viewLoad` (destroying the jump view would drop the 164 KB jumper cache
  and its 1.5 s prewarm).
- OS policy unchanged: `systemUnuse()` while running, `systemUse()` only
  around file I/O.
- All files (save, replay, language, roster) are BIG-ENDIAN with explicit
  byte-wise access (`binio.h`) - never raw structs: host tools run on
  little-endian x86 and must read the same files.
- Stats / equipment reach the physics only through `tJumperMods`; all
  neutral = today's physics bit for bit (`tools/host_sim.sh` stays the
  regression test).

## Phases

### Phase 0 - foundation
- [x] `binio.h`: big-endian put/get helpers + host test
- [x] `tJumperMods` in `jumper.h` (inrun speed, push, lift, drag,
      instability, landing tolerance); neutral = identical host_sim output
- [x] gust RNG moved from a static into `tJumper` (several jumpers can be
      simulated side by side - rivals, replays)
- [x] `tJumpSetup` / `tJumpOutcome` (`jump_setup.h`); `jump.c` reads its hill, wind, gate, mods,
      assists, kit colours from the setup and fills the outcome
- [ ] second view (menu) + state switching without destroying the jump view
- [x] `ai-agent-instructions.md` updated (section 0f)

### Phase 1 - menus and languages
- [ ] menu framework: list / table / dialog widgets, mouse + joystick + keys
- [ ] dark palette (navy 0x112 background, ice-blue text, orange accent,
      slate inactive)
- [ ] `tools/make_font.py`: 4x6 font + larger title font with
      ą ć ę ł ń ó ś ź ż ä ö ü ß (and upper case)
- [ ] `tools/lang/{pl,en,de}.txt` + `tools/make_lang.py` (key check, glyph
      check, pixel width check) -> `data/lang_xx.dat`; `lang.c` loads one
- [ ] main menu: Career, Single competition, Team competition, Training,
      Replay studio, Options, Records

### Phase 2 - dynamic wind, assists
- [ ] `wind.c`: wind(seed, time, x) - base per venue/day, slow drift,
      gusts, 5 sectors along the hill, cross-wind component
- [ ] wind changes while at the gate; start light, ~10 s to go
- [ ] wind + gate compensation points (coefficients from host_sim)
- [ ] snowflakes drifting with the wind (free sprite channel 5)
- [ ] assist flags: takeoff bar, landing bar, balance gauge, cue texts -
      off in competitions, switchable in training
- [ ] host_sim extended; gates re-tuned (`--write-gates`); fps re-measured

### Phase 3 - sound
- [ ] ptplayer at boot; looped-sample test (stop-channel bug, see ace-dev)
- [ ] `tools/make_sfx.py`: wind loop, ski hiss loop, start beep, takeoff,
      landing thud, fall, crowd cheer (by distance), gasp, judges ding,
      menu tick / confirm, jingles (title, win, podium); <= 80 KB chip
- [ ] `sfx.c` hooks in jump + menus; frame time re-measured

### Phase 4 - rivals and single competition
- [x] `tools/data/roster.txt` (real names, nation, skill, birth year, tier; 119 jumpers / 24 nations, draft from memory - the user corrects it; `tools/make_data.py` -> roster_data.c; also name pools for rookies)
- [x] `tools/make_ai_model.c`: distance + takeoff speed per hill x skill x wind
      from the real physics + bot -> `ai_model_data.c` (style / noise in `ai_model.c`)
- [~] competition rules: qualification, round 1 (50), final (30, reverse
      order) done in `comp.c` (logic); results ticker and skip / watch the
      best in 3D = UI, open
- [~] single competition on one hill or a tour of several (`comp.c` + `tourAdd`; logic done, UI open)

### Phase 5 - team competition, training
- [~] team event: 4 per nation, 8 nations to the final round (`comp.c`
      COMP_TEAM; logic done, UI open)
- [ ] training mode: any hill / gate / wind preset, all indicators
      switchable, instant retry

### Phase 6 - replays
- [ ] `replay.c`: setup header + per-step inputs, format version, final
      distance as check
- [ ] playback: pause, frame step, slow motion, restart, telemetry overlay
- [ ] replay studio: list, save / delete, auto-offer PB / hill record / win
- [ ] host test: a recorded replay reproduces the distance exactly

### Phase 7 - career core
- [x] calendar (Continental Cup, World Cup, tour, championship per cycle) - `calendar.c` (logic)
- [x] tiers: Continental Cup start (age 17) -> call-up -> World Cup;
      relegation on bad form - `career.c` (logic)
- [x] national team selection (4 best by form) for team events and
      championships - `career.c` (logic)
- [x] simulate-event option (`careerSimulateEvent`; UI option open)
- [~] save / load: `save.c` (3706 bytes, version + checksum + seq counter) done;
      the two alternating files = UI / fileio, open
- [x] `tools/host_career.c`: 16 seasons x 1020 runs, sanity checks,
      save round trip, determinism - ALL OK

### Phase 8 - career depth
- [x] stats: takeoff, flight, landing, nerves, fitness, form; training
      sessions, fatigue, age curve (logic; screens open)
- [x] equipment: skis, suit, bindings, wax per snow temperature; suit
      check risk (DSQ) (logic; shop screen open)
- [x] money, sponsors, fans, coach trust (logic)
- [x] random events: 18 events in `events.c` (logic; texts / screens open)
- [~] post-jump interviews: 36 situations x 3 answers, effects on morale /
      fans / sponsor / coach done in `interview.c` (logic); the texts in
      3 languages are written by another agent, open

### Phase 9 - polish
- [ ] title screen, records, medal cabinet, retirement summary
- [ ] flags, calendar and standings screens
- [ ] ADF / LHA packaging, size check, floppy boot test

## Risks

- Looped samples and ptplayer's stop-channel bug - test first in phase 3.
- Frame budget: flight is 17-23 fps on the test config; wind, sound and
  snow must add no blitter work - measure with F1 before keeping them.
- Balance: stats only shift the best distance by a few percent.
- Career length: simulate-event and shorter seasons.
- Text volume: ~300 strings per language; Polish reviewed by the user.

## Log

- 2026-12-10: plan agreed; repository published to github.com/mirq/ASJ;
  phase 0 started.
- 2026-12-10: phase 0 - binio.h (+ host test), tJumperMods (neutral =
  identical host_sim output; sensitivity noted in ai-agent-instructions
  0f), gust RNG per jumper, tJumpSetup / tJumpOutcome + assists + kit
  colours in jump.c. ACE moved to a pinned submodule. Verified: host_sim
  ALL OK, Amiga build, FS-UAE bot jump K120 130.0 m telemark, results ->
  next jump, F2 bot persists. Next: menu view + state switching.
- 2026-12-10: phases 4/5/7/8 LOGIC (no UI): two new hills (idx 6 K125 HS140
  SILVER BASIN, idx 7 K200 HS240 FROST ARENA; gates re-tuned, host_sim ALL OK
  on 8 hills, ribbon check 0 bad frames), roster + venues data and
  `tools/make_data.py`, `ai_model` (skill -> mods, measured table, noise /
  falls / style), `comp` (individual, quali, 30-cut finals, flying 4 rounds,
  teams, tour), `career` (16 seasons, rivals evolve, stats / training /
  equipment / money, records, call-up / relegation, selection), `events`
  (18), `interview` (36 situations), `save` (3706 bytes). API:
  `docs/career_api.md`. host_comp and host_career (1020 careers) ALL OK.
  Next: UI screens for all of it (menus, event flow, shop, standings),
  interview / event texts, two-file save handling in fileio.
