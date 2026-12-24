"""Icicles. A machine gets one more mesh, <machine>__ice. The game draws it in the place of the body while the frost is above FROM (kit/style.py), and its material lets the icicles grow from the root down, to full length at TO.

They hang where water runs together and drips: along the lowest edge of a face of the body that looks down and outwards, if this edge is long enough, no other face goes on further down from it, there is air below it,
the part frosts over readily, and somebody outside can see the place. Moving parts carry none, and none hangs where one passes: a machine may freeze at any point of its round. About 9 on a metre, in groups, most of them short. The same machine always gets the same ones.
Each has 5 sides and 20 triangles: a cap that clings to the face above, two rings, a tip.

What the material needs lies in the mesh, in metres and in the machine's own space:
  UV 0    how far below its root (the tip of the cap: a little above it, so less than 0), and how long the icicle is
  UV 1    how far beside the icicle's axis, x and y: with these the material can draw a corner back to the root
  colour  R 0 at the root to 1 at the tip, G a number of chance, the same for all of one icicle"""
import math
from collections import defaultdict
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

from .motion import pose
from .style import FROM, TO

MOST, SIDES, EACH = 700, 5, 20           # icicles on a machine at most; sides and triangles of each
DOWN = (-.97, -.30)                      # faces that look down and outwards: the z of their normal
EDGE, AIR, READY = .05, .16, .6          # metres: the shortest edge, the least air below it; the least frost number of the part
EVERY = 9                                # icicles on a metre of edge
SHORT, LONG = .03, .20                   # metres
STEP = .02                               # an edge is looked at every 2 cm
Z = Vector((0, 0, 1))

def key(p): return tuple(round(c * 1000) for c in p)

def width(long): return .0045 + .07 * long                                                                              # the radius at the root

def edges(me):
    """The edges that drip: corner, corner, normal of the face, how far this face reaches up from the edge."""
    V, frost, beside, out, had = [v.co for v in me.vertices], me.color_attributes["aa"].data, defaultdict(list), [], set()
    for q in me.polygons:
        for a, b in q.edge_keys: beside[frozenset((key(V[a]), key(V[b])))].append(q)
    for q in me.polygons:
        if not DOWN[0] <= q.normal.z <= DOWN[1] or min(frost[i].color[2] for i in q.vertices) < READY: continue
        low = min(V[i].z + V[j].z for i, j in q.edge_keys)
        for a, b in ((V[i], V[j]) for i, j in q.edge_keys if V[i].z + V[j].z < low + .002):
            e = b - a; same = frozenset((key(a), key(b)))
            if e.length < EDGE or abs(e.z) > .35 * e.length or same in had: continue
            if any(o.normal.z > DOWN[0] and min(V[i].z for i in o.vertices) < min(a.z, b.z) - .004 for o in beside[same] if o != q): continue      # the water runs on down that face; under one that is nearly level it drips
            had.add(same); up = q.normal.cross(e).normalized(); up = up if up.z > 0 else -up; out.append((a.copy(), b.copy(), q.normal.copy(), max((V[i] - a).dot(up) for i in q.vertices)))
    return sorted(out, key=lambda e: (key(e[0]), key(e[1])))

def lines(found):
    """Edges that go on into one another, put together: the round rim of a tank is one line."""
    ends, left, out = defaultdict(list), set(range(len(found))), []
    for i, e in enumerate(found): ends[key(e[0])].append(i); ends[key(e[1])].append(i)
    def onward(at, way, n):
        best = None
        for j in ends[key(at)]:
            if j not in left: continue
            a, b, m, _ = found[j]; other = b if key(a) == key(at) else a; turn = (other - at).normalized().dot(way)
            if turn > .8 and m.dot(n) > .6 and (best is None or turn > best[0]): best = turn, j, other
        return best
    for i in range(len(found)):
        if i not in left: continue
        left.discard(i); a, b, n, deep = found[i]; line = [(a, b, n, deep)]
        while (q := onward(line[-1][1], (line[-1][1] - line[-1][0]).normalized(), line[-1][2])): left.discard(q[1]); line.append((line[-1][1], q[2], found[q[1]][2], found[q[1]][3]))
        while (q := onward(line[0][0], (line[0][0] - line[0][1]).normalized(), line[0][2])): left.discard(q[1]); line.insert(0, (q[2], line[0][0], found[q[1]][2], found[q[1]][3]))
        out.append(line)
    return sorted(out, key=lambda l: (-round(sum((b - a).length for a, b, _, _ in l), 3), key(l[0][0])))

