# Machine models
All machines are built from Python code in Blender: no downloads, no hand work. Change the code, run it, get the machine again. `STYLE.md` says what they look like.

| File | What it does |
|---|---|
| `STYLE.md` | the look, on one page: sizes, shapes, materials, colours, heat |
| `machines/*.py` | one file per machine: `CELLS`, `FAMILY`, `build(k)`, if you like `TRIANGLES`, a limit of its own. Sets of pieces (belts, storage) have `PIECES`. `items.py` holds what travels on the belts |
| `drafts/*.py` | rough drafts of the buildings of Eras 4 to 8, at most 10,000 triangles each: size, outline, ports, what stands where. They never go into Unreal |
| `kit/parts.py` | the kit: places, basic shapes, moving parts, ports, collision, export |
| `kit/shared.py` | what machines share: ports, lift, motor, belt drive, flywheel, bearing, door, feet, profiles, bricks, heaps, decks |
| `kit/heavy.py` | more of them, mostly for larger machines: chute, trough that turns, roller table, fan of rollers, flue, valve, switch post, snail casing, mast, rope wheel, winch, stairs, roof |
| `kit/motion.py` | the kinds of movement, and what they mean |
| `kit/ice.py` | the icicles: a second mesh, made for each machine by itself |
| `kit/style.py` | colours and proportions, in one table. A style changes every machine at once |
| `kit/check.py` | what a machine must pass |
| `make.py` | builds one machine or set, checks it, takes its pictures, exports it |
| `ask.py` | answers questions about a machine: what a picture shows at some place, which parts run through each other, what each line costs in triangles |
| `build.ps1` | rebuilds all of them with one command, under a time cap; with `-Unreal` up to the finished map |
| `group.py` | all machines in one picture, and each as a black outline |
| `sheet.py` | puts pictures side by side, for reports; needs Pillow |
| `frost/` | the look of frost: a small picture and the text that puts it on a machine. `unreal/material.py` reads both |
| `unreal/` | the way into the game: `import.ps1` (models, materials, map), `shot.ps1` (a picture from the running game), `check-bars.ps1` (the test of the way in) |

## Running it
Blender 5.2 LTS, from this folder:

    & "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --python-exit-code 1 -P make.py -- bloomery front,back,near,night,above,export

That is: machine, pictures wanted, style (C if left out). `export` alone checks and exports without a picture. Pictures go to `out/`, models to `export/`, those of drafts to `export/drafts/`; none of it is committed. A draft is called `drafts.reactor`. A look from anywhere is `ex/ey/ez/ax/ay/az`: from the eye to the aim, with `h` behind it for hot, `r` for running, `hr` for both; the person is left out there. `front@.3` shows everything that moves at that part of its cycle, contents at that level. `check` only checks. `belts:belt_end` is one piece of a set by itself. Blender shows no frost and no icicles; for those see "Into Unreal".

What is that spot in the picture, and which line made it? Which parts run through each other? What does each line cost?

    ... -P ask.py -- bloomery pixel near 512,300 640,410
    ... -P ask.py -- bloomery cross .012
    ... -P ask.py -- bloomery triangles

At most three runs at once on one computer; further ones wait. A run ends after ten minutes. Exit code 1: a check failed.
Everything at once, from nothing to the map in Unreal: `powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1 -Unreal`. `-Names crusher,separator` or `-Drafts` builds only those.

