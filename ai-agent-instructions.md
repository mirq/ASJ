# AI Agent Instructions — ASJ (ACE vector ski jumping)

Project-specific findings. Read the `ace-dev` skill first; where this file
disagrees with it, this file wins. Layout, build and test rig are copied
from `~/amiga-xahball` (see its ai-agent-instructions.md for the general
ACE lessons).

## 0. CURRENT VIEW

**Test target (2026-11-11):** FS-UAE A500 OCS/ECS + 68030 @ 50 MHz + 8 MB fast
(`tools/a500-xephyr.fs-uae`, cpu_multiplier 14; measured 2 frames/loop = 25 fps on inrun, flight and outrun, R 400-470 lines, P3+P1 fills ~180 of them); the exe is still a 68000 build.
**Take-off split:** the hill data has two x = 0 vertices (table edge, knoll
under it). When both deck and landing hill are in the window the ribbon is
split there: landing hill + banks + buildings fill P2 even-odd as usual; the
deck ribbon + deck face + pillars (`SM_DECK`) go through `vecFillPolyCover`
(fill in the edge buffer, OR into P2, AND-NOT out of P1, clear) so the deck
covers the knoll instead of XOR-cancelling it. Banks start at x = 6 m and grow
over 20 m (`BANK_X0`, `BANK_RAMP`). Box end faces are P2 only (a P1 end face
leaves a P1+P2+P3 seam). Palette 14/15 = yellow 0xEB2 (fences over the banks,
K/HS lines, banners, crowd).: fake-3D chase camera (2026-11-11) - read this first

The oblique 2.5D side view (sections 3, 4 heightfield parts, 5b plane alias,
7b width copper, 7c lean levels) is REPLACED. Those sections stay as
history; where they disagree with this one, this one wins.

- **Camera** (`camera.c/.h`): beside the jumper, follows his smoothed
  travel direction. Framing set with the user 2026-12-09: back 0, up
  2.35 m, side 9 m, look 1.6 m ahead (~80 deg off the travel direction,
  near side view so the body / ski angle reads), no roll. Was 0.5 / 3 /
  11.5 / 4.5 (66 deg). `tools/proto_chase.py` mirrors it (CAM_* constants)
  and the figure's fixed view must match it: jumper_gfx.c VIEW_* (yaw 80,
  pitch -14.4) + JGFX_SCALE 1.215, tools/proto_jumper.py YAW / PITCH.
- **Jumper shape** (user's layered sketch `Untitled.xcf`, 2026-12-09):
  flight pose straight legs 10 deg over the skis, torso -5 deg (flat, over
  both legs), head tilted -10 deg (HEAD_TILT), arms straight back (180).
  Skis bound at 1/3 (front 22.5 / back 11.5 px), V also splayed in the
  side plane (2/3 of the spread: near tip down, far tip up) - the yaw
  alone was invisible from the side camera. Binding at sprite (26, 38).
  Measure new sketches per layer (PCA angle / length / thickness) and
  scale by the near leg; preview with tools/proto_jumper.py first.
- **Jumper colours** (SUPERSEDED 2026-12-10: lime / blue / red, see 0e) (3 sprite colours, user 2026-12-09): colour 1 blue
  0x36D = helmet, arms, gloves, skis; colour 2 purple 0x93C = torso;
  colour 3 red 0xD31 = both legs. A 4th colour (e.g. navy skis) needs
  attached sprites (8 channels, 4bpp work bitmap, 2x cache chip RAM).
- **Balance input** (input.c): mouse counts go into a pool, each physics
  step takes 1/4 of it (max 2 deg/step), pool dropped outside the flight.
  Mouse forward / joystick port 2 up (= arrow up in FS-UAE, ACE JOY1) / Q
  = lean back (nose up); the reverse felt inverted to the user. Held keys
  add 7 turn units (~0.6 deg) per STEP. Host check: a bang-bang
  player with 0.3 s reaction balances K75..K250 at 7; 14 overshoots, 1.2
  deg/step tipped him over in 0.5 s. FS-UAE configs grab the mouse on a
  click (automatic_input_grab = 1; release: middle button / F12+G) -
  without a grab mouse motion never reaches the game.
- **HUD meter** (hud.c `hudSetMeter`, jump.c `meterCompute`) in the MID
  text slot: inrun = time to the edge (1 s bar, orange = perfect push
  <= 1 m, dim = >= half push); flight = angle of attack vs 30 deg (2 px/deg,
  now the sprite gauge, see below); from 1 s before touchdown = time to
  touchdown (orange 0.15-0.35 s: host check, all hills = full-distance
  telemark; earlier costs 1-3 m). Line 2 shows the cue / takeoff verdict.
- **Landing buttons** (user 2026-12-09): ONE button (L or R) = telemark,
  that leg in front; both, the second within BOTH_WINDOW (4 steps) =
  two-footed. No second press for the telemark any more.
- **No mid-flight fall** (user 2026-12-09): angle of attack clamped to
  2..58 deg after the first 12 flight steps; bad balance costs distance +
  style, only the landing can fall. host_sim check "no balancing" =
  shorter (a FALL there = touched down before K/2, where the bot never
  presses the landing button).
- **Flight start / difficulty** (user: perfect position after the jump,
  harder to hold): the first 12 flight steps snap the body to alpha = 30
  deg (6 deg/step), no lean / drift there. Then INST_DIV 50 and gusts
  GUST_16 16, in 1/16 turn units with the remainder carried
  (pJ->wDriftAcc). LAND_ROTATE 4 deg/step (2 could not land a badly
  balanced flight). Gates re-tuned (--write-gates); host check "average
  near K" floor 0.80 K. Host bang-bang key player (7 units/step, 0.1-0.3 s
  reaction) balances K75..K250 within 4-12 deg.
- **Game speed** (jumper.h GAME_SPEED_DEFAULT 70 %, F5 / F6 in 10 % steps,
  30..100): one step is still 1/50 s real time, the world advances
  jumperStepDt() = 0.02 s x speed. Step-counted things (pose blends, late
  takeoff, landing posture, lean per step) keep their real-time length;
  the instability / gusts are scaled with the speed (world motion). HUD
  meters convert to REAL seconds (inrun px/m from speed x game speed,
  landing time / game speed). host_sim runs at the default speed - re-run
  --write-gates after changing GAME_SPEED_DEFAULT.
- **Balance gauge**: hardware sprite 4 (colours 25..27) at the right edge
  (x 298, y 60, 96 px), jumper_gfx.c jumperGfxSetGauge, called every loop.
  2.5 px/deg, needle follows the hand (mouse forward = nose up =
  needle up). The HUD meter is only for the timing bars (takeoff,
  landing, telemark).
- **Shadow** (render.c drawShadow): filled silhouette (V-skis + body in
  flight, parallel skis on the ground), sun straight down, last pass of
  the frame: `vecFillPolyCover` into P1 masked by ~P3 (objects stay in
  front; a P3 mark under P1+P2 would turn yellow). Colour = bank 6/7.
