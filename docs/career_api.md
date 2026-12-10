# Career and competition logic - API for the UI

All of this is pure logic (no ACE graphics, no file I/O, no libc), builds on
the host and the Amiga, and is deterministic from explicit seeds. Files:
`rng`, `roster` (+ generated `roster_data.c`), `calendar` (+ `calendar_data.c`),
`ai_model` (+ generated `ai_model_data.c`), `comp`, `career`, `events`,
`interview`, `save`. Data sources: `tools/data/roster.txt`,
`tools/data/venues.txt` -> `python3 tools/make_data.py`;
`tools/make_ai_model.sh` regenerates the AI table after a physics change.
Host tools: `tools/host_sim.sh`, `tools/host_comp.sh`, `tools/host_career.sh`.

Text: the logic never produces words. Events are `tEventId`, interviews
`tInterviewSit` (+ answer 0 modest / 1 cocky / 2 absurd); texts are keyed by
the enum names. Names (jumpers, venues) are Latin-2 upper case data strings.

## Concepts

- **Seed order**: entrants are passed best first (World Cup ranking). Round 1
  and the qualification start in reverse seed order.
- **Hill**: `tCompDef.ubHill` is an index into `g_pHills` (8 hills; 6 = K125
  HS140 "SILVER BASIN", 7 = K200 HS240 "FROST ARENA"). The comp never calls
  `hillSelect`; the 3D session does (`jump.c` reads `tJumpSetup.ubHill`).
- **Gate**: 1 step = 1 m, + = higher than the hill default. The jury chooses
  a base gate per round from the wind (lower for headwind) and may change it
  between jumpers (`pC->isGateChanged`). Gate points use the metres lowered
  against the round's base gate (`compGateLowered`).
- **Wind per jump**: `compJumpWind(round, pos)` = base wind of the day read
  at a 30 s time offset per jump + a per-jump gust seed. The player's
  physics measures it; for a rival the average over the flight drives the
  AI model.
- **Rival jumps** are instant (`aiJump`): table (hill x skill x wind, from
  the real physics + perfect bot) + gate effect + normal noise (2-3 % of K)
  + 4-6 % botched takeoff (-8..-15 %) + falls (1-2 %, more past HS) +
  telemark/two-foot by skill + five judges like scoring.c.
- **Watching a rival in 3D**: `compPrepareJump(c, entry, &setup)` for a rival
  entry gives `eControl = JUMP_CONTROL_BOT`, `ubBotSkill = 0` (perfect bot)
  and `sMods = aiSkillToMods(skill + form)`: run the real physics, then feed
  the `tJumpOutcome` to `compApplyOutcome`. The official result is that 3D
  jump. (The instant jump and the 3D jump use the same table, so they are
  statistically equal; host_comp checks the mean difference.)
- **Totals**: main-round points only (the qualification does not count).
  Ranking key: main rounds the jumper was admitted to, total, qualification
  points, seed. Ties share the rank.

## 1. Single competition (one hill, or several = tour)

```c
tCompDef d = {0};  d.eType = COMP_INDIVIDUAL; d.ubHill = 3;
d.ubRounds = 2;            // 4 = flying championships
d.isQuali = 1; d.ubPreQual = 10;   // optional; best 10 seeds skip it
d.ubFieldMax = 50; d.ubCut = 30; d.isWindComp = 1;
d.ubDsqPermille = 3;       // rival suit DSQ chance per jump
d.ulSeed = rngNext(&rng);
d.sWind.fMean = ...; d.sWind.fVar = ...; d.sWind.fCross = ...;
aiPartsToMods / careerPlayerMods(...) -> d.sPlayerMods;  d.pKit[] = kit;
tCompEntrant e[n];  // uwId (roster index / COMP_ID_PLAYER), ubNation, ubSkill,
                    // bForm, isPlayer, szName ; best seed first
static tComp comp;  compInit(&comp, &d, e, n);

for(;;) {
  UBYTE entry;
  tCompNext n = compNext(&comp, &entry);
  if(n == COMP_NEXT_DONE) break;
  if(n == COMP_NEXT_ROUND_DONE) { /* show comp.pStand[] */ continue; }
  // JUMP: entry jumps now; gate = compGateS(&comp), comp.isGateChanged
  if(compIsPlayer(&comp, entry) || userWantsToWatch) {
    tJumpSetup s; compPrepareJump(&comp, entry, &s);   // szName, szInfo = points to take the lead
    ... run jump.c with s -> tJumpOutcome o ...
    compApplyOutcome(&comp, entry, &o);                 // returns 0 if not the jumper due
  } else compSimJump(&comp, entry);                     // instant
}
```
- `compNext` is idempotent until a result is applied. `ROUND_DONE` is returned
  once per round; the next call starts the next round (`comp.ubRound`).