## A new machine
```python
"""Name, w x d x h m. What it does and how the real one works, in up to ten lines; then what each visible part is for."""
CELLS, FAMILY = (2, 3, 2), "break"
import math
from mathutils import Matrix, Vector
from kit import motion

def build(k):
    k.box((1.6, .5, .77), "paint", at=(1, 1, 0))                     # stands on `at`, the middle of its underside
    for x in (.4, 1.4): k.bearing((x, 1, .9), (1, 0, 0), r=.035, drop=.135)
    with k.moves("wheel", (1.86, 1, .9), (1, 0, 0), motion.turn(60)):
        k.rod((.25, 1, .9), (1.94, 1, .9), .035, "steel"); k.flywheel((1.88, 1, .9), (1, 0, 0), .45)
    k.item_port("+y", 0, "ore", "in", deep=.3)
    k.collide((0, 0, 0), (2, 3, 1.9))
```
- Metres, z up. The machine stands on x 0..W, y 0..D, z 0; **its front is y = 0 and looks to -y.** In Unreal the front looks to +y; `export` turns it.
- Nothing sticks out of the cells. Only a flue, a mast or the head of a lift may stand up to 1 m above them.
- `k.on(side, along, into=...)`, `k.place(at, turn)` and `k.face(at, axis)` give you a space to build in, for example to make something once and set it on another side. Read their first lines in the kit. From a to b along +y with `up` z, an outline's "right" is -x; along -y it is +x.
- Seen from the front, x runs to the right. `k.on("+y", .5)` is .5 m from the left corner **as seen from behind**, so at x = W - .5.
- Overlap parts by a few millimetres where they join. Never let two faces lie in the same plane: they flicker. Nothing hangs in the air; the check finds what isn't joined to the floor, to 4 mm.
- `**k` at the end of every part takes `heat`, `frost`, `soot`, `tone`. Heat and soot can be functions of the place: `heat=lambda p: .9 if p.z < .5 else .3`. A part added to a finished machine gets its own `tone=`: without one it draws from the shared chance, and everything built after it changes a little.
- Round parts with fewer than 10 sides look faceted: edges over 38 degrees stay sharp.
- Hidden faces of the body are dropped by themselves, those of moving parts are not. The floor counts as closed. Cheap small boxes: `bevel=0` (12 triangles instead of 44); the style makes other bevels 1.4 times as large, and leaves out bolts under r .010; a `lathe` profile that does not start and end on the axis is a sheet and counts twice.
- Round brickwork: `k.brick_round(at, line, cuts=[(degrees, half width, where the round top begins)])` cuts the bricks along an opening; set a `k.arch` into it.
- Loose ore, coal, slag: `k.heap` for a mound, `k.rubble(spot, rise, grid)` for a bed between slanting walls. `broken=True`: rock fresh from the rock face, ten faces a stone, for ore that lies in the open where one stands before it. Loose pieces are not tested for running through sheets: look at a chute from below too.
- Shapes that grow or bend: `k.loft([ring, ring, ...], mat)`, with rings from `k.oblong(at, wide, deep, r)`: beds, hoods, tapered castings. A bar bent round corners: `k.band(points, wide, high)`. Timber: `k.balk`, `k.planks`; angle irons: `k.angle`.
- Stones, bricks and cracks fall the same way every time, by their place: a change somewhere else doesn't move them. For chance of your own: `r = k.dice("what", at).uniform`.
- A fire: `k.embers(spot, rise, grid)`, a bed of coals whose faces glow each in its own tone; `k.ember` is one lump, coal or iron; with `broken=True` it is sharp and angular, for coke and slag. `k.lump` is one stone broken from the rock. `k.coal(at, size, hot, top=.24)` is a round coal, hot below and dark on top, 80 triangles; `k.billet(a, b, r, hot=1)` a charred log with glowing cracks, about 600.
- A switch that opens when the machine is off: `k.switch_post(..., moves="main_switch", needle="load_needle")`; `opens=30` where there is little room before it (51 degrees is the usual); a needle the game sets: `k.gauge(..., name="pressure")`.
- A window with something to see behind it stays open between its bars: `glass` is not clear.

**Ports.** Items and pipes meet the machine in the middle of a cell's edge, .5 m above the floor (`PORT_HEIGHT`). Use `item_port`, `pipe_port`, `wire_port`: they make the shape and tell the game. A pipe port costs about 1,100 triangles with its stand and its arrow; `plain=True` leaves out ring and bolt holes and saves 140, for drafts. `item_port(..., fine=True)` where ore, slag, coal or lime lies loose on it: plates between the rollers; `arrow=-1` puts its arrow on the left, `arrow=0` leaves it out where the machine has its own. A belt and a pipe never share an edge of a cell. `k.hand(name, at)` marks a place where a person puts something in or works something. Rope points: `k.port("rope", name, at, facing)`. The arrow of `pipe_port` stands on a tilted plate over the flange, where one reads it from the front; `plate="slate"` makes the plate dark, for pale machines; `plain=True`, for drafts, lays the arrow flat on the pipe.
- A machine two cells wide has its middle on the line between two cells, but things come in at x .5 or 1.5. Let them in at the back on one side and out in front on the other, straight through the middle at a slant; or let a chute turn (`k.trough`), or a fan of rollers (`k.fan`).
- A machine fed from the top has a lift: `k.item_port("+y", 0, "ore", "in", deep=.55, legs=2)`, then `with k.on("+y", .5, into=.55): k.lift(spout=(1.0, 1.9), port=0)`. It finds its own height, and boards lead things into its mouth. The spout may turn to one side: `(x, y, z)`. What lies in the buckets: `load="ore"`, or a function `(at, size)` that makes one lump. Ore slides from 35 degrees on.
- Room a part needs, in metres: lift of width .28: .48 from its middle to the motor's side, .29 to the other, .45 deep, and .23 above its upper shaft. `valve` of radius .039: .22 from the pipe's axis to the front of its wheel. `switch_post(post=False)`, board .20 x .28: .24 x .32, stands out .16; with its post: .30 wide, its handle .19 before the middle of the post. Wire port: .17 high, .13 across.
- `machines/crusher.py` shows how things cross a machine two cells wide: in at the back on one side, out in front on the other, by a slanting chute.

