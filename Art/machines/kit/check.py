"""What every machine has to pass before anybody looks at it. problems(kit) returns a list of sentences; empty means it passes."""
import math
from collections import defaultdict
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import tessellate_polygon
from . import ice
from .motion import KINDS, PUT, pose
from .parts import MATERIALS, PORT_HEIGHT, eyes, tree

Z = Vector((0, 0, 1))
FLUE = 1.0                                     # a flue or mast may stand up to FLUE metres above the cells
def limits(k):
    """Triangles and collision boxes: more for machines over 20 cells of floor or over 4 m tall."""
    W, D, H = k.cells; large = W * D > 20 or H > 4; return k.limit or (80000 if large else 40000), 16 if large else 8

def r2(p): return tuple(round(float(c), 2) for c in p)

def whole(k):
    """The machine as one tree for rays, with the piece and the normal of each face."""
    v, f, who = [], [], []
    for o in k.objects: n = len(v); v += [o.location + q.co for q in o.data.vertices]; f += [[n + i for i in q.vertices] for q in o.data.polygons]; at = o.data.attributes["piece"].data; who += [(at[q.index].value, q.normal.copy()) for q in o.data.polygons]
    return BVHTree.FromPolygons(v, f), who

def seen_from_behind(k):
    """Where an eye outside meets the back of a face first; and how many looks met anything at all."""
    t, who = whole(k); bad, looks = [], 0
    for o, d in eyes(k.cells, 60, .5):
        h = t.ray_cast(o, d)
        if h[0] is None: continue
        looks += 1
        if h[1].dot(d) > .06 and not any(n.dot(d) < 0 for _, n, _, _ in t.find_nearest_range(h[0], 2e-4)): bad.append((k.where[who[h[2]][0]], r2(h[0]), "looking along", r2(d)))
    return bad, looks

def floating(k, gap=.004):
    """Pieces that hang in the air: joined to the floor by nothing that touches, to 4 mm. A piece is what one call to box, lathe and so on made. Returns (material, where, how many pieces hang together)."""
    up = list(range(k.pieces + 1)); who = k.piece
    def find(i):
        while up[i] != i: up[i] = up[up[i]]; i = up[i]
        return i
    t = BVHTree.FromPolygons(k.v, k.f); verts, faces = defaultdict(set), defaultdict(list)
    for i, (f, p) in enumerate(zip(k.f, who)): verts[p].update(f); faces[p].append(i)
    for a, b in t.overlap(t):
        if who[a] != who[b]: up[find(who[a])] = find(who[b])
    held = {n for n, m in enumerate(k.moving, 1) if m["motion"]["kind"] == "level"}                  # contents rest on whatever is in there
    for p, vs in verts.items():
        if min(k.v[i].z for i in vs) < .008 or k.group[faces[p][0]] in held: up[find(p)] = find(0)
    for near in (False, True):                                                         # small pieces mostly touch with their corners, large ones with the small one's corners
        for p, vs in verts.items():
            if find(p) == find(0): continue
            for i in vs:
                for _, _, j, _ in t.find_nearest_range(k.v[i], gap):
                    if who[j] != p: up[find(who[j])] = find(p)
    alone = [i for i, p in enumerate(who) if find(p) != find(0)]
    if alone:                                                                          # and the other way round: a small thing that carries a large one, as a roller does a belt
        t = BVHTree.FromPolygons(k.v, [k.f[i] for i in alone])
        for f, p in zip(k.f, who):
            for i, j in zip(f, f[1:] + f[:1]):
                a, b = k.v[i], k.v[j]; n = max(1, min(60, round((b - a).length / .02)))
                for q in range(n):
                    for _, _, h, _ in t.find_nearest_range(a.lerp(b, q / n), gap):
                        if who[alone[h]] != p: up[find(who[alone[h]])] = find(p)
    lost = defaultdict(list); [lost[find(p)].append(p) for p in verts if find(p) != find(0)]; out = []
    for ps in lost.values():
        fs = [i for p in ps for i in faces[p]]
        if all(i in k.hidden for i in fs): continue
        vs = [k.v[i] for p in ps for i in verts[p]]; out.append((k.called_for(fs[0]), r2(sum(vs, Vector()) / len(vs)), len(ps)))
    return out

