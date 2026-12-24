"""Shared parts for Above Ambient's machines. Every machine is built from these, so they look like one family.

Metres, z up. A machine stands on x 0..W, y 0..D, z 0 (its lowest grid corner is the origin); its front is the -y side.
Each vertex carries what the game's one shared material needs, in the colour attribute "aa":
  R  clean: 1 clean, 0 black with soot or deep in a corner (worked out by bake_dirt, and by the soot a part is given)
  G  heat: how much this part glows when the machine is hot (0 never, 1 like the fire itself)
  B  frost: how readily it frosts over when cold
  A  tone: a small random shade per part, so bricks and planks differ
"""
import json, math, os, random, sys
from contextlib import contextmanager
import bmesh, bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

from . import ice
from .heavy import Heavy
from .motion import PUT, at_work, pose, setting
from .shared import Shared, onto
from .style import BASE as MATERIALS, COLUMNS, FAMILIES, ROWS, STYLES, palette

SIDES = {"-y": 0, "+x": 90, "+y": 180, "-x": 270}                    # how far a part made for the front has to be turned to stand on that side
PORT_HEIGHT = 0.5                                                    # metres: the top of every belt, and the axis of every pipe, in the middle of a cell's edge

def mesh_name(machine, part=None): return machine if not part else f"{machine}__{part}"      # what the mesh is called in Unreal

