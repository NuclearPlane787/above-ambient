# 004: The first evening, a report

Leading session on branch `spec/004-first-evening`, worktree `C:\Dev\AboveAmbient-wt\b`. Unattended run on Friday 25 December 2026,
from about 00:40 KST. Hard stop 15:00 KST.

## How Shane plays it
1. Start `C:\Dev\AboveAmbient-wt\b\Saved\Package\AboveAmbient.exe` with a double click. It fills the screen, Alt+F4 ends it. If Windows asks about the network, either answer will do.
2. It is 16:30 and -5 °C. The hut in front of you holds the store and the notice board. You have one of each machine: **B** opens the menu, a click places, **R** turns.
3. The survey's test runs from 17:30 to 07:30: iron without a break, 3 frames, no machine below 80 % of its speed. Walls and a roof on foundations keep the heat of the fires in. **E** on a machine says what it does and what slows it.
4. **V** shows the heat. **F**, held down, makes time run eight times as fast and lets go by itself when something happens.
5. **F6** saves, **F7** loads, **H** lists all keys. In the morning the notice board in the hut says how the night went, and a sledge brings goods.

From 16:30 to the test are only 100 real seconds. `AboveAmbient-at-14.cmd` beside it, also with a double click, starts at 14:00, and there are six minutes (question 1).

![The arrival](004/arrival.jpg)

## Summary
The first evening can be played as a packaged game, from the arrival to the morning and on into the next days. Everything the spec asks for is built and tested, with one exception: evening 3 ends in failure by heat, but not in the spec's words (question 6).
- Six fresh players, agents that saw only the screen and knew only the keys, all reached the first morning; five of them passed the night. Two more played on through the second day and passed both nights. What stopped them is repaired.
- All 426 tests pass, with the machine models and without them. So do the checks of every key, of Play in the editor, and of the packaged game.
- 60 machines at work take 5 to 6 ms a frame at 1080p (limit 8.3), and the sim 0.11 ms a step (limit 1).
- Three things need a decision first: only 100 real seconds lie between the arrival and the test (question 1), by night there is nothing to do (question 2), and the sledge brings too little ore for a second night (question 4).

## What is done
| Stage | State | In one line |
|---|---|---|
| A1 scale | done | one file, `Data/scale.json`: 1 sim second is 36 clock seconds, everywhere |
| A2 heat paths | done | walls and slabs hold heat, films, sky, deep ground |
| A3 rooms and openings | done | all 61 target numbers hold (tables below) |
| A4 machines feel the air | done | slow, freeze, trip and come back by the air around them |
| A5 fires | done | stove, kiln, bloomery with fuel, flue and hearth (table below) |
| A6 recipes, goods, stores | done | whole pieces, lists of recipes, one store within 40 m |
| A7 calls | done | old `Merge` and `AddBelt` are gone |
| A8 speed | done | 12 huts, 60 machines: 0.11 ms a step (limit 1), 0.12 ms for the rooms after the worst single change (limit 2) |
| B1 packaged game | done | `package.ps1`: two minutes, 1.1 GB, first picture two to three seconds after the start |
| B2 real machines | done | six machines and the store, 43 moving parts, heat glow, frost and icicles from the sim; gray boxes with a line on the screen when `Content/Machines` is not built. The crate has a model too, but crates are only a number in the menu so far |
| B3 bridge, visor, new pieces, station | done | the hut from pieces equals the bare sim to the last bit; the visor sees walls and floors behind machines |
| B4 prices, menu, crates, sledge | done | 14 pieces, each two key presses away |
| B5 windows, room panel, fast time | done | |
| B6 the night, the board, orders | done | |
| B7 saving | done | F6 and F7: pieces, sim, goods, clock, orders, player to the last bit, and how far each machine is frosted. A save that can't be read says why in plain words |
| B8 proof | **evening 3 not as written** | evenings 1, 2 and 4 end as written (below); every key checked, in the packaged game too; Play in the editor without an error; eight fresh players in three rounds; frame time |
| B9 ten days, random players | done | ten days: the books of goods and heat close, a step takes as long on day 10 as on day 1, a game loaded after day 5 goes on to the last bit. Forty random players x 500 things: all forty without a fault. What broke on the way is below |
| C1 frost, C2 icicles, C3 look test | done | every answer on the new frost says frozen, iced or frosted, by day, moonlight and lamplight (below). 200 frozen machines cost less than 0.1 ms more a frame (limit 0.2) |
| C4 small flaws | done | all ten repaired; of the four machines looked at again, drill and assembler got a repair, ropeway and tanks needed none |
| D map | done, on its own branch | `spec/004d-map`, report `docs/reports/004d-map.md` there: one command builds the 8 x 8 km map in two minutes, and the player walks all 17 trails without a stop. The bare land runs at about 250 frames a second. 7 of 10 checks pass, the other three are faults of the export. Nothing can be built there yet: the game's build area is a box around the world's origin |