def triangles(k, faces):
    out = []
    for i in faces:
        f = k.f[i]
        if len(f) == 3: out.append((f, i))
        elif len(f) == 4: out += [((f[0], f[1], f[2]), i), ((f[0], f[2], f[3]), i)]
        else: out += [(tuple(f[j] for j in t), i) for t in tessellate_polygon([[k.v[j] for j in f]])]
    return out

def crossings(A, B):
    """Points where the edges of triangles A go through triangles B, both arrays of (n, 3, 3)."""
    pts = []
    for e in range(3):
        p, d = A[:, e], A[:, (e + 1) % 3] - A[:, e]; e1, e2 = B[:, 1] - B[:, 0], B[:, 2] - B[:, 0]; h = np.cross(d, e2); det = (e1 * h).sum(1); ok = np.abs(det) > 1e-13; det = np.where(ok, det, 1); s = p - B[:, 0]; u = (s * h).sum(1) / det; q = np.cross(s, e1); v = (d * q).sum(1) / det; t = (e2 * q).sum(1) / det
        ok &= (u >= 0) & (v >= 0) & (u + v <= 1) & (t >= 0) & (t <= 1); pts.append((p + d * t[:, None])[ok])
    return np.concatenate(pts)

def hits(k, steps=16):
    """Moving parts that run into something on their way: (part, what, where, when)."""
    out, by = [], defaultdict(list); [by[g].append(i) for i, g in enumerate(k.group)]
    for n, part in enumerate(k.moving, 1):
        kind = part["motion"]["kind"]
        if kind == "run": continue
        P, A, reach = Vector(part["pivot"]), Vector(part["axis"]).normalized(), part["bearing"]; far = lambda p: ((p - P) - A * (p - P).dot(A)).length
        mine = [(t, i) for t, i in triangles(k, [i for i in by[n] if k.piece[i] not in k.loose]) if max(far(k.v[v]) for v in t) > reach]
        skip = {n} | {j for j, m in enumerate(k.moving, 1) if m["name"] in part["mates"] or part["name"] in m["mates"]}; rest = triangles(k, [i for g in by if g not in skip for i in by[g] if k.piece[i] not in k.loose])
        if not mine or not rest: continue
        solid = BVHTree.FromPolygons(k.v, [t for t, _ in rest], all_triangles=True); ids = sorted({v for t, _ in mine for v in t}); at = {v: i for i, v in enumerate(ids)}; tri = [[at[v] for v in t] for t, _ in mine]; B = np.array([[k.v[v] for v in t] for t, _ in rest]); found = None
        for s in range(steps):
            t = s / (steps - 1) if kind in ("level", *PUT) else (s + .13 * (s > 0)) / steps; M = Matrix.Translation(P) @ pose(part, t) @ Matrix.Translation(-P); vs = [M @ k.v[v] for v in ids]; pairs = BVHTree.FromPolygons(vs, tri, all_triangles=True).overlap(solid)[:20000]
            if not pairs: continue
            V = np.array(vs); a = V[np.array(tri)[[i for i, _ in pairs]]]; b = B[[j for _, j in pairs]]; i = np.array([j for _, j in pairs]); pts = np.concatenate([crossings(a, b), crossings(b, a)])
            if len(pts): q = pts - np.array(P); q = q - np.outer(q @ np.array(A), np.array(A)); pts = pts[np.linalg.norm(q, axis=1) > reach + .001]
            if len(pts):
                near = solid.find_nearest(Vector(pts[0])); f = rest[near[2]][1]; found = (part["name"], f"the {k.called_for(f)}" + (f", part of {k.moving[k.group[f] - 1]['name']}," if k.group[f] else ""), r2(pts[0]), round(t, 2)); break
        if found: out.append(found)
    return out