class Air:
    """What stands around and below a place: the whole machine, moving parts too, and the floor."""
    def __init__(self, k, eyes): self.tree, self.floor, self.eyes = BVHTree.FromPolygons(k.v, k.f), 0.0 if k.floor else -.10, eyes          # what hangs on a wall or a rope has no floor below: there icicles may reach a hand's width below the cells
    def below(self, p, far=3.0): h = self.tree.ray_cast(p, -Z, far); return min(far if h[0] is None else h[3], p.z - self.floor)
    def room(self, p, far=.03): h = self.tree.find_nearest(p, far); return far if h[0] is None else h[3]                   # how far it is to the nearest thing
    def seen(self, p):
        for i, e in enumerate(self.eyes):
            d = e - p; far = d.length
            if self.tree.ray_cast(p, d / far, far)[0] is None: self.eyes.insert(0, self.eyes.pop(i)); return True          # the next place is probably seen from there too
        return False

def places(k, line, air, taken):
    """A line looked at every STEP metres: (place on the edge, normal, how far the face reaches up, metres of air below, the edge's ends) or None where nothing can hang."""
    out, rest = [], STEP / 2
    for a, b, n, deep in line:
        long, s = (b - a).length, rest; out_ = Vector((n.x, n.y, 0)).normalized()
        while s < long:
            p = a.lerp(b, s / long); free = air.below(p + out_ * .003 - Z * .003) + .003; cell = tuple(math.floor(c / .035) for c in p)
            near = any(q[1] is not line and (q[0] - p).length < .035 for x in (-1, 0, 1) for y in (-1, 0, 1) for z in (-1, 0, 1) for q in taken.get((cell[0] + x, cell[1] + y, cell[2] + z), ()))      # a thin rail has two lowest edges side by side: one is enough
            ok = free >= AIR and not near and air.seen(p + out_ * .004 - Z * .03); out.append((p, n, deep, free, a, b) if ok else None); s += STEP
            if ok: taken[cell].append((p, line))
        rest = s - long
    return out

def hang(k, line, spots, air, dense):
    """Groups of icicles along one line: the longest in the middle of its group."""
    out, L = [], len(spots) * STEP; r = k.dice("ice", line[0][0], line[-1][1]); mean = 3.4 / (EVERY * dense); s = r.uniform(-.1, mean * .8)
    while s < L:
        n = r.choice((1, 2, 3, 3, 4, 5, 6)); step = r.uniform(.022, .045); peak = SHORT + (LONG - SHORT) * (.10 + .90 * r.random() ** 1.1)
        for i in range(n):
            long, at, luck, turn = peak * (1 - .55 * abs(i - (n - 1) / 2) / (n / 2)) * r.uniform(.6, 1), s + i * step + r.uniform(-.006, .006), r.random(), r.uniform(0, math.tau); lean = [r.uniform(-1, 1) for _ in range(6)]
            j = int(at // STEP); q = spots[j] if 0 <= j < len(spots) else None
            if q is None: continue
            p, normal, deep, free, a, b = q; p = a.lerp(b, min(1, max(0, (p - a).length + at - (j + .5) * STEP) / (b - a).length)) if j and j + 1 < len(spots) and spots[j - 1] and spots[j + 1] else p          # not only on the grid of STEP, but never past the end of the edge
            long = max(SHORT, min(LONG, long, free * .75)); wide = width(long) * (.88 + .3 * luck)
            for x, y in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1)): long = min(long, air.below(p + Vector((x, y, 0)) * wide * .8 - Z * .014) + .014 - .02)
            steps = max(4, round(long / .008)); thin = min(air.room(p - Z * long * f) / (wide * max(.37, 1.25 * (1 - f) + .16)) for f in (.3 + .7 * j / steps for j in range(steps + 1)))          # close to a wall it is thinner. An icicle is never wider, with all its chance, than this at the part f of its length
            thin = min(1, thin)
            if long >= SHORT and thin > .3: out.append((p, normal, deep, long, wide * thin, luck, turn, lean))
        s += n * step + r.expovariate(1 / max(.02, mean - 3.4 * .0335))
    return out