- Camera space = WORD 1/32 m, basis Q14 WORDs: a point = 8 `muls.w`,
  derived points (`cameraOffsetX/Y/Z`) 2-3, projection 2 `divs.w`
  (`camDivCoord` clamps to +-8000 px so the quotient fits).
- **Skis steady**: the jumper's screen angle = projection of binding + a
  point 1 m along the skis (jump.c), so the figure follows the camera
  pitch instead of the flight path.
- **Plane contract** (index = P3 P2 P1 P0):

| Plane | Content |
|---|---|
| P0 | mountains panorama, strip bottom on the horizon row (landscape.c) |
| P1 | snow on the trees' branches |
| P2 | track ribbon + inrun deck face + pillars (one polygon fill) |
| P3 | deck face + pillars (fill, also clears last frame's P3), trees, fences, posts, marks, shadow |

  Colours: 0..3 copper bands (sky / mountains / hillside, ALL snow below the
  horizon - the ground costs no fill), 4..7 track 0xFFF, 8/9 pine body and
  fences, 10/11 tree snow (also the results panel text), 12..15 slate.
- **Copper**: per line WAIT + 2 slots (colours 0/1 -> snow on the horizon
  row), per 8-line band 4 colour MOVEs rewritten every frame from
  precomputed gradient tables (`renderCopperUpdate`, after
  viewProcessManagers).
- **Polygon fill** (`vecFillPolyBegin/Add/Run`): several polygons in one
  edge buffer, even-odd; a shared edge cancels (deck face merges with the
  ribbon). Parts left of the screen are DROPPED, parts right of it go onto
  the last column (the fill runs right to left). Band = union(rows the page
  may hold, new rows).
- **Visible window**: the ribbon is built only from the vertex nearest
  the camera outwards to the first vertex off each screen side
  (`screenSide`, 5 muls). Before: 44 vertices / 2100 lines on the inrun.
- Trees: own snowy pines (`tools/make_art.py` -> trees.png, 16 sizes area-sampled
  from ONE master tree so frame switches don't pop; far-side trees are kept out
  of the zone in front of the tower/stands (`treeBlocked`) and stand BANK_H up
  beyond the bank,
  `trees_data.h`), placed per hill with a fixed seed (`placeTrees`), ground
  height cached per tree. Near side: P3 |= body, P1 |= snow, P2 &= ~body;
  far side: OR under ~P2 (hidden by the track / deck).
- Results panel: P3 = 1, P0..P2 = 0 (colour 8), text colour 10.

- **Jumper figure** (jumper_gfx.c): a 3D skeleton (separate left/right
  legs and arms, V-skis) seen from a FIXED side view (yaw 66, pitch -15),
  limbs depth-sorted and drawn with overwrite (OR/ERASE line per plane).
  Tune poses in `tools/proto_jumper.py` first (same maths). Telemark lead
  leg = the first landing button (L = left). Cache 160 slots keyed by
  screen-angle bucket / lean / split / pose.
- **Falls**: `tools/make_falls.py` simulates a Verlet ragdoll on a 36 deg
  slope (FORWARD / BACKWARD / SLIDE, skis come off) -> `falls_data.c`,
  25 frames/s, played once the fallen jumper is on the snow (jump.c picks
  the variant from ski-vs-slope angle and impact). Live render per frame.
- **F3** = debug slow motion (physics 1/4) for checking animations.
- **Hill extras** (render.c buildBanks / buildBuildings): cut-in bank on
  the far side (P1+P2 = colour 6/7), red K/HS lines + fence banners + crowd
  dots (P1+P2+P3 = 14/15), judges' tower / stands / start cabin as boxes
  (front P2+P3, window slots = P3 holes, top P2, end face P1+P2). Structure
  polygons carry a plane mask; P2, P3 and P1 each get one polygon fill pass
  (P3/P1 passes also clear last frame's objects: fill over the polygon
  rows, D-only clear for the rest).
- Panorama (make_art.py): clouds in the top rows + valley villages; the
  copper colour 1 gradient makes the strip top white (snow caps, clouds).

**Measured (FS-UAE A500, K120, beam lines, 313 per frame):**
- One projected point ~2.5-3 lines, a mark across the track ~20, a tree
  candidate ~5, a P3 structure fill ~350 (inrun).
- Plain C is already clean (no libgcc in hot paths - check with
  m68k-amiga-elf-objdump). `__mulsi3/__divsi3` hide in `(LONG)a*b/c` clip
  code and `UWORD*WORD` address maths: use `fixMulDivS16`, `fixMulU16`.
- With full scenery + banks/buildings the loop is 5 frames on the inrun
  and 7-9 in flight (~6 fps): the P1/P3/P2 polygon passes ~400, ribbon +
  structures ~370, fences ~200, marks ~300. Earlier (trees only) 4-5; without trees/structures the inrun ran
  2 frames. The prototype's cost model was ~3x optimistic.
- `beamNow()/beamSince()` (game.h) do not wrap at a frame: the old
  ray-row deltas read 300-line sections as tiny numbers.
- F1 line: R render, T loop, F frames/loop, Q = ribbon / polygon+structures
  / trees / P3 fill+feet / fences / marks / shadow / ribbon vertices.

## 0b. Rendering fixes 2026-12-09 (user-reported, all verified in FS-UAE)

- **Frustum clipping** (render.c clipFrustum / clipSegment): polygons AND
  lines are clipped in camera space against the near plane plus a guard
  band (|x| <= 1.6 z, |y| <= 1.4 z) before projection. Near-plane-only
  clipping let points project to +-32000 px and fixMulDivS16 (16-bit) in
  the edge clipping overflowed. Lines with one end behind the camera
  (marks, fences) used to vanish - "marks disappear near the landing".
- **Near-plane cut must not be rounded inside out**: planeCut sets z =
  CAM_NEAR exactly for the near plane; rounding gave CAM_NEAR - 1,
  cameraProject rejected it and the caller kept STALE screen points (the
  white track vanished on the outrun, the stands lost P2 = green). Callers
  now drop a polygon if a projection fails. planeCut is direction
  independent (shared edges must cancel pixel-exactly in the XOR fill).
- **Curved strips + near plane**: clipping a whole non-flat strip at the
  near plane joins the two cut points with a straight chord that can run
  across the screen (camera inside the 26-34 m wide track). addStrip: the
  segments reaching behind the near plane go in as single flat quads, the
  rest as one polygon. Guard-plane cuts lie off the screen and cannot flip
  the even-odd fill; only the near plane needs this.
- Host harness that runs the SAME ribbon / clip / edge code with a
  software XOR fill over every physics step of a bot jump: see
  `python3 tools/ribbon_check.py` - "bad frames: 0" on all hills
  after the fixes (281 on K120 before).
- **Inrun pillars** are teeth of the deck face polygon (buildDeckFace): one
  polygon, pillars in the face plane. Separate quads overlapped the face
  and each other in the even-odd fill (holes, odd shapes).
- **Stands**: seating quad + a P2 end-face wedge on the camera side.
- **Border bars**: OCS shows colour 0 in the border; the copper now sets
  colour 0 = row sky / snow only between COP_EDGE_L 0x40 and COP_EDGE_R
  0xDC on every game line (border = HUD background 0x112). Measured on
  pure colour 0 rows (colour 1 rows hide the error!): 3 px dark inside the
  picture's sky at both edges, 0 border pixels. Copper waits step 4 px.
  The line-255 edge WAIT doubles as the PAL wrap wait (a second WAIT 255
  after it hung the copper and lost the HUD).
- **Results panel**: jumper sprite rows above the panel bottom are blanked
  while it shows (jumperGfxSetPanelClip) - he stands behind it.
- **K / HS lines red**: palette 14/15 = 0xE33 (also banners, crowd);
  fence rails / posts now ERASE P1 (projectLineEx) so they stay slate /
  pine over the banks instead of turning red.
- Cost (68030 test config, full scene): flight 17-25 fps (R 550-630),
  P3/P1 fills 160-320 lines are the biggest pass; marks now draw full
  length near the camera (up to 90 lines), the masked shadow ~30.

## 0c. Round 2 fixes 2026-12-09 (verified in FS-UAE + host tests)

- **HUD copper timing**: ACE's HUD simplebuffer block (14 cmds) WAITs at
  hpos ~0xD8 of the last game line and needs that time to load the HUD
  plane pointers before its first fetch. A right-edge WAIT/MOVE (0xDC) on
  that line delayed it: the HUD's plane-4 pointer came late and plane 3
  showed shifted HUD bytes (green specks, flickering). The last game line
  has no right-edge switch; its colour 0 is the border colour instead.
  Diagnosed with a probe that scanned HUD planes 2/3 (always clean) - so
  it was the display pointers, not memory.
- **Telemark timing**: TELEMARK_PREP_MIN 10 steps (0.2 s) between the
  landing button and the touchdown, else two-footed. Host check: telemark
  + full distance when pressed 0.25-0.45 s before touchdown on all hills
  (= the HUD landing meter's orange zone).
- **Takeoff**: POSE_TAKEOFF is a forward-low extension (42/52/22/200; the
  old 66/88/40 stood upright in the air), flight pose blend from step 4,
  body eases into the flight position (1/4 of the rest per step, max 3
  deg, 16 steps).
- **Smooth position**: LEAN_STEP 3 deg, LEAN_LEVELS 6 (cache key: lean 4
  bits at 9..12, pose 3 bits at 13..15); beyond +-18 deg of attack error
  the skis turn too (was frozen). Host check with held keys: largest
  change of the shown body angle per frame 5.7 -> 2.8 deg.
- **Landing animation**: pose blends eased (smoothstep table in
  jumperPoseBlend) and shown in 8 steps (was 4); POSE_ABSORB = deep
  telemark absorb (rear leg kneels), rate 3, rise at step 10.
- **Inputs during F3 slow motion**: a button press in a loop without a
  physics step is kept for the next step (s_ubPendingPress) - the landing
  press was lost and the jump "fell".
- **Stands**: the front edge IS the bank's outer top edge (same ribbon
  vertices + same offsets as buildBanks, full-size bank only), so the
  shared edge cancels pixel-exactly in the P2 even-odd fill: it stands on
  the bank (a 4 m gap + 0.5 m lift looked like levitation). Seating rises
  12 m back / 7 m up; crowd rows along it; white end wedge on the camera
  side. Outside the ribbon window (the stand is high and set back, so it
  shows before the track there does) its front points come from the hill
  data every 10 m; it is built within 200 m of the camera (it used to pop
  in when the ribbon reached it).
- **Trees near the track**: lateral spread up to 28 m beyond the edge
  zone (was 90: the far ones sat on the horizon and scrolled slowly, as if
  stuck at the top of the screen). Popping (found by recording F3 slow
  motion frames and tracking pine-green blobs, scratch tree_pops.py):
  trees are clipped at the screen sides through the hidden 16 px margins
  (2-word blit at a side, the cut part always lands in a margin word);
  candidates around the camera x +-130 m (not the ribbon window, the far
  side shows a wider x range), up to 120 m deep, 12 drawn; no horizon cut.
- **Uphill hillside** (addHillside): the far-side terrain where it rises
  above eye level, strips from the bank / track-far boundary to 800 m,
  cut at eye level, ORed into P1 where P2 is clear (cover pass, mask P2).
  P1 above the horizon = copper snow colour, so the trees up the hill
  behind the camera stand on snow instead of hanging in the sky. Trees,
  tree feet and pillar feet clear P1 under their dark parts (else white).
- **Tree feet**: drawTreeFoot - 3 short P3 strokes at the foot along the
  slope, stretched downhill. Beyond the bank there is no drawn ground,
  only horizontal copper bands, so the trees looked like floating.

## 0d. Round 3 fixes 2026-12-09 (from a 1-per-second frame recording)

How to record: `tools/emu.sh start`, `tools/emu.sh keys F2` (bot), then
`tools/emu.sh grab` in a loop once per second (~every 50th PAL frame).
The desktop FS-UAE window can be covered by other windows, so don't
screen-grab it; use the Xephyr test instance.

- **Dark notches at the screen sides** wherever the sky (colour 0) reached
  an edge. The copper turns colour 0 into the sky 3 px inside the picture
  and back to the border ~5 px before the right edge. Fix: `jump.c` trims
  the display window to exactly those points (`DIW_TRIM_L 3`,
  `DIW_TRIM_R 5` in game.h). DIWSTRT/DIWSTOP are write-only: write the full
  value. The picture is now 312 px wide.
- **Row 0's left switch was 16-40 px late.** ACE's bitplane-pointer block
  ends in row 0, and band 0's colour MOVEs pushed the edge WAIT past 0x40.
  Fixes: band moves only carry colours 1..3 (`COP_BAND_MOVES 3`; colour 0
  is already the border there). Band 0's moves sit in the vertical blank
  (`COP_BAND0`, before the game SB block). Row 0's horizon slots come after
  its edge switch.
- **Far-tree foot shadows lay across the inrun deck.** They are blitter lines
  with no P2 mask. Fix: `drawTreeFoot` reads P2 at the foot and at both ends
  of the longest stroke, and skips the foot if any of them is set.
- **Outrun: bank ended in a slanted cap mid-screen.** `screenSide()`'s window
  margin is now `half width + BANK_W + 2 m`, not 8 m: the bank's outer edge
  is deeper and projects nearer the centre. Cost: about 1 fps in flight
  (16.3-17.3 -> 15-16.6 fps on the 68030 config).
- **Hillside strip** gets one flat vertex `HILLSIDE_EXT` (400 m) beyond each
  ribbon window end (towards the horizon the screen spans far more x).

## 0e. Gate, adverts, triple buffering 2026-12-09 (verified in FS-UAE + host tests)

- **Start gate** (`render.c` addGate / drawGate): a red START board (struct
  polygon P1|P2|P3, `SM_DECK`) facing the camera on the far deck edge,
  2.1-2.8 m above the gate (`g_pHillGateS`, same inrun table as the jumper).
  Posts on both deck edges, plus cross beams at the top (P3 lines that
  erase P1). The side camera looks across the track, so a board spanning the
  track's width would be seen edge-on; that's why the board runs along it.
- **Fan-area adverts** (`addStandBoards`): up to 5 boards on the lowest strip
  of the stand seating (`ADV_T0`..`ADV_T1` of its depth). Crowd rows moved
  to 0.34..0.94. Board points are lerped on the stand's own sample points,
  so they lie exactly inside the stand polygon. A red board is SM_P1
  (P1+P2+P3); a white board is SM_P3, which XORs a hole into the stand's
  P3 (P2 = white). Text is a 1bpp word from `adverts_data.h`
  (`tools/make_adverts.py`: HUD font glyphs, x1 / x2, invented brand
  names). The CPU ORs or clears it after the fills (`drawBoardTexts`): red
  board = white text (P1, P3 cleared), white board = dark text (P3 set,
  rows go into the P3 band). Boards are skipped unless the stand is on the
  SCREEN, not just inside the guard band; off-screen they cost 25-45 CPU
  lines.
- **Stand x range** is snapped to the nearest hill render vertices
  (`standRange`), so its ends are always sample points.
- **Triple buffering**: page 2 is our own bitmap, and `renderPresent()` writes
  the rendered page's plane pointers into the back copper list (COP_GAME_SB
  + 6..). jump.c only waits until a vblank has passed since the last
  `copProcessBlocks`, then presents and renders on into the third page.
  Measured: inrun 25 fps, flight 18-23.5 (was 16.3-17.3), landing / stands
  17.6-19.6 (was 15-16.3). Bands and landscape state are per page (3);
  results draw into all 3 pages (`renderGetPage`).
