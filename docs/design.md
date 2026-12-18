# Above Ambient: design

Owner: Shane. Only Shane (or the lead session) edits this file.

## Setting
An Earth-like world. Ores and minerals are modelled on real Earth minerals.

## Arc
Cold to hot. The game opens somewhere freezing, where heat keeps machines alive and early bases
cluster for warmth. Scaling up turns that heat into the main threat. The late game uses heat on
purpose: temperature differences become power, and cold sinks become resources.

## Pitch
A first-person 3D factory game where heat and airflow are actually simulated. Machines make heat,
heat spreads through air, floors and walls, and a factory has to be designed to shed it.

## Pillars
1. Heat is the core system. It must be readable: a thermal view shows why something failed.
2. Built for scale from the start: chunked, data-oriented sim on a fixed tick, idle regions sleep.
3. One system at a time. Later systems stay decoupled until each one is fun on its own.

## Later systems (not yet)
- Structural load: pieces have mass and strength; load flows to the ground; rechecked on build/remove.
- Geology: hidden 3D ore bodies found by surveying; grades vary; deposits deplete.

## Roadmap
1. Project setup + agent harness (build, test, run-sim, capture, perf).
2. Gray-box heat hall: a few heat-producing machines, simulated heat and airflow, thermal overlay.
   Question: is managing heat fun?
3. Scale test: 1,000+ machines, chunking, sleeping regions. Question: does the architecture hold?
4. Structural load as its own system, with a stress overlay.
5. Geology in world generation.
6. One coupling (likely heat weakening structures), only if the game needs it.