**Partly done or left out**
- Evening 3 ends in failure by heat, but not in the spec's words (below, and question 6).
- White stones lie in the kiln whatever it makes, and the crusher's chute is always full: the models can't show their goods yet.
- The survey's messages, the machines' names and the results of old nights are saved as finished words. In a Korean game an old save would show them in English.
- Seen through the visor, a wall that a stove warms from behind may lag by up to half a minute.
- The open notice board costs 0.1 to 0.2 ms a picture, 0.46 in its worst case.
- `docs/sim-model.md` still describes the old model of heat. No part of this run was allowed to touch it.
- `first-night.ps1` and `captures-003b.ps1` are gone. What they did, `evenings.ps1` and `capture.ps1` do now; the pictures of report 003b can't be made again.

![A frozen dawn: evening 1, everything outdoors](004/evening-1-dawn.jpg)

## The tables of A3, target and measured (°C)
Every number lies within the spec's tolerance, and within 0.005 K of a second program written apart from the game (`heatref`).

**Table 1, settled at -20 outdoors, 6 x 6 x 4 m, 10 kW** (within 1.5)

| Wall | door shut | door open |
|---|---|---|
| brick | 20.2 / 19.8 | -7.1 / -7.1 |
| timber | 22.9 / 23.0 | -6.9 / -6.9 |
| steel sheet | -4.0 / -3.9 | -10.5 / -10.5 |
| insulated panel | 143.5 / 143.8 | -4.6 / -4.6 |

**Table 2, the first night** (within 1.5)

| Wall | 18:00 | 22:00 | 05:00 |
|---|---|---|---|
| brick | 10.8 / 10.8 | 17.7 / 17.7 | 21.1 / 21.1 |
| timber | 16.5 / 16.5 | 30.8 / 30.8 | 25.2 / 25.2 |
| steel sheet | 8.4 / 8.4 | 3.6 / 3.6 | -3.7 / -3.7 |

**Table 3, brick, 12 x 12 x 6 m, heaters of 60 kW, settled** (within 5 % of the rise)

| Heaters | shut | door and roof vent open |
|---|---|---|
| one | 53 / 52.2 | -3.6 / -3.6 |
| two | 129 / 127.5 | 7.8 / 7.8 |

**Table 4, the first evening's huts** (within 2.5)

| Hut | 18:00 | 22:00 | 05:00 | 14:00 |
|---|---|---|---|---|
| 8 x 8, one bloomery, shut | 12 / 12.1 | 41 / 40.6 | 46 / 45.5 | 54 / 53.9 |
| 8 x 8, two, shut | 26 / 26.2 | 79 / 79.1 | 95 / 95.1 | 105 / 105.2 |
| 8 x 8, two, door open | 14 / 13.7 | 21 / 20.9 | 13 / 13.4 | 29 / 29.0 |
| 8 x 12, one, shut | 8 / 7.7 | 28 / 27.9 | 28 / 28.2 | 36 / 36.4 |
| 8 x 12, one, door open | 4 / 3.8 | 7 / 7.1 | 0 / -0.4 | 14 / 13.8 |
| 8 x 12, two, shut | 18 / 18.1 | 56 / 56.2 | 64 / 63.6 | 73 / 72.6 |
| 8 x 12, two, door open | 10 / 10.5 | 18 / 17.7 | 10 / 10.4 | 25 / 25.4 |
| 8 x 12, two, door and roof vent open | 4 / 4.0 | 3 / 2.6 | -5 / -5.2 | 11 / 10.7 |
| 12 x 12, one, shut | 4 / 4.3 | 19 / 18.7 | 16 / 16.4 | 25 / 24.6 |
| 12 x 12, two, shut | 14 / 13.9 | 42 / 42.1 | 44 / 44.2 | 53 / 52.7 |

