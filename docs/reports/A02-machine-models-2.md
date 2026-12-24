# A02 — Machine models for Eras 2 and 3, drafts for Eras 4 to 8: report

Run on 2026-12-24, 06:26 to 11:54 KST, unattended. Branch `spec/A01-machine-models`, in
`C:\Dev\AboveAmbient-wt\c`. Blender 5.2.3 LTS, Unreal 5.9, one RTX 4090.

![All machines of Eras 1 to 3](A02/all-day.jpg)

**All 18 machines of Eras 2 and 3 are done, in look C, and stand in Unreal at the right size. A fresh
agent named each one from its pictures. The working line from drill to blast furnace stands, and every
port meets the next. Twelve drafts for Eras 4 to 8 show size, outline and ports. The eighteen small items
of Era 1, left over from A01, are made too.**

![Drafts for Eras 4 to 8](A02/drafts.jpg)

## Results

| Check | Result |
|---|---|
| `check.py` | All pass: 74 models of Eras 1 to 3 (24 of them pipes in three kinds), 16 pieces of the drafts and 18 small items |
| Named by a fresh agent | 18 of 18 machines at the second look; 24 of 24 at the very last one, 82 to 98 % sure (the other 4 were not finished in time); 12 of 12 drafts |
| "Broken" faults left | After all repairs seven new agents looked at 24 of the 28 machines of Eras 1 to 3: none of weight 3, 5 of weight 2, 20 of weight 1. One of them, a motor without its frame, came from the kit and is repaired; the rest is under "Known and left" |
| Outlines, Eras 1 to 3 together | 28 of 28 matched, by two fresh agents one after the other, 86 to 99 % sure, with three names too many in the list |
| Working line in Unreal | Drill, belt, crusher, separator, belt, blast furnace: 5 joints, 0.00 cm off, all at 0.5 m |
| Size in Unreal | All 74 models and 18 small items: inside their cells, at most 0.005 cm off Blender's size, with the same triangle counts; parts in mid-movement at most 0.005 cm off. `test_bars` passes: heat, frost and tone within 0.002 |
| 200 machines, 1920x1080, RTX 4090 | GPU 3.26 ms from above, 3.85 ms at eye height; whole frame 3.60 and 3.95 ms |
| Clean checkout, one command | In a fresh clone it built and checked all models and drafts, compiled the code and filled Unreal in 308 s |
| Harness | Build OK, 146 of 146 tests pass. No game code was changed |

## Era 2

| Machine | Cells (w x d x h) | Triangles | Moving parts | Looks | Taken for, at the last look | Sure | "Broken" at the last look |
|---|---|---|---|---|---|---|---|
| drill | 3 x 4 x 6 | 63,448 | 13 | 2 | Ore drilling rig with auger | 94 % | 4 of weight 1 |
| water_intake | 2 x 3 x 2 | 23,141 | 7 | 3 | electric centrifugal pump with valves | 98 % | 1 of weight 2 |
| inline_pump | 1 x 2 x 1 | 14,172 | 5 | 3 | electric centrifugal pump | 97 % | 1 of weight 1 |
| boiler | 3 x 5 x 3 | 39,633 | 9 | 3 | coal-fired steam boiler with stoker | 96 % | none |
| steam_engine | 3 x 5 x 3 | 39,723 | 13 | 3 | Steam engine driving electric generator | 97 % | 1 of weight 1 |
| separator | 2 x 3 x 3 | 29,661 | 11 | 3 | magnetic drum separator for ore | 95 % | 2 of weight 1 |
| foundry | 4 x 4 x 3 | 39,958 | 15 | 3 | foundry casting wheels on mould turntable | 95 % | 1 of weight 1 |
| lathe | 2 x 4 x 2 | 39,889 | 13 | 3 | engine lathe with bar feeder | 97 % | 1 of weight 2, 1 of weight 1 |
| hot_belt | 9 pieces | 1,826 to 6,994 | 52 | 3 | Set of powered slat conveyors | 97 % | 1 of weight 1 |
| pipes | 24 pieces | 696 to 3,218 | 3 | 3 | pipe pieces: bare, insulated, heated | 95 % | none |
| tanks | 2 pieces | 16,252 to 25,367 | 11 | 2 | liquid storage tanks, two sizes | 96 % | 1 of weight 1 |
| power_line | 2 pieces | 4,189 to 6,900 | 1 | 3 | wooden power-line poles with wall bracket | 96 % | none |
| ropeway | 3 pieces | 3,699 to 47,489 | 17 | 2 | aerial ropeway station and tower | 97 % | 2 of weight 1 |

![Era 2 by day](A02/era2-front.jpg)

![Era 2, close, running](A02/era2-near.jpg)