- **vecFillPolyCover** blits only the word columns its edges touch (it ORs,
  so this is exact): the uphill hillside cover went from 80-110 to ~10-60
  lines on the landing hill.
- The P1 band only grows by lines that SET P1 (`s_wP1Top/Bottom`). P3-only
  lines (meter lines, rails, posts) only erase P1.
- Measured and rejected: per-16-row x-limits for the P1 / P3 fills (only
  20-30% fewer words, risky). The fills and lines are the real work, and
  there is little static data to precalculate.
- `tools/ribbon_check.py` cuts render.c at '// Triple buffering
  (2026-12-09)' and declares `s_wEdgeMinX/MaxX` (vecfill addEdge).

- **Trees cut in half** (user 2026-12-09, behind the inrun and next to the
  stands), fixed at placement, so nothing pops at run time:
  `treeDeckOffset` keeps a far tree under the inrun (x < 4 m) only if it
  lies wholly below the deck's screen band (top tan > 0.58) or wholly above
  it (base tan < 0.17). Otherwise it is pushed out sideways until it shows
  above the deck (at most 100 m), or dropped. The test does not depend on
  where the camera is along the inrun: the slope term cancels.
  `treeBlocked`: no far trees at all for x in HS..HS + 100 m (stands, plus
  ~25 m past their ends, where they cover trees seen obliquely) or around
  the judges' tower (fTx - 14..fTx + 19 m).
  Trees partly hidden by a pillar are real occlusion and were left alone.