**The fires of A5, room at 10 °C** (within 10 %)

| | hot after, s | fuel until then, kg | the room gets, kW | burns besides its recipe, kg a minute |
|---|---|---|---|---|
| bloomery | 72 / 71.1 | 6 / 5.97 | 19 / 18.9 | 0 / 0.02 |
| kiln, bricks | 34 / 33.0 | 4 / 3.96 | 17 / 16.5 | 4.0 / 4.0 |
| kiln, quicklime | 34 / 33.0 | 4 / 3.96 | 17 / 16.5 | 6.1 / 6.1 |
| kiln, charcoal | 9 / 9.0 | 1 / 1.08 | 8 / 7.8 | 0 / 0.0 |

## The four evenings
`evenings.ps1` plays them headless, all four in half a minute: a scripted player arrives at 16:30, builds at walking speed, pays from the store,
and leaves the machines alone until 07:30. Evenings 1, 2 and 4 end as the spec says, evening 3 does not.

| Evening | As written? | What came |
|---|---|---|
| 1, everything outdoors | yes | Failed. The board: "Press: stood still at 04:22, too cold at -20 °C. Slow from 19:45." The same of the assembler, slow from 00:00. "Not one frame of three." |
| 2, 8 x 12 m, one bloomery, shut | yes | Passed: iron 100 %, 4 frames, nothing ever slow. The hut stood at 17:03 for 874 kg timber; 31.7 °C at 22:30, 35.2 at 01:30, 34.3 at 07:30. |
| 3, 8 x 8 m, two bloomeries, shut | **no** | Failed by the heat, but otherwise than written. The board: "Press: down to 56 % at 01:28, too hot at 79 °C. Slow from 22:54." The room reached 88.7 °C, the crusher felt 79.9 at most and had no ore left after 19:30. |
| 4, the third with the door opened at 05:00 | yes, but nothing had stopped | The press was down to 57 % and was above 80 % again 0.3 s after the door opened; it felt 43.6 °C after 4 s and 22.5 after two minutes. The coldest machine until morning: 9.5 °C. That a machine which has stopped starts again is shown with the press between the bloomeries (below). |

For evenings 3 and 4 the player also gets 250 kg ore and 125 kg charcoal with the second bloomery. With the first evening's goods alone two bloomeries have no more iron to make from 03:03 on, and nothing is too hot at 05:00 (`evenings.ps1 -CrateOnly`).

Why evening 3 differs: machines slow down from 70 °C on and then give less heat, and the crusher has crushed all its ore by 19:30, so it can't
stop at work. In 1,603 random but sensible layouts of that hut the spec's sentence never came true. In the 1,020 of them with a kiln the press fell below
80 % in 95 % and stood still in 13 %. With the press between the two bloomeries it stands still from 22:04 on, when it passes 90 °C, and with the door open it runs again
after 7 s (`evenings.ps1 -PressBetween`). The spec's numbers came from a program in which every machine gives the same heat all the time.
A sentence that holds: "the night is failed, and the board names the press as too hot."