def catches(k):
    """Where somebody who walks along a side with a shoulder on the machine is stopped: the boxes step out by more than .12 m after less than 1 m."""
    W, D, _ = k.cells; tall = [b for b in k.boxes if b[1][2] > .35 and b[0][2] < 1.85]; out = []
    for side, L, far in (("-y", W, lambda b, s: b[0][1] if b[0][0] <= s <= b[1][0] else 9), ("+y", W, lambda b, s: D - b[1][1] if b[0][0] <= s <= b[1][0] else 9), ("-x", D, lambda b, s: b[0][0] if b[0][1] <= s <= b[1][1] else 9), ("+x", D, lambda b, s: W - b[1][0] if b[0][1] <= s <= b[1][1] else 9)):
        n = round(L / .05); d = [min([far(b, (i + .5) * .05) for b in tall] + [9]) for i in range(n)]
        for q in (d, d[::-1]):
            start = next((i for i, x in enumerate(q) if x < 9), None)
            if start is None: continue
            for i in range(start + 1, n):
                if q[i - 1] - q[i] > .12:
                    j = i - 1
                    while j > 0 and q[j - 1] - q[i] > .12: j -= 1
                    if (i - j) * .05 < 1.0 and (j > 0 or start == 0): s = (i if q is d else n - i) * .05; out.append((side, round(s, 2), round(min(q[i - 1], 1) - q[i], 2))); break
    return out

def ports(k):
    out, W, e, taken = [], k.cells, .002, {}
    for p in k.ports:
        ax, s = "xyz".index(p["facing"][1]), p["facing"][0]; at = p["at"]; name = f"port {p['name']}"
        if p["kind"] in ("wire", "rope"):
            if any(at[i] < -e or at[i] > W[i] + (FLUE if i == 2 else 0) + e for i in range(3)): out.append(f"{name} lies outside the cells")
            continue
        if p["kind"] == "hand":
            if any(at[i] < -e or at[i] > W[i] + (FLUE if i == 2 else 0) + e for i in range(3)): out.append(f"{name} lies outside the cells")
            continue
        if p["kind"] not in ("item", "pipe"): out.append(f"{name}: no such kind {p['kind']}; item, pipe, wire, rope or hand"); continue
        if p.get("way") not in ("in", "out"): out.append(f"{name} does not say in or out")
        if ax == 2: out.append(f"{name} faces {p['facing']}; belts and pipes come from the side"); continue
        if abs(at[ax] - (W[ax] if s == "+" else 0)) > e: out.append(f"{name} is not on the {p['facing']} side of the cells")
        if abs(at[2] % 1 - PORT_HEIGHT) > e: out.append(f"{name} is at height {at[2]}, not {PORT_HEIGHT} above the floor of a cell")
        if abs(at[1 - ax] % 1 - .5) > e: out.append(f"{name} is not in the middle of a cell's edge")
        edge = (p["facing"], int(at[1 - ax]), int(at[2]))
        if edge in taken: out.append(f"{name} and port {taken[edge]} share one edge of a cell")
        taken[edge] = p["name"]
    return out

def outside(k, far=.15):
    """Pieces at the height of a person that stick out of the collision boxes by more than .15 m."""
    seen, out = set(), []
    for i, (f, p) in enumerate(zip(k.f, k.piece)):
        if p in seen or i in k.hidden: continue
        c = sum((k.v[v] for v in f), Vector()) / len(f)
        if not .2 < c.z < 1.8: continue
        if min((max(max(a[j] - c[j], c[j] - b[j], 0) for j in range(3)) for a, b in k.boxes), default=9) > far: seen.add(p); out.append((k.called_for(i), r2(c)))
    return out

