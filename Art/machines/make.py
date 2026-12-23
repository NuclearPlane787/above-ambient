"""Build one machine (or one set of pieces, as the belts), check it, take its pictures, export it.

    blender -b --python-exit-code 1 -P make.py -- bloomery front,back,near,cold,night,export [style]
    python make.py crusher front,export B          (with the bpy package instead of the Blender app)

Pictures go to out/<name>-<shot>-<style>.jpg, exports to export/<name>.glb and .json. Exit code 1 if a check fails.
Shots: front, back, near (close up and hot), cold (frozen, on snow), night (running, moving parts a third of the way through their cycle), above (as from a platform, front right). Without a list: front.
A look from anywhere: 1/-2/1.6/1/1/0.8 is an eye at (1, -2, 1.6) looking at (1, 1, 0.8); its picture is called eye1, eye2 and so on. Add h for hot: 1/-2/1.6/1/1/0.8h.

A machine's file has CELLS, FAMILY and build(k). A set has FAMILY, PIECES = {"belt_4": dict(cells=(1, 4, 1), build=function, triangles=6000)} and, for its pictures,
LAYOUT = [("belt_4", (x, y, z), quarter turns to the left)]: where each piece stands, by the lowest corner of its cells. floor=False: a piece that hangs on a wall or a rope."""
import json, os, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import bpy
sys.stdout.reconfigure(line_buffering=True)                 # the app holds text back when it goes to a file, and the time cap would lose it
from kit import check, look
from kit.run import HEAT, arrange, build, far_enough, guarded, load, pose

def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    name, shots, style = args[0], (args[1].split(",") if len(args) > 1 else ["front"]), args[2] if len(args) > 2 else "C"; mod = load(name); name = name.split(".")[-1]; t = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True); kits = build(name, mod, style); built = time.time() - t; failed = False
    for k in kits:
        t = time.time(); bad = check.problems(k); failed |= bool(bad)
        print(f"{k.name}: {k.tris()} triangles ({k.before} before hiding what nobody sees), {len(k.slots)} materials, {len(k.moving)} moving parts, {len(k.ports)} ports, checked in {time.time() - t:.1f} s: " + ("PASSES" if not bad else "FAILS"))
        for b in bad: print("  -", b)
    print(f"built in {built:.1f} s"); os.makedirs(os.path.join(HERE, "out"), exist_ok=True); os.makedirs(os.path.join(HERE, "export"), exist_ok=True)
    if "export" in shots:
        for k in kits: path = k.export(os.path.join(HERE, "export")); print("exported", os.path.basename(path) + ".glb", os.path.getsize(path + ".glb") // 1024, "KB")
    layout = getattr(mod, "LAYOUT", None); scene, far = arrange(kits, layout); W, D, H = far; d = max(W, D, H)
    if "export" in shots and hasattr(mod, "PIECES"):                                       # how the pieces of a set stand together: for the map in Unreal
        os.makedirs(os.path.join(HERE, "export", "sets"), exist_ok=True); json.dump(dict(pieces=[k.name for k in kits], layout=layout or [(k.name, [round(c) for c in M.translation], 0) for k, M in scene], size=[round(far.x), round(far.y), round(far.z + .49)]), open(os.path.join(HERE, "export", "sets", name + ".json"), "w"))
    for k in kits:
        for o in k.objects: o.hide_render = True
    for i, shot in enumerate(s for s in shots if s != "export"):
        t = time.time(); free = "/" in shot; tag = f"eye{i + 1}" if free else shot; look.clear([o for k in kits for o in k.objects]); look.person(look.stage(shot == "night", shot == "cold", (W, D)), (W + .55, .15)); pose(scene, .34 if shot == "night" else 0, on=shot in ("near", "night"))
        for k in kits:
            for m in k.slots: look.material(k, m, HEAT.get(shot, 1.0 if shot.endswith("h") else 0.0), run=shot in ("night", "near"))
        aim = (W / 2, D / 2, H * .45)
        if not free: way, z = {"back": ((.62, .78), max(2.3, H * .5)), "above": ((.60, -.80), H * 1.5 + d * .6 + 1)}.get(shot, ((-.52, -.85), max(1.7, H * .36))); eye, aim = far_enough(way, z, aim, far, 34)
        if shot == "near": aim = (W / 2, D / 2, .85); eye = (W / 2 - .9, -1.5, 1.45)
        if free: q = [float(c) for c in shot.rstrip("h").split("/")]; eye, aim = q[:3], q[3:]
        look.shoot(os.path.join(HERE, "out", f"{name}-{tag}-{style}.jpg"), eye, aim, lens=30 if shot == "near" or free else 34)
        print(f"picture {name}-{tag}-{style}.jpg in {time.time() - t:.1f} s on {bpy.context.scene.cycles.device}")
    return 1 if failed else 0

guarded(main)