| | |
|---|---|
| ![Evening 2 by night](004/evening-2-night.jpg) | ![Evening 2, the board in the morning](004/board.jpg) |
| ![Evening 3, the press too hot](004/evening-3-press.jpg) | ![Evening 4, the door just opened](004/evening-4-door.jpg) |
| ![Evening 3, the press's window](004/press-window.jpg) | |

## What the fresh players got stuck on
**The three the spec asks for.** They knew only the list of keys and played the packaged game of 04:16 with `hands.ps1`. All three reached the first morning; two passed the night.
Their game stood still while they thought. Four of the six players below say that at a person's speed they would probably have lost the first night's iron (question 1).

| Player | Actions | The night | How |
|---|---|---|---|
| 1 | 217 | not passed: press down to 35 % at 23:06, too cold at -15 °C | took a wall away for a moment to put one with a vent in its place, and the hut's warm air was gone |
| 2 | 282 | passed: iron 100 %, 4 frames, slowest machine 90 % | bloomery, press and assembler in a hut of 4 x 8 m, door open from 21:53 |
| 3 | 260 | passed: iron 100 %, 4 frames, slowest machine 91 % | press, assembler and the free stove in the station's hut, widened by 4 x 8 m; bloomery and crusher outside |

| Stuck on | Players | Repaired? |
|---|---|---|
| The hint at the crosshair names another machine than the one one sees | 1, 2, 3 | yes: what counts is what one sees, the machine's own shape |
| The bloomery's fuel forecast says "until 00:46" while the hearth is still heating up, hours too early: one player tore down half a workshop for timber | 1, 2, 3 | yes: worked out by the rules of the sim, and it names the fuel |
| What the night asks stands on a notice board that nobody mentions before 17:30 | 1, 2, 3 | yes: the survey says it at the arrival |
| Two kinds of time: "29 min, until 10:25" | 1, 2, 3 | yes: every window tells time by the game's clock |
| "Fuel for all 2 fires" gives two answers, for charcoal and for timber | 1, 2, 3 | yes: it counts the fires that burn that fuel |
| "Everything is in the crates": they looked for crates in the snow | 1, 3 | yes: "You have one of each machine, ready to place (B)." |
| Machines set down only to read which temperatures they need | 2, 3 | yes: the build menu says what each machine makes of what, its heat and the cold and heat it bears |
| Fast time runs on past 17:30, the first iron and 07:30 | 2, 3 | yes: it lets go when the test begins, when an order is done and when the verdict comes |
| "E Shut" while looking at something else from the doorway, or at the planks beside the door | 1, 2 | yes: E means the door, its frame and a foot beside it |
| They go out, the workshop's door stays open, and nothing outdoors says so | 2, 3 | yes: outdoors the card at the top right says "A room 12 m away, door open: 47 °C" |
| A wall can't take the place of a wall | 1 | yes: in one move, for the difference in price, and the warm air stays in |

**Three more, to see whether the repairs hold** (package of 07:25). All three passed the night: iron 100 %, 4 frames, no machine ever below 100 %, in 192, 198 and 210 actions.
Of the table above three things came back in part: how long the charcoal lasts, where the notice board hangs, and the open door (player 5: the room fell from 47 to 19 °C). What two or three of them stumbled over now:

| Stuck on | Players | Repaired? |
|---|---|---|
| How long the charcoal lasts: "Burns 8.4 kg an hour besides the batch's own" was read as twice the use for the whole night | 5, 6 | yes: "Burns 17 kg charcoal an hour until 1,300 °C, then 8.3 kg." |
| Does the kiln eat the bloomery's charcoal while it waits for timber? (It doesn't: its fire is out) | 4, 5, 6 | yes: it says "Its fire is out.", and its window lists only the fuel it burns next |
| "The test of Era 1", slag, coal: words that nothing explains | 4, 5, 6 | yes: no era any more, the store says of slag that nothing uses it yet, coal is named only where there is some |
| The yellow arrow "front": does anything depend on it? (Nothing does) | 4, 5, 6 | yes: where one turns a machine it says that it works facing any way |
| "on the snow" in orange: what is the harm? (None) | 4, 6 | yes: said quietly. At the floor's edge it says what comes of it: no wall fits there |
| Doors: the leaf opens against one's nose, and in the doorway E does nothing without a word | 4, 6 | yes: the leaf swings round flat against the wall, and the doorway says "The door can't shut: you stand in it" |
| The notice board hangs where one doesn't look when coming in, and its papers are blank | 4, 6 | yes: the survey says at the arrival that it hangs "in the hut, on the right as you come in", and the papers have a list, a curve, a plan and a table on them |
| The kiln looks dead while it works | 5, 6 | yes: any fire glows from the moment it burns, and no light falls where no glow is |
| The verdict names iron and speed, but not the frames | 5, 6 | yes: "Iron all night, 4 frames, and no machine below 80 %." |
| The bars of the room's heat change their scale | 4, 5 | yes: one scale for each room. It grows at once and comes down eight seconds after it was last needed |

**Two more, to see the day after** (package of 09:40). They played on until 07:30 on day 3, in 327 and 401 actions, and passed both nights. In the first the trouble was heat, not cold: the press one metre from the bloomery fell to 94 and 89 %.
The second they passed only because both worked out by hand that the ore would end at about 05:20, and switched the bloomery off for two hours by day (question 4).

