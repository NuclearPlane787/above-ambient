# 004d — Map F in Unreal, a first try: report

Part D of spec 004. Run on Friday 25 December 2026, unattended. Unreal 5.9, one RTX 4090.
The map's data: `world/export/` of `above-ambient-mockup`, commit **1e1d4a9** (v0.3.0).

![The field station: The Anvil under the west wall of Frost Hollow](004d/1-station.jpg)

**The way in works, and I would go on with it.** One command, without a window, turns the export into the whole
8 x 8 km map in about two minutes: ground, colours, water, 47 solid rock formations, sky and clock, the player at
the field station. It loads in a second and draws about 250 frames a second at 1080p. The player walks to the West
valley flat, to the Steelworks flat and along every other trail of the map without a stop. 7 of 10 checks pass; the
three that fail are faults of the export, and none of them blocks the way.

**Two things in the game stand in the way of playing here.** Its build area is a box around the world's origin at
height 0, so nothing can be built anywhere on this map. And its compass is mirrored against the map, so the noon sun
stands in the north.

## How to build it

`Tools\world\build-world.ps1` (`-Force` replaces an older map). It gets the data, compiles the project if nobody has,
writes `Content/Maps/World.umap` and `Content/Maps/World/`, and ends with a picture from the station.
`check-world.ps1` then checks the map, `measure-world.ps1` measures and photographs it; each says at its top what it
can do. Nothing they make is committed.

To walk in it with the clock standing at noon:
`UnrealEditor.exe <repository>\AboveAmbient.uproject /Game/Maps/World -game -AAHour=12 -AAGameSpeed=0`

## Numbers

The PC was shared with up to five other Unreal runs, so every time here is too long.

| Measured | Value |
|---|---|
| Build, all in all | 128 s from nothing, the download of the data (43 MB) included; 98 s with `-Force`; 48 s of that inside Unreal. The first time ever on this PC, with an older version of the script: 263 s |
| On disk | `World.umap` 38.9 MB, 85 other files 13.7 MB |
| Load time | 0.9 to 1.0 s (the Valley map: 0.1 s) |
| Memory, in the editor's program | At the station 3.6 GB resident and 7.1 GB asked for (the Valley map: 2.9 and 5.1); 4.0 and 7.3 GB after a visit to all 47 formations |
| In the map | 2,017 x 2,017 heights in 1,024 landscape components, 21 colours, 11 waters, 47 formations with 337,766 triangles |

Frame times in ms at 1920 x 1080, noon, no frame limit, the best of four rounds:

| Place | Frame | Median | 99th percentile | GPU | Game thread | Every round |
|---|---|---|---|---|---|---|
| Station | 3.8 (264 a second) | 3.8 | 4.5 | 3.0 | 1.5 | 3.8, 4.1, 4.8, 5.0 |
| Saltgrass | 4.0 (248) | 4.0 | 4.8 | 3.0 | 1.6 | 5.3, 4.1, 4.0, 4.7 |
| Windpan | 4.2 (236) | 4.2 | 5.4 | 2.9 | 1.7 | 4.6, 4.2, 7.5, 7.7 |
| Long Strand | 3.8 (263) | 3.8 | 4.5 | 2.8 | 1.4 | 4.6, 4.8, 3.8, 4.2 |
| For comparison: the Valley map | 3.3 (306) | 3.2 | 4.1 | 2.4 | 1.5 | 3.3, 3.3, 5.1, 3.8 |

No grass, no tree and no machine stands on it yet: this is the price of the land alone.

## Checks

`check-world.ps1` runs the real game without graphics and compares it with the export. It takes a minute.

