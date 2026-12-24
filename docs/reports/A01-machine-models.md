# A01 — Machine models, look C: report

Run on 2026-12-24, 02:11 to 06:30 KST, unattended. Branch `spec/A01-machine-models`, in
`C:\Dev\AboveAmbient-wt\c`. Blender 5.2.3 LTS, Unreal 5.9, one RTX 4090.

![All machines by day](A01/all-day.jpg)

**All ten machines are done, in look C, and stand in Unreal at the right size. A fresh agent named each one from its pictures, and another matched 10 of 10 black outlines.**

This is how things stood at 06:30. During A02 all of them but the stove and the hand controls got repairs, and the small
items ("if time is left") were made after it. See [the report on A02](A02-machine-models-2.md).

## Results

| Check | Result |
|---|---|
| `check.py` | 19 of 19 models pass (the belts are nine pieces, the store is a bin and a crate) |
| Named by a fresh agent | 10 of 10 machines, at all 21 looks |
| "Broken" faults left | None that anybody sees at once. The last looks named five of middle weight: four are repaired, one is a reflection (kiln). **No fresh agent has seen these last repairs.** Small ones are listed at the end |
| Outlines | 10 of 10 matched, 92 to 99 % sure, with two names too many in the list |
| `test_bars` in Unreal | Passes: posts in place, heat, frost and tone drawn within 0.004 |
| Size in Unreal | All 19 inside their cells, at most 0.005 cm off Blender's size, same triangle counts |
| Moving parts in Unreal | 78 parts, each at most 0.005 cm off Blender's place in mid-movement |
| 200 machines, 1920x1080, RTX 4090 | GPU 3.1 ms from above, 3.7 ms at eye height; whole frame 3.8 and 3.9 ms |
| The same on an RTX 3060 | About 10 to 15 ms of GPU time. **An estimate**, see below |
| Clean checkout, one command | In a fresh clone it built and checked all models, compiled the code and filled Unreal in 129 s |
| Harness | Build OK (46 s in the fresh clone). Tests: 146 of 146 pass. No game code was changed |

## The machines

| Model | Cells (w x d x h) | Height | Triangles | Moving parts | Boxes | Ports |
|---|---|---|---|---|---|---|
| stove | 1 x 1 x 1 | 1.88 m | 13,246 | 1 (set) | 2 | fuel in -y |
| bloomery | 2 x 2 x 3 | 3.65 m | 29,112 | 8 (2 turn, 4 set, 2 loop) | 3 | bloom out +y, slag out +y, ore and charcoal in -y, power in +z |
| crusher | 2 x 3 x 2 | 2.55 m | 24,875 | 8 (2 loop, 3 turn, swing, 2 set) | 3 | ore in -y, crushed ore out +y, motor in +z |
| kiln | 3 x 3 x 3 | 3.85 m | 32,119 | 5 (2 loop, turn, 2 set) | 4 | fired goods out +y, charge in -y, power in +z |
| press | 2 x 2 x 3 | 2.98 m | 21,940 | 5 (2 turn, screw, slide, set) | 2 | hot iron in -y, pressed iron out +y, slag out +x, power in +z |
| assembler | 3 x 3 x 2 | 2.87 m | 28,017 | 9 (2 swing, 5 turn, 2 set) | 2 | plates and rods in -y, wire in -y, finished parts out +y, power in +z |
| generator | 2 x 3 x 2 | 2.89 m | 25,364 | 13 (4 set, 4 turn, crank_rod, crank_slide, 2 slide, rock) | 2 | charcoal in -y, power out +z |
| bin | 2 x 2 x 2 | 2.94 m | 19,029 | 7 (2 shift, set, level, 2 loop, turn) | 4 | in -y, out +y, power in +z |
| crate | 1 x 1 x 1 | 0.99 m | 2,872 | 4 (4 level) | 1 | none, filled by hand |
| controls | 1 x 1 x 2 | 1.98 m | 13,869 | 6 (6 set) | 3 | wire in +z, wire out +z |
| belt_1 | 1 x 1 x 1 | 0.63 m | 907 | 1 (run) | 1 | in -y, out +y |
| belt_4 | 1 x 4 x 1 | 0.63 m | 2,006 | 1 (run) | 1 | in -y, out +y |
| belt_right | 1 x 1 x 1 | 0.63 m | 1,415 | 1 (run) | 1 | in -y, out +x |
| belt_left | 1 x 1 x 1 | 0.63 m | 1,417 | 1 (run) | 1 | in -y, out -x |
| belt_slope | 1 x 4 x 2 | 1.59 m | 2,250 | 1 (run) | 4 | in -y, out +y |
| belt_slope_down | 1 x 4 x 2 | 1.59 m | 2,242 | 1 (run) | 4 | in -y, out +y |
| belt_splitter | 1 x 1 x 1 | 0.59 m | 1,494 | 1 (set) | 1 | in -y, out +y, left out -x, right out +x |
| belt_merger | 1 x 1 x 1 | 0.68 m | 1,408 | 3 (run, 2 set) | 1 | in -y, out +y, left in -x, right in +x |
| belt_end | 1 x 1 x 1 | 0.66 m | 1,473 | 2 (run, turn) | 1 | in -y |