| Stuck on | Players | Repaired? |
|---|---|---|
| The bloomery's window says how long the charcoal lasts, but the crushed ore ends first | 7, 8 | yes: "Crushed ore lasts 14 h, until 05:21." |
| "Twenty more frames, 33 h left": until then the sledge brings ore for 13 | 7, 8 | yes: at least 72 hours, not 30 |
| Another key in the kiln's window gives up a batch that is 90 or 98 % done | 7, 8 | yes: it asks first, "4 again stops the charcoal at 90 % and gives back 100 kg timber." |
| By day the notice board doesn't say how cold the next night will be | 7, 8 | yes: "the same tonight" |
| F runs on while the press gets too hot and slow | 7, 8 | yes: it lets go below 90 % and again below 80 %, "Press: too hot at 72 °C, speed 89 %." |
| "A room 105 m away stands open", though only the vents are, and on purpose | 7, 8 | yes: only an open door brings that line |
| The room is at 49 °C, but the press in it feels 72 | 7, 8 | yes: the room's card says "average of 175 m³ of air" |
| What comes when the time for the order is up? | 7, 8 | yes: "It takes all twenty from the store, or leaves with none." |
| After a door stood open the bars of the room's heat stay tiny for hours | 8 | yes: eight seconds after the door is shut they are as long as before |
| The orange frame round a gap was taken for the outline of the wall in hand | 7 | yes: it says "gap" |
| With the remover in the hand a wall is red, but the crosshair says "E Press" | 7 | yes: it names no other piece than the one that would go |
| Through the open door, from outside, E means the machine one sees in there, not the door | 7, 8 | no: what counts is what one sees. The door's leaf stands beside it |
| What is a brick wall better for? | 7, 8 | no (question 5) |
| What does a passed night bring, what does a failed one cost? | 7, 8 | no: nothing yet (question 2) |

What I can't repair: all eight found the night itself dull. Once the workshop stands nothing is left to decide, and the cold never came near a closed hut with a bloomery in it. The second day was no better: from about 10:00 on both had timber, but no ore, and so nothing worth building (question 2).

## How the frost looks
![Before and now](004/frost.jpg)

Fresh judges, six for each test, each on its own: "What has happened to this machine?"

| Pictures | Answers | Frozen, iced or frosted | Paint, whitewash, dust, wear |
|---|---|---|---|
| by day, eight machines from 6 m and 25 m, **the frost of report A02**, two rounds of six judges | 192 | 31 | 178 |
| the same places, **the new frost** (in the second round the version in the game) | 192 | **192** | none |
| the new frost by day at 25 m through the game's own lens | 48 | **48** | none |
| the new frost by moonlight, seven machines from 6 m and 25 m, two of them from behind too | 96 | **96** | none |
| the new frost by lamplight in the hut | 12 | **12** | four answers on one of the two pictures add: it could almost be white paint, whitewash or dust |

- Players meet frozen machines by night, and there the first version looked like a coat of dark blue paint. So the moon's light, and only that, now finds a paler frost.
- It differs from the spec's pictures on purpose. At frost 1 the cover has no bare patches, because with them it still looked like old paint to its maker; both colours are bluer; the crystals show up to 16 m and white edges up to 60 m.
- At the test through the game's own lens some judges could have read a commit title with the word "frost" in it. At the others nothing gave it away. Machines without frost, mixed in as a check, got "nothing" every time.

## What the long runs broke (B9)
All of it is repaired and held by tests.
- A save written right after building, before the next step, spoilt the book of heat by 0.57 MJ, in the save and in the running game. No temperature was wrong.
- A machine placed within the last tenth of a second had no number of its own in a save; the loaded game could call "Press 3" "Press 2".
- The window of a kiln flashed "4,808 kW up the flue" at the end of a batch.
- Lines and windows that ran off the screen or lay over each other: the remover's list, the room's panel under the notice board, a machine's window over the survey's messages.

What they showed besides: in the ten days the base of evening 2 passed the first night only. Later nights had iron for 54 to 84 % of the time, because the sledge's ore feeds one bloomery for 18 of 24 hours (question 4). No random player ever passed a night, for they take down walls; passed nights are tested by the evenings and the ten days.

Three reviewers read the code besides, two of them twice. The faults a player would have met: a key held down in a window counted twice; a double click in the menu built something in the world, or took something down; a double click placed two machines; the fuel forecast cost up to 4 ms a picture with 40 fires. All repaired.

## Frame and sim times
The packaged game of 09:40, offscreen, without a frame limit, on this PC. The final one was measured against it in turns, while other programs kept six cores busy: it was no slower, and took 5.1 to 6.0 ms in the first scene.