**Moving parts.** `with k.moves(name, pivot, axis, motion.turn(60)):` everything inside becomes a mesh of its own. See `kit/motion.py`; `setting` turns what the game sets (a lever, a needle), `shifting` moves it along a straight way (a gate, a damper plate). The check moves each part through its whole cycle; it may touch what holds it only within `bearing` metres of its axis (.12 if you say nothing). What lies loose in a machine (`heap`, `rubble`, `lump`, `belt_drive`, or `loose=True`) may be touched; give `loose=True` also to a spring or to the clip a switch blade drops into.
- What the game sets (`motion.setting`: switches, valves, needles, dampers) stands as modelled while the machine is off. `run`, 0 to 1, says where it stands while it runs; left out, a switch is on, a door shut, the rest at .6. The pictures `near` and `night` show it so.
- A drive belt needs no `k.moves`: `k.belt_drive(a, ra, b, rb, axis, turns=60)` with axis and turns of the wheel at a; its surface runs by itself. A conveyor belt turns down at both ends of a piece in a round of 2.4 cm (`NOSE` in `belts.py`).
- `per_minute` of two wheels on one belt goes against their radii. A crank that turns `per_minute` moves its piston, slide or jaw at the same `per_minute`; name them in each other's `mates`.
- Every motor gets its wire: a steel pipe (`k.pipe`, radius .012) from the switch to its box.
- `k.motor` is a smooth open motor with copper windings, as before 1930. In drafts, which play later, it gets cooling ribs by itself (`k.modern`).
- The nameplate for pieces that may cost little, like belts: `k.mark(at, wide)`, a third of the triangles of `k.nameplate`.

**Icicles** come by themselves; there is nothing to build. They hang along the lowest edges of faces of the body that look down and outwards (normal z from -.97 to -.30), where the edge is 5 cm or longer, 16 cm of air are below it, the part's `frost` is .6 or more, and somebody outside can see the place. About 9 on a metre, in groups, 3 to 20 cm long, most of them short; 20 triangles each, at most 700 on a machine. Moving parts carry none, and none hangs where one passes. The same machine always gets the same ones. They aren't counted in the triangles of the machine. `heat` keeps no icicle away: give a lining or a fire door its low `frost`. Drafts and items get none.

**Sets.** A file with several pieces that join, as the belts, has `PIECES` (each with `cells`, `build`, its own limit of `triangles`) in place of `CELLS` and `build`, and a `LAYOUT` for the pictures. Pieces join on the edge of a cell without a gap: what runs on ends exactly on the edge, and both sides have the same section there.

**Items.** What travels on a belt is a piece in `items.py`, at most 500 triangles, called `item_` and its id in `Data/items.json`. `item=True` puts the origin in the middle of its foot, so that a belt can carry and turn it, and it needs no port. It lies along the belt (y) and is as large as the simulation says: loose goods are the heap on one metre of a full belt, 20 l; of parts it is one. Heat 1 on an instance is as hot as this thing ever gets.

**Drafts.** As a machine, but one round and one repair: the top of the file says how the thing works and why it has this size, and which size the spec proposed. A machine that takes the draft's place starts from its file, keeps its ports if it can, and moves to `machines/`.

**Large machines,** over 20 cells of floor or over 4 m tall: may have 80,000 triangles and 16 boxes instead of 40,000 and 8; `kit/check.py` sees it by `CELLS`.

**Collision.** 1 to 8 boxes, `k.collide(low corner, high corner)`, up to 1 m above the cells where a mast or a lift stands there. A person walks along every side with a shoulder on the machine and is never caught: mostly one box over the whole outline up to 1.9 m, and others above it.