19 models, 225,055 triangles

"Height" includes a flue, chimney or lift head above the cells, at most 1 m as the spec allows. The front is +y.

![From the front](A01/front.jpg)

![From behind](A01/back.jpg)

![Close, running](A01/near.jpg)

**Rounds.** One agent built each machine from a brief. A fresh one, who got only the pictures under
neutral names, said what it is and what is wrong with it; another repaired it. "Taken for" is that
fresh agent's answer.

| Machine | Looks | Taken for, at the last look | Sure |
|---|---|---|---|
| stove | 2 | belt-fed cast-iron heating stove | 97 % |
| bloomery | 2 | small iron-smelting shaft furnace (bloomery) | 88 % |
| crusher | 2 | jaw crusher with bucket elevator | 97 % |
| kiln | 2 | round coal-fired lime kiln | 90 % |
| press | 2 | friction screw forging press | 96 % |
| assembler | 3 | assembly station for electrical machines | 90 % |
| generator | 2 | gas-engine electric generator set | 96 % |
| storage (bin, crate) | 2 | ore bunker plus storage crate | 95 % |
| controls | 2 | electric switchboard with thermostat | 96 % |
| belts | 2 | set of conveyor belt pieces | 98 % |

The judges were not fully blind: every agent on this PC sees the names of changed files in the git
status it starts with. I told them to say so, and they did. The outlines had numbers only.
The belts are my own work, and so are the last repairs of every machine.

One more agent looked only for what does not belong together. It found one family, with the belts
furthest out. From its list I changed the belts' feet, arrow plates and nameplate, the crusher's
switch, flywheels and ore, the stove's arrow, the kiln's hopper and chimney, and frost on what looks
down. Left: motors with cooling ribs look like 1930, the engine like 1910; the bin's gray enamel is
close to bare steel.

![Outlines](A01/outlines.jpg)

![Running at night](A01/all-night.jpg)

![Frozen](A01/all-frozen.jpg)

## In Unreal

![Day, night, idle and frozen in the running game](A01/unreal-all.jpg)

![Frozen, idle and hot, side by side; the last two at night](A01/unreal-states.jpg)

The map is `/Game/Machines/Machines`. It is made by script and not committed, like all assets.

**200 machines and 800 m of belt** on 108 x 80 m, everything running, measured with `perf.ps1`. Among the
200 are copies of the two sample sheets of shared parts, which are heavier than any machine:

| View | GPU mean | Frame mean | 99th percentile | Worst frame | Game thread | Render thread |
|---|---|---|---|---|---|---|
| From above | 3.14 ms | 3.75 ms | 4.58 ms | 5.19 ms | 1.62 ms | 3.75 ms |
| At eye height | 3.66 ms | 3.86 ms | 5.25 ms | 7.20 ms | 1.63 ms | 3.86 ms |

