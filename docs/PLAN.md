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

All phases implemented (2026-12-10). Evidence per item: the commit log,
the host tests (`tools/host_sim.sh`, `host_comp.sh`, `host_career.sh`,
`host_replay.sh`, `python3 tools/ribbon_check.py`) and FS-UAE screenshots
taken during the session. Open follow-ups are listed at the end.

### Phase 0 - foundation
- [x] `binio.h`: big-endian put/get helpers + host test
- [x] `tJumperMods` (inrun friction, push, lift, drag, instability,
      landing tolerance); neutral = identical host_sim output
- [x] gust RNG per `tJumper` (rivals, replays)
- [x] `tJumpSetup` / `tJumpOutcome` (`jump_setup.h`)
- [x] menu state + jump state pushed over it; the jump view, jumper cache
      etc. are created on the first push and kept (`jumpShutdown` at exit)
- [x] `ai-agent-instructions.md` (sections 0f, 0g, 0h)

### Phase 1 - menus and languages
- [x] `ui.c`: menu view (320x256, copper gradient), lists, panels, flags,
      input (keys / joystick / mouse, auto-repeat), name editor
- [x] dark palette (navy, ice-blue text, orange accent, slate)
- [x] `tools/make_font.py`: 9-row font with all Latin-2 capitals
      (PL/DE/CZ/SK/SI...) + missing punctuation, 2x title font
- [x] `tools/lang/<lang>/*.txt` + `tools/make_lang.py` (keys, glyphs,
      pixel widths, wrapped texts) -> `data/lang_xx.dat`; `lang.c`
- [x] language picker at first start, main menu, options (language,
      game speed, sound volume, controls help), `asj.cfg`

### Phase 2 - dynamic wind, assists
- [x] `wind.c`: deterministic drift + gusts + 5 sectors + cross wind
- [x] wind adjustable: direction, strength 0..4 m/s, gusts (user request)
- [x] wind moves while waiting at the gate; start light + 10 s (DSQ)
- [x] wind + gate compensation, coefficients measured by
      `host_sim --write-gates` (`g_pHillWindPts`, `g_pHillGatePts`)
- [x] snowfall: sprite 5, 24 flakes in one DMA chain, drift with speed +
      wind, no blitter cost (25 fps unchanged)
- [x] indicators (takeoff / landing bars, balance gauge, help texts) off
      in competitions, switchable in training
- [x] host_sim: wind checks, gates re-tuned, F1 fps 23-25 in flight

### Phase 3 - sound
- [x] ptplayer at boot; loops started once, silenced by volume (no stop)
- [x] `tools/make_sfx.py`: 18 samples, 159 KB (budget raised to 160 KB)
- [x] hooks: menu ticks, start light, takeoff, landings, fall, crowd by
      distance, judges, jingles, wind / ski loops by speed; audio checked
      on the emulator's own PipeWire stream

### Phase 4 - rivals and single competition
- [x] roster (119 real jumpers, 24 nations; draft from memory - correct
      `tools/data/roster.txt`, run `tools/make_data.py`)
- [x] AI model from the real physics (`tools/make_ai_model.sh`)
- [x] rules: qualification, round 1 (50), final (30, reverse order),
      flying championships 4 rounds, jury gate, DSQ
- [x] runner (`screens_comp.c`): ticker, skip ahead, watch the next rival
      or the last 3/5/10 of the final round in 3D
- [x] single competition on 1..4 hills (tour standings)

### Phase 5 - team competition, training
- [x] team event: 8-12 nations x 4, groups, best 8 to round 2, player's
      group selectable
- [x] training: any hill / gate / wind, indicators switchable, retry

### Phase 6 - replays
- [x] `replay.c`: setup + per-step inputs + game speed, RLE, checksum
- [x] playback: P pause, arrow step, R restart, F3 slow, telemetry
- [x] studio: watch / save the last jump, list, watch, delete
- [x] host test: bit-exact on all hills (`tools/host_replay.sh`)