| Check | Result |
|---|---|
| In the build: heights and masks as the engine has them | All 4,068,289 heights and all 21 masks are the export's, bit for bit |
| The editor's own map check | 0 errors, 0 warnings |
| The player stands at the field station | Pass: at (-2740, 2280), feet 2 cm over the ground |
| The land has the heights of `height.png` | Pass: 4,225 places, 1.1 cm off at most, no hole |
| Ground within 0.5 m of the given height, 12 sites | Pass: 1 cm off at most, all over their flats too |
| The same, 91 deposits | **Fail: 74 of 91.** Worst: cyanopyrite4 1.54 m, rubiginite2 1.10 m, nixite1 1.04 m, limestone6 1.00 m |
| 47 formations in their places, turned right, solid | Pass: 47 of 47; 2,806 of 2,820 lines from outside met the rock within 5 cm of where its file has it |
| The Anvil's long horn | Pass: points to 21 degrees, 20.9 by its file |
| The foot of every formation within 0.5 m of the ground | **Fail: 45 of 47.** The Trunk 17.5 m (known), The Eyelet 0.86 m |
| No formation has an open edge above the ground | **Fail: 37 of 47.** The others: see below |
| Walk to the West valley flat, 35 degrees walkable | Pass: 828 m in 3:03 of game time, no stop; steepest ground 14 degrees, deepest wade 0.7 m |
| Walk to the Steelworks flat | Pass: 1,812 m in 6:41, no stop; steepest ground 14 degrees, deepest wade 0.5 m |

**All 17 trails** (`-AllTrails`), there and back: 52 km in three hours of game time, no stop anywhere. The steepest
ground is 33 degrees, on the path to Calving Bay; the deepest wade 0.9 m, on the way to the Chemical works.

**Every formation that promises a way has one.** The player walked through The Tent, both lanes of The Quarters, The Cleft,
The Honeycomb and the gap of The Giant Steps, under The Bridge and over it, and 50 m into The Blue Door. A capsule of the
player's size, tried every half metre, also gets between the blades of The Stone Wood, between the feet of Amber Fall and
under The Hood. Onto The Bridge one comes only from the north, over its two arms.

**The walker does notice steep ground:** sent straight over cliffs it stopped 7 times, each time where the land ahead
is 35.1 to 38.3 degrees steep.

## Pictures

Eyes 1.6 m over the ground, straight from the game, at noon where no hour is given. Is it a place one wants to walk
in? **Yes, wherever a landmark or a wall of the valley stands close (1, 2, 3, 6, 7, 8). On the open flats (4, 5) not
yet:** one colour runs from one's feet to the horizon, and nothing says how far anything is. The light of 003b fits; no
picture is too bright or too dark.

| | |
|---|---|
| ![The Quarters](004d/2-frost-hollow.jpg) **2** The Quarters near the West valley flat, 16:30, with The Beak on the rim: the best of them. The small dark holes in the rock are folded triangles in the export | ![The Gate](004d/3-the-gate.jpg) **3** The way out of the start valley: Valley Water, Cinder Head, the sea. The cliffs have the meadow's colour. The river's left bank is ragged, because the ground has a point only every 4 m |
| ![Saltgrass](004d/4-saltgrass.jpg) **4** From the Chemical works, 15:00: The Thorn, The Sail before The Knuckles, Windpan. Every landmark can be told from kilometres away; the plain is empty and too yellow | ![The Larches](004d/5-the-larches.jpg) **5** From the Larch works: The Oldest, The Whale, and The Giant Steps with their long shadow. Without its forest this is a desert |
| ![The Blue Door](004d/6-white-mountain.jpg) **6** The Blue Door, where the Ice Beck comes out of the glacier. The sun behind it stands in the map's north, at noon | ![The Lantern](004d/7-windpan.jpg) **7** The Lantern on the edge of The Cut |
| ![The Gateposts](004d/8-long-strand.jpg) **8** The Gateposts from Long Strand. The map calls them black stacks; their mask says pale ground | All 47 formations were photographed and looked at too: each stands upright and has the shape its description gives |

## Wrong with the export

1. **Deposits' heights** are those of the nearest sample of `height.png`, not of their own place: 17 of 91 are 0.5 to
   1.5 m off.
