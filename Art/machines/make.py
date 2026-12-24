"""Build one machine (or one set of pieces, as the belts), check it, take its pictures, export it.

    blender -b --python-exit-code 1 -P make.py -- bloomery front,back,near,night,export [style]
    python make.py crusher front,export B          (with the bpy package instead of the Blender app)

Pictures go to out/<name>-<shot>-<style>.jpg, exports to export/<name>.glb and .json, those of drafts to export/drafts/. Exit code 1 if a check fails.
Shots: front, back, near (close up and hot), night (running, moving parts a third of the way through their cycle), above (as from a platform, front right). Without a list: front. How a machine looks frozen, only Unreal shows: unreal/import.ps1 -Layout single -Frost 1.
A look from anywhere: 1/-2/1.6/1/1/0.8 is an eye at (1, -2, 1.6) looking at (1, 1, 0.8), without the person; its picture is called eye1, eye2 and so on. Add h for hot, r for running (switches and needles as at work, lamps lit), hr for both: 1/-2/1.6/1/1/0.8hr.
Any shot with @ and a number, front@.3: everything that moves at that part of its cycle, contents at that level, what the game sets that far open.
export and check take no picture: export writes the model, check only checks. Of a set one piece by itself: belts:belt_end front,back.
What a picture shows at some place, which parts cross, where the triangles are: ask.py.

A machine's file has CELLS, FAMILY and build(k). A set has FAMILY, PIECES = {"belt_4": dict(cells=(1, 4, 1), build=function, triangles=6000)} and, for its pictures,
LAYOUT = [("belt_4", (x, y, z), quarter turns to the left)]: where each piece stands, by the lowest corner of its cells. floor=False: a piece that hangs on a wall or a rope."""
import json, os, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import bpy
sys.stdout.reconfigure(line_buffering=True)                 # the app holds text back when it goes to a file, and the time cap would lose it
from kit import check, look
from kit.run import HEAT, arrange, beside, build, camera, guarded, load, pose

def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    (name, _, only), shots, style = args[0].partition(":"), (args[1].split(",") if len(args) > 1 else ["front"]), args[2] if len(args) > 2 else "C"; unknown = [s for s in shots if "/" not in s and s.partition("@")[0] not in (*HEAT, "export", "check")]
    if unknown: print(f"no such picture: {', '.join(unknown)}. There are {', '.join(HEAT)}, and a look from anywhere"); return 2
    mod = load(name); name = name.split(".")[-1]; t = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True); kits = build(name, mod, style, only); built = time.time() - t; failed = False
    for k in kits:
        t = time.time(); bad = check.problems(k); failed |= bool(bad)
        print(f"{k.name}: {k.tris()} triangles ({k.before} before hiding what nobody sees), {len(k.slots)} materials, {len(k.moving)} moving parts, {len(k.ports)} ports, checked in {time.time() - t:.1f} s: " + ("PASSES" if not bad else "FAILS"))
        for b in bad: print("  -", b)
    print(f"built in {built:.1f} s"); folder = os.path.join(HERE, "export", *(["drafts"] if mod.__name__.startswith("drafts.") else [])); os.makedirs(os.path.join(HERE, "out"), exist_ok=True); os.makedirs(folder, exist_ok=True)
    if not kits: print(f"{name} has no piece {only}: {', '.join(getattr(mod, 'PIECES', []))}"); return 2
    if "export" in shots:
        for k in kits: path = k.export(folder); print("exported", os.path.basename(path) + ".glb", os.path.getsize(path + ".glb") // 1024, "KB")
    layout = None if only else getattr(mod, "LAYOUT", None); scene, far = arrange(kits, layout); W, D, H = far; d = max(W, D, H)
    if "export" in shots and hasattr(mod, "PIECES") and not only:                                       # how the pieces of a set stand together: for the map in Unreal
        os.makedirs(os.path.join(folder, "sets"), exist_ok=True); json.dump(dict(pieces=[k.name for k in kits], layout=layout or [(k.name, [round(c) for c in M.translation], 0) for k, M in scene], size=[round(far.x), round(far.y), round(far.z + .49)]), open(os.path.join(folder, "sets", name + ".json"), "w"))
    for k in kits:
        for o in k.objects: o.hide_render = True
    for i, shot in enumerate(s for s in shots if s not in ("export", "check")):
        t = time.time(); shot, _, when = shot.partition("@"); free = "/" in shot; tag = (f"eye{i + 1}" if free else shot) + (f"-at{when}" if when else ""); look.clear([o for k in kits for o in k.objects]); stand = look.stage(shot == "night", (W, D), shot == "back"); free or look.person(stand, (beside(shot, far), .15)); runs = shot in ("near", "night") or free and "r" in shot; pose(scene, float(when) if when else .34 if shot == "night" else 0, on=runs, all=bool(when))
        for k in kits:
            for m in k.slots: look.material(k, m, (1.0 if "h" in shot else 0.0) if free else HEAT[shot], run=runs)
        eye, aim, lens = camera(shot, far, kits[0].cells if len(scene) > 1 and layout is None else None); look.shoot(os.path.join(HERE, "out", f"{only or name}-{tag}-{style}.jpg"), eye, aim, lens=lens)
        print(f"picture {only or name}-{tag}-{style}.jpg in {time.time() - t:.1f} s on {bpy.context.scene.cycles.device}")
    return 1 if failed else 0

guarded(main)
