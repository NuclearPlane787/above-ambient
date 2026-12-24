# The new frost
Made by the lead session on 24 December 2026 for spec 004, part C. Everything here is made for this project.

- `frost.hlsl`: the look, part of `SHADE` in `unreal/material.py`, which reads this file. The pictures in `docs/specs/004/` were drawn with it in a browser, on six of the exported machines; since then it has changed in Unreal:
  - It reads the picture and finds the edges in another way, to suit Nanite.
  - Its two colours are bluer: the sun of the game is warm, and under it the first ones looked like cream.
  - Its crystals show up to 16 m away instead of 10.
  - From frost 0.6 on the veil grows into a cover, nearly the same on brick, iron and copper, grainier close by and with soft white patches in it, and the white edges last to 60 m instead of 24. Under an even veil a machine looked painted: every part shone through in its own pale colour. How dense the cover gets is one number, the 0.37 beside `thick`.
- `T_Frost.png`: a tile of frost that repeats every 17 cm. Red is when a point freezes, green is grain, blue glitters.
- `grow_frost.py`: grows that tile (a phase field, 6,500 steps, about 75 s). It needs numpy.