### Phase 7 - career core
- [x] calendar with the championship cycle (WCH odd, SFWC even,
      Olympics every 4th season), Four Hills Tour, team events
- [x] CC start at 17 -> call-up letter -> World Cup; relegation letter
- [x] national team selection; "not selected" events can be watched
- [x] simulate-event option
- [x] save / load: two alternating files (`career0/1.sav`), newest valid
- [x] `tools/host_career.sh`: 1020 careers, invariants, save round trip

### Phase 8 - career depth
- [x] stats, training sessions, fatigue, age curve, practice jumps
- [x] equipment shop, wax per snow temperature, aggressive suit (DSQ)
- [x] money, sponsors, fans, coach trust, morale
- [x] 18 random events with choices (texts in 3 languages)
- [x] post-jump TV interviews: 36 situations x 3 answers + reactions,
      effects shown; also after wins / podiums / falls / records in
      single and team competitions

### Phase 9 - polish
- [x] title (mountain backdrop, jingle), hill records (`records.dat`),
      medals / trophies in profile, season summary, retirement summary
- [x] flags, calendar and standings screens
- [x] `tools/dist.sh`: dist folder, LHA, ZIP, bootable ADF (size check);
      ADF boot tested in FS-UAE (`tools/a500-adf.fs-uae`)

### Follow-ups (not blocking)
- [x] roster moved to the 2000/01 season with the legends (user request)
- [ ] user: check roster skills / debut years / peaks and the Polish text
- [ ] menu .mod (user supplies it): ptplayer music + loops share channels
- [ ] balance pass from real play (host_career numbers in 0g)
- [ ] stock 68000 / 1 MB: runs (low-memory mode: smaller jumper cache,
      no jingles), but the jump is 6-9 fps there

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
- 2026-12-10: UI for everything (lead): menu framework, fonts, three
  languages, dynamic wind (strength adjustable), start light, snow,
  sound, replays + studio, records, runner, single / team / tour,
  career screens, interviews / events, dist + ADF. Interview / event texts
  and the sound generator by agents. All host tests ALL OK; flows checked
  in FS-UAE (training, single, team, career event -> interview, replay,
  ADF boot).
- 2026-12-10: review (amiga-code-reviewer via venice/openai-gpt-62-sol;
  the OpenAI route hit its usage limit): 1 blocker, 7 majors, 5 minors -
  all fixed in 3813a20 (see its message). Stock A500 (chip only): crash
  on the first jump fixed with a low-memory mode (ai-agent-instructions
  0h); the jump now runs there with HUD, snow, start light.
- 2026-12-10: re-review of the fixes (glm53-plan-reviewer; the OpenAI and
  Venice routes were out of quota / credits): every earlier finding
  confirmed fixed, no new blocker / major. Minor follow-ups done: the hub
  can be left after a second failed save, a failed first save of a new
  career is shown, zero-step replays rejected, remaining table-string
  copies bounded. Open: slow (trapdoor) RAM counts as fast for the
  low-memory test; every save reads the file back (double floppy I/O).
- 2026-12-10: career starts in the 2000/01 season (user). Roster rewritten:
  141 real jumpers - the 2000/01 field (Małysz, Schmitt, Hannawald,
  Ahonen, Widhölzl, Goldberger, Cecon, Funaki, Kasai...) plus later stars
  who debut in their real season and grow towards their peak (Morgenstern
  2002, Stoch 2004, Schlierenzauer 2006, Freund, Prevc, Kraft, Kobayashi
  ...). Championship hosts 2001-2016 as in reality, Olympics in seasons
  2/6/10/14 (2002 Park City, 2006 Pragelato, 2010 Whistler, 2014 Sochi).
  Rival pool 224, save format 2 (4730 bytes; old career saves are not
  loaded). Single / team competitions: field = season 2000/01 or all-time
  legends at their peak. host_* ALL OK; a simulated career keeps the
  history believable (Małysz/Ahonen -> Hautamäki/Ammann -> Morgenstern,
  Stoch, Schlierenzauer, Freund, Prevc).

