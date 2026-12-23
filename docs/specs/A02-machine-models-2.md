# A02 — Machine models: Eras 2 and 3, and drafts for Eras 4 to 8

Goal: every machine of Early Access as a finished model in the look of A01, and a rough draft of each
later building so that its size can be settled.

Owner: agent c, in the same worktree and on the same branch as A01 (`spec/A01-machine-models`). MCP
port: 8003. Content owner: **no**, same rule as A01. Shane merges both specs as one commit.

## How this run works
- Start when A01's report is pushed. Hard stop and number of agents: in Shane's prompt.
- **Every rule of A01 holds here too:** the contract with the game, only the main session builds C++
  and starts Unreal, three rounds per machine, real machines as the reference and never another
  game's models, `git add` by file name, commit and push after every finished machine.
- Before the first new machine, read A01's report. What went wrong there more than once goes into
  `STYLE.md`, the kit or `check.py`, so it can't happen 18 more times.

## Read first
`docs/specs/A01-machine-models.md` and its report, `Art/machines/STYLE.md`, `Art/machines/kit/`,
`docs/decisions.md`.

## May touch
`Art/**`, `docs/reports/A02-machine-models-2.md`, `docs/reports/A02/`. Nothing else is committed.

## Added to A01's contract
| | Rule |
|---|---|
| Sizes | The cells below are the lead's decision for Eras 2 and 3. If the real machine doesn't fit, change the size by whole cells and say why in the report |
| Pipe ports | The pipe's axis is at 0.5 m, in the middle of a cell's edge, like belts. A belt and a pipe never share an edge of a cell. A pipe is 0.25 m across, 0.4 m with insulation |
| Wires and ropes | The game draws them. The model gives their points in the `.json`, as ports of kind `wire` and `rope`. These may be anywhere on the model |
| Large machines | Over 20 cells of floor or over 4 m tall: at most 80,000 triangles and 16 collision boxes |
| People | Whatever a person would work on (doors, valves, levers, gauges) is within reach of a 1.8 m person from the ground or from a platform the model has |
| Sets | A set is one job and one file. Its pieces line up on the grid and join without a gap |
| Paint | The kinds of work that exist in `kit/style.py`. If one is missing, add it at the end |

## Era 2
| Job | Cells w x d x h | Modelled on | You know it by | Ports |
|---|---|---|---|---|
| Drill | 3 x 4 x 6, mast to 7 m | rig with one long auger | a tall mast with a screw as thick as a person, rock climbing up it | ore out, power |
| Water intake | 2 x 3 x 2 | horizontal centrifugal pump on a bed | snail-shaped casing, motor in line with it, wide suction pipe | water in, water out, power |
| Inline pump | 1 x 2 x 1 | booster pump | the same casing, small, between two flanges | in, out, power |
| Boiler | 3 x 5 x 3, flue to 4 m | Cornish boiler in a brick setting | long riveted drum, fire door that glows, steam dome, safety valve | coal in, water in, steam out |
| Steam engine | 3 x 5 x 3 | horizontal mill engine with an alternator | crank and piston rod in the open, spoked flywheel taller than a person, governor balls. Not to be mistaken for Era 1's generator | steam in, exhaust out, power |
| Separator | 2 x 3 x 3 | magnetic drum separator | a wide drum turning in a trough, two chutes: dark ore, pale waste | ore in, ore out, waste out, power |
| Foundry | 4 x 4 x 3 | tilting crucible furnace with a wheel of moulds | a pot that tips, a ring of moulds, glow in both | metal in, castings out, power |
| Lathe | 2 x 4 x 2 | engine lathe | chuck, long bed, carriage, curls of metal in the tray | bar in, part out, power |
| Hot belt | the belt's pieces | slat conveyor | steel plates on chains instead of a belt | as the belt |
| Pipe set | 1 m wide | flanged steam pipe | straight 1 m and 4 m, corner, tee, riser, valve, wall sleeve, end. Each bare, insulated (jacket with bands) and heat-traced (a cable wound round it) | in, out |
| Tanks | 2 x 2 x 3 and 4 x 4 x 4 | riveted upright tank | ladder, manhole, and a float gauge that shows how full it is | in, out |
| Power line | pole 1 x 1 x 7, wall bracket 1 x 1 x 1 | timber pole | cross-arm with white insulators | wire points |
| Ropeway | station 4 x 8 x 5, tower 2 x 2 x 10, bucket 1 x 1 x 2 | freight ropeway with one moving rope | a large wheel lying flat under an open roof; a lattice tower with small wheels; a bucket that hangs and tips | items in or out, power, rope points |