- **Half tree at the right screen edge** (user screenshot 2026-12-10): in
  drawTree's right-side 2-word path, ALWM was 0xFFFF. The unmasked 2nd
  source word carried its shifted-out bits (BLTAOLD) into the next row's
  first word, which drew a copy of the tree's right half at screen x 304.
  Now ALWM = 0; those bits only belonged in the hidden margin word.
- **Sponsor boards** (user 2026-12-10): 4 boards, `s_pAdvStyle`. RED BULL =
  white board with red text (text sets P1 + P3, rows go into both bands);
  BIEDRONKA = red board with white text; MANNER = white board with a pink
  32 px sprite panel; VIESSMANN = white board with red text. Words come from
  tools/make_adverts.py. There is no pink in the playfield palette, so the
  pink panel is sprites 6 + 7 (colours 29 = 0xF59 pink, 30 = white).
  renderFrameEnd fills `g_sAdSprite`, and jump.c calls `jumperGfxSetAdBoard`
  every loop (double-buffered like the jumper). It is hidden outside the
  game rows and behind the results panel.

- **Start bench** (user 2026-12-10): POSE_SIT at the gate (jumper.c init;
  pose table + proto_jumper.py 'sit'); the start blends it into the crouch.
  POSE_COUNT is 9 now, so the cache key packs pose * 3 + split into bits
  11..15. The brown plank (no brown in the playfield palette) is drawn with
  sprites 6/7, colour 31 = 0x852, when the pink panel is off (the gate and
  the stands are never on screen together). render.c setPlank projects a
  0.3 m deep board (+-1.2 m across the track) plus 2 feet;
  jumperGfxSetPlank / plankDraw fill the quad and draw the legs.
- **Sponsor names follow their board's slope**: drawBoardTexts shears the
  word per column by the board's screen slope (Q8, from the mid-line ends
  sL / sR). Level text ran off sloped boards, and red text vanished on the
  next red board. The pink panel is sheared the same way in its sprite
  canvas (AD_ROWS 40, tight extents for the on-screen checks). RED BULL =
  BOARD_BLUE (P3 hole + P1 = P1+P2 blue-grey) with red text.
- **Flight shows level at the optimum** (user 2026-12-10): jump.c
  s_wFlightTilt is a display-only tilt, eased (1/4 per loop) towards
  FLIGHT_LEVEL_ANGLE (-1 deg, where the flight figure's feet-to-head line
  is level in proto_jumper.py) + the ski part of the error, while the flight
  pose is settled; 0 otherwise. Physics and shadow are unchanged. Flight
  prewarm range is -12..+24 deg.
- **Late one-button landing = fall** (user 2026-12-10): touchdown() makes a
  telemark pressed < TELEMARK_PREP_MIN (10 steps, 0.2 s) before the snow a
  FALL (it used to pass as two-footed). Both buttons late stay two-footed.
  host_sim checks "late one button" / "late both".
- **Jumper colours** (user 2026-12-10): slot 1 = lime 0x9E2 (skis, arms,
  gloves; JCOL_GEAR), slot 2 = blue 0x36D (torso), slot 3 = red 0xD31 (legs
  and the head). The far leg checker is now red / blue.
- **Telemark legs** (user 2026-12-10, "doesn't look like a telemark"): the rear
  shin lay flat on the ski. Now TELEMARK = shank 95, thigh 160, torso 95,
  rshank 50, rthigh 120; ABSORB = 85 / 175 / 75 / 40 / 125. Angles are relative
  to the ski (~30 deg downhill), so design them in proto_jumper.py.
