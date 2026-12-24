# The new frost
Made by the lead session on 24 December 2026 for spec 004, part C. Everything here is made for this project.

- `frost.hlsl`: the look, for `SHADE` in `unreal/material.py`. The pictures in `docs/specs/004/` were drawn with this very file, in a browser, on six of the exported machines.
- `T_Frost.png`: a tile of frost that repeats every 17 cm. Red is when a point freezes, green is grain, blue glitters.
- `grow_frost.py`: grows that tile (a phase field, 6,500 steps, about 75 s). It needs numpy.