## Era 3
| Job | Cells w x d x h | Modelled on | You know it by | Ports |
|---|---|---|---|---|
| Blast furnace | 5 x 8 x 12 | small coke blast furnace with a skip hoist | tall waisted tower, a ring pipe with blowpipes round its foot, a skip on a slope up the back | ore, coke and limestone in at the skip; iron out, slag out, air in, gas out |
| Coke ovens | 6 x 4 x 4 | short battery of slot ovens | a row of tall narrow doors with glowing seams, a charging car on top | coal in, coke out, gas out |
| Converter | 4 x 5 x 6 | Thomas converter, the basic Bessemer type | a pear-shaped pot on two bearings that tips, flame at its mouth | iron in, steel out, slag out, air in, power |
| Rolling mill | 3 x 8 x 3 | two-high reversing plate mill | two rolls in a heavy frame, big screws on top, roller tables on both sides, a glowing plate | slab in, plate out, power |
| Fans | wall fan 2 x 1 x 2, roof vent 2 x 2 x 2, blower 2 x 2 x 2 | propeller fan, powered roof vent, centrifugal blower | blades behind shutters that open; blades under a hood; a snail casing with a square mouth, wider than a pump's | power; blower: air out |

Not here: the field station. It is a building and needs its own design.

## Stages

### Stage A — Eras 2 and 3 (a workflow, 18 jobs)
As A01's stage 3: one agent builds, a fresh agent who sees only the pictures says what the machine
does, what is broken and what looks like a placeholder. Three rounds at most.

### Stage B — One family
As A01's stage 4, with all machines of Eras 1 to 3 together: by day, running at night, frozen, and as
outlines. Look hardest at the pairs that are alike: generator and steam engine, pump and blower,
bloomery and blast furnace, crusher and separator.

### Stage C — In Unreal (main session alone)
As A01's stage 5, with everything. Also one working line put together from the models: drill, belt,
crusher, separator, belt, blast furnace. Every port meets the next one, at the same height.

### Stage D — Drafts for Eras 4 to 8 (a workflow, 12 jobs)
It needs only Blender, so it may run while the main session does stage C. One agent each, one round
and one repair. A draft has the right size, the right outline, its main parts and its ports, and at
most 10,000 triangles. Two pictures: front and back. The top of the file says how the machine works and
why it has this size. Change the size freely. Keep drafts in `Art/machines/drafts/` and out of stage B.

| Draft | Start from | Modelled on |
|---|---|---|
| Reactor (Era 4) | 3 x 3 x 4 | stirred pressure vessel with a jacket |
| Distillation column (4) | 4 x 6 x 16 | column with reboiler and condenser |
| Heat exchanger (4) | 2 x 4 x 2, and a radiator 4 x 1 x 3 | shell and tube; finned panel |
| Cooling tower (4) | 6 x 6 x 8 | tower with a fan on top |
| Railway (4) | track 3 x 4 x 1, loading station 4 x 16 x 6, locomotive 3 x 12 x 4, wagon 3 x 10 x 4 | standard gauge |
| Electrolysis cell (5) | 3 x 8 x 3 | aluminium pot with anode bars |
| Heat pump (5) | 2 x 4 x 2 | screw compressor on a skid |
| Gas turbine (6) | 3 x 8 x 3 | small industrial turbine with its generator |
| Crystal puller (6) | 3 x 3 x 5 | Czochralski furnace |
| Cleanroom line (7) | 4 x 8 x 3 | glovebox line under a ceiling of filters |
| Engine test stand (8) | 6 x 16 x 7 | thrust frame with an exhaust tube |
| Aircraft (8) | 28 m wingspan, 24 m long, 8 m tall | twin-engine freighter with a high wing and a rear ramp. Its own design, not a real type |

### If time is left
The items from the last section of A01.

## Acceptance
- Eras 2 and 3: the same as A01.
- The line of stage C stands in Unreal with every port meeting the next.
- Every draft has a size and a reason for it.
- One command still rebuilds everything, with a time cap.

## Report
`docs/reports/A02-machine-models-2.md`: first one picture of all machines of Eras 1 to 3, then one of
the drafts. The same table as A01. A second table with the floor area of every building by era, which
the lead needs for the map. Numbers from Unreal, sizes changed and why, guesses, questions. Pictures as
`.jpg`, at most 500 KB each, at most 20.

## Out of scope
Finished models for Eras 4 to 8, the field station, game code, sounds, smoke and steam. No downloaded
models or textures, no mesh or image generators.
