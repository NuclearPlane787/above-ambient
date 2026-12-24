# Decisions

- 2026-12-18 — Engine: Unreal Engine 5.9 (final UE5; improved official Unreal MCP). Move to 5.9.1 when it ships.
- 2026-12-18 — Core: simulated heat/airflow. Structural load and geology later, decoupled.
- 2026-12-18 — Clean room: nothing from Satisfactory in this repo.
- 2026-12-18 — Layout: C:\Dev on the SSD (the E: drive is a hard drive, too slow); worktree per agent.
- 2026-12-18 — Work flow: specs in docs/specs, reports in docs/reports, lead session on Shane's Mac.
- 2026-12-18 — Name: Above Ambient (repo/project id AboveAmbient). Entropic was dropped: a pending US filing for ENTROPIC by a studio covers classes 9/41/42.
- 2026-12-18 — Repo: public at github.com/NuclearPlane787/above-ambient, all rights reserved (LICENSE). Own assets only, no secrets.
- 2026-12-19 — Setting: Earth-like world, minerals modelled on real ones.
- 2026-12-19 — Arc: cold start (heat helps) -> overheat (heat hurts) -> heat engineering (temperature difference is power).
- 2026-12-19 — Git: .umap/.uasset no longer lockable; one Content owner per spec instead.
- 2026-12-19 — Machine trips: stop with hysteresis for now; damage undecided.
- 2026-12-20 — Heat: an energy-based (enthalpy) solver, so things can freeze, melt and boil.
- 2026-12-20 — Airflow: a room-and-opening network, not per-cell flow.
- 2026-12-20 — Players: single-player only. The sim stays bitwise deterministic on one machine (the tests rely on it); results need not match across PCs.
- 2026-12-20 — Build grid: walls sit on cell faces with their own conductance; 1 m snapping; 4 m foundations.
- 2026-12-20 — Units: the sim tracks mass; belts show kg/min, pipes m3/min; parts are counted.
- 2026-12-20 — Camera: first-person; the thermal overlay is a visor.
- 2026-12-20 — First hour (for now): arrive at dusk, get iron going, the night slows every machine, wall them in and let the bloomery heat the room.
- 2026-12-20 — Throughput (lead's default, reversible): limits come from physics. Belts carry volume and have a temperature rating; pipe flow comes from pump head and friction; machines are limited by the heat their room can remove; power lines trip when overloaded.
- 2026-12-20 — Sim limits: temperatures stop at 0 K and 1e6 K; negative machine watts are allowed (coolers, heat-absorbing recipes); fluid needs a composition, like lots.
- 2026-12-20 — Saves: may break until the first build players touch; from then on every update loads older saves.
- 2026-12-23 — World: map F, "Three summits", from the mockup (github.com/NuclearPlane787/above-ambient-mockup, `world/export/`). No single centre; several biomes with in-between ones.
- 2026-12-24 — Machine look: C, "Enamel", for now. Paint shows the kind of work; red, orange and yellow are kept for heat. The look is one table, so it can change later.
- 2026-12-24 — Belts and item ports: the top of every belt is at 0.5 m, and items enter and leave machines at that height, in the middle of a cell's edge. A belt and its load then fit in one 1 m layer of cells, and a player can hop over it.
- 2026-12-24 — Machine models: the front faces +Y, and the lowest grid corner is the origin. The game turns them (walls use rotation 0 = +X, 1 = +Y).
- 2026-12-24 — Era 1 sizes in cells, width x depth x height: stove 1x1x1, bloomery 2x2x3, crusher 2x3x2, kiln 3x3x3, press 2x2x3, assembler 3x3x2, generator 2x3x2, crate 1x1x1, bin 2x2x2, controls 1x1x2. Only a flue or mast may rise up to 1 m above that, so everything fits under a 4 m wall.
- 2026-12-24 — Pipe ports: the pipe's axis is at 0.5 m, in the middle of a cell's edge, like belts. A belt and a pipe never share an edge of a cell.
- 2026-12-24 — Sizes of Era 2 and 3 machines: the tables in spec A02. Eras 4 to 8 follow from its drafts.

The lead's answers to the questions of A01 and A02 (24 December 2026). All of them can still be changed.

- Heads: the head of a lift counts like a flue or mast. It may stand up to 1 m above the machine's cells.
- Ports: every port has a list of items it takes. A belt that brings anything else stops there and says why.
- Power: in Era 1 the starter generator feeds every machine near it, and the game draws those wires itself. From Era 2 on, players lay wires.
- Writing: no words on models, since the game ships in at least two languages. Numbers on gauges are fine.
- Climbing: players can climb machines that have stairs or ladders. This comes after the first playable build and needs slopes for collision boxes.
- Heat-traced pipe: one wire feeds a whole connected run, and it uses power. The wire port goes on the traced valve piece.
- Water: coke ovens and rolling mill get a water port. The mill gives its water back warm.
- Blast furnace: cold air from the blower works. Air that any heat exchanger has warmed saves coke. It needs no stove of its own.
- Slag has uses: crushed for concrete and paving, spun into wool for insulated walls and pipes.
- Pipes: add a straight length without stands, 2 m up, 1 m and 4 m long.
- Small parts travel on belts as bundles: rods, bars, plates, wire.
- Aircraft: engines under the wing. The drafted layout is too close to a real type. Floor counts only where it touches the ground; people and belts pass under the wings. The takeoff strip belongs to the airfield.
- Later, with their eras: ports for ducts, busbars and fuel; space that must stay clear; how an engine reaches its test stand; wagons whose trucks swivel, which needs moving parts that carry other moving parts.
- The game ships with a frame-rate limit switched on. It removes the slow frames A02 found.
- The machines' Unreal assets (about 40 MB) are built from `Art/machines/` with `build.ps1 -Unreal` and stay out of Git for now.

For spec 004 (24 December 2026).

- Heat runs on the game clock: conductivities and walls are real, only heat capacity is divided by 36 (a day is 40 real minutes). The x100 and x0.01 of spec 003a were the lead's mistake.
- Machines respond to the air around them, not to their own body. Furnaces have a hearth with a temperature of its own, and burn fuel.
- A room is what walls, floor and roof close in on every side. Doors and vents exchange air with outdoors. Everything else is outdoors, at the clock's temperature.
- Frost: an even, thin layer that lets the paint through, white on tops, edges and bolts, icicles from the lower edges. No noise patches. It has to read as frozen from far away.
- Machines don't wear or rust. How a machine looks tells its temperature and whether it runs, nothing else.
- Until spec 005 brings belts, machines draw from the nearest store within 40 m. Prices, orders and the night's test are the mockup's.
- World, from the mockup: climate by region (start valley -12 C on average, basin +12, coast +6, glacier edge -22, high plateau -8); rail reaches a railhead and a ropeway takes the last climb; 35 degrees is the slope of the ground itself; cold sinks have a size.