![The pipe's eight shapes, each bare, insulated and heat-traced](A02/pipes.jpg)

## Era 3

| Machine | Cells (w x d x h) | Triangles | Moving parts | Looks | Taken for, at the last look | Sure | "Broken" at the last look |
|---|---|---|---|---|---|---|---|
| blast_furnace | 5 x 8 x 12 | 79,312 | 20 | 3 | blast furnace with pig casting machine | 97 % | 2 of weight 1 |
| coke_ovens | 6 x 4 x 4 | 76,988 | 13 | 3 | coke oven battery with pusher | 97 % | 2 of weight 1 |
| converter | 4 x 5 x 6 | 78,137 | 31 | 3 | tilting steel converter with ingot casting | 93 % | 2 of weight 1 |
| rolling_mill | 3 x 8 x 3 | 57,220 | 12 | 3 | hot rolling mill with roller tables | 97 % | 1 of weight 2 |
| fans | 3 pieces | 14,729 to 20,689 | 19 | 3 | Set of three industrial ventilators | 97 % | none |

![Era 3 by day](A02/era3-front.jpg)

![Era 3, close, running](A02/era3-near.jpg)

### Pieces of the sets

| Model | Cells (w x d x h) | Height | Triangles | Boxes | Ports |
|---|---|---|---|---|---|
| drill | 3 x 4 x 6 | 6.89 m | 63,448 | 7 | ore out +y, power in +z |
| water_intake | 2 x 3 x 2 | 1.97 m | 23,141 | 1 | water in +y, water out -y, power in +z |
| inline_pump | 1 x 2 x 1 | 0.99 m | 14,172 | 1 | water in -y, water out +y, power in +z |
| boiler | 3 x 5 x 3 | 3.96 m | 39,633 | 6 | coal in +y, water in +x, steam out +x, power in +z |
| steam_engine | 3 x 5 x 3 | 2.72 m | 39,723 | 8 | steam in -y, spent steam out -y, power out +z |
| separator | 2 x 3 x 3 | 3.76 m | 29,661 | 3 | crushed ore in -y, rich ore out +y, waste out +y, power in +z |
| foundry | 4 x 4 x 3 | 3.43 m | 39,958 | 3 | metal in -y, castings out +y, power in +z |
| lathe | 2 x 4 x 2 | 2.00 m | 39,889 | 1 | bars in -y, parts out +y, power in +z |
| hot_1 | 1 x 1 x 1 | 0.63 m | 1,969 | 1 | in -y, out +y |
| hot_4 | 1 x 4 x 1 | 0.63 m | 5,202 | 1 | in -y, out +y |
| hot_right | 1 x 1 x 1 | 0.63 m | 1,982 | 1 | in -y, out +x |
| hot_left | 1 x 1 x 1 | 0.63 m | 1,980 | 1 | in -y, out -x |
| hot_slope | 1 x 4 x 2 | 1.59 m | 6,994 | 4 | in -y, out +y |
| hot_slope_down | 1 x 4 x 2 | 1.59 m | 6,993 | 4 | in -y, out +y |
| hot_splitter | 1 x 1 x 1 | 0.59 m | 1,987 | 1 | in -y, out +y, left out -x, right out +x |
| hot_merger | 1 x 1 x 1 | 0.68 m | 1,826 | 1 | in -y, out +y, left in -x, right in +x |
| hot_end | 1 x 1 x 1 | 0.66 m | 2,046 | 1 | in -y |
| pipe_1 (3 kinds) | 1 x 1 x 1 | 0.70 m | 696 to 1,293 | 1 | in -y, out +y |
| pipe_4 (3 kinds) | 1 x 4 x 1 | 0.70 m | 884 to 3,218 | 1 | in -y, out +y |
| pipe_corner (3 kinds) | 1 x 1 x 1 | 0.70 m | 856 to 1,366 | 1 | in -y, out +x |
| pipe_tee (3 kinds) | 1 x 1 x 1 | 0.70 m | 914 to 1,485 | 1 | in -y, out +y, right out +x |
| pipe_riser (3 kinds) | 1 x 1 x 3 | 2.70 m | 1,466 to 2,867 | 2 | in -y, out +y |
| pipe_valve (3 kinds) | 1 x 1 x 1 | 0.97 m | 1,070 to 1,495 | 1 | in -y, out +y |
| pipe_wall (3 kinds) | 1 x 1 x 1 | 0.86 m | 1,146 to 1,473 | 1 | in -y, out +y |
| pipe_end (3 kinds) | 1 x 1 x 1 | 0.70 m | 1,118 to 1,499 | 1 | in -y |
| tank_small | 2 x 2 x 3 | 2.93 m | 16,252 | 2 | in -y, out +y |
| tank_large | 4 x 4 x 4 | 4.54 m | 25,367 | 4 | in -y, out +y |
| pole | 1 x 1 x 7 | 6.98 m | 6,900 | 4 | a both +z, b both +z, c both +z |
| bracket | 1 x 1 x 1 | 0.98 m | 4,189 | 1 | a both +z, b both +z, c both +z |
| ropeway_station | 4 x 8 x 5 | 4.99 m | 47,489 | 15 | out +y, back +y, items in -y, items out +x, power in +z |
| ropeway_tower | 2 x 2 x 10 | 9.64 m | 13,728 | 5 | out +y, back -y |
| ropeway_bucket | 1 x 1 x 2 | 2.14 m | 3,699 | 2 | clip +z |
| blast_furnace | 5 x 8 x 12 | 12.38 m | 79,312 | 15 | gas out +x, air in +x, ore in -y, coke in -y, limestone in -y, iron out +y, slag out -x, power in +z |
| coke_ovens | 6 x 4 x 4 | 4.95 m | 76,988 | 8 | coke out +y, power in +z, gas out -x, coal in -y |
| converter | 4 x 5 x 6 | 6.97 m | 78,137 | 6 | pig iron in -y, air in +x, slag out -x, steel out +y, power in +z |
| rolling_mill | 3 x 8 x 3 | 2.94 m | 57,220 | 2 | slab in -y, plate out +y, power in +z |
| wall_fan | 2 x 1 x 2 | 2.00 m | 14,769 | 1 | power in +z |
| roof_vent | 2 x 2 x 2 | 2.00 m | 14,729 | 1 | power in +z |
| blower | 2 x 2 x 2 | 1.91 m | 20,689 | 1 | air out -x, power in +z |

![Eras 2 and 3 from behind](A02/back.jpg)

## One family

![Running at night](A02/all-night.jpg)

![Frozen](A02/all-frozen.jpg)

**Outlines.** A fresh agent got 28 black outlines and 31 names, three of them false. It matched all 28.
After the repairs below a second one did the same with new outlines, again 28 of 28. Both saw commit
messages of this branch in their `git log`; the first says they helped with two outlines. The closest
pair is rubber belt and plate belt. Then come crusher and separator, both with a lift on the left and a
wide funnel. The outline of the inline pump says the least by itself.

![Outlines](A02/outlines.jpg)

**One family.** A third agent looked for what does not belong together, a fourth did it again after the
repairs. Both say it is one family from one works, and that the four pairs the spec names can be told apart
at a glance. Both name the crusher as the best measure for the rest.

![The four pairs](A02/pairs.jpg)

The first found 14 points, none grave. Repaired, in the machines of Era 1 too:

- **Motors** had cooling ribs, as after 1950. Now they are smooth, open at the ends, with copper windings.
  Only the drafts keep the ribs.
- **Wall fan and roof vent** looked like bought ventilation. Now they have riveted plate, cast rings and
  arms, and a guard of flat iron.
- **Coke and ballast** were balls with many faces. Now they are broken stones, like the ore.
- **Foundation stones** had three sizes of bevel, and the boiler's bricks were lower than the kiln's. Now
  both are alike everywhere.
- **Tanks** had plates in two grays. The kit put dirt on every second ring; now it stays at the seam.
- **Power line:** fewer and finer cracks in the timber. **Steam engine:** the railing is 1.05 m high.
- **Belts** carry the same maker's plate as everything else.
- One more, from a builder: thin tubes were pinched flat at sharp corners, on every machine. Not any more.

The second found 18 points, all in single parts, seven of them of weight 2. Repaired after that:

- **Generator:** the dynamo had cooling ribs like a later motor. Now it is a smooth cast ring with bolted
  poles, and copper coils show at its open end.
- **Assembler:** the hoist looked like one of the 1950s. Now it has the works' open motor, a small gear case
  and a chain wheel.
- **Foundry:** the moulds looked like boxes of clay. Now they are moulding boxes of black iron, in two halves
  with ribs, handles and pins. The oil tank got rivets and straps.
- **Press:** its switch board stood at the back. Now it is in front; only the wire still arrives at the back.
- **Water intake, converter, boiler and coke ovens** stand on dressed stones with joints, not on a smooth slab.
- **Storage:** the ore runs out of the bin as a slope of single stones. The planks have cracks and nails.
- **Large tank:** no safety cage; the ladder's rails turn over into the railing.
- **Small things:** stones in the kiln's hopper and coke in the ovens are nearer the size they have on chute and
  belt; a thinner board behind the bloomery's plate; screws on the plates of the pipes' covers.

I compared the pictures before and after.

**The very last look.** After that seven new agents, each with four machines under neutral file names, looked at
24 of the 28 machines of Eras 1 to 3 once more. All 24 were named right, 82 to 98 % sure. They found
5 broken spots of weight 2 and 20 of weight 1, and spots that look unfinished: 6 of weight 2
and 23 of weight 1. None is of weight 3.
The seventh agent was not done at the hard stop: assembler, drill, ropeway and tanks have only the earlier looks.

One was a fault of the kit. The rolling mill's back roller table is a mirror image of its front one. In a mirror
image the kit turned some single-sided faces inwards, so the motor of that table had no frame: only its core, its
terminal box and its feet were left. `check.py` said nothing, because the step that drops faces nobody can see had dropped them
before. Two builders had met the same trap and worked around it in their own files. Now `kit/parts.py` turns such
faces the right way, and the workarounds are gone. I built everything again after it: 91 of the 93
files for Unreal are the same to the byte. The rolling mill has 413 triangles more, and the plate belt's left curve
differs a little. The three pictures that show the mill up close or from behind are new, all others are from before.

## In Unreal

![Every model at rest, frozen, running, and running at night](A02/unreal-rows.jpg)

The map is `/Game/Machines/Machines`. It is made by script and not committed, like all assets. It shows
every model of Eras 1 to 3 at rest, frozen and running. Press Play and all parts of the running ones
move, each in its own cycle.

![The working line](A02/unreal-line.jpg)

**The working line** runs from left to right: drill, belt, crusher, separator, belt, blast furnace. Heaps of
ore, one for each metre, lie on its belts.
Crusher and separator stand back to back, roller table to roller table.

**200 machines of 32 kinds and 676 m of belt and pipe** on 99 x 84 m, everything running, measured with
`perf.ps1`:

| View | GPU mean | Frame mean | 99th percentile | Worst frame | Game thread | Render thread |
|---|---|---|---|---|---|---|
| From above | 3.26 ms | 3.60 ms | 4.7 ms | 5.9 ms | 1.27 ms | 3.60 ms |
| At eye height | 3.85 ms | 3.95 ms | 6 to 12 ms | 20 to 35 ms | 1.30 ms | 3.95 ms |

**Slow frames, and how to get rid of them.** At eye height most frames take 3.7 ms, but one in a hundred takes
8 to 35 ms. They come in groups of 5 to 10, about every one to two seconds. No machine is too heavy: a trace shows
that the processor stands still then, waiting 3 to 4 ms at a time for the graphics card to finish an earlier frame,
several times within one frame. The card's own time stays the same. **With a limit on the frame rate they are gone:**

| At eye height | 99 of 100 frames | Worst frame |
|---|---|---|
| no limit (so the harness measures) | 6 to 12 ms | 20 to 35 ms |
| limit of 200 frames a second | 5.1 ms | 5.2 ms |
| limit of 120 frames a second | 8.3 ms | 8.4 ms |

So the game should have a limit or vertical sync switched on. The slow frames come with Nanite: with `r.Nanite 0`
the worst takes 4.8 ms. Without virtual shadow maps, without Lumen, or with one of five parts of Nanite off
(streaming, async drawing and others) they stay. I did not find out more. The valley map without machines has none (worst
4.5 ms).

**RTX 3060, an estimate:** with the factor of 3 to 4 from A01's report this gives 10 to 15 ms of GPU time,
inside 16.7 ms, but without valley, hut and field in the picture. Nobody measured it on such a card.

![200 machines](A02/unreal-200.jpg)

**Dark splinters in still pictures.** My first pictures from Unreal had black splinters on round shapes. The
sun stands still in such a picture, so Unreal keeps shadows that it drew while the meshes were still
loading. `shot.ps1` now has them drawn anew in every frame. In the game the sun moves, so I left the
project's settings alone. If a place with a sun that stands still ever shows this, that is the cause.

## Drafts for Eras 4 to 8

Built from the kit in look C, at most 10,000 triangles each, not in Unreal, not part of "one family"
above. One round and one repair each. A fresh agent named all twelve rightly at its first look (90 to 98 %
sure). The top of each file in `Art/machines/drafts/` says how the real thing works and why it is this large.
They show size, outline and ports; details and movements are only as far as the triangles went.

| Era | Draft | Size in the spec | Size now | Triangles | Why |
|---|---|---|---|---|---|
| 4 | reactor | 3 x 3 x 4 | 3 x 3 x 4 | 9,997 | A batch of 4.5 m3 makes 3 to 4 t of plastic a shift. Its wall carries off 150 to 200 kW; a larger one would run hot. The motor stands .55 m above the cells |
| 4 | column | 4 x 6 x 16 | 4 x 6 x 16 | 9,977 | 1.24 m across lets vapour rise at 1 m/s, for 1 to 1.5 kg of product a second. Twenty trays half a metre apart, on a skirt high enough for the reboiler |
| 4 | heat_exchanger | 2 x 4 x 2 | 2 x 4 x 2 | 9,991 | 400 bent tubes have 120 m2 and pass on 1 to 2 MW. Its tube bundle is pulled out to the front: 3 m must stay free there |
| 4 | radiator | 4 x 1 x 3 | 4 x 1 x 3 | 8,698 | 75 m2 of fins give 20 kW, enough for a hall of 250 m2. Higher would bring little, so it may only grow in length. No fan |
| 4 | cooling_tower | 6 x 6 x 8 | 6 x 6 x 8 | 9,933 | Cooling 3.5 MW takes 80 m3 of air a second, one fan of 3.6 m. The fan needs 4 m of depth, the laths 1 m in front and 1 m behind it; basin, laths and stack make 8 m |
| 4 | track | 3 x 4 x 1 | 3 x 4 x 1 | 1,442 | Standard gauge, sleepers of 2.5 m on a bed of stones |
| 4 | loading_station | 4 x 16 x 6 | **6 x 16 x 8** | 9,862 | The track takes 3 whole cells, legs and lift 1 m on the left, belt and stair 2 m on the right. A hopper for one wagon (50 t) above a wagon makes 8 m |
| 4 | locomotive | 3 x 12 x 4 | 3 x 12 x 4 | 9,033 | 600 hp, 70 t: engine, generator and radiator in a row, and a cab |
| 4 | wagon | 3 x 10 x 4 | 3 x 10 x 4 | 9,270 | 42 m3 or 50 t, on four axles; two slopes of 36 degrees so that everything slides out |
| 5 | electrolysis | 3 x 8 x 3 | **3 x 8 x 4** | 10,000 | 50,000 A make 15 kg of aluminium an hour; that takes 16 anodes. An anode with its rod is 1.9 m tall and has to be lifted over the edge: 4 m |
| 5 | heat_pump | 2 x 4 x 2 | 2 x 4 x 2 | 9,981 | 300 kW taken in, 400 kW given off, 100 kW of power. The tubes decide the length, two drums the width |
| 6 | gas_turbine | 3 x 8 x 3 | **3 x 9 x 3** | 9,884 | 4 MW. A generator for that at 1,500 turns is 2.8 m long, so 9 m and not 8. The stack stands 1 m above the cells |
| 6 | crystal_puller | 3 x 3 x 5 | 3 x 3 x 5 | 9,957 | 30 kg of silicon make a crystal of 11 cm by 1.5 m a day. The crystal needs a tube of its own length above the furnace |
| 7 | cleanroom | 4 x 8 x 3 | **8 x 4 x 4** | 9,942 | The long side is the front, since people work there. Four cabinets, two air locks. Blowers and filters lie on top of the room: 4 m |
| 8 | test_stand | 6 x 16 x 7 | **6 x 16 x 8** | 9,895 | An engine of 50 kN with its tube wants 300 kg of air a second. The exhaust has to leave above the intake: 8 m |
| 8 | aircraft | 28 x 24 x 8 | **28 x 24 x 9** | 9,840 | 8 t of freight for 1,500 km from ice: 28 t, 90 m2 of wing. If one engine stops the fin must hold the nose: 15 m2, so 9 m |

![The drafts from behind](A02/drafts-back.jpg)

## Small items for Era 1's recipes (A01, "if time is left")

![The eighteen items](A02/items.jpg)

Every item in `Data/items.json` has a model now: the seventeen A01 names, and slag. They have 42 to 496
triangles. A heap is what one metre of a full belt carries, 20 l; of parts it is one piece, as large as the
simulation counts it. Each lies along the belt with the middle of its foot at the origin, so a belt can carry
and turn it. Heat 1 is as hot as this thing ever gets: a bloom glows yellow, a brick only orange, and timber,
clay, frame and coil do not glow.

**A fresh agent named 18 of 18 at the first guess**, 50 to 95 % sure. It was the third one. The first had 16: it
took charcoal for coal and slag for coke. The second had all 18, but mixed up the two ores, saw shells in the slag
and called the bloom the worst made. Each time I repaired what it said. What the third one still minds: limestone
looks like folded paper, and quicklime is close to it; rod and bar differ only in thickness.

In Unreal, ore lies on both belts of the working line, as the picture above shows. A model of its own for each
thing on a belt is dear for small parts: one metre of a full belt holds about 150 rods (see question 12).

## Floor area of every building, by era

| Era | Building | Cells (w x d x h) | Floor | Height of the model |
|---|---|---|---|---|
| 1 | stove | 1 x 1 x 1 | 1 m2 | 1.9 m |
| 1 | bloomery | 2 x 2 x 3 | 4 m2 | 3.7 m |
| 1 | crusher | 2 x 3 x 2 | 6 m2 | 2.6 m |
| 1 | kiln | 3 x 3 x 3 | 9 m2 | 3.9 m |
| 1 | press | 2 x 2 x 3 | 4 m2 | 3.0 m |
| 1 | assembler | 3 x 3 x 2 | 9 m2 | 2.9 m |
| 1 | generator | 2 x 3 x 2 | 6 m2 | 2.9 m |
| 1 | bin | 2 x 2 x 2 | 4 m2 | 2.9 m |
| 1 | crate | 1 x 1 x 1 | 1 m2 | 1.0 m |
| 1 | controls | 1 x 1 x 2 | 1 m2 | 2.0 m |
| 1 | belts | 1 m wide | 1 m2 a metre | 1.6 m |
| 2 | drill | 3 x 4 x 6 | 12 m2 | 6.9 m |
| 2 | water_intake | 2 x 3 x 2 | 6 m2 | 2.0 m |
| 2 | inline_pump | 1 x 2 x 1 | 2 m2 | 1.0 m |
| 2 | boiler | 3 x 5 x 3 | 15 m2 | 4.0 m |
| 2 | steam_engine | 3 x 5 x 3 | 15 m2 | 2.7 m |
| 2 | separator | 2 x 3 x 3 | 6 m2 | 3.8 m |
| 2 | foundry | 4 x 4 x 3 | 16 m2 | 3.4 m |
| 2 | lathe | 2 x 4 x 2 | 8 m2 | 2.0 m |
| 2 | hot_belt | 1 m wide | 1 m2 a metre | 1.6 m |
| 2 | pipes | 1 m wide | 1 m2 a metre | 2.7 m |
| 2 | tank_small | 2 x 2 x 3 | 4 m2 | 2.9 m |
| 2 | tank_large | 4 x 4 x 4 | 16 m2 | 4.5 m |
| 2 | pole | 1 x 1 x 7 | 1 m2 | 7.0 m |
| 2 | bracket | 1 x 1 x 1 | 1 m2 | 1.0 m |
| 2 | ropeway_station | 4 x 8 x 5 | 32 m2 | 5.0 m |
| 2 | ropeway_tower | 2 x 2 x 10 | 4 m2 | 9.6 m |
| 2 | ropeway_bucket | 1 x 1 x 2 | 1 m2 | 2.1 m |
| 3 | blast_furnace | 5 x 8 x 12 | 40 m2 | 12.4 m |
| 3 | coke_ovens | 6 x 4 x 4 | 24 m2 | 4.9 m |
| 3 | converter | 4 x 5 x 6 | 20 m2 | 7.0 m |
| 3 | rolling_mill | 3 x 8 x 3 | 24 m2 | 2.9 m |
| 3 | wall_fan | 2 x 1 x 2 | 2 m2 | 2.0 m |
| 3 | roof_vent | 2 x 2 x 2 | 4 m2 | 2.0 m |
| 3 | blower | 2 x 2 x 2 | 4 m2 | 1.9 m |
| 4 | reactor (draft) | 3 x 3 x 4 | 9 m2 | 4.6 m |
| 4 | column (draft) | 4 x 6 x 16 | 24 m2 | 15.9 m |
| 4 | heat_exchanger (draft) | 2 x 4 x 2 | 8 m2 | 2.0 m |
| 4 | radiator (draft) | 4 x 1 x 3 | 4 m2 | 3.0 m |
| 4 | cooling_tower (draft) | 6 x 6 x 8 | 36 m2 | 8.0 m |
| 4 | track (draft) | 3 x 4 x 1 | 12 m2 | 0.4 m |
| 4 | loading_station (draft) | 6 x 16 x 8 | 96 m2 | 8.9 m |
| 4 | locomotive (draft) | 3 x 12 x 4 | 36 m2 | 3.8 m |
| 4 | wagon (draft) | 3 x 10 x 4 | 30 m2 | 3.9 m |
| 5 | electrolysis (draft) | 3 x 8 x 4 | 24 m2 | 3.8 m |
| 5 | heat_pump (draft) | 2 x 4 x 2 | 8 m2 | 2.0 m |
| 6 | gas_turbine (draft) | 3 x 9 x 3 | 27 m2 | 4.0 m |
| 6 | crystal_puller (draft) | 3 x 3 x 5 | 9 m2 | 4.9 m |
| 7 | cleanroom (draft) | 8 x 4 x 4 | 32 m2 | 3.9 m |
| 8 | test_stand (draft) | 6 x 16 x 8 | 96 m2 | 8.0 m |
| 8 | aircraft (draft) | 28 x 24 x 9 | 672 m2 | 9.0 m |

One of each: Era 1 45 m2, Era 2 139 m2, Era 3 118 m2, Era 4 255 m2, Era 5 32 m2, Era 6 36 m2, Era 7 32 m2, Era 8 768 m2.

## Sizes changed, and why

- **Eras 2 and 3: none.** Every machine keeps the cells the spec gave it.
- Heads of bucket lifts, masts and flues reach up to 1 m above the cells, as in Era 1: drill 6.9 m,
  converter 7.0 m, coke ovens and boiler 4.0 to 5.0 m, separator 3.8 m, foundry 3.4 m.
- **Drafts: six of 16 pieces differ from the spec**, each in one or two numbers. The table of drafts says why:
  loading station, electrolysis cell, gas turbine, clean-room row, test stand, aircraft.

## Guesses I made

**How the machines work**

- **Drill:** an auger brings broken ore up and drops it on a chute. The drive does not sink while it runs.
- **Foundry:** burns oil from a tank of its own, filled by hand. There is no oil port.
- **Boiler:** a screw lifts the coal; the pump for the water stands on the machine and needs a wire.
- **Steam engine:** its generator sits on the same shaft. Spent steam leaves by a port of its own, so
  the player has to lead it away or into a condenser.
- **Lathe:** makes shafts from bars; the bars travel on a small lift with hooks.
- **Water intake:** the water comes in through a pipe in front. The shore end of that pipe is not made.
- **Separator:** a magnetic drum. Rich ore is the dark one, on the left; waste goes out on the right.
- **Blast furnace:** three ports at the back (ore, coke, limestone), a skip hoist, pigs of iron in front
  on the left, slag on the left side. Hot blast comes in by pipe, gas goes out by pipe.
- **Coke ovens:** gas goes out by pipe. Water for quenching comes out of the ground, without a port.
- **Converter:** pig iron comes in cold and is melted on the way (nothing shows where). Lime rides up
  with it. It casts ingots in moulds on a chain.
- **Rolling mill:** the plate goes to and fro through one stand. Water runs round inside the machine.
- **Heat-traced pipe:** a cable is wound round it. Where its current comes from is not shown.
- **Ropeway:** the player lays rope between station and towers; the game draws it. The station loads and
  empties the tubs. A tower every 20 to 40 m is meant.
- **Power line:** three wires. The pole carries a lamp and a switch box at eye height.

**For the game**

- Rope and wire ports have a place, but "facing" says little: the game should take the nearest pair.
- Contents, needles, valves and gates are parts the game sets, as in A01.
- Things that lie on a machine's rollers are part of the machine and never move away. The game puts the
  travelling ones on the belt.

## Questions for the lead

1. **Shall players climb the machines?** Drill, converter, blast furnace, coke ovens and ropeway have
   stairs, ladders and platforms, but the collision boxes of most fill the whole footprint up to 1.9 m, so
   nobody gets up there. Boxes alone cannot make a stair; the kit would need slopes.
2. **Where does the trace heating's current come from?** A wire port on every eighth pipe, or for free?
3. **Does the water for coke ovens and rolling mill need a port?** Now it comes out of the ground.
4. **Hot blast:** the blast furnace takes air at a pipe port. Is that the blower's cold air, or does it
   need a stove of its own to heat it?
5. **Slag:** three machines give it (bloomery, blast furnace, converter). Is there a use for it?
6. **Pipes that cross a path:** the riser and the loop show it at 2 m, but a straight length without
   stands is missing. Shall I add it?
7. **How does an engine get to the test stand?** It is over 3 m long, too much for a belt. The draft takes it
   in on the left and gives it out on the right on trolleys on rails. The game would need a port for that.
8. **Railway:** the wagons' trucks do not swivel, because a moving part cannot carry another. So there is no
   curve and no switch yet. How should trains turn?
9. **Ports that do not exist yet:** a wide duct for exhaust (gas turbine), busbars (electrolysis cells pass
   50,000 A from one to the next), fuel. The drafts show shapes of their own for them.
10. **Room that must stay free:** the heat exchanger needs 3 m in front to pull its tubes. Does the game know
    space that costs no floor?
11. **The aircraft** takes 28 x 24 cells, but only body, wheels, ramp and stair touch the floor. May people
    and belts pass under the wings? It also needs a strip in front of its nose, by my guess 600 m. And its
    layout, engines on top of a high wing and a ramp behind, is that of a real type, the Antonov An-72. If
    that is too close, engines under the wing would change the outline most.
12. **Rods, wire and other small parts on a belt:** one model for each piece, or a bundle? A full belt holds
    about 150 rods a metre. I made single pieces. Bundles would cost less and look better on a belt.

## Known and left

**About the checking**

- Two fresh agents looked at each machine, one after the other, and after the third round of repairs a third
  one looked at 24 of the 28 machines of Eras 1 to 3. I checked the motor that was repaired after that myself.
- Agents that judged could see the names of new files in their `git status`. Some said so. They were told to
  go by the pictures alone, but the names may have helped.

**Found at the very last look (weight 2), not repaired.** Three rounds were used up.

- Belts: at a free end the belt has a sharp upper edge where it should go round its roller. A piece that follows hides it.
- Lathe: the grip of one lever touches the small handwheel above it.
- Water intake: the front flange hides most of the arrow plate behind it.
- Press: the glowing scale in its trough looks like torn paper.
- Stove: up close its fire is a few flat, sharp pieces.
- Foundry: a square conduit with sharp corners stands free in front of two of its motors.
- Plate belt: the inner side of its toothed wheels is a plain disc; the outer side is right.
- Kiln: its draw door glows red all over, while the straps and bolts on it stay cold.
- Coke ovens: the coke on the belt is one group of lumps again and again, each time with the same tall one.
- Power line: the stones round the foot of the pole have few, flat faces.

**Things that stand still or jump**

- A moving part cannot sit on another moving part in this kit. So the skip of the blast furnace does not
  tip, handwheels of the lathe and rollers of the mill's tables stand still, and the governor's sleeve too.
- The rope of the ropeway does not run, and no tubs travel through the station. The game has to do that.
- The bar in the lathe never gets shorter, and what lies in the foundry's moulds jumps at the end of a turn.
- The converter's mould chain runs on while the pot does not pour.
- The charging car of the coke ovens does not reach the oven at the left end.

**Things that look less real than the rest**

- Bricks of boiler and coke ovens are about twice as high as real ones. Smaller ones would cost the coke
  ovens about 5,000 triangles they do not have.
- The ropeway's tubs look nearly empty at night, since that picture shows contents at a third of their
  height.
- The blast furnace's shell is bare between its hoops, and its big pipes are bright; it is at its limit.
- Large gears of rolling mill and plate belt are flat discs without spokes.
- The rolling mill's plate has one thickness on both sides of the rolls.
- The wall bracket of the power line is shown without a wall, the wall fan without its wire.
- The float board of the tanks is full at the bottom, as on real ones. Two small pictures of a tank say so.
- Only the drive end of a plate belt shows a motor. A long straight line of `hot_4` shows none.

**What the kit cannot do yet** (builders asked for it)

- Ports of other kinds: rail, coupler, busbar, wide duct. Parts below the floor: flanges, pits.
- Slopes for collision boxes; stairs and railings that cost few triangles, for drafts.

**From the second family look, not done**

- The little motors under the belts' ends show no copper. It would cost too many triangles.
- The insulated pipe keeps its bright sheet, like the big pipes of the blast furnace.
- Two small poured feet are left on the coke ovens, under the water pipe and the gas pipe.

## What changed in A01's files

The branch is the same, so these files of A01 changed too:

- `kit/shared.py`, `kit/heavy.py`, `kit/parts.py`, `kit/run.py`, `kit/look.py`, `kit/style.py`: open motors
  with copper windings, broken rock and coke instead of round lumps, tubes that keep their width at
  corners, drums without dirty rings, a small maker's plate for belts, a rust colour. **Hot iron now turns
  from red to orange to yellow.** It was too pink, three judges said so. A01's report still shows the old glow.
- `unreal/material.py`: the same glow in the game.
- `machines/`: all of Era 1 but stove and controls. The two sections on "One family" say what changed.
- `make.py`, `build.ps1`: drafts go to `export/drafts/` and are not brought into Unreal.
- `unreal/showroom.py`, `unreal/in_unreal.py`, `unreal/import.ps1`: the working line, rows that hold all
  models, and movements that play in the map. `unreal/shot.ps1`: clean shadows.
- `STYLE.md`, `README.md`: what the judges taught us, how to make a set or a draft.

## Rebuilding it

    powershell -NoProfile -ExecutionPolicy Bypass -File Art\machines\build.ps1 -Unreal

This builds and checks every machine and every draft, builds the project's code if needed, brings Eras 1 to 3
into Unreal and lays out the map. In a fresh clone it took 308 s, 42 s of that for the project's own code. It has a time cap of 40 minutes for the models and one
for each step in Unreal; each Blender stops after 10 minutes, and at most three run at once.

- One machine with pictures: `build.ps1 -Names drill -Shots front,near`
- Only the drafts: `build.ps1 -Drafts`
- The working line, or the field of 200: `unreal\import.ps1 -Steps map -Layout line` (or `field`, `rows`)
- A picture from the running game: `unreal\shot.ps1 -Place line-left -Hour 11 -Out picture.jpg`