| Scene | visor off | visor on | slowest 1 % |
|---|---|---|---|
| 60 machines at work and 10 stores, 1920 x 1080 (**limit 8.3 ms**) | **5.2 ms** | **5.1 ms** | 6.2 ms |
| the plain scene, 41 pieces, 1920 x 1080 (report 003b, 50 pieces: 3.9 and 4.1) | 4.0 | 4.1 | 5.2 |
| 60 machines and 10 stores, 7680 x 2160, Shane's screen | 8.9 | 9.1 | 10.6 |
| the plain scene, 7680 x 2160 | 6.4 | 6.7 | 7.8 |

The sim takes 0.16 ms a step in the first scene, ten steps a second. The benchmark of A8, twelve closed huts with 60 machines: 0.11 ms a step (limit 1), 0.12 ms for the rooms after the worst single change (limit 2).

## Old tests that changed
No check of conservation, determinism, saving or bad input got weaker; several are stricter. Two tolerances grew, both in the last rows. 282 tests are new and two are gone: 426 now, 146 before.

| Old tests | What changed | Why |
|---|---|---|
| All tests of the solver: `AASim.Heat`, `.Machines`, `.Coupled`, `.Verify`, `.Walls`, `.Phase`, `.Invariants`, `.Hostile`, `.Save`, `.Lot.CarriesHeat` | They load tables with the old factors (conductivity x 100, heat x 0.01), bit for bit what the game had | They test the solver in short runs, and only mean something where heat moves that fast |
| `Heat.MaterialsLoad`, `Walls.SetClearSaveHash`, the checks of data in `Fluid`, `Phase`, `Process`, `Belt` | The new scale's numbers | One time scale in place of three factors (A1) |
| `Machines.ColdHysteresis`, `Save.RefusesBadData` | A byte's place in the save; format 10 | More is saved |
| `Process.*` | New batch times, fuel, hearths, machines added by type; a batch's end is checked to one step (before: 3 s), hot charging to 1e-9 (before: 3 %) | A5, A6 |
| `Belt.*` and others with belts | Belts are added by a tier, not by lots a minute; the checks of the two calls that are gone went with them | A7 |
| `Heat.HutWarmsAndOpenDoorWarmsLess`, `Heat.PiecesMapToSimCells`, `Build.SnapsToTheHeatGrid`, `Build.WallsSitOnCellFaces` | Walls sit on faces, not in cells; the outdoors has the clock's temperature | B3 |
| `Heat.OutdoorAirStandIn`, `Night.FirstNightAtTenTimesSpeed` | Gone, and `first-night.ps1` with them | The first tested a stand-in that is gone. The second held the sim against the wall clock and failed on a busy PC; the four evenings took its place |
| `Build.BlockedPlacement` | A wall of another kind fits where a wall stands, and takes its place | A player stumbled over it |
| `Build.ToolPlacesRotatesAndRemoves`, `Player.KeysDriveThePlayer` | They get a store with goods and a crate | Building costs something (B4) |
| `Valley.FieldStationHut`, `Valley.MapContents`, `Save.*` | The new station, 4 x 4 m and 8 pieces; the new save | B3, B7 |
| `Visor.PaletteAndScale` | The visor's scale ends at 120 °C, not at 60 | Two bloomeries warm a small hut to 95 |
| `TimeOfDay.Clock` | The hour may be off by one step of the sim, 0.001 h (before: 0.000001); the hour that is drawn may not | The clock counts the sim's steps |
| `Visor.TextureFollowsTheSim` | A machine's own temperature may be off by 0.06 K more | It goes to the picture in steps of an eighth of a kelvin |

## Guesses made
Where the spec left something open I took the safest choice. The ones worth knowing:

**Rules**
- A night is judged by each machine's mean speed over three minutes of the clock, not by its worst moment. The mockup does the same over one and a half.
- A game that begins more than 15 minutes of the clock after 17:30 is judged from the next evening on.
- The bloomery's order (the first bloom) only asks that it is made. Frames count once they lie in a store, and all ten or twenty are taken in one go.
- The order for twenty frames ends at the first 07:30 or 17:30 that is at least 72 hours away. The spec says "at least 30", but by then the sledge has brought ore for 13 of the 20. In a game saved before this change the order keeps its old end.
- The sledge brings the spec's 900 kg of timber, not the mockup's 600.