- `compSimRound` simulates the rest of the current round, `compSimAll` the
  rest of the competition (the player too, with his equivalent skill).
- Standings: `comp.pStand[0..ubStandCount)` {entry, rank, total}, refreshed
  after every result; per entry `pEntry[i].pDist/pPts/pWindPts/pGatePts/
  pStyleHalf/pLand/pGate/pWind/pFlags[round]` (round 0 = qualification when
  `isQuali`). "Best N of the round so far": `compBestOfRound(&comp, N, out)`.
- DSQ: `compForceDsq(&comp, entry, round)` before or after the jump; a
  `tJumpOutcome.isDsq` also voids the jump (jump void = 0 points, flag CF_DSQ).
- Cancelled round: `d.ubCancelRound = 2` ends the competition after round 1.
- `szInfo` of the setup: points still needed to take the lead (digits only).

**Tour** (Four Hills style): run one comp per hill with the same entrants and
`tourAdd(&tour, &comp)` after each (`tourInit` first); `tour.pRow[]` is sorted,
rows hold id, total raw points, stages, rank.

## 2. Team competition

Same loop with `d.eType = COMP_TEAM`, `d.ubRounds = 2`, `d.ubTeamFinalists = 8`.
Entrants carry `ubTeam` (0 = best seed .. 11) and are listed team by team (up
to 4 members each, member order = jump group). Round 1: four groups (all first
jumpers, then all second ...), weakest team first inside a group; the best 8
teams (ties jump too) jump round 2, again 4 groups in reverse ranking.
`comp.pTeam[t]` {nation, members, ubRoundsIn, ubRank, fTotal, pRoundPts[]},
`comp.pTeamStand[]` = team indices best first. Team total = sum of members.

## 3. A career event

```c
tCareer c;  careerNew(&c, seed, "NAME", nationIdx, kit3, isShort);   // 16 seasons
// per event:
tEventRes w; eventsRollWeek(&c, &w);          // between events, ~30 %: w.ubId or EVT_NONE
if(w.hasChoice) eventChoose(&c, &w, accepted);  // SPONSOR_OFFER, TV_SHOW, TRAINING_CAMP, NEW_COACH
UBYTE sit = interviewPickEvent(&c, w.ubId, accepted);   // INT_NEW_SPONSOR
// training sessions (c.sP.ubTrainLeft): focus TRAIN_TAKEOFF..FITNESS or TRAIN_REST
careerTrain(&c, TRAIN_FLIGHT, &gain);
careerShopBuy(&c, SHOP_SKIS);  careerShopPrice(&c, item);
careerSetWax(&c, 0..3);  careerSetAggressive(&c, on);

tCareerEvent ev;
while(careerEventInfo(&c, &ev)) {     // 0 = no more events: eState == CST_SEASON_END
  // ev: sCal (venue, hill, kind NH/LH/FH/TLH/TFH, tier, champ, tour stage, rounds,
  //     isTeam, isQuali), szVenue, isPlayerStarting, isHome, bSnowTemp, ubIdealWax,
  //     ubNo/ubTotal, ubWeeksSince
  static tComp comp;
  UBYTE pl = careerBuildComp(&c, &comp);    // rolls DSQ / gate change / cancelled round /
                                            // weather / home crowd into c.sPlan (UI can show
                                            // c.sPlan.pRes[0..ubCount)); 0xFF = player not in it
  ... walk comp as in section 1 (compPrepareJump gives the player's mods incl. wax) ...
  tCareerResult r;  careerFinishEvent(&c, &comp, &r);    // points, prize, fans, records, call-up ...
  UBYTE si = interviewPick(&c, &r);          // INT_NONE or a situation
  if(si != INT_NONE) interviewApply(&c, si, answer 0..2, &effect);
}
tSeasonSummary s;  careerEndSeason(&c, &s);   // history, trophies, tier, aging, retirements, rookies;
                                              // next season starts (or c.eState == CST_RETIRED)
UBYTE si = interviewPickSeason(&c, &s);       // INT_SEASON_WIN / INT_RETIRE
```
- Which events the player sees: all events of his tier plus every
  championship (the player is "starting" only when selected: his nation's best
  four by skill + form + coach trust; injured players sit out). Events of the
  other tier are skipped. Everything else in the event (rivals, points) is
  still simulated by `careerFinishEvent`.