2. **Open edges above the ground**, through which one looks into hollow rock: The Frozen Fall 11.8 m up, The Fringe
   7.6, The Weeping Wall 5.5, The Window 5.2, The Fold 4.1, The Blue Door 1.5, The Comb 1.4, The Latch and The Eyelet
   under 0.3 m. A walker comes close enough to see it at The Weeping Wall's east end, behind The Fringe and at The
   Fold's north-west end.
3. **The Eyelet's foot** is given 0.86 m too high.
4. **Folded triangles.** About one in twenty of the 337,766 is folded back over its neighbour (16,031) or faces against
   its own normals (17,542). They show as small dark holes, most on The Window, The Plates, The Honeycomb and The Fringe.
5. **Loose splinters in the air**, one each: at The Window 54 m up, at The Stone Wood 11 m, at The Frozen Fall.
6. **The masks know the kind of country, not the rock.** Cliffs get the colour of the meadow below them, Rust Hill is
   white, The Gateposts are cream, Candle Rock is green.
7. **The land ends in a cut** at the west and north border, up to 775 and 809 m high, with nothing behind it.

The rock of The Trunk and The Causeway ends under water, as known.

## Wrong in the game, for this map

- **The compass.** The game has south at -Y (`UAATimeOfDaySubsystem::SunDirectionAt`; a test in `AAValleyTests.cpp`
  holds it there). The rows of `height.png` run from north to south, so on this map south is +Y. The sun rises in the
  east, stands in the north at noon and sets in the west, as it would south of the equator.
- **The build area.** Building and heat work in a box of 128 x 128 x 32 m at the world's origin, with flat ground at
  height 0 (`UAABuildSubsystem::GetBuildArea`, `AAHeatBridgeSubsystem.cpp`). On this map the box lies 230 m under the
  land, 3.6 km from the station. The sites would suit it: each is flat to 1 cm, from 60 x 60 m at the station to
  3,000 x 300 m at the runway.

Both are the same in the first evening's branch.

## About the engine

- Unreal 5.9's own `LandscapeEditorSubsystem` makes a landscape from Python in a commandlet, so no plugin was needed.
  The commandlet needs `-AllowCommandletRendering`; there is still no window.
- Python scripts also run inside the game: `-game -ExecutePythonScript=...`, even with `-nullrhi` and a fixed time step.
  All checks and pictures here are made so.
- The game compiles the ground's shaders when it first draws them and shows a grey grid until then: 16 to 22 s, once
  after the ground's material has changed. The build ends with such a first look, so nobody meets the grid.

## Guesses

- **Colours:** the ground colours of the map's repository, toned down and mixed with snow by mean temperature.
  Placeholders.
- **Water:** flat sheets. The sea reaches 60 km out. The lakes are 3 m wider than their outlines and the rivers 1.5
  times as wide as given, so that no gap shows beside the 4 m steps of the ground. One walks on the bed; only the
  frozen Station Tarn carries.
- **"Stands on the ground"** means: the foot within 0.5 m of it, and no open edge above it.
- **The walks** follow the trails of `world.json` and go on to the middle of each flat. The trail to the Steelworks
  begins at a fork, so that walk first follows the trail to the West valley flat.
- **Left out**, because the spec doesn't ask for it: the hut at the station, the 201 small waymarks (boulders, ice
  towers, poles), deposits, roads. The four formations without a mesh are part of the ground.
- No World Partition; Nanite for the rocks alone.

## Questions for the lead

1. **Which way is south?** I would turn the sign in `SunDirectionAt` and in its test, not the map.
2. **Where does the build area lie?** Either the import moves the map so that the station's ground is the origin: a few
   lines, and one can build on the station's flat and nowhere else. Or the area follows the base, which eight eras
   spread over 8 km need in any case. I would do the first now, to try the first evening in Frost Hollow, and plan the
   second.
3. **Who mends the export?** Points 1 to 5 belong into the map's own repository.
4. **What next?** Rock on steep ground first, then grass and larches: they give the scale that is missing.
5. `.gitignore` should get `Content/Maps/World*`. I was not to touch it.
