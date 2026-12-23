# Machine models

Every machine is a Python file that builds its model from the shared parts in `kit/`. No model files, textures or downloads: the code is the source, the rest is rebuilt from it.

    & "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --python-exit-code 1 -P make.py -- bloomery front,back,near,cold,night,export C

That is: machine, pictures wanted, style (C if left out). Pictures go to `out/`, the model for Unreal to `export/` (both git-ignored). `make.py` runs the checks each time and exits with 1 if one fails. At most three run at once on one computer, and each stops itself after ten minutes.
Without the Blender app: `pip install bpy==5.2.6` (Python 3.13), then `python make.py bloomery front C`.

| File | What it holds |
|---|---|
| `kit/parts.py` | the parts (box, rod, pipe, flange, bolt, band, handwheel, gauge, turned shapes), ports, moving parts, collision boxes, dirt, export |
| `kit/style.py` | the look: edges, bolts, bands, bricks, dirt, and every colour. Styles A to D |
| `kit/look.py` | the pictures: light, floor with a 1 m grid, a 1.8 m person, the material for frozen, idle and hot |
| `kit/check.py` | what a machine has to pass before anybody looks at it |
| `unreal/` | the way into the game: `import.ps1` (models, material, map), `shot.ps1` (a picture from the running game), `check-bars.ps1` (the test of the way in) |
| `sheet.py` | puts pictures side by side, for reports; needs Pillow |
| `machines/*.py` | one file per machine: `CELLS`, `FAMILY`, `build(k)`. `bloomery` and `crusher` are the samples; `test_bars` tests the way into Unreal |

## Conventions
- Metres, z up. The machine stands on x 0 to W, y 0 to D, z 0. Its front is the -y side.
- `heat` says how much a part glows when the machine is hot, `frost` how readily it frosts over, `soot` how dirty it is, `tone` a small difference in shade. They end up in the vertex colour `aa`: R clean, G heat, B frost, A tone.
- Colours are never written in a machine's file. Name a material from `kit/style.py`.
- Anything that moves goes in a `with k.moves(name, pivot, axis, motion):` block and becomes a mesh of its own.
- `export` turns the model for Unreal: there it stands on x 0 to W, y 0 to D, with its front facing +y. The `.json` beside it is in those axes too.

## Into Unreal
    powershell -NoProfile -ExecutionPolicy Bypass -File unreal\import.ps1
    powershell -NoProfile -ExecutionPolicy Bypass -File unreal\shot.ps1 -Place bay-crusher -Hour 11 -Out picture.jpg

`import.ps1` brings in everything in `export/`, headless and as often as you like, into `/Game/Machines` (not committed). It fails if a size is more than 1 cm off Blender's, a machine leaves its cells, or a single triangle is lost on the way.
- One mesh for the body and one for each moving part, named `<machine>` and `<machine>__<part>`. The body lies on x 0..W, y 0..D; a moving part is placed at its `pivot` from the `.json` and turns about it.
- One material, `Look/M_Machine`. UV 0 picks a point of the palette: 32 columns for materials, 8 rows for kinds of machine. New colours change two small pictures and no mesh.
- Heat and frost, 0 to 1 each: per-instance custom data 0 and 1 on instanced meshes, custom primitive data 0 and 1 on a mesh of its own.
- Vertex colours reach the material as they were in Blender, to 1 part in 255: the glTF importer converts them once and building the mesh converts them back. `M_Machine` has nothing to undo.
- Nanite must not mix UVs (`lerp_u_vs` off): a number half way between two materials is a third material.
- Unreal draws no backs of faces. The kit gives sheets without thickness a second side, and `kit/check.py` looks for holes.