def shape(normal, deep, long, wide, turn, lean):
    """The 12 corners of an icicle, seen from its root: the tip of its cap, two rings, its own tip."""
    e = normal.cross(Z).normalized(); up = normal.cross(e).normalized(); up = up if up.z > 0 else -up; cap = up * min(wide * 1.1, deep * .9) - normal * .001
    ring = lambda far, r, dx, dy: [Vector((math.cos(turn + math.tau * i / SIDES) * r + dx, math.sin(turn + math.tau * i / SIDES) * r + dy, -far)) for i in range(SIDES)]
    return [cap] + ring(-.0015, wide, 0, 0) + ring(long * (.42 + .06 * lean[0]), wide * (.55 + .07 * lean[1]), wide * .12 * lean[2], wide * .12 * lean[3]) + [Vector((wide * .25 * lean[4], wide * .25 * lean[5], -long))]

ROUND = [(i, (i + 1) % SIDES) for i in range(SIDES)]
SKIN = [(0, 1 + i, 1 + j) for i, j in ROUND] + [q for i, j in ROUND for q in ((1 + i, 1 + SIDES + i, 1 + SIDES + j), (1 + i, 1 + SIDES + j, 1 + j))] + [(1 + SIDES + i, 1 + 2 * SIDES, 1 + SIDES + j) for i, j in ROUND]

def struck(k, verts, faces, steps=48):
    """Which triangles of the ice some moving part goes through anywhere on its round."""
    out = set(); t = BVHTree.FromPolygons(verts, faces); at = np.array([[verts[i][:] for i in f] for f in faces]); lo, hi = at.min(1), at.max(1)
    for part, o in zip(k.moving, k.objects[1:]):
        if part["motion"]["kind"] == "run": continue
        V, F = np.array([v.co[:] for v in o.data.vertices]), [q.vertices[:] for q in o.data.polygons]
        for s in range(steps + 1):
            M = np.array(pose(part, s / steps)); W = V @ M[:3, :3].T + M[:3, 3] + np.array(part["pivot"])
            if ((lo < W.max(0)) & (hi > W.min(0))).all(1).any(): out |= {i for i, _ in t.overlap(BVHTree.FromPolygons(W.tolist(), F))}
    return out

def grow(k):
    """The machine's icicles as an object of their own, or None if it has no place for any. k.icicles then says where they hang: (root, length)."""
    from .parts import looks
    k.icicles = []
    if k.modern or getattr(k, "item", False): return None                                                              # drafts never reach the game; goods lie on belts
    air, taken = Air(k, [e for e, _ in looks(k.cells, 60, 11)]), defaultdict(list); drip = [(l, places(k, l, air, taken)) for l in lines(edges(k.objects[0].data))]; dense = 1.0; k.drip = sum(q is not None for _, s in drip for q in s) * STEP
    for _ in range(8):
        found = [i for l, s in drip if any(s) for i in hang(k, l, s, air, dense)]
        if len(found) <= MOST: break
        dense *= .97 * MOST / len(found)
    if not found or len(found) > MOST: return None
    build = lambda of: ([p + c for p, _, c, _ in of for c in c], [tuple(n * len(c) + i for i in f) for n, (_, _, c, _) in enumerate(of) for f in SKIN])
    found = [(p, long, shape(n, deep, long, wide, turn, lean), luck) for p, n, deep, long, wide, luck, turn, lean in found]; hit = {i // EACH for i in struck(k, *build(found))}; found = [q for i, q in enumerate(found) if i not in hit]
    if not found: return None
    verts, faces = build(found); k.icicles = [(p, long) for p, long, _, _ in found]
    low, side, colour = [(-c.z, long) for _, long, cs, _ in found for c in cs], [(c.x, c.y) for _, _, cs, _ in found for c in cs], [(min(max(-c.z / long, 0), 1), luck, 0, 1) for _, long, cs, luck in found for c in cs]
    me = bpy.data.meshes.new(k.name + ".ice"); me.from_pydata(verts, [], faces); me.polygons.foreach_set("use_smooth", [True] * len(faces)); me.materials.append(bpy.data.materials.get("ice") or bpy.data.materials.new("ice"))
    for name, data in (("low", low), ("side", side)):
        u = me.uv_layers.new(name=name).data
        for l in me.loops: u[l.index].uv = data[l.vertex_index]
    a = me.color_attributes.new("aa", "FLOAT_COLOR", "POINT")
    for i, c in enumerate(colour): a.data[i].color = c
    me.update(); return bpy.data.objects.new(k.name + ".ice", me)