def icicles(k, hand=.10):
    """The icicles, judged by their mesh alone: each hangs straight down from an edge that drips, has air below, meets no other part, no moving one anywhere on its round either, and carries the numbers its material needs. And they come out the same a second time."""
    me = k.ice.data; V = [v.co for v in me.vertices]; low, side = [None] * len(V), [None] * len(V); up = list(range(len(V))); bad = defaultdict(list); W = k.cells
    for l in me.loops: low[l.vertex_index], side[l.vertex_index] = tuple(me.uv_layers["low"].data[l.index].uv), tuple(me.uv_layers["side"].data[l.index].uv)
    def find(i):
        while up[i] != i: up[i] = up[up[i]]; i = up[i]
        return i
    for q in me.polygons:
        for a, b in zip(q.vertices, q.vertices[1:]): up[find(b)] = find(a)
    each, faces = defaultdict(list), defaultdict(list); [each[find(i)].append(i) for i in range(len(V))]; [faces[find(q.vertices[0])].append(q) for q in me.polygons]
    if len(each) > ice.MOST: bad[f"more than {ice.MOST} icicles"].append(len(each))
    body = k.objects[0].data; B, frost, bt = [v.co for v in body.vertices], [d.color[2] for d in body.color_attributes["aa"].data], tree(body); all_, _ = whole(k); T = [q.vertices[:] for q in me.polygons]; crosses = defaultdict(set); [crosses[a].add(b) for a, b in BVHTree.FromPolygons(V, T).overlap(all_)]
    for n, vs in each.items():
        root = V[vs[0]] - Vector((*side[vs[0]], -low[vs[0]][0])); long = low[vs[0]][1]; tip = min((V[i] for i in vs), key=lambda v: v.z); at = r2(root)
        if len(faces[n]) != ice.EACH: bad[f"not {ice.EACH} triangles"].append(at)
        if any((V[i] - Vector((*side[i], -low[i][0])) - root).length > 1e-4 or abs(low[i][1] - long) > 1e-6 for i in vs): bad["the numbers for its material don't lead back to one root"].append(at)
        if not ice.SHORT - 1e-4 <= long <= ice.LONG + 1e-4 or abs(root.z - tip.z - long) > 1e-4: bad[f"not {ice.SHORT * 100:.0f} to {ice.LONG * 100:.0f} cm long"].append(at)
        if (tip - root).xy.length > .1 * long or max(V[i].z for i in vs) - root.z > .03: bad["doesn't hang straight down"].append(at)
        drips = False
        for _, _, i, _ in bt.find_nearest_range(root, .012):                                              # on a face 3 m long and 1 cm wide the tree is wrong by some millimetres; the edge below is measured exactly
            normal = body.polygons[i].normal; P = [B[j] for j in body.polygons[i].vertices]; ends = list(zip(P, P[1:] + P[:1])); lowest = min(a.z + b.z for a, b in ends)
            if ice.DOWN[0] - 1e-3 <= normal.z <= ice.DOWN[1] + 1e-3 and min(frost[j] for j in body.polygons[i].vertices) >= ice.READY - .005: drips |= any(a.z + b.z < lowest + .003 and (b - a).length >= ice.EDGE - 1e-4 and (root - a - (b - a) * min(1, max(0, (root - a).dot(b - a) / (b - a).length_squared))).length < .003 for a, b in ends)
        if not drips: bad["hangs from no edge that drips"].append(at)
        h = all_.ray_cast(root - Z * .02, -Z, long - .02 + .005)
        if h[0] is not None or k.floor and tip.z < .005 or any(min(v.z for v in (V[j] for j in T[q.index])) < root.z - .02 and max(V[j].z for j in T[q.index]) < root.z - .003 and crosses[q.index] for q in faces[n]): bad["runs into a part below"].append(at)
        if any(V[i][j] < -hand or V[i][j] > W[j] + (FLUE if j == 2 else 0) + hand for i in vs for j in range(3)): bad["more than a hand's width outside the cells"].append(at)
    for n in sorted({find(T[i][0]) for i in ice.struck(k, V, T, 16)}): bad["stands in the way of a moving part"].append(r2(V[n]))
    again = ice.grow(k); same = again and len(again.data.vertices) == len(V) and all((a.co - b).length < 1e-6 for a, b in zip(again.data.vertices, V))
    if again: bpy.data.meshes.remove(again.data)
    if not same: bad["come out differently a second time"].append("all")
    return [f"{len(ps)} icicles: {what}, first at {ps[0]}" for what, ps in bad.items()]