**Heat**
- The crusher, press and assembler give 5, 8 and 2 kW at full speed, as in the mockup. Table 4 of the spec counts on that; the old recipes would give 1.25, 1.85 and 0.19.
- Goods and gas leave a kiln or a bloomery at the temperature of its body. Only so does the table of A5 come out.
- Bare ground is no floor: walls and a roof without foundations make no room.
- In one step the openings replace at most a quarter of a room's air. Only a tiny room with several large openings comes near that.
- The visor's scale runs from -30 to 120 °C.
- "Settled" in tables 1 and 3 means two hours of play from -20 °C. The insulated panel would creep on to 157 °C.

**Building and goods**
- Doors and vents are shut when they are new. The wall vent sits low, the roof vent is 2 x 1 m.
- A machine uses the nearest store within 40 m by itself. For a piece the nearest store pays that has the whole price; two stores never pay together, except for a row of pieces.
- What is taken down gives its goods to a store within 40 m. Where there is none, nothing that cost goods can be taken down, not even an empty store. A machine from a crate goes back into a crate.
- The station's store and board can't be taken down, and the rest of its hut gives nothing back.
- Foundations lie at ground level only. Rows with the button held work for foundations, walls and roofs.
- A machine that is given a list makes, batch by batch, the first thing on it that the store has the goods for (the press: plates before bars).
- Two whole bars weigh 15 kg and a bloom 18: a bloom now gives two bars and 3 kg of slag, with 7 % of its iron in it.

**Windows and keys**
- Every window tells time by the game's clock. No text says what to do about cold or heat, only what is.
- Fast time does not let go for a machine that only waits for goods which another machine is still making. It does when a machine falls below 90 % and below 80 % of its speed.
- A choice in a machine's window that would give up a batch more than 5 % done asks first, for eight seconds. If the batch ends meanwhile, what was chosen begins by itself.
- X switches a machine on or off in its window. F3 shows the developers' numbers.
- On screens of 5:4 and 4:3 an open window takes the place of the panels in the corners.

## Questions for the lead
**About the evening as a game**
1. Between the arrival and the test lie 100 real seconds, and a cold bloomery needs 72 of them to get hot. Whoever reads first has failed the first night's iron; four of the six fresh players say so. Start earlier, say at 14:00, or begin the test with the second night? (`StartHour` in `Config/DefaultGame.ini`.)
2. The first night is easy once one knows the rules, and once the workshop stands nothing is left to do: all six players held F for about three minutes and found it dull. One free stove, or the bloomery indoors, is enough. The second day was as empty from 10:00 on, and nothing says what a passed night is good for. Fewer crates, a colder night, or more to do?
3. Outdoors the coldest moment of the night, 05:00, is exactly the -20 °C at which press and assembler freeze. So they only just freeze, but then stand still until 08:24, because a frozen machine starts again only above -15 °C. A machine that freezes at -19 would stand from about 02:35 on. Is so thin a margin wanted?
4. The sledge's 300 kg of ore feed one bloomery for 18 of 24 hours. So the base of evening 2, left alone, passes the first night and no other; a player passes the second by switching the bloomery off for two hours by day. The second bloomery that comes with the thanks for ten frames has nothing to eat. More ore, or is that the push to go mining?
5. What is the brick wall for? It keeps heat in a little worse than timber (table 1) and evens the temperature out (table 2), but the menu says only its size and price. Three of the eight players asked.

**About the spec**
6. Evening 3 can't end as written while machines slow down from 70 °C on, and so give less heat. Which sentence should hold instead?
7. A roof vent alone passes no air by the rule of A3: an opening low down has to be open too. That is how a chimney works, and the room's card says so now. Is it wanted? In the same way a flat hatch between two storeys passes none.
8. Table 1 says 143.5 °C for the insulated panel "settled". Truly settled it is 157.
9. When a machine is told to make something else, the batch in hand is given back whole, but the heat it gave stays in the room: free heat for a patient player. Finish the batch first, or give back only what is not done yet?
10. A cold bloomery burns part of its first batch's charcoal to get hot, so the first bloom costs 26 kg, not 20. Wanted?

**About the project**
11. `.gitignore` should get `Content/Machines/` and `/Build/`: both are built, and git shows them as new files. No part of this run was allowed to touch that file.
12. Windows asks for network access for every new folder the packaged game is started from. The engine's profiler does it in every Development build and can't be switched off; a Shipping build would not ask. Should `package.ps1` also make a Shipping build?
