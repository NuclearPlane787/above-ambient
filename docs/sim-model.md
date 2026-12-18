# Heat model v0 (draft for Shane's review)

The lead session writes this; spec 002 builds it. Nothing here is final until Shane signs off.

## What the player should feel
Machines make heat. Heat spreads into the air and through floors and walls. Hot machines slow down,
then trip. A good factory moves heat out: spacing, vents, fans, heat sinks, coolant loops, and later
using waste heat on purpose. The thermal view always shows why something tripped.

## World representation
- **Air cells**: a 3D grid, 1 m cells, stored per chunk of 16 x 16 x 16 cells.
  Only chunks that contain buildings, or touch a chunk that does, are simulated.
- **Solids**: foundations, walls and machine bodies are cells too, marked solid with their own material.
- Per cell: temperature T (kelvin, float), material id, and for air a velocity (later, see Airflow).
- Outside the simulated chunks the air is at ambient temperature T_amb (biome and time of day).

## Per step (fixed sim tick, 10 Hz to start; separate from rendering)
1. **Sources**: each running machine adds its waste heat P (watts) to the cells it occupies:
   dT = P * dt / (rho * c * V).
2. **Conduction**: explicit diffusion between neighbour cells,
   dT_i = dt * sum_j k_ij * (T_j - T_i) / (rho_i * c_i * dx^2),
   with k_ij the harmonic mean of the two materials' conductivities. Explicit is stable only if
   dt <= dx^2 / (6 * alpha_max); take substeps when it isn't.
3. **Convection, simple first**: hot air rises. v0 moves a fraction of the temperature excess upward
   per step (a buoyancy flux), instead of solving real airflow.
4. **Loss to ambient**: cells on the edge of the simulated region, and roofs open to the sky,
   relax toward T_amb: dT = -h * (T - T_amb) * dt.
5. **Machine response**: each machine reads its mean temperature. Above T_warn it slows linearly;
   at T_trip it stops until it cools below T_reset (hysteresis, so it doesn't flicker).

## Airflow (later spec, not v0)
Fans and vents need real air movement: a coarse velocity field with pressure projection
(stable-fluids style) on the GPU. Only after v0 proves heat management is fun.

## Scaled physics, on purpose
Real air is a very poor conductor and real rooms take hours to heat. Material constants are
game-scaled so a hall heats up in minutes. Ratios between materials (metal >> concrete >> air)
stay true to life so intuition still works.

## Architecture rules
- **CPU reference first.** Spec 002 is a plain C++ implementation in `AASim`: deterministic, small,
  unit-tested (energy conservation with no losses, steady-state checks, symmetry).
- **GPU second.** A compute-shader version later must match the CPU reference within tolerance
  on the same test scenes. The reference stays as the test oracle.
- Chunks with no change above a threshold for N steps go to sleep and wake when a neighbour changes.

## Open questions for Shane
- Cell size: 1 m (cheap) or 0.5 m (finer heat patterns, 8x the cost)?
- Do players see temperatures as numbers (K or C), or only colours and warnings?
- How harsh is a trip: just a stop, or damage that needs repair?