def problems(k):
    out, W = [], k.cells; most, boxes = limits(k); pts = [o.location + v.co for o in k.objects for v in o.data.vertices]; lo = [min(p[i] for p in pts) for i in range(3)]; hi = [max(p[i] for p in pts) for i in range(3)]; e = .002
    if min(lo) < -e or hi[0] > W[0] + e or hi[1] > W[1] + e: out.append(f"sticks out of its cells: {[round(c, 3) for c in lo]} to {[round(c, 3) for c in hi]}, cells {W}")
    if hi[2] > W[2] + FLUE + e: out.append(f"too tall: {hi[2]:.2f} m")
    if hi[2] < W[2] - 1: out.append(f"looks too small for its cells: only {hi[2]:.2f} m tall")
    if lo[2] > .01 and k.floor: out.append(f"floats {lo[2]:.3f} m above the floor")
    if k.tris() > most: out.append(f"{k.tris()} triangles, at most {most}")
    if not 1 <= len(k.boxes) <= boxes: out.append(f"{len(k.boxes)} collision boxes, 1 to {boxes} wanted")
    for a, b in k.boxes:
        if min(a) < -e or any(b[i] > W[i] + (FLUE if i == 2 else 0) + e for i in range(3)) or any(b[i] <= a[i] for i in range(3)): out.append(f"bad collision box {a} {b}")
    if not k.ports and not getattr(k, "item", False): out.append("no ports")
    out += ports(k)
    for m in k.moving:
        if m["motion"].get("kind") not in KINDS: out.append(f"moving part {m['name']}: no such motion {m['motion']}; see kit/motion.py")
    flat = [(o.name, r2(o.location + q.center)) for o in k.objects for q in o.data.polygons if q.area < 1e-9]
    if flat: out.append(f"{len(flat)} faces without area, first at {flat[:3]}")
    # two faces in the same place flicker
    bad = {}
    for o in k.objects:
        t = tree(o.data); at = o.data.attributes["piece"].data
        for q in o.data.polygons:
            if q.area < .0015: continue
            for p in [q.center] + [q.center.lerp(o.data.vertices[v].co, .6) for v in q.vertices]:
                h = t.ray_cast(p + q.normal * .0012, -q.normal, .0024)
                if h[0] is not None and h[2] != q.index and h[1].dot(q.normal) > .999 and not {at[q.index].value, at[h[2]].value} <= k.loose: bad.setdefault(tuple(sorted({k.where[at[n].value] for n in (q.index, h[2])})), r2(o.location + p)); break
    for who, p in list(bad.items())[:6]: out.append(f"faces in one plane will flicker: {' and '.join(who)}{' (twice)' if len(who) < 2 else ''}, at {p}")
    if len(bad) > 6: out.append(f"... and {len(bad) - 6} more such pairs")
    # Unreal draws no backs: a face seen from behind is a hole there, though Blender shows it
    holes, looks = seen_from_behind(k)
    if len(holes) > looks * .0003 + 2: out.append(f"{len(holes)} of {looks} looks from outside meet the back of a face, a hole in Unreal, for example {holes[::len(holes) // 4 + 1]}")
    air = floating(k) if k.floor else []
    if air: out.append(f"{len(air)} pieces touch nothing that stands on the floor: " + "; ".join(f"{m} at {p}" + (f" with {n - 1} more" if n > 1 else "") for m, p, n in air[:6]))
    for part, what, where, when in hits(k): out.append(f"moving part {part} runs into {what} at {where}, {when} of the way through its cycle")
    for side, where, step in catches(k): out.append(f"somebody walking along {side} is caught at {where} m: the collision boxes step out by {step} m there")
    bare = outside(k)
    if len(bare) > 3: out.append(f"{len(bare)} pieces stand outside the collision boxes, for example " + "; ".join(f"{m} at {p}" for m, p in bare[::len(bare) // 4 + 1]))
    if k.ice: out += icicles(k)
    elif k.drip > .3: out.append(f"{k.drip:.1f} m of edge drip, but there are no icicles")
    heat = [c for o in k.objects for c in (d.color[1] for d in o.data.color_attributes["aa"].data)]
    if k.family == "heat" and max(heat) < .5: out.append("nothing in it can glow: give the hot parts heat")
    return out
