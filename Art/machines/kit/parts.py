"""Shared parts for Above Ambient's machines. Every machine is built from these, so they look like one family.

Metres, z up. A machine stands on x 0..W, y 0..D, z 0 (its lowest grid corner is the origin); its front is the -y side.
Each vertex carries what the game's one shared material needs, in the colour attribute "aa":
  R  clean: 1 clean, 0 black with soot or deep in a corner (worked out by bake_dirt, and by the soot a part is given)
  G  heat: how much this part glows when the machine is hot (0 never, 1 like the fire itself)
  B  frost: how readily it frosts over when cold
  A  tone: a small random shade per part, so bricks and planks differ
"""
import json, math, os, random
from contextlib import contextmanager
import bmesh, bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

from .style import BASE as MATERIALS, STYLES, palette

class Kit:
    def __init__(self, name, cells, style="A", family="", seed=1):
        self.name, self.cells, self.rng = name, cells, random.Random(seed); self.style, self.palette = STYLES[style], palette(style, family)
        self.v, self.f, self.mat, self.smooth, self.data, self.group = [], [], [], [], [], []   # data per vertex: heat, frost, tone, soot
        self.slots, self.ports, self.moving, self.boxes, self.now = [], [], [], [], 0

    # ---- the one place where geometry comes in ----
    def add(self, verts, faces, mat, heat=0.0, frost=1.0, soot=0.0, m=None, smooth=False, tone=None):
        n = len(self.v); t = self.rng.random() if tone is None else tone
        if mat not in self.slots: self.slots.append(mat)
        k = self.slots.index(mat)
        for p in verts:
            p = m @ Vector(p) if m else Vector(p); self.v.append(p); self.data.append((heat(p) if callable(heat) else heat, frost, t, soot(p) if callable(soot) else soot))
        for f in faces: self.f.append([n + i for i in f]); self.mat.append(k); self.smooth.append(smooth); self.group.append(self.now)

    # ---- parts ----
    def box(self, size, mat, at=(0, 0, 0), rot=None, bevel=0.012, taper=1.0, **k):
        """A box with chamfered edges, standing on `at` (middle of its underside). taper: width of the top against the bottom."""
        x, y, z = (s / 2 for s in size); b = min(bevel * self.style.edge, x * .49, y * .49, z * .49); vs, idx = [], {}
        for sx in (-1, 1):
            for sy in (-1, 1):
                for sz in (-1, 1):
                    t = taper if sz > 0 else 1.0
                    for a, p in enumerate(((x, y - b, z - b), (x - b, y, z - b), (x - b, y - b, z))):
                        idx[sx, sy, sz, a] = len(vs); vs.append((sx * p[0] * t, sy * p[1] * t, sz * p[2] + z))
        fs = []; g = lambda *q: [idx[i] for i in q]
        for s in (-1, 1):
            fs += [g((s, -1, -1, 0), (s, 1, -1, 0), (s, 1, 1, 0), (s, -1, 1, 0)), g((-1, s, -1, 1), (-1, s, 1, 1), (1, s, 1, 1), (1, s, -1, 1)), g((-1, -1, s, 2), (1, -1, s, 2), (1, 1, s, 2), (-1, 1, s, 2))]
            for q in (-1, 1): fs += [g((s, q, -1, 0), (s, q, 1, 0), (s, q, 1, 1), (s, q, -1, 1)), g((s, -1, q, 0), (s, 1, q, 0), (s, 1, q, 2), (s, -1, q, 2)), g((-1, s, q, 1), (1, s, q, 1), (1, s, q, 2), (-1, s, q, 2))]
        fs += [g((a, b2, c, 0), (a, b2, c, 1), (a, b2, c, 2)) for a in (-1, 1) for b2 in (-1, 1) for c in (-1, 1)]
        m = Matrix.Translation(at) @ (rot.to_4x4() if rot else Matrix()); self.add(vs, fs, mat, m=m, **k)

    def lathe(self, profile, mat, at=(0, 0, 0), rot=None, n=24, a0=0.0, a1=math.tau, closed=False, cap=True, **k):
        """A profile of (radius, height) turned round z. closed: the profile is a loop, as for a ring."""
        full = abs(a1 - a0 - math.tau) < 1e-6; c = n if full else n + 1; vs = [(r * math.cos(a0 + (a1 - a0) * i / n), r * math.sin(a0 + (a1 - a0) * i / n), z) for i in range(c) for r, z in profile]; p = len(profile); fs = []
        for i in range(n):
            j = (i + 1) % c
            for q in range(p if closed else p - 1): r = (q + 1) % p; fs.append([i * p + q, j * p + q, j * p + r, i * p + r])
        if cap and not closed and full:
            for q in (0, p - 1):
                if profile[q][0] > 1e-4: fs.append([i * p + q for i in range(c)])
        m = Matrix.Translation(at) @ (rot.to_4x4() if rot else Matrix()); k.setdefault("smooth", True); self.add(vs, fs, mat, m=m, **k)

    def rod(self, a, b, r, mat, n=12, bevel=None, **k):
        a, b = Vector(a), Vector(b); d = b - a; L = d.length; c = min(bevel if bevel is not None else r * .18, L * .4)
        self.lathe([(0, 0), (r - c, 0), (r, c), (r, L - c), (r - c, L), (0, L)], mat, at=a, rot=d.to_track_quat("Z", "Y").to_matrix(), n=n, cap=False, **k)

    def pipe(self, path, r, mat, n=14, bend=0.12, flanges=(), **k):
        """A round pipe through the points, with rounded bends; flanges: indices of points that get a bolted flange."""
        pts = [Vector(p) for p in path]; line = [pts[0]]
        for a, b, c in zip(pts, pts[1:], pts[2:]):
            u, w = (a - b).normalized(), (c - b).normalized(); s = min(bend, (a - b).length * .45, (c - b).length * .45)
            for t in (0, .25, .5, .75, 1): line.append((b + u * s) * (1 - t) ** 2 + b * 2 * t * (1 - t) + (b + w * s) * t ** 2)
        line.append(pts[-1]); vs, fs, up = [], [], None
        for i, p in enumerate(line):
            t = (line[min(i + 1, len(line) - 1)] - line[max(i - 1, 0)]).normalized(); up = (up - t * up.dot(t)).normalized() if up else t.orthogonal().normalized(); s = t.cross(up)
            vs += [p + (up * math.cos(q * math.tau / n) + s * math.sin(q * math.tau / n)) * r for q in range(n)]
        for i in range(len(line) - 1): fs += [[i * n + q, i * n + (q + 1) % n, (i + 1) * n + (q + 1) % n, (i + 1) * n + q] for q in range(n)]
        fs += [list(range(n)), [(len(line) - 1) * n + q for q in range(n)]]; self.add(vs, fs, mat, smooth=True, **k)
        for i in flanges:
            t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized(); self.flange(pts[i], t, r, **k)

    def flange(self, at, axis, r, mat="cast_iron", bolts=6, **k):
        rot = Vector(axis).to_track_quat("Z", "Y").to_matrix(); R = r * 1.75; self.lathe([(0, -.014), (R - .004, -.014), (R, -.010), (R, .010), (R - .004, .014), (0, .014)], mat, at=at, rot=rot, n=20, cap=False, **k)
        for i in range(bolts): a = i * math.tau / bolts; self.bolt(Vector(at) + rot @ Vector((math.cos(a) * r * 1.4, math.sin(a) * r * 1.4, .013)), axis, .011, **k)

    def bolt(self, at, axis, r=.014, mat="steel", **k):
        if r < self.style.smallest: return
        r *= self.style.bolt
        self.lathe([(0, 0), (r, 0), (r, r * .7), (r * .75, r), (0, r)], mat, at=at, rot=Vector(axis).to_track_quat("Z", "Y").to_matrix(), n=6, cap=False, smooth=False, **{q: w for q, w in k.items() if q != "smooth"})

    def hoop(self, z, r, mat="cast_iron", h=.07, t=.016, at=(0, 0), lugs=2, a=0.0, **k):
        """An iron band round something, closed by bolted lugs."""
        t *= self.style.band; h *= self.style.band ** .5
        self.lathe([(r, z - h / 2), (r + t, z - h / 2 + .004), (r + t, z + h / 2 - .004), (r, z + h / 2)], mat, at=(*at, 0), n=40, closed=True, **k)
        for i in range(lugs):
            b = a + i * math.tau / lugs; o = Vector((math.cos(b), math.sin(b), 0)); s = Vector((-math.sin(b), math.cos(b), 0)); rot = Matrix((s, o, Vector((0, 0, 1)))).transposed()
            for e in (-1, 1): self.box((.022, .055, h * .95), mat, at=Vector((*at, z - h * .475)) + o * (r + t + .02) + s * e * .032, rot=rot, bevel=.004, **k)
            self.rod(Vector((*at, z)) + o * (r + t + .026) - s * .075, Vector((*at, z)) + o * (r + t + .026) + s * .075, .010, "steel", n=8, **k)

    def wheel(self, at, axis, r, mat="paint", spokes=5, **k):
        """A handwheel."""
        rot = Vector(axis).to_track_quat("Z", "Y").to_matrix(); w = r * .13; self.lathe([(r + w * math.cos(i * math.tau / 8), w * math.sin(i * math.tau / 8)) for i in range(8)], mat, at=at, rot=rot, n=22, closed=True, **k)
        for i in range(spokes): b = i * math.tau / spokes; self.rod(Vector(at), Vector(at) + rot @ Vector((math.cos(b) * r, math.sin(b) * r, 0)), w * .55, mat, n=6, **k)
        self.rod(Vector(at) - rot @ Vector((0, 0, r * .35)), Vector(at) + rot @ Vector((0, 0, r * .2)), r * .2, mat, n=10, **k)

    def gauge(self, at, axis, r=.06, **k):
        rot = Vector(axis).to_track_quat("Z", "Y").to_matrix(); self.lathe([(0, -.05), (r * .4, -.05), (r * .4, -.02), (r, -.02), (r, .018), (r * .86, .024), (r * .84, .014), (0, .014)], "brass", at=at, rot=rot, n=22, cap=False, **k)
        self.lathe([(0, .0145), (r * .82, .0145)], "mortar", at=at, rot=rot, n=22, cap=False, **k); self.box((r * .07, r * .75, .004), "dark", at=Vector(at) + rot @ Vector((r * .15, r * .2, .0155)), rot=rot @ Matrix.Rotation(-.6, 3, "Z"), bevel=.001, **k)

    # ---- what the game needs to know ----
    def port(self, kind, name, at, facing): self.ports.append(dict(kind=kind, name=name, at=[round(c, 3) for c in at], facing=facing))
    def collide(self, lo, hi): self.boxes.append([[round(c, 3) for c in lo], [round(c, 3) for c in hi]])

    @contextmanager
    def moves(self, name, pivot, axis, motion):
        """Everything added inside this block becomes a part of its own, turning or sliding about `pivot` along `axis`."""
        self.moving.append(dict(name=name, pivot=[round(c, 3) for c in pivot], axis=list(axis), motion=motion)); self.now = len(self.moving)
        try: yield
        finally: self.now = 0

    # ---- into Blender ----
    def mesh(self, trim=True, rays=20):
        """One object, and one more for each moving part. trim: drop the faces nobody can ever see (behind bricks, inside pipes)."""
        me = bpy.data.meshes.new(self.name); me.from_pydata(self.v, [], self.f)
        for m in self.slots: me.materials.append(bpy.data.materials.get(m) or bpy.data.materials.new(m))
        me.polygons.foreach_set("material_index", self.mat); me.polygons.foreach_set("use_smooth", self.smooth); g = me.attributes.new("group", "INT", "FACE"); g.data.foreach_set("value", self.group); me.update()
        bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free(); R = bake_dirt(me, rays); a = me.color_attributes.new("aa", "FLOAT_COLOR", "POINT")
        for i, (h, f, t, so) in enumerate(self.data): a.data[i].color = (R[i] * (1 - so), h, f, t)
        self.before = sum(len(q.vertices) - 2 for q in me.polygons); hidden = unseen(me) if trim else set(); out = []
        for n in range(len(self.moving) + 1):
            bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table(); lay = bm.faces.layers.int["group"]
            bmesh.ops.delete(bm, geom=[q for q in bm.faces if q[lay] != n or (q.index in hidden and not n)], context="FACES")
            m2 = bpy.data.meshes.new(self.name if not n else f"{self.name}.{self.moving[n - 1]['name']}"); piv = Vector(self.moving[n - 1]["pivot"]) if n else Vector((0, 0, 0)); bmesh.ops.translate(bm, verts=bm.verts, vec=-piv); bm.to_mesh(m2); bm.free(); m2.set_sharp_from_angle(angle=math.radians(38))
            for m in self.slots: m2.materials.append(bpy.data.materials[m])
            nm = self.name if not n else f"{self.name}.{self.moving[n - 1]['name']}"; o = bpy.data.objects.new(nm, m2); o.location = piv; bpy.context.scene.collection.objects.link(o); out.append(o)
        bpy.data.meshes.remove(me); self.objects = out; return out

    def export(self, folder):
        """<name>.glb with one material for everything (the palette number is in the UVs), and <name>.json with what the game needs.

        Unreal turns y round when it imports. So the machine is exported standing on y -D..0 and arrives on x 0..W, y 0..D, z 0 with its
        front facing +y. The .json is already in the game's axes, in metres: nothing in it has to be turned."""
        names = list(MATERIALS); one = bpy.data.materials.get("machine") or bpy.data.materials.new("machine"); keep = [(o, o.data) for o in self.objects]; bpy.ops.object.select_all(action="DESELECT"); D = self.cells[1]
        for o, me in keep:
            c = me.copy(); uv = c.uv_layers.new(name="palette"); slot = [names.index(m.name) for m in c.materials]
            for q in c.polygons:
                for l in q.loop_indices: uv.data[l].uv = ((slot[q.material_index] + .5) / 16, .5)
                q.material_index = 0
            c.materials.clear(); c.materials.append(one); o.data = c; o.location.y -= D; o.select_set(True)
        path = os.path.join(folder, self.name); bpy.ops.export_scene.gltf(filepath=path + ".glb", export_format="GLB", use_selection=True, export_yup=True, export_vertex_color="NAME", export_vertex_color_name="aa", export_all_vertex_colors=False, export_attributes=False)
        for o, me in keep: o.data = me; o.location.y += D
        at = lambda p: [p[0], round(D - p[1], 3), p[2]]; turn = {"-y": "+y", "+y": "-y"}
        ports = [dict(p, at=at(p["at"]), facing=turn.get(p["facing"], p["facing"])) for p in self.ports]
        moving = [dict(m, pivot=at(m["pivot"]), axis=[-m["axis"][0], m["axis"][1], -m["axis"][2]]) for m in self.moving]     # turning by a positive angle about this axis in Unreal is the same movement
        boxes = [[[a[0], round(D - b[1], 3), a[2]], [b[0], round(D - a[1], 3), b[2]]] for a, b in self.boxes]
        json.dump(dict(id=self.name, cells=list(self.cells), palette=names, ports=ports, moving=moving, collision=boxes, triangles=self.tris()), open(path + ".json", "w"), indent=1); return path

    def tris(self): return sum(len(q.vertices) - 2 for o in self.objects for q in o.data.polygons)

def tree(me): return BVHTree.FromPolygons([v.co for v in me.vertices], [q.vertices[:] for q in me.polygons])

def ball(n, seed=7):
    rng, d = random.Random(seed), []
    while len(d) < n:
        v = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)))
        if .1 < v.length < 1: d.append(v.normalized())
    return d

def unseen(me, rays=40):
    """Faces from which no ray gets out: nobody will ever see them."""
    t, dirs, out = tree(me), ball(rays, 3), set()
    for q in me.polygons:
        n, c = q.normal, q.center; pts = [c] + [c.lerp(me.vertices[v].co, .8) for v in q.vertices]; free = False
        for i, d in enumerate(dirs):
            if d.dot(n) < 0: d = -d
            if t.ray_cast(pts[i % len(pts)] + n * .003, d, 30)[0] is None: free = True; break
        if not free or (n.z < -.99 and c.z < .003): out.add(q.index)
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