## What `make.py` writes
One mesh, one more for each moving part, and one for the icicles, `<machine>__ice`; one material for the ice and one for all the rest. The `.json` beside it: cells, `ice`, ports, moving parts with pivot, axis and motion, collision, triangles, all in the game's axes in metres. Vertex colours: red clean, green heat, blue frost, alpha shade. UV 0 is a place in the palette (column = material, row = family); UV 1, where a belt runs, is metres along it and its speed in metres a second at full run. What lies in the mesh of the icicles instead stands at the top of `kit/ice.py`.

## Into Unreal
    powershell -NoProfile -ExecutionPolicy Bypass -File unreal\import.ps1
    powershell -NoProfile -ExecutionPolicy Bypass -File unreal\shot.ps1 -Place bay-crusher -Hour 11 -Out picture.jpg

`import.ps1` brings in everything in `export/`, headless and as often as you like, into `/Game/Machines` (not committed). It fails if a size is more than 1 cm off Blender's, a machine leaves its cells, or a single triangle is lost on the way. The descriptions go along as plain files, `Content/Machines/Json/<name>.json`: the game reads them there. The map has one of four layouts:
- `-Layout rows`: each machine five times under signs, at rest, frost 0.35, frost 0.65, frozen, running; then all of them together, five times. Places: `bay-crusher`, `near-crusher` (the frozen one from 2 m), `read-crusher` (the signs from 15 m), `line-frozen` and so on; all of them stand in `unreal/out/places.json`.
- `-Layout single`, at most 11 `-Names`: each machine alone, 100 m from the next one, at frost 0, 0.35, 0.65 and 1, or at one `-Frost`. Places: `2m-crusher`, `6m-crusher`, `25m-crusher`; with four levels `6m-crusher-0.65`. This is the one for judging frost.
- `-Layout field`: 200 machines as instanced meshes, for the frame time; with `-Frost 1` all of them frozen, icicles too.
- `-Layout line`: a working line, port to port.

What they hold:
- One mesh for the body and one for each moving part, named `<machine>` and `<machine>__<part>`. The body lies on x 0..W, y 0..D; a moving part is placed at its `pivot` from the `.json` and moves about it.
- **Frost** lies on the machine by `Look/M_Machine`, from the frost number alone. A machine without frost doesn't pay for it. By moonlight it adds a little light of its own (`Moonlit` in `frost.hlsl`): the moon is blue, and under it the frost that looks right by day and by lamplight looked like dark blue paint. For that it reads the sky's second directional light, so a map without one has nothing of it.
- **Icicles** are a mesh of their own, `<machine>__ice`, with the material `Look/M_MachineIce`. The `.json` has `"ice": {"mesh": "<machine>__ice", "from": 0.7, "to": 1.0, "icicles": 407, "triangles": 8140}`; a piece with no place for icicles has no `ice` and no such mesh. The game puts it in the place of the body, with the same four numbers, while frost is above `from`. The material does the growing, from the root down, from nothing at `from` to full length at `to`. No collision.
- One material for all but the ice, `Look/M_Machine`. UV 0 picks a point of the palette: 32 columns for materials, 16 rows for kinds of machine. New colours change two small pictures and no mesh.
- Four numbers per instance: per-instance custom data 0 to 3 on instanced meshes, custom primitive data 0 to 3 on a mesh of its own. 0 heat and 1 frost, 0 to 1 each. 2 run: 1 at full speed, 0 standing; above 0 its lamps are lit. 3 phase: how many seconds its belts have run already, so that they stop and start without a jump.
- Vertex colours reach the material as they were in Blender, to 1 part in 255: the glTF importer converts them once and building the mesh converts them back. `M_Machine` has nothing to undo.
- Nanite must not mix UVs (`lerp_u_vs` off): a number half way between two materials is a third material.
- Unreal draws no backs of faces. The kit gives sheets without thickness a second side, and `kit/check.py` looks for holes.
- Dark splinters on round shapes in a still picture are old shadows: Unreal keeps them while the sun stands still, also those it drew from coarse meshes during loading. `shot.ps1` draws them anew (`r.Shadow.Virtual.Cache.ForceInvalidateDirectional 1`). In the game the sun moves, so nothing is needed there.
- After a change of material take a picture to throw away first, with `-WarmupFrames 1500`, and look at it. Until the shaders are ready, Unreal draws everything in a plain gray-brown stand-in, and says nothing. 1500 frames have been too few at times: then take it again.
- How bright frost looks depends on what lies around it: the eye of the game gets used to the brightest things in the picture. Over a dark floor frost burns out to plain white; so `rows` and `single` have a floor nearly as bright as the snow of the valley.