class Kit(Shared, Heavy):
    def __init__(self, name, cells, style="C", family="", seed=1):
        if family not in FAMILIES: raise ValueError(f"no family {family!r}; there are {FAMILIES}")
        self.name, self.cells, self.family, self.rng = name, cells, family, random.Random(seed); self.style, self.palette = STYLES[style], palette(style, family)
        self.modern = False                                                  # True in drafts, which play later: motors get cooling ribs
        self.v, self.f, self.mat, self.smooth, self.data, self.group, self.piece, self.uv = [], [], [], [], [], [], [], {}   # data per vertex: heat, frost, tone, soot; piece: which call made a face; uv: metres along a belt
        self.slots, self.ports, self.moving, self.boxes, self.now, self.pieces, self.frame, self.loose, self.backless = [], [], [], [], 0, 0, Matrix(), set(), set()
        self.ice, self.icicles, self.drip = None, [], 0.0                    # the icicles, an object beside those in self.objects; where they hang; metres of edge that drip. See kit/ice.py
        self.limit, self.floor, self.hidden, self.where = 0, True, set(), {}        # limit: most triangles, if not the usual; floor: False for what hangs on a wall or a rope; where: which line of the machine's file made each piece

    # ---- where things go ----
    @contextmanager
    def place(self, at=(0, 0, 0), turn=0.0, rot=None, mirror=False):
        """Everything inside is made in a space of its own: standing at `at`, turned by `turn` degrees about z (or by the matrix `rot`), or mirrored in x. Ports, boxes and pivots too. Can be nested.
        A part made for the front (outwards is -y) stands on another side with turn=SIDES["+x"] and so on; see also `on`."""
        keep = self.frame; m = Matrix.Translation(at) @ (rot.to_4x4() if rot else Matrix.Rotation(math.radians(turn), 4, "Z"))
        self.frame = keep @ m @ (Matrix.Scale(-1, 4, (1, 0, 0)) if mirror else Matrix())
        try: yield
        finally: self.frame = keep

    def on(self, side, along, z=0.0, into=0.0):
        """A space on one side of the cells, for whoever stands before that side: x to the right, -y towards them, y = 0 on the edge of the cells. along: metres from the left corner as they see it."""
        W, D, _ = self.cells; c = {"-y": (along, into), "+x": (W - into, along), "+y": (W - along, D - into), "-x": (into, D - along)}[side]; return self.place((*c, z), SIDES[side])

    # ---- the one place where geometry comes in ----
    def dice(self, *what):
        """Chance of its own for one thing, by its place and size: what is added elsewhere doesn't shake it up again."""
        return random.Random(repr((self.name, *(tuple(round(c, 4) for c in w) if hasattr(w, "__len__") and not isinstance(w, str) else round(w, 4) if isinstance(w, float) else w for w in what))))

    def add(self, verts, faces, mat, heat=0.0, frost=1.0, soot=0.0, m=None, smooth=False, tone=None, along=None, loose=False, back=True):
        """heat, soot: a number, or a function of the place in the machine's own space. along: for belts, for each vertex (metres along, metres a second at full speed). loose: moving parts may touch it, as a jaw does with ore. back=False: an open sheet whose back nobody can see; others get a second side. Its faces must look the right way: their corners run anticlockwise as you see them."""
        n = len(self.v); t = self.rng.random() if tone is None else tone
        if mat not in MATERIALS: raise ValueError(f"no material {mat!r}; there are {', '.join(MATERIALS)}")
        if mat not in self.slots: self.slots.append(mat)
        k = self.slots.index(mat); m = self.frame @ m if m else self.frame; self.pieces += 1
        if loose: self.loose.add(self.pieces)
        if not back: self.backless.add(self.pieces)
        flip = -1 if not back and m.determinant() < 0 else 1                                 # mirrored: the corners run the other way round, and nobody turns such a face outwards later
        self.where[self.pieces] = made_by(mat)
        for i, p in enumerate(verts):
            p = m @ Vector(p); self.v.append(p); self.data.append((heat(p) if callable(heat) else heat, frost, t, soot(p) if callable(soot) else soot))
            if along: self.uv[n + i] = along[i]
        for f in faces:
            f = [i for j, i in enumerate(f) if i != f[j - 1] and (self.v[n + i] - self.v[n + f[j - 1]]).length > 5e-6]      # at the axis of a turned shape two corners are one point; Unreal drops a triangle without area, so it is not made
            if len(f) > 2: self.f.append([n + i for i in f[::flip]]); self.mat.append(k); self.smooth.append(smooth); self.group.append(self.now); self.piece.append(self.pieces)

    def called_for(self, face): return self.where[self.piece[face]]                                                     # face: its number in self.f

    # ---- parts ----
    def box(self, size, mat, at=(0, 0, 0), rot=None, bevel=0.012, taper=1.0, **k):
        """A box with chamfered edges, standing on `at` (middle of its underside). taper: width of the top against the bottom, or two numbers for x and y."""
        tx, ty = taper if isinstance(taper, tuple) else (taper, taper)
        x, y, z = (s / 2 for s in size); b = min(bevel * self.style.edge * (.45 if mat == "timber" else 1), x * .49, y * .49, z * .49); vs, idx = [], {}; m = Matrix.Translation(at) @ (rot.to_4x4() if rot else Matrix())
        if b < 1e-5: q = [(sx * x * (tx if sz else 1), sy * y * (ty if sz else 1), sz * 2 * z) for sz in (0, 1) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; return self.add(q, [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], mat, m=m, **k)      # bevel=0: 12 triangles
        for sx in (-1, 1):
            for sy in (-1, 1):
                for sz in (-1, 1):
                    t, u = (tx, ty) if sz > 0 else (1.0, 1.0)
                    for a, p in enumerate(((x, y - b, z - b), (x - b, y, z - b), (x - b, y - b, z))):
                        idx[sx, sy, sz, a] = len(vs); vs.append((sx * p[0] * t, sy * p[1] * u, sz * p[2] + z))
        fs = []; g = lambda *q: [idx[i] for i in q]
        for s in (-1, 1):
            fs += [g((s, -1, -1, 0), (s, 1, -1, 0), (s, 1, 1, 0), (s, -1, 1, 0)), g((-1, s, -1, 1), (-1, s, 1, 1), (1, s, 1, 1), (1, s, -1, 1)), g((-1, -1, s, 2), (1, -1, s, 2), (1, 1, s, 2), (-1, 1, s, 2))]
            for q in (-1, 1): fs += [g((s, q, -1, 0), (s, q, 1, 0), (s, q, 1, 1), (s, q, -1, 1)), g((s, -1, q, 0), (s, 1, q, 0), (s, 1, q, 2), (s, -1, q, 2)), g((-1, s, q, 1), (1, s, q, 1), (1, s, q, 2), (-1, s, q, 2))]
        fs += [g((a, b2, c, 0), (a, b2, c, 1), (a, b2, c, 2)) for a in (-1, 1) for b2 in (-1, 1) for c in (-1, 1)]
        self.add(vs, fs, mat, m=m, **k)

    def lathe(self, profile, mat, at=(0, 0, 0), rot=None, n=24, a0=0.0, a1=math.tau, closed=False, cap=True, **k):
        """A profile of (radius, height) turned round z. It starts and ends at radius 0, or closed=True makes a loop of it, as for a ring; any other profile is an open sheet and counts twice, for its two sides."""
        full = abs(a1 - a0 - math.tau) < 1e-6; c = n if full else n + 1; vs = [(r * math.cos(a0 + (a1 - a0) * i / n), r * math.sin(a0 + (a1 - a0) * i / n), z) for i in range(c) for r, z in profile]; p = len(profile); fs = []
        for i in range(n):
            j = (i + 1) % c
            for q in range(p if closed else p - 1): r = (q + 1) % p; a, b = (0 if profile[q][0] < 1e-6 else p), (0 if profile[r][0] < 1e-6 else p); fs.append([i * a + q, j * a + q, j * b + r, i * b + r])      # one point at the axis, not n
        if cap and not closed and full:
            for q in (0, p - 1):
                if profile[q][0] > 1e-4: fs.append([i * p + q for i in range(c)])
        if closed and not full: fs += [list(range(p)), [(c - 1) * p + q for q in range(p)][::-1]]                         # the two ends of part of a ring
        m = Matrix.Translation(at) @ (rot.to_4x4() if rot else Matrix()); k.setdefault("smooth", True); self.add(vs, fs, mat, m=m, **k)

    def oblong(self, at, wide, deep, r=0.0, n=3):
        """An oblong with round corners as a list of places, lying level round `at`: a ring for loft(). r: radius of its corners, n: steps in each."""
        a, b = wide / 2, deep / 2; r = min(r, a * .98, b * .98); return [Vector(at) + Vector((u * (a - r) + r * math.cos(math.radians(90 * (i + j / n))), v * (b - r) + r * math.sin(math.radians(90 * (i + j / n))), 0)) for i, (u, v) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))) for j in range(n + 1)]

    def loft(self, rings, mat, closed=False, **k):
        """A skin over rings (lists of places) with the same number of points each: hoods, beds, castings that grow or bend. Both ends are filled; closed: the last ring joins the first instead, as in a moulding that runs round."""
        n, m = len(rings[0]), len(rings); k.setdefault("smooth", True)
        self.add([p for r in rings for p in r], [[i * n + j, i * n + (j + 1) % n, (i + 1) % m * n + (j + 1) % n, (i + 1) % m * n + j] for i in range(m if closed else m - 1) for j in range(n)] + ([] if closed else [list(range(n))[::-1], [(m - 1) * n + j for j in range(n)]]), mat, **k)

    def rod(self, a, b, r, mat, n=12, bevel=None, **k):
        a, b = Vector(a), Vector(b); d = b - a; L = d.length; c = min(bevel if bevel is not None else r * .18, L * .4)
        self.lathe([(0, 0), (r - c, 0), (r, c), (r, L - c), (r - c, L), (0, L)] if c > 1e-5 else [(0, 0), (r, 0), (r, L), (0, L)], mat, at=a, rot=d.to_track_quat("Z", "Y").to_matrix(), n=n, cap=False, **k)

    def pipe(self, path, r, mat, n=14, bend=0.12, flanges=(), **k):
        """A round pipe through the points, with rounded bends; flanges: indices of points that get a bolted flange."""
        pts = [Vector(p) for p in path]; line = [pts[0]]
        for a, b, c in zip(pts, pts[1:], pts[2:]):
            u, w = (a - b).normalized(), (c - b).normalized(); s = min(bend, (a - b).length * .45, (c - b).length * .45)
            for t in (0, .25, .5, .75, 1): line.append((b + u * s) * (1 - t) ** 2 + b * 2 * t * (1 - t) + (b + w * s) * t ** 2)
        line.append(pts[-1]); line = [p for i, p in enumerate(line) if not i or (p - line[i - 1]).length > 1e-4]; vs, fs, up = [], [], None       # without a bend its points fall together
        for i, p in enumerate(line):
            a, b = ((line[j + 1] - line[j]).normalized() for j in (max(i - 1, 0), min(i, len(line) - 2))); t = (a + b).normalized() if (a + b).length > .1 else a; up = (up - t * up.dot(t)).normalized() if up else t.orthogonal().normalized(); s = t.cross(up)
            w = (b - a).normalized(); wide = 1 / max(.5, t.dot(b)) - 1                   # the ring lies in the plane that halves the corner and is wider there, so that the pipe keeps its width
            vs += [p + (o + w * w.dot(o) * wide) * r for q in range(n) for o in [up * math.cos(q * math.tau / n) + s * math.sin(q * math.tau / n)]]
        for i in range(len(line) - 1): fs += [[i * n + q, i * n + (q + 1) % n, (i + 1) * n + (q + 1) % n, (i + 1) * n + q] for q in range(n)]
        fs += [list(range(n)), [(len(line) - 1) * n + q for q in range(n)]]; self.add(vs, fs, mat, smooth=True, **k)
        for i in flanges:
            t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized(); self.flange(pts[i], t, r, **k)

    def flange(self, at, axis, r, mat="paint", bolts=6, **k):
        rot = Vector(axis).to_track_quat("Z", "Y").to_matrix(); R = r * 1.75; self.lathe([(0, -.014), (R - .004, -.014), (R, -.010), (R, .010), (R - .004, .014), (0, .014)], mat, at=at, rot=rot, n=20, cap=False, **k)
        for i in range(bolts): a = i * math.tau / bolts; self.bolt(Vector(at) + rot @ Vector((math.cos(a) * r * 1.4, math.sin(a) * r * 1.4, .013)), axis, .011, **k)

    def bolt(self, at, axis, r=.014, mat="steel", **k):
        """The six-sided head of a bolt, or a nut. at: where it sits, axis: the way it looks. Small ones have no chamfer: half the triangles."""
        if r < self.style.smallest: return
        small = r < .0125; r *= self.style.bolt
        self.lathe([(0, 0), (r, 0), (r, r * .85), (0, r * .85)] if small else [(0, 0), (r, 0), (r, r * .7), (r * .75, r), (0, r)], mat, at=at, rot=Vector(axis).to_track_quat("Z", "Y").to_matrix(), n=6, cap=False, smooth=False, **{q: w for q, w in k.items() if q != "smooth"})

    def hoop(self, z, r, mat="paint", h=.07, t=.016, at=(0, 0), lugs=2, a=0.0, ends=None, **k):
        """An iron band round something, closed by bolted lugs. a: where the first lug sits. ends: (from, to) in radians, for a band that stops at a door post; then there are no lugs."""
        t *= self.style.band; h *= self.style.band ** .5; a0, a1 = ends or (0, math.tau); lugs = 0 if ends else lugs
        self.lathe([(r, z - h / 2), (r + t, z - h / 2 + .004), (r + t, z + h / 2 - .004), (r, z + h / 2)], mat, at=(*at, 0), n=max(3, round(40 * (a1 - a0) / math.tau)), a0=a0, a1=a1, closed=True, **k)
        for i in range(lugs):
            b = a + i * math.tau / lugs; o = Vector((math.cos(b), math.sin(b), 0)); s = Vector((-math.sin(b), math.cos(b), 0)); rot = Matrix((s, o, Vector((0, 0, 1)))).transposed()
            for e in (-1, 1): self.box((.022, .055, h * .95), mat, at=Vector((*at, z - h * .475)) + o * (r + t + .02) + s * e * .032, rot=rot, bevel=.004, **k)
            self.rod(Vector((*at, z)) + o * (r + t + .026) - s * .075, Vector((*at, z)) + o * (r + t + .026) + s * .075, .010, "steel", n=8, **k)

    def wheel(self, at, axis, r, mat="trim", spokes=5, **k):
        """A handwheel."""
        rot = Vector(axis).to_track_quat("Z", "Y").to_matrix(); w = r * .13; self.lathe([(r + w * math.cos(i * math.tau / 8), w * math.sin(i * math.tau / 8)) for i in range(8)], mat, at=at, rot=rot, n=22 if r < .18 else 30, closed=True, **k)
        for i in range(spokes): b = i * math.tau / spokes; self.rod(Vector(at), Vector(at) + rot @ Vector((math.cos(b) * r, math.sin(b) * r, 0)), w * .55, mat, n=6, **k)
        self.rod(Vector(at) - rot @ Vector((0, 0, r * .35)), Vector(at) + rot @ Vector((0, 0, r * .2)), r * .2, mat, n=10, **k)

    def gauge(self, at, axis, r=.06, name=None, **k):
        """A round dial in brass. name: its needle becomes a part the game can set, from the left stop to the right one."""
        rot = onto(axis); self.lathe([(0, -.05), (r * .4, -.05), (r * .4, -.02), (r, -.02), (r, .018), (r * .86, .024), (r * .84, .014), (0, .014)], "brass", at=at, rot=rot, n=22, cap=False, **k)
        self.lathe([(0, .0145), (r * .82, .0145)], "porcelain", at=at, rot=rot, n=22, cap=False, **k); needle = lambda q: self.box((r * .07, r * .75, .004), "dark", at=Vector(at) + rot @ Vector((-math.sin(q) * r * .25, math.cos(q) * r * .25, .0155)), rot=rot @ Matrix.Rotation(q, 3, "Z"), bevel=.001, **k)
        for i in range(9): c, s = math.cos(math.pi * (1.25 - i * 1.5 / 8)), math.sin(math.pi * (1.25 - i * 1.5 / 8)); w = .045 if i % 4 else .07; self.add([Vector(at) + rot @ Vector((c * a * r - s * b * r * w, s * a * r + c * b * r * w, .0166)) for a, b in ((.56 if i % 4 else .50, -1), (.76, -1), (.76, 1), (.56 if i % 4 else .50, 1))], [[0, 1, 2, 3]], "dark", tone=.5, **k)
        if name:
            with self.moves(name, Vector(at) + rot @ Vector((0, 0, .0155)), axis, setting(0, -270), bearing=r): needle(math.radians(135))
        else: needle(-.6)

    # ---- what the game needs to know ----
    def port(self, kind, name, at, facing, **more):
        """kind: item, pipe, wire or rope. The kit's item_port, pipe_port and wire_port make the shape and call this."""
        at = self.frame @ Vector(at); d = Vector((0, 0, 0)); d["xyz".index(facing[1])] = 1 if facing[0] == "+" else -1; d = self.frame.to_3x3() @ d; i = max(range(3), key=lambda i: abs(d[i]))
        self.ports.append(dict(kind=kind, name=name, at=[round(c, 3) for c in at], facing=("+" if d[i] > 0 else "-") + "xyz"[i], **more))

    def hand(self, name, at, facing="-y"):
        """Where a person puts something in, takes something out or works something: a door, a lid, a switch. facing: the side they stand on."""
        self.port("hand", name, at, facing)

    def collide(self, lo, hi):
        a, b = self.frame @ Vector(lo), self.frame @ Vector(hi); self.boxes.append([[round(min(p, q), 3) for p, q in zip(a, b)], [round(max(p, q), 3) for p, q in zip(a, b)]])

    @contextmanager
    def moves(self, name, pivot, axis, motion, bearing=.12, mates=()):
        """Everything added inside this block becomes a part of its own that moves about `pivot` along or round `axis`; motion: see kit/motion.py.
        For the check: within `bearing` metres of its axis a turning part may touch what holds it; `mates` are moving parts it may touch, as gears do."""
        p = self.frame @ Vector(pivot); a = (self.frame.to_3x3() @ Vector(axis)).normalized(); motion = dict(motion)
        if "along" in motion: motion["along"] = [round(c, 6) for c in (self.frame.to_3x3() @ Vector(motion["along"])).normalized()]
        self.moving.append(dict(name=name, pivot=[round(c, 4) for c in p], axis=[round(c, 6) for c in a], motion=motion, bearing=bearing, mates=list(mates))); self.now = len(self.moving)
        try: yield
        finally: self.now = 0

    # ---- into Blender ----
    def called(self, mat): return f"{mat}@{self.family}" if mat in self.style.families.get(self.family, {}) else mat       # Blender's name for a material: paint is another one in each family

    def mesh(self, trim=True, rays=20):
        """One object, and one more for each moving part; and self.ice. trim: drop the faces nobody can ever see (behind bricks, inside pipes)."""
        me = bpy.data.meshes.new(self.name); me.from_pydata(self.v, [], self.f)
        for m in self.slots: me.materials.append(bpy.data.materials.get(self.called(m)) or bpy.data.materials.new(self.called(m)))
        me.polygons.foreach_set("material_index", self.mat); me.polygons.foreach_set("use_smooth", self.smooth); g = me.attributes.new("group", "INT", "FACE"); g.data.foreach_set("value", self.group); g = me.attributes.new("piece", "INT", "FACE"); g.data.foreach_set("value", self.piece); me.update()
        if self.uv:
            u = me.uv_layers.new(name="run").data
            for l in me.loops: u[l.index].uv = self.uv.get(l.vertex_index, (0, 0))
        came, self.doubled = both_sides(me, self.backless); R = bake_dirt(me, rays); a = me.color_attributes.new("aa", "FLOAT_COLOR", "POINT")
        for i, c in enumerate(came): h, f, t, so = self.data[c]; a.data[i].color = (R[i] * (1 - so), h, f, t)
        self.before = sum(len(q.vertices) - 2 for q in me.polygons); hidden = self.hidden = unseen(me, self.cells) | buried(me) if trim else set(); out = []
        for n in range(len(self.moving) + 1):
            bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table(); lay = bm.faces.layers.int["group"]
            bmesh.ops.delete(bm, geom=[q for q in bm.faces if q[lay] != n or q.index in hidden], context="FACES")
            m2 = bpy.data.meshes.new(self.name if not n else f"{self.name}.{self.moving[n - 1]['name']}"); piv = Vector(self.moving[n - 1]["pivot"]) if n else Vector((0, 0, 0)); bmesh.ops.translate(bm, verts=bm.verts, vec=-piv); bm.to_mesh(m2); bm.free(); flat = [False] * len(m2.polygons); m2.polygons.foreach_get("use_smooth", flat); m2.set_sharp_from_angle(angle=math.radians(38)); m2.polygons.foreach_set("use_smooth", flat)      # that call makes every face smooth, so what was meant to be flat is set again
            for m in self.slots: m2.materials.append(bpy.data.materials[self.called(m)])
            nm = self.name if not n else f"{self.name}.{self.moving[n - 1]['name']}"; o = bpy.data.objects.new(nm, m2); o.location = piv; bpy.context.scene.collection.objects.link(o); out.append(o)
        bpy.data.meshes.remove(me); self.objects = out; self.ice = ice.grow(self); return out

    def export(self, folder):
        """<name>.glb with one material for everything, and <name>.json with what the game needs.

        UV 0 is a place in the palette (kit/style.py): column = material, row = family, row 0 at the top once it is in Unreal.
        Unreal turns y round when it imports. So the machine is exported standing on y -D..0 and arrives on x 0..W, y 0..D, z 0 with its
        front facing +y. The body's mesh already lies there; every moving part is a mesh about its own pivot, to be placed at `pivot`.
        An item (PIECES with item=True) has the middle of its foot at the origin instead, so that a belt can carry and turn it.
        The .json is already in the game's axes, in metres: nothing in it has to be turned."""
        names = list(MATERIALS); row = FAMILIES.index(self.family); one = bpy.data.materials.get("machine") or bpy.data.materials.new("machine"); keep = [(o, o.data, o.location.copy()) for o in self.objects]; bpy.ops.object.select_all(action="DESELECT"); item = getattr(self, "item", False); ox, D = (self.cells[0] / 2, self.cells[1] / 2) if item else (0, self.cells[1])          # what becomes the origin
        for i, (o, me, loc) in enumerate(keep):
            c = me.copy(); belt = [tuple(l.uv) for l in c.uv_layers["run"].data] if "run" in c.uv_layers else None
            if belt: c.uv_layers.remove(c.uv_layers["run"])
            uv = c.uv_layers.new(name="palette"); slot = [names.index(m.name.split("@")[0]) for m in c.materials]; name = mesh_name(self.name, self.moving[i - 1]["name"] if i else None)
            me.name = "kept." + name; c.name = name
            for q in c.polygons:
                for l in q.loop_indices: uv.data[l].uv = ((slot[q.material_index] + .5) / COLUMNS, 1 - (row + .5) / ROWS)
                q.material_index = 0
            if belt: u = c.uv_layers.new(name="run"); [setattr(u.data[i], "uv", (x, 1 - y)) for i, (x, y) in enumerate(belt)]
            c.materials.clear(); c.materials.append(one); o.data = c; o.select_set(True)
            if i: o.location.y -= D
            else: c.transform(Matrix.Translation((-ox, -D, 0)))
        if self.ice:                                                                   # a mesh in the body's space, with a material of its own. V runs the other way in a .glb, and y the other way in Unreal
            frozen = self.ice.copy(); frozen.data = c = self.ice.data.copy(); c.name = mesh_name(self.name, "ice"); c.transform(Matrix.Translation((-ox, -D, 0))); bpy.context.scene.collection.objects.link(frozen); frozen.select_set(True)
            for l in range(len(c.loops)): low, side = c.uv_layers["low"].data[l], c.uv_layers["side"].data[l]; low.uv.y = 1 - low.uv.y; side.uv.y = 1 + side.uv.y
        path = os.path.join(folder, self.name); bpy.ops.export_scene.gltf(filepath=path + ".glb", export_format="GLB", use_selection=True, export_yup=True, export_vertex_color="NAME", export_vertex_color_name="aa", export_all_vertex_colors=False, export_attributes=False)
        for o, me, loc in keep: c = o.data; o.data = me; o.location = loc; bpy.data.meshes.remove(c); me.name = me.name.removeprefix("kept.")
        if self.ice: bpy.data.meshes.remove(frozen.data)
        at = lambda p: [round(p[0] - ox, 4) if ox else p[0], round(D - p[1], 4), p[2]]; turn = {"-y": "+y", "+y": "-y"}
        ports = [dict(p, at=at(p["at"]), facing=turn.get(p["facing"], p["facing"])) for p in self.ports]
        moving = []
        for m in self.moving:
            x, y, z = m["axis"]; motion = dict(m["motion"]); straight = motion["kind"] in ("slide", "loop", "crank_slide", "level", "screw", "shift")
            if motion["kind"] in ("screw", "loop") and "degrees" in motion: motion["degrees"] = -motion["degrees"]          # Unreal's space is Blender's in a mirror: a right-hand thread turns the other way
            if motion["kind"] in PUT: motion["run"] = at_work(m)
            if "along" in motion: q = motion["along"]; motion["along"] = [q[0], -q[1], q[2]]
            moving.append(dict(name=m["name"], mesh=mesh_name(self.name, m["name"]), pivot=at(m["pivot"]), axis=[x, -y, z] if straight else [-x, y, -z], motion=motion))     # turning by a positive angle about this axis in Unreal is the same movement
        moved = {}                                                                     # where each moving part is a third of the way through its cycle: Unreal checks its own way of moving against this
        for m, o in zip(self.moving, self.objects[1:]): M = Matrix.Translation(m["pivot"]) @ pose(m, .34); q = [M @ v.co for v in o.data.vertices]; b = [(min(c), max(c)) for c in zip(*q)]; moved[m["name"]] = [[round(b[0][0], 4), round(b[0][1], 4)], [round(D - b[1][1], 4), round(D - b[1][0], 4)], [round(b[2][0], 4), round(b[2][1], 4)]]
        boxes = [[[round(a[0] - ox, 3), round(D - b[1], 3), a[2]], [round(b[0] - ox, 3), round(D - a[1], 3), b[2]]] for a, b in self.boxes]
        size = [[round(min(c), 4), round(max(c), 4)] for c in zip(*[o.location + v.co for o in self.objects for v in o.data.vertices])]; size[1] = [round(D - size[1][1], 4), round(D - size[1][0], 4)]; size[0] = [round(c - ox, 4) for c in size[0]]
        frost = dict(ice=dict(mesh=mesh_name(self.name, "ice"), **{"from": ice.FROM, "to": ice.TO}, icicles=len(self.icicles), triangles=len(self.ice.data.polygons))) if self.ice else {}      # a machine without a place for icicles has no such mesh
        json.dump(dict(id=self.name, cells=list(self.cells), family=self.family, **(dict(item=True) if item else {}), body=mesh_name(self.name), **frost, size=size, ports=ports, moving=moving, moved=dict(t=.34, boxes=moved), collision=boxes, triangles=self.tris(), mesh_triangles={o.data.name: sum(len(q.vertices) - 2 for q in o.data.polygons) for o in self.objects}), open(path + ".json", "w"), indent=1); return path

    def tris(self): return sum(len(q.vertices) - 2 for o in self.objects for q in o.data.polygons)