- **Far leg darker**: limbs with isDither draw plane 0 with a checker line
  texture (BLTBDAT; BLIT_LINE_MODE_OR copies B along the line), so red
  alternates with purple. The phase flips per parallel line.

## 0f. Full-game foundation (phase 0, 2026-12-10) - plan: docs/PLAN.md

- **ACE is a git submodule** (`game/deps/ace`, pinned 5feb792; was a
  symlink to ~/ace/ACE). Its asset tools are looked up INSIDE the
  submodule (`game/deps/ace/tools/bin`): build them once with
  `cmake -S game/deps/ace/tools -B game/deps/ace/tools/build`. After the
  switch an old `game-build` failed with "Unknown CMake command
  CPMAddPackage" (stale CPM cache): configure a fresh build dir.
  `tools/host_sim.sh` uses the submodule by default (ACE_DIR overrides).
- **binio.h**: all game files are big-endian, written / read byte-wise
  (`binPutU16/U32`, `binGetU16/U32`, `binChecksum`). host_sim checks the
  byte layout and the round trip.
- **tJumperMods** (jumper.h): fix16 multipliers for inrun friction, push,
  lift, drag, instability, landing tolerance. `fix16_one` is skipped (not
  multiplied), so neutral mods give the old physics bit for bit (host_sim
  output diffed identical). Set by jumperInit* to neutral; override after.
  Sensitivity (average bot): lift +3% = +1..+10 m; inrun friction -20% =
  +1.4..+4.7 km/h and up to +27 m on K185; push -20% = -5..-15 m. Keep
  equipment / stat ranges SMALL (a few percent).
- **Gust RNG lives in tJumper** (`uwRand`, seeded from the wind as before):
  several jumpers can be simulated side by side and replays stay exact.
- **Jump session** (jump_setup.h, jump.h): `g_sJumpSetup` (hill, gate,
  wind or random wind, free play, assists, control, bot skill, mods, kit,
  name) is read by startJump(); `g_sJumpOutcome` is filled when the
  results panel comes up (isDone). Without a menu the session fills a
  free-play default (jumpSetupDefault). Assists gate the takeoff bar,
  landing bar, balance gauge and cue texts. `jumperGfxSetKit` writes the
  three sprite colours into the palette AND the colour registers (the
  copper only touches 0..3, so they stay).

## 0g. Career / competition logic (phases 4/5/7/8, 2026-12-10) - API: docs/career_api.md

- **Files** (all pure logic, host-buildable, no libc: no struct copies of
  big structs either, they compile to memcpy - use byte loops): `rng`,
  `roster`, `calendar`, `ai_model`, `comp`, `career`, `events`, `interview`,
  `save`. Generated: `roster_data.c` + `calendar_data.c`
  (`python3 tools/make_data.py` from `tools/data/roster.txt` /
  `venues.txt`), `ai_model_data.c` (`tools/make_ai_model.sh`, rerun after ANY
  physics or hill change; `tools/host_sim.sh` fails when it is stale).
  Hills: idx 6 K125 HS140, idx 7 K200 HS240 appended (0..5 unchanged).
  `tools/ribbon_check.py` is stale (needs wind.c / wind.h copied, uses the old
  ~/ace/ACE path and only 6 hills): run a patched copy; 8 hills = 0 bad frames.
- **Skill -> physics** (`aiSkillToMods`): skill 100 = neutral mods (perfect
  bot lands HS-2..HS-4 at the default gate), skill 0 = lift x0.91, push x0.80
  AND inrun friction x1.15 (tied to the push level), landing tolerance x0.85,
  instability x1.3 -> ~0.80-0.83 K on large hills (0.87 K on K95). Lift and
  push alone could not get below 0.88 K without leaving the "few %" range.
  Table result: skill 50 = 0.95 K, skill 80 ~ 1.05 K; wind +-1 m/s = +-5..9 m.
  Frost Arena + 2 m/s headwind makes the perfect bot fall at 264 m (the
  landing zone ends there): the jury lowers the gate 2 m per m/s headwind.
- **Rival jump**: table (bilinear skill x wind) - gate slope x lowered metres
  + N(0, 2..3 % K) + botched takeoff 4-6 % (-8..-15 %) + fall 1-2.5 % (+3 %/m
  past HS) + landing by skill; winners land ~1.00 HS, 30th ~0.94 K in a
  roster field (host_comp). Fall rate on K185/K200 ~2.3-2.6 %.
- **Determinism**: every jump's RNG = hash(comp seed, round, slot), so
  instant sims, watched rivals and replays of the same competition agree; the
  career RNG state is in the save. `compNext` is idempotent until a result is
  applied.
- **Career balance** (host_career, 1020 careers): average human (skill bonus
  0) is called up in season 3-4, WC top-10 from ~season 7 (60-75 % later),
  rank ~9; strong human (+8) called up in 2-3, rank 5-7, ~8 wins; weak (-10)
  called up in 5-6, rank ~22. Rival top-10 mean skill held at ~90 by a
  calibration in `evolveRivals` (rookies alone let the field decay);
  WC tier mean ~71-78. Money 115k / 240k / 400k per career (weak / average /
  strong) vs. 540k for the full shop: tune `s_pPrizeWc`, `s_pShopPrice`.
- **Pitfalls found**: a call-up / relegation resets the season points (a
  tier change leaves the standings empty at the last event: do not assert on
  filled standings); `tCompDef` copies must not use `*a = *b` on the Amiga
  build; the roster has more WC-level names than the 48 WC slots (the tier is
  re-assigned by skill every season, the player does not take a slot).
- **Open**: equipment -> equivalent skill (`careerPlayerSkill`) is a rough
  match to the mods (+1.2 / +1.7 / +0.7 skill per skis / suit / bindings
  level, +3.3 aggressive suit), not measured; the roster is a draft from
  memory (2024/25 field, the user corrects it).


## 0g2. Historical roster (2026-12-10)

- Career season 1 = 2000/01 (`CAREER_START_YEAR` 2000, `START_YEAR` in
  tools/make_data.py). roster.txt lines have optional `| debut | peak`:
  debutants start as `RIVAL_WAITING` and become active in evolveRivals
  for the coming season; real jumpers grow towards `ubPeak` until 28.
  Generated rookies only take FREE / RETIRED slots (never a waiting star).
  CAREER_RIVALS 224 (UBYTE indices in assignTiers: keep <= 255).
- Weak profile in host_career is rarely called up now (the CC field is
  real juniors + rookies); average / strong as before. Re-check after any
  roster skill change.

## 0h. Menus, languages, sound, replays (2026-12-10)

