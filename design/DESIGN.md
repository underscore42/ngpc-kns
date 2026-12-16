# KNS Racing: design

*KNS = Kansai Not So.* Studio So Not Kansai, original IP. A single cart with three
disciplines on one engine: WipeOut Pocket's raster road, plus Southern Cross Rally's
hills, gearbox, splits and ghost.

| Discipline | Feel | Race | Field |
|---|---|---|---|
| **SUPERBIKE** | Island mountain road course, stone walls and villages | Time trial, staggered starts (riders set off 10 s apart; you catch and pass them on the road) | 5 riders on the road ahead of you |
| **OPEN WHEEL** | Street circuit: barriers, kerbs, a tunnel, a hairpin | Qualifying lap, then a 3-lap race from your grid slot | 7 cars |
| **STOCK** | High-banked oval | 8 laps, pack racing, drafting | 7 cars |

No real events, series, teams, sponsors or circuit names: invented ones throughout.

## 1. What carries over

| From | Piece |
|---|---|
| WipeOut | Raster ISR, double-buffered line tables, curves, start lights, rival AI (rubber band, bumps), lap logic, records with initials, Konami code |
| Rally | Hills and crests, interpolated heights, per-line ground and kerb colours, scenery with LOD and crest hiding, gearbox (Auto/Manual), progress bar, splits, ghost and split time, PC harness and renderer |
| hangon_1 | Ideas only: segment-table track format, reverse tracks, the unlock flags |

## 2. Shared pieces to build once

- **Rivals.** WipeOut's rival code, ported onto the hill engine (rivals placed by sample like the ghost, and hidden behind crests).
- **Lap or point-to-point** per track.
- **Discipline record** per track: handling constants (grip, steer, push, drag), camera height, road width, gearbox (bikes 6 gears, F1 7, stock 4).

## 3. SUPERBIKE

- **Lean-to-steer.**
  - Left/Right builds a lean angle (0..7 frames each way) rather than moving sideways directly; lean sets the cornering force.
  - Snapping from full lean one way to the other passes through upright.
  - Up tucks (less drag, slower lean). A throttle, B brake.
- **Crash.**
  - Over the grip limit, the rear lets go: past a slip threshold the rider highsides.
  - Hitting a wall or a stone kerb, or a rider at speed, also crashes you.
  - The rider tumbles (6-frame animation), the bike slides off, and you rejoin after about 2 s.
- **The road.**
  - Narrow (0.7x the rally width).
  - Walls close to the edge: a wall is a scenery kind with continuous LOD strips.
  - Villages: houses as tall sprite stacks, and a pub.
  - Jumps: humpback bridges. The crest lifts the camera and the bike goes airborne with a short shadow drop; landing while leaned means a wobble.
- **Checkpoints and time.** It's a time trial, so you don't run against a time limit. Three sectors with splits; the ghost is the same as the rally's.
- **Camera.** Low, with the horizon tilted by lean (a per-line X shear, see section 6). That tilt is the signature bike feel.

## 4. OPEN WHEEL

- **Grip.** High; braking is the skill. Kerbs give a rumble and are fine to use, but past them is gravel that grabs.
- **Barriers.** Hitting one stops you dead, then you reverse and rejoin.
- **Tunnel.** The ground and sky colours go dark for a stretch, and the HUD box shows TUNNEL.
- **Slipstream.** Within a short distance behind a car you get +4% top speed.
- **Qualifying.** One flying lap sets your grid slot among the 7 AI cars.
- **Race.** 3 laps, with positions on the HUD.

## 5. STOCK

- **The track.** One continuous left turn with two straights, lap about 25 s.
- **Banking.** The per-line X shear tilts the road surface in the turns. The turn's curve value is high, but the banking adds a grip bonus, so the line, not the brakes, is the skill. Feather the throttle only.
- **Pack.**
  - 7 cars run in lanes.
  - Drafting: running directly behind a car gives +6% top speed.
  - Side-by-side bumps.
  - The AI pulls out of the draft to pass on the straights.
- **Race.** 8 laps. A yellow flag after a big wreck would be stretch scope.

## 6. Tilt (banking and bike lean)

The ISR already writes plane 1's X scroll per line, so adding `tilt * (line - hz) >> 6` to each line's X shears the road. Plane 2 (the sky silhouette) gets one global offset per frame, so it stays flat, which reads right for banking. For the bike, the sky also needs to shear: its X can't be set per line without a second per-line write, so it would cost one more ISR write. Test it the same way as the kerbs: try it, then check the `SHOW_IDLE` count.

## 7. Screens

1. Title: KNS RACING, with attract mode cycling the three disciplines.
2. Discipline select (three cards), then machine select, then track select.
3. Race: discipline HUD. Bike: lean meter and sector. F1 and stock: position and lap.
4. Results, then Best Times per track (and best lap for F1 and stock).

Konami code: ghosts in all three, plus reverse tracks.

## 8. Budgets (first guess)

- **Sprites (64):**
  - player 6 (bike 3x3 = 9 when leaning)
  - rivals 7 x up to 6 near, fewer by LOD (cap 24)
  - scenery about 20
  - text and lights 8
- **Tiles (512):**
  - font 128
  - road 56
  - sky 70 (per track, reloaded)
  - scenery 64 (per discipline, reloaded)
  - player 40 (bike leans plus tumble, or car 5 frames)
  - rivals 24 (palette-swapped)
  - UI 81
  - about 463 at worst
- **ROM:** about 45 KB per track (heights, objects, notes): 3 disciplines x 2 tracks is well under 1 MB.

## 9. Order of work

1. Prototype the bike: lean frames, horizon tilt, walls, crash. It's the riskiest piece and the most fun.
2. Shared rivals on the hill engine (needed by F1 and stock).
3. FORMULA, then STOCK, then menus, attract mode and records.

## 10. Later: kart racer

A kart racer is the last racing genre. The King of Fighters roster belongs to SNK, so it would need an original cast: a So Not Kansai fighters line-up (a ramen chef, a sumo bouncer, a mascot fox), with items and drift boosts on the same engine.

## 11. As built (first build)

- **Tiles:** 505 of 512.
  - Each track reloads its own road (up to 94 tiles), horizon (up to 99) and scenery (up to 38).
  - Each machine reloads its own frames, far sizes and the 2-frame explosion (up to 60).
- **Sprites:**
  - 0-8: you, or the explosion.
  - 9-58: rivals, ghost and scenery, merged nearest first. Nothing is drawn over the HUD bar.
  - 59-63: the 5 start lights, which go out for GO.
- **Sprite palettes:**
  - 0: you.
  - 1: blue rivals and blue scenery.
  - 2: the track's scenery.
  - 3: red rivals, crowds, barriers, lights, text and explosions.
- **Tilt:** one shear table per frame. Bike: -lean/4. Ovals: segment bank. Sprites shear with the road.
- **Rivals:** follow the inside line, take bends 1/16 under the grip limit, pull out to pass, and bump you. On circuits they rubber-band a little. A perfect autopilot works up from P8 to win at about half distance.
- **Sim timings:** Mountain Course 68 s, Coast Road 56 s, Harbour Street 92 s, Night Street 82 s, Super Oval 92 s, Short Track 89 s.
- **Not yet:**
  - The tunnel.
  - Jumps.
  - Rally-style splits on the road courses (they have the progress bar).
  - Qualifying: you always start last.
  - Rival-to-rival bumps.
  - Rally sounds: it still uses the WipeOut effects.