FILES = [os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), q) for q in ("machines", "drafts")]

def made_by(mat):
    """Which call in a machine's file is at work, for the messages of the check: 'box of cast_iron, line 93', and the line that called it if it sits in a function of that file."""
    f, via, lines = sys._getframe(2), "add", []
    while f:
        if os.path.dirname(os.path.abspath(f.f_code.co_filename)) in FILES: lines.append(f.f_lineno)
        elif not lines: via = f.f_code.co_name
        f = f.f_back
    lines = [n for i, n in enumerate(lines) if n not in lines[:i]]; return f"{via} of {mat}" + (f", line {lines[0]}" if lines else "") + (f" called in {lines[1]}" if len(lines) > 1 and lines[1] != lines[0] else "")

def both_sides(me, backless=()):
    """Turns every face outwards. A sheet without thickness (a tube's wall, a lining) gets a second side: Unreal does not draw the back of a face, Blender does.
    Returns for each vertex which one it was before, and which pieces were such sheets. backless: pieces that stay as they are."""
    bm = bmesh.new(); bm.from_mesh(me); lay = bm.verts.layers.int.new("came"); bm.verts.ensure_lookup_table()
    for v in bm.verts: v[lay] = v.index
    piece = bm.faces.layers.int["piece"]; bmesh.ops.recalc_face_normals(bm, faces=[f for f in bm.faces if f[piece] not in backless]); seen, sheets = set(), []
    for f in bm.faces:
        if f in seen: continue
        seen.add(f); island, i, is_open = [f], 0, False
        while i < len(island):
            for e in island[i].edges:
                is_open |= e.is_boundary
                for g in e.link_faces:
                    if g not in seen: seen.add(g); island.append(g)
            i += 1
        if is_open and f[piece] not in backless: sheets += island
    names = {f[piece] for f in sheets}
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    if sheets:
        new = bmesh.ops.duplicate(bm, geom=sheets)["geom"]; bmesh.ops.reverse_faces(bm, faces=[g for g in new if isinstance(g, bmesh.types.BMFace)]); bm.normal_update()
        for v in new:
            if isinstance(v, bmesh.types.BMVert): v.co += v.normal * .0004                              # not in the same place: pictures would show now one side, now the other
    bm.verts.index_update(); came = [v[lay] for v in bm.verts]; bm.to_mesh(me); bm.free(); return came, names

