"""All machines together, to see whether they are one family.

    blender -b --python-exit-code 1 -P group.py -- day,night,outlines [style] [machine,machine...]

day, night (running): one picture of everything, low machines in front, high ones behind. Goes to out/group-<shot>-<style>.jpg.
outlines: each machine in black, from its front, all at one scale beside a gray person of 1.8 m, in a shuffled order: out/outlines/1.png, 2.png and so on, and which is which in out/outlines/key.json.
Without names: everything in machines/. A set counts as one, put together by its LAYOUT."""
import json, math, os, random, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import bpy
from mathutils import Matrix, Vector
sys.stdout.reconfigure(line_buffering=True)
from kit import look
from kit.run import HEAT, arrange, build, far_enough, guarded, load, pose

def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    shots, style = args[0].split(","), args[1] if len(args) > 1 else "C"; assert set(shots) <= {"day", "night", "outlines"}, "pictures: day, night, outlines"; names = args[2].split(",") if len(args) > 2 else sorted(f[:-3] for f in os.listdir(os.path.join(HERE, "machines")) if f.endswith(".py") and f not in ("__init__.py", "kit_parts.py", "kit_heavy.py", "test_bars.py"))
    bpy.ops.wm.read_factory_settings(use_empty=True); things, t = [], time.time()
    for n in names: mod = load(n); kits = build(n, mod, style); scene, far = arrange(kits, getattr(mod, "LAYOUT", None)); things.append((n.split(".")[-1], kits, scene, far)); print(f"{n} built, {time.time() - t:.0f} s")
    kits = [k for _, ks, _, _ in things for k in ks]
    for k in kits:
        for o in k.objects: o.hide_render = True
    keep = [o for k in kits for o in k.objects]; os.makedirs(os.path.join(HERE, "out", "outlines"), exist_ok=True)
    # packed on a floor, the low ones first and so in front, each as far to the front as there is room; as wide as fills the picture best
    order = sorted(things, key=lambda q: (q[3].z, q[3].x))
    def packed(wide):
        front, out = [0.0] * wide, []
        for q in order:
            w, d = math.ceil(q[3].x + 1), q[3].y + .6 + q[3].z * .9                                     # behind a high one more room, so that it hides nothing
            y, x = min((max(front[x:x + w]), x) for x in range(wide - w + 1)); out.append((x, y)); front[x:x + w] = [y + d] * w
        return out, max(y + q[3].y for (x, y), q in zip(out, order))
    widest = max(math.ceil(q[3].x + 1) for q in order); best = min(range(widest, 90), key=lambda w: max(w, (packed(w)[1] * .40 + 3.5) * 1.8)); at, deep = packed(best)
    everything = [(k, Matrix.Translation((x, y, 0)) @ M) for (x, y), (n, ks, scene, f) in zip(at, order) for k, M in scene]; far = Vector((max(x + q[3].x for (x, y), q in zip(at, order)), deep, max(q[3].z for q in order)))
    for shot in shots:
        if shot == "outlines": continue
        t = time.time(); look.clear(keep); look.person(look.stage(shot == "night", (far.x, far.y)), (far.x + .55, .15)); pose(everything, .34 if shot == "night" else 0, on=shot == "night")
        for k in kits:
            for m in k.slots: look.material(k, m, HEAT.get(shot, 0.0), run=shot == "night")
        aim = (far.x / 2, far.y / 2, far.z * .30); eye, aim = far_enough((-.22, -.97), max(3.2, far.y * .42 + 1.8), aim, far, 34, 1000 / 1800, .48); look.shoot(os.path.join(HERE, "out", f"group-{shot}-{style}.jpg"), eye, aim, 34, (1800, 1000)); print(f"group-{shot}-{style}.jpg in {time.time() - t:.0f} s")
    if "outlines" in shots:
        mix = [q for q in things]; random.Random(11).shuffle(mix); key = {}
        for i, (n, ks, scene, f) in enumerate(mix, 1):
            look.clear(keep); look.outline_stage(); look.person(look.plain("grey man", (.45, .45, .45)), (f.x + .55, .15)); shown = pose(scene, 0); black = look.plain("black", (0, 0, 0))
            for o in shown: o.active_material = None; look.dress(o, black)
            eye, aim = far_enough((-.52, -.85), 1.7, (f.x / 2, f.y / 2, f.z * .45), f, 34, 600 / 700); look.shoot(os.path.join(HERE, "out", "outlines", f"{i}.png"), eye, aim, 34, (700, 600)); key[i] = n
        json.dump(key, open(os.path.join(HERE, "out", "outlines", "key.json"), "w"), indent=1); print(f"{len(mix)} outlines")
    return 0

guarded(main)
