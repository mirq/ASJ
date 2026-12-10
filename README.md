# ASJ — vector ski jumping for the Amiga 500

An original ski-jumping game for the classic Amiga, built with
[ACE (Amiga C Engine)](https://github.com/AmigaPorts/ACE). The hill is drawn
as real-time blitter vectors (line + area fill), the jumper is a vector
figure on hardware sprites, the scenery is masked bitmap objects.

Target: Amiga 500, 68000 7 MHz, Kickstart 1.3, 1 MB chip RAM (ECS Agnus).

**Status: proof of concept in progress** (see `ai-agent-instructions.md`).

## Controls (mouse in port 1)

| Phase | Action |
|---|---|
| Gate | left button: go |
| Takeoff | left + right button together at the table edge (one button = weaker jump) |
| Flight | move the mouse forward/back to balance the body angle |
| Landing | left or right button = telemark (that leg in front), both at once = two-footed |
| any | F5 / F6 game speed slower / faster (default 70 %, `GAME_SPEED_DEFAULT` in jumper.h) |
| any | ESC quits |

## Build (Linux host, Bartman GCC)

ACE is a git submodule (`game/deps/ace`, pinned):

```sh
git clone --recurse-submodules https://github.com/mirq/ASJ   # or: git submodule update --init
```

The full-game plan and its progress: `docs/PLAN.md` (agents: `AGENTS.md`).

```sh
# host asset tools (once, after an ACE update; any ACE checkout works)
cmake -S /home/mirek/ace/ACE/tools -B /home/mirek/ace/ACE/tools/build -DCMAKE_BUILD_TYPE=Release
cmake --build /home/mirek/ace/ACE/tools/build -j 8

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

## Testing

- `tools/emu.sh deploy|start|keys|grab|stop` — FS-UAE (A500, 1 MB chip,
  Kick 1.3) inside a nested Xephyr display (default `:9`).

## Credits

- ACE Amiga C Engine (MPL-2.0); blitter line routine after Cahir's blt-line.c
- Silkscreen font — from the ACE showcase assets