def tree(me): return BVHTree.FromPolygons([v.co for v in me.vertices], [q.vertices[:] for q in me.polygons])

def ball(n, seed=7):
    rng, d = random.Random(seed), []
    while len(d) < n:
        v = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)))
        if .1 < v.length < 1: d.append(v.normalized())
    return d

def eyes(cells, across, shift):
    """Rays as eyes all round a machine send them, from the height of the floor to nearly overhead: (from, direction)."""
    W, D, H = cells; mid, r = Vector((W / 2, D / 2, H / 2)), max(W, D, H) * .95 + .3; far = max(8, mid.length + .5)          # outside of every machine
    for up in (.04, .25, .60, 1.15):
        for i in range(10):
            a = (i + shift) * math.tau / 10 + up; d = Vector((math.cos(a) * math.cos(up), math.sin(a) * math.cos(up), math.sin(up))); s = d.cross(Vector((0, 0, 1))).normalized() * (2 * r / across); q = s.cross(d); row = mid + d * far - (s + q) * (across / 2 - shift)
            for x in range(across):
                for y in range(across): yield row + s * x + q * y, -d

def looks(cells, n, seed=5):
    """Looks of somebody who walks round a machine and into its openings, .15 to 2.5 m away, sometimes from above: (eye, direction)."""
    W, D, H = cells; rng = random.Random(seed); r = rng.uniform
    for i in range(n):
        a, far = r(0, math.tau), r(.15, 2.5); x, y = math.cos(a), math.sin(a); k = min((W / 2 + far) / max(abs(x), 1e-6), (D / 2 + far) / max(abs(y), 1e-6)); eye = Vector((W / 2 + x * k, D / 2 + y * k, r(.3, 2.0) if i % 3 else r(1.0, H + 2.5)))
        yield eye, (Vector((r(.02, W - .02), r(.02, D - .02), r(0, H))) - eye).normalized()

