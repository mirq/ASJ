#!/bin/sh
# ASJ release: dist/ASJ (exe + data + README), dist/asj.lha, dist/asj.zip
# and a bootable floppy dist/asj.adf (OFS, Kickstart 1.3 bootblock).
# Run after a Release build: cmake --build game-build
# Needs lha, zip and xdftool (pip install amitools).
set -e
cd "$(dirname "$0")/.."
OUT=dist
DIR=$OUT/ASJ
ADF_MAX=860000   # OFS DD floppy: ~837 KB of file space after metadata

[ -f game-build/asj.exe ] || { echo "build first: cmake --build game-build"; exit 1; }
rm -rf "$OUT"
mkdir -p "$DIR"
cp game-build/asj.exe "$DIR/"
cp -r game-build/data "$DIR/"
# the build may leave files that are not part of the game any more
rm -f "$DIR/data/silkscreen.fnt"
cat >"$DIR/README-INSTALL.txt" <<'TXT'
ASJ - ski jumping for the Amiga (fan project)

Requirements: Amiga 500/600/1200 (OCS/ECS/AGA), 1 MB chip RAM; an
accelerated machine (68020+ and fast RAM) is recommended for 25 fps.

Hard disk: copy the ASJ drawer anywhere and start asj.exe from it (the
game loads data/ from the current directory; saves, records and replays
are written next to it).
Floppy: boot asj.adf (keep it write-enabled for saves and replays).

Controls: mouse in port 1 - left button start, both buttons takeoff,
move the mouse forward/back to balance, one button telemark / both
two-footed landing. Esc leaves a jump. Keys: Z/X = buttons, Q/A or the
joystick in port 2 = balance, F5/F6 game speed.

PL: Skoki narciarskie na Amigę. Uruchom asj.exe z katalogu ASJ albo
    zbootuj asj.adf (dyskietka bez zabezpieczenia - zapisy kariery).
DE: Skispringen für den Amiga. asj.exe aus der ASJ-Schublade starten
    oder asj.adf booten (Diskette nicht schreibschützen - Spielstände).
TXT
SIZE=$(du -sb "$DIR" | cut -f1)
echo "dist size: $SIZE bytes"
if [ "$SIZE" -gt "$ADF_MAX" ]; then
	echo "too big for a floppy (max $ADF_MAX)"
	exit 1
fi
(cd "$OUT" && lha -aq asj.lha ASJ >/dev/null && zip -qr asj.zip ASJ)
tools/make_adf.sh "$DIR" "$OUT/asj.adf" >/dev/null
ls -la "$OUT"