**RTX 3060, an estimate:** public comparisons put the 4090 at about 3 times
([xbenchmarks](https://diaaab.github.io/xbenchmarks/compare/gpu/geforce-rtx-3060-vs-geforce-rtx-4090),
[theframecoach](https://theframecoach.com/gpu-vs/nvidia-rtx-4090/nvidia-rtx-3060-12gb)) to 4 times
([gpuprix](https://gpuprix.com/australia/compare/geforce-rtx-3060-12gb-vs-geforce-rtx-4090)) a 3060.
That gives 10 to 15 ms here, inside 16.7 ms, but without the valley, the hut and the field in the
picture. Nobody measured it on such a card.

![200 machines, from above and at eye height](A01/unreal-200.jpg)

![Crusher, belt, corner, belt, slope: four joints, 0.00 cm off](A01/unreal-line.jpg)

## What the game code needs to use them

- **One mesh for the body and one for each moving part**, in `/Game/Machines/<name>/`. The body lies
  on x 0..W, y 0..D; a moving part is placed at its `pivot` from the `.json` and moves about it.
  `kit/motion.py` says in one page what each kind of movement means, `unreal/showroom.py` `moved()`
  is the same sums done with Unreal's own functions, checked against Blender to 0.05 mm.
- **Four numbers per instance** (custom data 0 to 3): heat, frost, run, phase. Run is 1 at full speed;
  above 0 the lamps are lit. Phase is how many seconds the belts have run, so that they stop and
  start without a jump.
- **Parts the game sets** (`set`, `shift`, `level`): switches, needles, valves, gates, contents. The
  `.json` says where each stands while the machine runs (`run`).
- **Ports** are in the `.json`: kind, name, way, place, side. Besides `item`, `pipe`, `wire` and `rope`
  I added `hand`: where a person puts something in or works something.
- **`AAAPieceRenderer`** is untouched. It would need: instanced meshes per part, the four numbers, and
  the moving parts' transforms each frame (or in the material, later).

- **Contents of the bin and the crate** are parts of kind `level`: the game gives them how full it is.
  The crate has four of them that take the same number.
- **Bloom, slag, ore and bars that lie in a machine are part of it.** Things that travel are
  models of their own, called `item_` and their name in `Data/items.json` (made after A02).

## Guesses I made

- **Lifts have an electric motor**, so bloomery, kiln and bin need a wire. The design says nothing of it.
- **A lift's head may stand up to 1 m above the cells**, like a flue or mast.
- Two-wide machines have no cell in their middle. Their in and out lie in different columns, so things
  cross them at a slant.
- Belts run 60 m a minute. The ribs are 0.25 m apart.
- `belt_slope_down` is a ninth belt piece: the slope with the belt running the other way.
- The crate has no port: it is filled by hand.
- Kiln: coal is shovelled into its two fire mouths by hand. It shows limestone going in and quicklime
  coming out, also when it makes charcoal, bricks or soft copper.
- Generator: charcoal in at the back left; the wire leaves on top of its post, front right.
- Press: hot iron in at the back right, pressed iron out in front on the left, slag out on the right side.
- Assembler: plates and rods in at the back middle, wire at the back beside the bench. It shows a
  dynamo in the making, though its recipes are frame and coil.
- Paint: green for heat, blue for breaking, purple for shaping, black for power, gray for storage,
  turquoise for moving, white for controls.

## Questions for the lead

1. Belt height 0.5 m and all sizes worked. Is a lift's head above the cells fine, as I assumed?
2. Do bloomery, kiln and bin get power for their lifts, or should the lifts turn with a crank?
3. How should ports of machines that take two different things tell them apart: by port or by item?
   The assembler has one port for plates and rods and one for wire.
4. The bin's gray enamel is close to bare steel. A warmer gray would set it apart. It is look C's
   colour, so I left it.
5. Do you want lettering on nameplates and gauges? Style C has none; every judge missed it.

## Known and left

- **Belts:** straight pieces show no drive of their own; the curve is tight; no bolts where legs and
  braces meet. Belt end and splitter get their power through a pipe out of the floor.
- **Bloomery:** a possible slot in the slag arch's right side; the core's back face is smooth beside
  the lift; no ladder to the lift's head. The arch stays open while the blast is on.
- **Stove:** the flue ends at head height (1.88 m); the panes stay clear when it is frozen.
- **Kiln:** the fire shows as two bright lines on the outlet's rollers, a reflection. The lowest hoop ends at the flue without a lug; one lump lies near the tray's side plate.
  Stones on the chute stand still. Door, damper and ash flaps don't move.
- **Generator:** the coal mouth's flap is hard to see; the governor's balls stand wide when it is idle.
- **Press:** the slag runner falls only 4 degrees; the ram's pockets stay bare when it is frozen.
- **Storage:** a layer of ore stays in the bin at 0. The gate opens 16 of 32 cm. The ladder's rails end
  10 cm above the rim.
- **Assembler:** the hoist does not lift, only the jib swings. The bar rack has no port of its own.
- **Controls:** all four lamps light together; frost makes the needles hard to read.
- **All:** cranks and flywheels of the same kind turn in step, because there is no start phase for them.

## Rebuilding it

    powershell -NoProfile -ExecutionPolicy Bypass -File Art\machines\build.ps1 -Unreal

This builds and checks every model, builds the project's code if needed, imports everything and lays
out the map. It stops after 40 minutes (`-TimeoutSec`). In a fresh clone it built and checked all models, compiled the code and filled Unreal in 129 s.
`-Shots front,back,near,cold,night,above` takes the pictures as well.

`Art/machines/README.md` says how to make a new machine, `STYLE.md` what it has to look like and what
the fresh agents criticised most.