def unseen(me, cells, rays=40):
    """Faces of the body nobody will ever see: no ray gets out from them, and no eye outside meets them. What a moving part hides counts as seen: it will move."""
    group = me.attributes["group"].data; body = [q for q in me.polygons if group[q.index].value == 0]; V = [v.co for v in me.vertices]; t = BVHTree.FromPolygons(V, [q.vertices[:] for q in body]); rnd = random.Random(9).random; first = ball(rays, 3); W, D, H = cells
    def gets_out(o, d):
        """Nothing stops the ray, not even the floor the machine stands on."""
        if t.ray_cast(o, d, 30)[0] is not None: return False
        if d.z > -1e-6: return True
        x, y = o.x - d.x * o.z / d.z, o.y - d.y * o.z / d.z; return not (0 < x < W and 0 < y < D)
    out = set(range(len(body)))
    for source in (eyes(cells, 70, .31), looks(cells, 120000)):                                      # most faces are met at once
        for o, d in source:
            h = t.ray_cast(o, d)
            if h[0] is not None and h[1].dot(d) < 0: out.discard(h[2])
    # the others may still show in a joint, through a small opening or as a strip behind an edge: rays from each, first anywhere, then to where people stand
    stand = [o for o, _ in looks(cells, 4000)]
    for i in list(out):
        q = body[i]; n, c = q.normal, q.center
        if n.z < -.99 and c.z < .003: continue
        pts = [c] + [c.lerp(V[v], .8) for v in q.vertices]
        if any(gets_out(pts[j % len(pts)] + n * .002, d if d.dot(n) >= 0 else -d) for j, d in enumerate(first)): out.discard(i); continue
        P = [V[v] for v in q.vertices]; T = [(P[0], a - P[0], b - P[0]) for a, b in zip(P[1:], P[2:])]; most, enough, tried, buried = min(700, 40 + int(q.area * 60000)), min(120, 30 + int(q.area * 8000)), 0, 0
        for _ in range(most):
            o, a, b = T[int(rnd() * len(T))]; x, y = rnd(), rnd()
            if x + y > 1: x, y = 1 - x, 1 - y
            o = (o + a * x + b * y).lerp(c, .04) + n * .0005; d = stand[int(rnd() * 4000)] - o                 # not on its edge, where a ray slips through to the other side of a thin sheet
            if d.dot(n) < .002: continue
            far = d.length; d /= far; h = t.ray_cast(o, d, far); tried += 1
            if h[2] == i: h = t.ray_cast(h[0] + d * .0005, d, far)                                             # a twisted face bulges past the spot
            if h[0] is None: out.discard(i); break
            buried += h[1].dot(d) > 0
            if tried == enough and buried == tried: break                                                      # every one of them started inside something
    # a face beside a seen one often shows a strip along their edge, as the sides of bricks do in a joint: look again from there. Faces are neighbours by where they are: many have corners of their own
    key = [tuple(round(c * 2000) for c in v) for v in V]; beside, before = {}, set(out)
    for i, q in enumerate(body):
        for a, b in q.edge_keys: beside.setdefault((min(key[a], key[b]), max(key[a], key[b])), []).append(i)
    for i in before:
        q = body[i]; n = q.normal
        if n.z < -.99 and q.center.z < .003: continue
        for a, b in q.edge_keys:
            if i not in out or all(j in before for j in beside[(min(key[a], key[b]), max(key[a], key[b]))]): continue
            for j, d in enumerate(first):
                if j % 2: d = (stand[int(rnd() * 4000)] - V[a]).normalized()
                if gets_out(V[a].lerp(V[b], (.15, .5, .85)[j % 3]).lerp(q.center, .05) + n * .001, d if d.dot(n) >= 0 else -d): out.discard(i); break
    return {body[i].index for i in out}

