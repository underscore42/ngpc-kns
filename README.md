# KNS Racing

*KNS = Kansai Not So.* Three racing games on one cart for the Neo Geo Pocket Color, in the long tradition of PSX racers that all ran on the same engine. Original IP by Studio So Not Kansai.

**Status:** first full build. It is checked on the PC harness (`tools/sim`) but not yet built with cc900 or run in Mednafen or on hardware.

![contact](screenshots/contact-1.png)

## Machines and tracks

| Machine | Feel | Home tracks |
|---|---|---|
| **SUPERBIKE** | lean to steer, tuck, crash at the walls; rally-style pace notes are optional, set with Up/Down on the track screen (off by default) | MOUNTAIN COURSE, COAST ROAD: island road races, point to point, against riders who set off 10 s apart |
| **OPEN WHEEL** | high grip, hard braking, red-and-white kerbs | HARBOUR STREET, NIGHT STREET: 4-lap street races from the back of an 8-car grid |
| **STOCK CAR** | banked turns, pack racing, drafting | SUPER OVAL (5 laps), SHORT TRACK (10 laps) |

- **Race:** against 7 cars, or 5 riders on the road courses.
- **Time Trial:** no rivals. Your ghost is the best lap on circuits, or the whole course on road courses, with a live split and the lap gap.
- **Konami code on the title** (Up Up Down Down Left Right Left Right B A) shows **ALL OPEN**: any machine on any track. Rivals match your machine.
- **Down x5 on the title** shows **GRIDLOCK** and opens a hidden track: **STH MOTORWAY, 5:15 PM**.
  - Three lanes of stop-start traffic, endless because cars that drop behind you rejoin the queue ahead.
  - The red bus lane on the left is wide open.
  - Stay in it for about 1.5 s and the cop pulls you over: red and blue lights, a dead stop, and 30 seconds on your time.
  - Bikes can lane-split, which makes it about 20 seconds instead of two minutes.
- **Best Times:** top 5 per track, plus the lap record.
- **Crashes:** a bike hitting a wall or a rider, or a car hitting a barrier at speed, explodes. You rejoin in the middle of the road with the clock still running.

## Controls

| Button | Auto | Manual |
|---|---|---|
| A / B | throttle / brake | same |
| Left / Right | steer (bike: lean) | same |
| Up | tuck (bike) | shift up |
| Down | handbrake (cars) | shift down |
| A + B | none | handbrake (cars) |
| Option | retire | same |

## Build

`make` in `devkit/ngpc-kns`, the same as the rally. Set `SHOW_IDLE 1` in `src/main.c` to show spare CPU in place of km/h.

- `tools/mkkns.py` regenerates `src/kns_data.c/h`: tiles, tracks, scenery and machines. The art is in `design/art.py`.
- `tools/sim/build.sh` builds the PC harness. For example, `MODE=1 MACH=0 TRACK=1 SHOTS=10,20 /tmp/kns-sim/sim` renders frames.
