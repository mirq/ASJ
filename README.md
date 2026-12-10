# ASJ — vector ski jumping for the Amiga 500

An original ski-jumping game for the classic Amiga, built with
[ACE (Amiga C Engine)](https://github.com/AmigaPorts/ACE). The hill is drawn
as real-time blitter vectors (line + area fill), the jumper is a vector
figure on hardware sprites, the scenery is masked bitmap objects.

Target: Amiga 500, 68000 7 MHz, Kickstart 1.3, 1 MB chip RAM (ECS Agnus).

**Status: full game playable** - plan and progress: `docs/PLAN.md`.

## Game modes

- **Career** - 16 seasons from winter 2000/01 (Małysz, Schmitt, Hannawald,
  Ahonen...; later stars debut in their real seasons), from the Continental Cup at 17 to the World
  Cup, Four Hills Tour, World Championships (odd seasons), Ski Flying
  World Championships (even seasons), Olympics (every 4th season), team
  events, training, equipment, wax, money, sponsors, random events and
  post-jump TV interviews. Two alternating save files.
- **Single competition** - one hill or a tour of up to four, with
  qualification, final round of 30 and wind compensation; skip ahead or
  watch the best jumpers in 3D.
- **Team competition** - 8-12 nations x 4 jumpers.
- **Training** - any hill, gate and wind (direction, strength, gusts),
  indicators switchable.
- **Replay studio** - watch / save / delete jump replays.
- **Records**, **Options** (language PL / EN / DE, game speed, sound).

In competitions the timing bars and the balance gauge are hidden; wait
for the green start light and go within 10 seconds.

## Controls (mouse in port 1)

| Phase | Action |
|---|---|
| Gate | left button: go |
| Takeoff | left + right button together at the table edge (one button = weaker jump) |
| Flight | move the mouse forward/back to balance the body angle |
| Landing | left or right button = telemark (that leg in front), both at once = two-footed |
| any | F5 / F6 game speed slower / faster (default 70 %, `GAME_SPEED_DEFAULT` in jumper.h) |
| any | ESC leaves the jump (back to the menu) |
| replay | P pause, right arrow step, R restart, F3 slow motion |
| results | S saves the replay |

## Build (Linux host, Bartman GCC)

ACE is a git submodule (`game/deps/ace`, pinned):

```sh
git clone --recurse-submodules https://github.com/mirq/ASJ   # or: git submodule update --init
```

The full-game plan and its progress: `docs/PLAN.md` (agents: `AGENTS.md`).

```sh
# host asset tools (once, after cloning or an ACE update)
cmake -S game/deps/ace/tools -B game/deps/ace/tools/build -DCMAKE_BUILD_TYPE=Release
cmake --build game/deps/ace/tools/build -j 8

# game
cmake -B game-build -S game \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/AmigaCMakeCrossToolchains/m68k-bartman.cmake \
  -DVSCODE_AMIGA_EXTENSION_PATH=$HOME/.vscode/extensions/bartmanabyss.amiga-debug-1.8.2 \
  -DM68K_CPU=68000
cmake --build game-build -j 8
```

Output: `game-build/dist/` with `asj.exe` + `data/`.

## Generated data (never hand-edit)

- `python3 tools/make_hill.py` — hill profile -> `game/src/hill_data.c`
- `python3 tools/make_tables.py` — trig tables -> `game/src/trig_data.c`
- `python3 tools/make_art.py` — landscape panorama (and later objects) -> `game/res/`
- `python3 tools/make_font.py` — fonts with Latin-2 capitals -> `game/res/font_*`
- `python3 tools/make_lang.py` — PL / EN / DE tables -> `game/res/lang`, `game/src/lang_keys.h`
- `python3 tools/make_sfx.py` — sound effects -> `game/res/sfx`
- `python3 tools/make_data.py` — roster + venues -> `roster_data.c`, `calendar_data.c`
- `tools/make_ai_model.sh` — rival distance table -> `ai_model_data.c`

## Release

`tools/dist.sh` -> `dist/ASJ`, `asj.lha`, `asj.zip`, bootable `asj.adf`
(boot test: `EMU_CONFIG=tools/a500-adf.fs-uae tools/emu.sh start`).

## Testing

- Host tests: `tools/host_sim.sh`, `tools/host_comp.sh`, `tools/host_career.sh`,
  `tools/host_replay.sh`, `python3 tools/ribbon_check.py` (all print ALL OK)
- `tools/emu.sh deploy|start|keys|grab|stop` — FS-UAE (A500, 1 MB chip,
  Kick 1.3) inside a nested Xephyr display (default `:9`).

## Credits

- ACE Amiga C Engine (MPL-2.0); blitter line routine after Cahir's blt-line.c
- Silkscreen font — from the ACE showcase assets