def buried(me):
    """Faces of moving parts that lie inside another piece of the same part, wherever it goes: the foot of a bolt, a shaft in its hub. Just outside such a face the way out leads through the back of another."""
    group = me.attributes["group"].data; V = [v.co for v in me.vertices]; out, by, rnd = set(), {}, random.Random(5).random
    for q in me.polygons:
        if group[q.index].value: by.setdefault(group[q.index].value, []).append(q)
    for part in by.values():
        t = BVHTree.FromPolygons(V, [q.vertices[:] for q in part])
        for i, q in enumerate(part):
            n, c = q.normal, q.center; P = [V[v] for v in q.vertices]; T = [(P[0], a - P[0], b - P[0]) for a, b in zip(P[1:], P[2:])]; pts = [c] + [c.lerp(p, .9) for p in P]
            for _ in range(min(100, 6 + int(q.area * 8000))): o, a, b = T[int(rnd() * len(T))]; x, y = rnd(), rnd(); x, y = (1 - x, 1 - y) if x + y > 1 else (x, y); pts.append((o + a * x + b * y).lerp(c, .04))
            for p in pts:
                h = t.ray_cast(p + n * .0006, (n + Vector((rnd() - .5, rnd() - .5, rnd() - .5)) * .1).normalized())
                if h[0] is None or h[2] == i or h[1].dot(n) < .05: break                                    # itself: a twisted face bulges past its middle
            else: out.add(q.index)
    return out

def bake_dirt(me, rays=20, reach=0.35):
    """How open each vertex is, from 0 (deep in a corner) to 1: rays into the half-sphere above it."""
    t, dirs, out = tree(me), ball(rays), []
    for v in me.vertices:
        n, o, hit = v.normal, v.co + v.normal * .006, 0.0
        for d in dirs:
            h = t.ray_cast(o, d if d.dot(n) >= 0 else -d, reach)
            if h[0] is not None: hit += 1 - h[3] / reach
        if v.co.z < .02: hit += rays * .3
        out.append(max(0.0, 1 - 1.5 * hit / rays))
    return out
