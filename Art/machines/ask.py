"""Questions about a machine as it stands, for whoever repairs it. Every answer names the line of the machine's file.

    blender -b --python-exit-code 1 -P ask.py -- bloomery pixel near 512,300 640,410      what the picture `near` shows there: x, y from its upper left corner, as in the .jpg; any shot make.py knows, free looks too
    blender -b --python-exit-code 1 -P ask.py -- bloomery cross .012                      fixed parts that run through each other, the deepest first; many are joints and meant so: read the list. The number: from how deep on, metres
    blender -b --python-exit-code 1 -P ask.py -- bloomery triangles                       what each line costs, after hiding what nobody sees

For a set, name its piece after a colon: belts:belt_end."""
import collections, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import bpy, numpy as np
sys.stdout.reconfigure(line_buffering=True)
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from kit import check
from kit.run import arrange, build, camera, guarded, load

def pixel(kits, layout, shot, places):
    scene, far = arrange(kits, layout); eye, aim, lens = camera(shot, far); eye, aim = Vector(eye), Vector(aim); fwd = (aim - eye).normalized(); right = fwd.cross(Vector((0, 0, 1))).normalized(); up = right.cross(fwd); v, f, who = [], [], []
    for k, M in scene:
        for o in k.objects:
            n = len(v); at = o.data.attributes["piece"].data; v += [M @ (o.location + q.co) for q in o.data.vertices]; f += [[n + i for i in q.vertices] for q in o.data.polygons]; who += [(k, at[q.index].value) for q in o.data.polygons]
    t = BVHTree.FromPolygons(v, f)
    for p in places:
        x, y = (float(c) for c in p.split(",")); d = (fwd + right * ((x - 560) / 1120 * 36 / lens) - up * ((y - 420) / 1120 * 36 / lens)).normalized(); o = eye; print(f"{shot} at {p}:")
        for _ in range(4):
            h = t.ray_cast(o, d)
            if h[0] is None: print("   nothing more"); break
            k, i = who[h[2]]; print(f"   {k.name + ': ' if len(kits) > 1 else ''}{k.where[i]}, at {check.r2(h[0])}" + (" (its back: a hole in Unreal)" if h[1].dot(d) > 0 else "")); o = h[0] + d * .0008

def cross(k, least):
    by = collections.defaultdict(list); [by[p].append(i) for i, p in enumerate(k.piece) if not k.group[i] and p not in k.loose]; T = {p: [t for t, _ in check.triangles(k, f)] for p, f in by.items()}; trees = {p: BVHTree.FromPolygons(k.v, t, all_triangles=True) for p, t in T.items()}; box = {}; out = []
    for p, t in T.items(): q = np.array([k.v[v] for f in t for v in f]); box[p] = (q.min(0), q.max(0))
    P = sorted(T)
    for i, a in enumerate(P):
        for b in P[i + 1:]:
            if k.where[a] == k.where[b] or (box[a][0] > box[b][1]).any() or (box[b][0] > box[a][1]).any(): continue
            pairs = trees[a].overlap(trees[b])
            if not pairs: continue
            A, B = np.array([[k.v[v] for v in T[a][x]] for x, _ in pairs]), np.array([[k.v[v] for v in T[b][y]] for _, y in pairs]); q = np.concatenate([check.crossings(A, B), check.crossings(B, A)])
            if len(q): s = np.sort(q.max(0) - q.min(0)); out.append((float(s[0]), float(s[1]), a, b, q.mean(0)))
    out.sort(key=lambda x: -x[0])
    for d, e, a, b, m in out[:150]:
        if d >= least: print(f"{d:.3f} by {e:.3f} at {check.r2(m)}: {k.where[a]}  AND  {k.where[b]}")
    print(f"{k.name}: {len(out)} pairs cross, {sum(d >= least for d, *_ in out)} by {least} m or more")

def triangles(k, source):
    cost = collections.Counter(); [cost.update({k.where[p].split(", line ")[-1].split(" ")[0]: len(f) - 2}) for i, (f, p) in enumerate(zip(k.f, k.piece)) if i not in k.hidden]; print(f"{k.name}: {k.tris()} triangles")
    for line, n in cost.most_common(40): print(f"{n:6d}  line {line}: {source[int(line) - 1].strip()[:110] if line.isdigit() else ''}")

def main():
    a = sys.argv[sys.argv.index("--") + 1:]; name, piece = (a[0].split(":") + [None])[:2]; mod = load(name); bpy.ops.wm.read_factory_settings(use_empty=True); kits = build(name.split(".")[-1], mod, "C")
    if a[1] == "pixel": pixel(kits, getattr(mod, "LAYOUT", None), a[2], a[3:]); return 0
    for k in kits:
        if piece in (None, k.name): cross(k, float(a[2]) if len(a) > 2 else .012) if a[1] == "cross" else triangles(k, open(mod.__file__, encoding="utf-8").read().split("\n"))
    return 0

guarded(main)