- **States**: STATE_MENU is the base state (ui.c view, screen stack in
  menu.c); STATE_JUMP is PUSHED over it (`menuRunJump`) and pops back on
  ESC or, outside free play, on the click after the results. The jump's
  first push creates view / render / jumper cache (systemUse around the
  file loads, prewarm with the OS off); later pushes only `viewLoad` it.
  `jumpShutdown()` frees it in genericDestroy. The menu view has no
  sprite pointers: `uiLoad` turns sprite DMA off, the jump turns it on.
- **The menu fills `g_sJumpSetup` before every push.** gsJumpCreate used
  to overwrite it with free-play defaults on the first push (the first
  competition jump ran as free play).
- **Fonts** (tools/make_font.py): 9 rows, caps in rows 3..7, accents in
  rows 0..1, ogonek / cedilla in row 8; codes are Latin-2, only capitals
  0xA1..0xDE (font_conv's char count is a byte: keep codes < 253).
  ACE fontGlyphWidth reads pCharOffsets[c + 1]: textSanitize replaces
  any code >= ubChars - 1 or without a glyph (zero-width blit).
- **Languages**: tools/lang/<en|pl|de>/*.txt, English is the master;
  `make_lang.py` checks keys, glyphs and pixel widths (options w=, big,
  wrap, max=, arg=) and writes game/src/lang_keys.h + game/res/lang/*.dat
  (copied to data/ by CMake configure_file). Interview keys are
  contiguous: STR_INT_WIN_Q + situation * 7 + part (screens_talk.c).
- **HUD with the 9-row font**: fields moved up 3 px; the meter clear
  covers rows 0..10 (it overlaps the text cell).
- **Sound**: sfx.c - one-shots alternate channels 0/1, wind loop ch 2,
  ski loop ch 3, started once, silenced by writing AUDxVOL (never
  ptplayerSfxStopOnChannel). The emulator's audio can be checked with
  `parec --monitor-stream=<sink input of OUR fs-uae pid>`.
- **Snow**: sprite 5 as a DMA chain (POS/CTL + 2 rows per flake, fixed
  9-row slots so the chain stays sorted by y). Colour 1 of sprites 4/5
  (0x89A) vanished in the sky - flakes use colour 3 (white).
- **Replays**: the jump records the exact input given to jumperStep each
  step (after the start-light filter) plus the game speed; playback sets
  g_uwGameSpeed per step. Judge notes use the jump's random generator,
  so style can differ in playback; the distance must match (host test).
- **Chip-only machines (stock A500, no fast RAM)**: exe + BSS (~400 KB)
  share the 1 MB with all graphics. With the full-game data the jump view
  failed to allocate (guru 4 on the first jump, then a garbage HUD).
  `g_isLowMem` (game.c, fast RAM < 256 KB): 32-slot jumper cache (160
  normally), jingles / cheer_big / gasp / fall not loaded. Free chip in
  the menu: 230 KB (Options shows CHIP / FAST). Keep big BSS buffers
  shared (one replay file buffer; the playback tReplay doubles as the
  studio's header scratch).
- **fontDrawStr overflows its text bitmap**: the string is rendered into
  the tTextBitMap first; a string wider than that bitmap writes past it
  into chip RAM (corrupted jump bitplanes with a long F1 line). Every
  HUD / results string goes through `textClipWidth` (text.c); ui.c skips
  lines that do not fit the screen.
- **Sprite DMA off leaves a stripe**: a sprite keeps showing its last
  data word on every line - uiLoad clears SPRxCTL / DATA / DATB.
- **ACE disk files**: fileWriteBytes returns the ITEM count of a direct
  fwrite for writes >= 512 bytes and never reports the final flush -
  fileio writes in 256-byte chunks and verifies by reading back.
  Directory calls (dir.c) need the blitter handed to the OS (floppy on
  Kickstart 1.3): fileio wraps them in systemReleaseBlitterToOs.
- **Emulator test tips**: the first key after boot is often lost (send a
  harmless key such as F9 first). `emu.sh grab` silently returns an old
  screenshot if FS-UAE did not take one; the opencode read tool caches by
  path, so write each composite to a NEW file name. Another FS-UAE
  instance (not ours) may run on the desktop - only stop ours.

## 0a. Experiment: hill + jumper only (2026-12-09)

F4 (debug, cycles; F1 shows `M<n> FPS x MIN y`, fps measured over 50-vblank
windows while jumping): 0 full scene locked 25 fps, 1 full uncapped,
2 ribbon + jumper + panorama, 3 ribbon + jumper (panorama frozen). Modes
1-3 run 1 frame/loop. Bare modes skip structures, trees, fences, marks,
shadow, crowd; the split deck still goes through `vecFillPolyCover`.
Stock 68000 config: `EMU_CONFIG=tools/a500-stock.fs-uae tools/emu.sh start`
(at <10 fps quick key taps get lost - hold keys: `f4+ sleep:0.35 f4-`).

K120 bot jump, fps (render lines R):

| Mode | 68030/50 + fast | stock 68000, chip only |
|---|---|---|
| 0 full, locked | 25 (min 24), R 340-480 | inrun 8-9, flight 6-7, R 1300-2000 |
| 1 full, uncapped | 25 (min 23.5): R > 313, still 2 frames | same as 0 |
| 2 hill + jumper + panorama | 47-50 (min 41 at the table) | inrun 18-19, table 15, flight 13-19 |
| 3 hill + jumper | 48-50 (min 37-48) | inrun 18-20, table 15, flight 12-21 |

- 68030: the ribbon build + polygon (Q0+Q1) is 4-7 lines; the frame is
  blitter-bound. Spikes = the table-edge cover pass (Q3 130-280 lines: four
  FULL-WIDTH blits). Hill + jumper fit 50 fps; scenery is what costs 25.
- 68000: Q0 ribbon build 70-100 + Q1 polygon 100-125 lines = CPU geometry
  alone ~2/3 of a frame, before any fill. Live jumper pose renders push a
  loop to 1000+ lines. 25 fps is out of reach even with no scenery.

## 1. Layout & build

```
ASJ/
├── AmigaCMakeCrossToolchains/   # vendored toolchain files (plain copy)
├── game/CMakeLists.txt          # Release default, FIXMATH_NO_OVERFLOW, assets
├── game/deps/ace -> /home/mirek/ace/ACE
├── game/res/                    # silkscreen font, landscape/ (generated)
├── game/src/                    # flat C sources; *_data.c are GENERATED
└── tools/                       # generators, emu rig, ADF/dist scripts
```

- New .c files: re-run `cmake game-build` (GLOB happens at configure).
- No libc on the Bartman toolchain: no `strncmp`, no `printf` - small
  hand-written helpers (jump.c `appendUInt`).
- Emulator: `tools/emu.sh` defaults to display **:9** (`:5` xahball, `:6`
  pool, `:7` is used by other sessions - never kill it). Config
  `tools/a500-xephyr.fs-uae`: A500, `chipset = ecs_agnus`, 1 MB chip, no slow.
  `emu.sh grab` silently falls back to an OLD screenshot if F12+S never
  reached FS-UAE (wrong display) - check the grab is really this game.

## 2. View & palette

- One view, ACE default **global palette** (`TAG_VIEW_GLOBAL_PALETTE` = 1):
  the first viewport's palette is loaded for the whole view, viewports get
  NO per-vport palette and no gap lines. Also one global BPLCON0: the HUD
  viewport must have the same depth as the game viewport (a 2bpp HUD under
  a 4bpp game vport showed garbage - wrong modulo/depth).
- Game viewport 320x224, 4bpp, interleaved, double buffered; bitmap is
  **352 px wide** (`GAME_BM_WIDTH`) with a hidden 16 px margin on both sides:
  `TAG_SIMPLEBUFFER_BOUND_WIDTH 352`, `USE_X_SCROLLING 0`,
  `cameraSetCoord(pCamera, 16, 0)`. Screen x 0 = bitmap x 16.
- HUD viewport 320x32 below it (single buffered). Its colours 0..3 are set
  by a copper block at its first line; sky band 0 restores them at the top.
- Wait with `vPortWaitForEnd(hudGetVPort())` - the LAST viewport. Waiting
  for the game viewport returns while the beam is drawing the HUD, and the
  HUD's text redraw then flickers / vanishes in grabs.
- HUD texts are touched only at the start of the loop (vertical blank).

## 3. Plane contract (game viewport)

| Plane | Content | Rewrite strategy |
|---|---|---|
| P0 | far landscape (1bpp panorama, `landscape.c`) | strip rows copied shifted every frame; rows above = 0, below = 1, only rows that changed for THIS buffer |
| P1 | hill snow (vector fill, `vecfill.c`) | fill blit from the edge buffer overwrites the rows that can differ |
| P2 | hill SIDE FACE: fill below the near edge (oblique view) | same as P1 |
| P3 | objects/structures (planned) | dirty-rect clear per buffer |

Oblique 2.5D view (user's choice over true 3D): the hill profile is the
track centre line; far edge = profile - HILL_DEPTH_PX/2 (P1 fill), near edge
= profile + HILL_DEPTH_PX/2 (P2 fill). Snow surface = P1 only, side face =
P1+P2 (indices 6/7). P2 without P1 never comes from the fills (4/5 free).
Scale 16 px/m (`camera.h`, world->screen is a shift).

Palette: 0 sky (copper gradient per 8 lines), 1 land (copper gradient,
aerial perspective), 2/3 snow surface, 6/7 side face, 4/5 and 8..15 objects.
Jumper = hardware sprites 0..3 (colours 17..19 and 21..23 set equal):
OCS sprites are 16 px wide per channel, 4 channels side by side = 64 px.

## 4. Vector fill (vecfill.c)

- Edge buffer: separate 1-plane chip bitmap, 320 x (224 + 1 guard row).
- One-dot XOR edge lines, drawn top-down; the FIRST (top) pixel of each line
  goes to a dummy chip word (`s_pDummy`). Do not use ACE `blitLinePlane`
  one-dot mode on a 1-plane bitmap: it writes that pixel to
  `Planes[Depth]`, which is not a real plane there.
- Skip-first-pixel makes polyline joints, peaks and valleys come out right
  with XOR; a polygon clipped at the screen top puts its skipped pixel into
  the guard row (edge row = screen row + 1).
- Heightfield fill = area BELOW the curve. Only the RIGHT closing edge is
  drawn (from the curve's right end to the bottom): the fill runs right to
  left and simply ends at column 0, so a left edge is pure cost.
- Fill blit: A = edge buffer, D = display plane, descending, `FILL_OR`;
  then the same lines again in XOR clean the edge buffer (no clear blit).
- Fill band: per buffer the rows the curve spanned last time; rows above both
  old and new curve are empty, rows below both are full -> not blitted.
- Hill render polyline (`make_hill.py` verts): new vertex every 4 deg of
  slope change or 16 m (chord error < 0.5 px at 10 px/m). 1.5 deg gave 86
  verts and ~45 % more frame time for no visible gain.

## 5. Measured cost (FS-UAE A500, beam lines of 312 per frame)

| Scene | Hill only | Hill + landscape |
|---|---|---|
| flat outrun (1-2 edges, band ~2 rows) | 27-37 | ~62 |
| table / knoll (4 edges) | 72 | ~108 |
| full-height 35 deg slope (4-6 edges, 224 rows) | 134-141 | 150-172 |
| worst seen | 150 | 190 |

- Fill throughput ~0.5 beam lines per 320 px row (A->D, 4bpp display DMA).
- Each edge line costs ~4-5 beam lines (draw + XOR erase, incl. CPU setup).
- Blitter-nasty (`DMAF_BLITHOG`) is on during the hill pass.
- Decision pending (after objects + jumper): 50 fps if the full scene fits
  in ~290 lines, else a steady 25 fps. Physics is a fixed 50 Hz step either
  way (`timerGet()` ticks, capped at 3 per loop).

## 5a. Frame rate NOW: locked 25 fps (FRAMES_PER_LOOP 2)

After the variable-width hill, marks and landscape the frame no longer fit
312 lines on a chip-RAM-only 68000 (code runs from chip RAM: every per-row
CPU loop costs 20-40 beam lines). Loops alternating 1/2/3 frames stutter;
a steady 2-frame loop with exactly 2 physics steps does not. The "jerky"
complaints at the first 25 fps were the chasing camera (fixed: camera.c).
The frame is pipelined: renderFrameBegin() draws the hill for state N and
starts the fill blit; physics N -> N+1 runs on the CPU meanwhile;
renderFrameEnd() erases edges, draws marks and the shadow; the sprite is
drawn from the snapshot `s_sShown` (state N), so hill and jumper match.

## 5b. History: the 50 fps work (still useful)

At 16 px/m and ~30 m/s the view moves ~32 px per frame at 25 fps: it
reads as stepping. What got the whole frame under 312 beam lines:
- **Plane alias for the far hill edge**: only the near-edge region is
  filled (P2); the displayed plane 1 points at P2's memory HILL_DEPTH_PX
  rows further on (`renderAliasPlanes`), so the surface band costs nothing.
  The bitmap has HILL_DEPTH_PX extra rows at the bottom for it. Planes 1/2
  cannot be written per pixel by objects/panels: palette 8..15 ignores them.
- **Raw copper list** (game.h `COP_*`): ACE block mode re-merges the WHOLE
  list whenever any block changes - every frame here (page swap, sprite
  pointers) = 52 beam lines. Raw mode: 5. Static parts (sky bands, line-255
  wrap WAIT, HUD palette) are written once into both copper buffers; each
  buffer permanently holds its own page's plane pointers.
- **Jumper figure cache** (jumper_gfx.c): 64 rendered figures keyed by
  pose / split / 2.8 deg angle step, pre-warmed after `systemUnuse()`
  (blitter-heavy work must not run while the OS owns the blitter). A miss or
  a live pose blend costs ~180 lines (one halfway blend figure per change).
- **Landscape strip** is only recopied when its offset changed for that
  buffer (it moves ~1 px every few frames).
- Physics steps = frames the previous loop took, sampled at ONE point
  (after the frame-end wait) - sampling mid-loop gave 3/1 step jitter.
- Debug readout (F1) is off by default; it costs ~30 lines when on.
- Camera is LOCKED to the jumper (camera.c): camera pixel = jumper pixel +
  framing offset pixels; only the offset is eased (1/16 per frame). The old
  chase camera (1/4 of the gap per frame) let the jumper drift on screen,
  worse when a loop ran 2 physics steps ("camera and jumper both move").
- Start of a jump: still camera (`cameraSetStill`, gate left on screen);
  the jumper rides into view and the camera locks on (`cameraLockOn`,
  current offset taken over = no jump) once he reaches the screen middle.
- Camera is snapped to whole pixels in `cameraToScreenX/Y` (each term
  floored separately): with a fractional camera the jumper and the hill
  vertices rounded differently and the jumper wobbled +-1 px on the slope.
- Track marks (render.c `drawMarks`): bars across the track every 5 m
  (10 m wider, K/HS 3 px), positions from make_hill.py. Drawn on P3 with a
  1-word XOR blit (D = A ^ C, mask in BLTADAT, A channel off), erased the
  same way two frames later per page. ACE `blitLinePlane` for these cost
  ~2.5k cycles per call (render went 170 -> 230 lines). Kept 3 px inside
  the band: the render polyline chord deviates from the profile.
- Debug line (F1): R render, T loop body (wraps at 313!), F vblanks per
  loop, P physics, G sprite jumper, H HUD, J lines/copy/sprite regs.
- `fastfix.h` (copied from xahball) is MANDATORY in every module: libfixmath
  fix16_mul = 64-bit __muldi3. With it: physics 86 -> 28 lines (inrun, 2
  steps), sprite jumper 146 -> ~25 lines.
- Bartman GCC turns `(LONG)WORD * WORD` into a __mulsi3 call: use
  `fixMulS16` / `fixDivU16` (fastfix.h) in hot code.
- ACE `blitLinePlane` costs ~2.5k cycles per call (row multiply + full
  setup): jumper_gfx.c has its own line routine (shared registers set once,
  shift-only addressing) and only redraws the figure when the pose or the
  1.4 deg-quantised angle changed.
- HUD texts are rebuilt every 3rd loop (fontDrawStr is slow).

## 6. World & hill

- World: fix16 metres, x right, y UP, origin at the takeoff edge. 10 px/m.
- Angles: WORD turn units, 4096 = 360 deg (`trig.h`), quarter-wave sine
  table + atan table generated by `tools/make_tables.py`.
- `tools/make_hill.py`: hill SET (K50..K250, own names), lengths scaled by
  K (inrun by sqrt(K): speed^2 ~ inrun length). Per hill: inrun table per
  0.5 m of track, terrain heightfield per 0.5 m, landing distance table,
  render vertices incl. the vertical table step, FIS meter value / K points,
  landscape parallax factors. Current hill = `g_pHill` (`hillSelect`);
  the old single-hill names are macros onto it (hill.h).
- Start gates: `tools/host_sim.sh --write-gates` bisects each hill's gate
  so the perfect bot lands at HS - 2 m and writes `game/src/hill_gates.c`.
  Re-run after ANY physics or hill change, then `tools/host_sim.sh` (all
  checks must pass). The inrun is longer than needed for that reason.

## 7. Physics model (jumper.c, tuned in host_sim)

- Flight: lift = KL sin(2a), drag = KD0 + KD1 sin^2(a), per mass, times v^2.
  L/D must stay BELOW the steepest landing slope's glide (~1.15 at a=30):
  with L/D 1.38 the jumper glided past HS on flying hills (366 m on K250).
- Wind acts as a lift factor (WIND_LIFT per m/s headwind). Putting it into
  the relative air velocity raised drag as much as lift: headwind got SHORTER.
- Pitch is unstable around ALPHA_EQ; the player balances it with the mouse.
- Landing: first button arms (skis rotate to the slope by themselves), the
  other button 3..25 steps later = telemark, both at once = two-footed.
  No preparation, hard impact, or skis still far off the slope = fall.
- Bot (jumper_bot.c): takeoff trigger must include one step of travel
  (0.66 m at 120 km/h) or it skips the window on flying hills.

## 7b. Variable surface width (wider at the bottom)

- `renderHillWidth(x)`: HILL_WIDTH_INRUN (20 px) on the inrun, ramps over
  the knoll to HILL_WIDTH_LAND (56), to HILL_WIDTH_MAX (64) after HS.
- Plane 1 (far edge region) = plane 2 memory shifted by the width: the
  copper sets BPL2PT on rows where the width changes, plus anchor rows
  every 16 (game.h COP_LINES: per line WAIT + 2 slots, no-ops otherwise).
  Change rows come from the hill segments (exact for a descending profile;
  rising outrun parts are skipped - constant width there).
- With ONLY the change rows written, frames with few changes showed plane
  1's own undrawn memory in the top rows: anchors every 16 rows plus the
  simplebuffer's own plane 1 pointer set to the row-0 alias fixed it.
- Copper values are written as raw ULONGs (`0x00E4hhhh` / `0x00E6llll`,
  no-op `0x01FE0000`): bitfield stores per row cost ~90 lines.

## 7c. Jumper presentation

- Flight: the skis hold flight path + optimal attack, the body leans over
  them by the attack error (7 lean levels, `LEAN_STEP` 6 deg) - the player's
  balance shows as the jumper moving up/down. Cache key = pose, lean,
  split, 2.8 deg ski angle; 128 slots (128 KB chip) pre-warmed (~1.5 s).
- Landing: first button blends into the landing posture at rate 1 (16
  steps ~0.3 s): pressed in time it completes at touchdown; touchdown ->
  POSE_ABSORB (knees deep, fast) -> landing posture -> stand.
- Shadow: 10 XOR bars along the slope under the airborne jumper (P3).
- Helmet + gloves: sprite colour 1, blue.

## 8. Pitfalls found

- **HUD text buffer overflow**: the F1 debug line grew past its 40 byte
  buffer and overwrote `g_sCamera` (next symbol in BSS, `nm -n
  game-build/asj.elf`): blank frames at phase changes, camera thousands of
  metres off. Buffers are 96 bytes now and cut in buildHud.

- **Silkscreen has no ',' glyph**: a missing glyph = zero-width blit =
  memory corruption (garbage screen at takeoff when the hint text changed).
  `textSanitize` replaces unsupported characters in HUD and results texts.
- `tools/xkey.py` mapped "x" to keycode 27 (= R). Fixed here (53); the same
  bug is in ~/amiga-xahball/tools/xkey.py.
- Results panel overwrites all planes: `renderReset()` clears both pages
  and forces every layer to rewrite all rows before the next jump.