- Field: WC = the 48 World Cup rivals + player; CC = random 49 of the CC rivals
  + player; championships = best four per nation (quali, 10 pre-qualified);
  team events = the best 12 nations that have four jumpers.
- Qualification: championships and flying (WC FH) events; regular WC / CC
  events have none.
- Calendar: `c.pCal[0..ubCalCount)` (all events of both tiers sorted by week;
  championship cycle: odd seasons WCH x3, even seasons SFWC x2 (4 rounds
  individual), every 4th season Olympics x3). WC ~19 events (16 individual,
  3 team, Four Hills tour stages 1..4), CC 10; short option ~8 WC events.
- Tiers: CC -> WC call-up after >= 3 CC events with CC standing <= 3 at
  mid-season or 3 CC podiums (coach trust >= 35), or top 3 at the season
  end; relegation after 6 WC events without points (4 short). `r.isCallup` /
  `r.isDropped`, interviews INT_CALLUP / INT_DROPPED.
- Standings: `careerStandings(&c, out, max)` (player's tier, best first),
  `c.pRival[]`, `careerRivalName`, hill records `c.pRec[venue][NH/LH/FH]`
  (dm + holder name reference; `NAME_PLAYER` = the player), `c.pHist[season-1]`.
- The player's 3D mods: `careerPlayerMods(&c, ev.bSnowTemp, &mods)`; his
  equivalent skill `careerPlayerSkill(&c, ev.bSnowTemp)`.

## 4. Watching a rival in 3D (inside any competition)

When `compNext` returns JUMP for a rival and the user chooses to watch:
`compPrepareJump(&comp, entry, &setup)` (bot, mods from skill + form, the
round's wind and gate), run the 3D session, fill `tJumpOutcome` (distance, land,
wind average, `sScore` from `scoringCompute(..., setup.fGateLowered,
setup.isWindComp)`), `compApplyOutcome(&comp, entry, &outcome)`. Rival DSQs
rolled by the career are applied by `compForceDsq`.

## 5. Simulate an event / a season

`careerSimulateEvent(&c, skillBonus, &result)` builds, simulates (player with
his equivalent skill + bonus, e.g. a human's play) and finishes the next event in one call.
Loop it with `eventsRollWeek` / `careerTrain` for a fast season.

## 6. Save / load

```c
c.ulSeq++;                                   // the UI alternates two files
UBYTE buf[CAREER_SAVE_MAX];                  // 4096
ULONG n = careerSave(&c, buf, sizeof(buf));  // CAREER_SAVE_SIZE = 3706 bytes
// load: read both files; ULONG seq = careerSaveSeq(buf, len) (0 = invalid);
// take the file with the higher valid seq
if(!careerLoad(&c, buf, len)) { /* corrupt: try the other file */ }
```
Big-endian field by field (`binio.h`), magic "ASJS", version, checksum
(`binChecksum`); `careerLoad` validates magic, version, exact size, checksum
and ranges and leaves `c` untouched on failure. The calendar is rebuilt from
the season; saves are taken between events (the event plan is not saved).

## Numbers

- `sizeof(tCareer)` 4344 bytes, `sizeof(tComp)` 12948 bytes (static, no malloc).
- Save 3706 bytes. AI table `g_pAiDist` + `g_pAiSpeed` 2464 bytes + gate slope 32 bytes.
- Rival pool 160 slots (124 active, 48 in the World Cup tier), roster
  119 jumpers / 24 nations (`tools/data/roster.txt`, draft - the user corrects it).
