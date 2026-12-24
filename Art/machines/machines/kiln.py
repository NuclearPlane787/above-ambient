"""Kiln, 3 x 3 x 3 m, its chimney to 3.9 m. A round beehive kiln with a downward draught: one chamber, two fires, for charcoal, bricks, quicklime and soft copper.
The fires burn on grates in two mouths outside the wall. Their flames rise behind a low inner wall to the dome, are drawn down through the goods into flues under the floor,
and leave by the low duct at the back for the chimney. The dome pushes outwards: iron bands hold the wall. They end at the posts of the door; round a porch of the fires the lower two go by way of the iron hoop over it.
Back: rollers bring the goods, grey stone with sharp corners, to a bucket lift; its trough turns to the hopper on the crown. The hopper stays full and so closes the hole; what lies in it sinks as the kiln is emptied.
Front: an iron door in a stone arch, hung on the left post, shut against an iron frame with a bar on the right one. It ends a hand's breadth above the sill: there the burnt lime, white and worn round, runs out on a steel chute until its own heap stops it.
A person shovels coal into the fire mouths and sets the air with the flap below the grate, which hangs in a chain; pulls the damper, a plate in a slot of the chimney, to slow the draught; rakes the soot out of the small door at its foot;
looks through the hole in the door at the colour of the heat, and reads it on the dial beside it. The switch on the right starts the lift, a steel pipe brings the wire up to its motor."""
CELLS, FAMILY = (3, 3, 3), "heat"
import math
import bmesh
from mathutils import Matrix, Vector

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
LIME = ("lime",), ("limestone",)
def way(deg): return Vector((math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0))
def arched(w, z0, zs, n=12): return [(-w, z0), (w, z0)] + [(w * math.cos(i * math.pi / n), zs + w * math.sin(i * math.pi / n)) for i in range(n + 1)]      # the outline of an opening: 2 w wide, upright to zs, round above

def laid(k, C, surf, rows, wide, mat="firebrick", cuts=(), deep=.10, c=.017, odd=0, bend=9, **q):
    """Courses of bricks or stones round C, bent to the round and cut along the openings. Their bevels run into each other: a joint that is open by a hair lets the fire shine through.
    surf(t): radius, height and the way the wall looks there (outwards, up), from its foot, t = 0, to its top, 1. cuts: (degrees, half the width of an opening, height where its arc begins)."""
    for i in range(rows):
        lo, hi = surf(i / rows), surf((i + 1) / rows); h = c / math.dist(lo[:2], hi[:2]); r = (lo[0] + hi[0]) / 2; n = max(5, round(math.tau * r / wide)); a = ((i + odd) % 2 - .5) * 180 / n
        half = lambda p, w, zs: math.degrees(math.asin(min(.99, math.sqrt(max(0, w * w - max(0, p[1] - zs) ** 2)) / p[0])))
        holes = [(at, half(lo, w, zs), half(hi, w, zs)) for at, w, zs in cuts if lo[1] < zs + w]
        for a0, a1, b0, b1 in [(p[0] + p[1], s[0] - s[1] + e, p[0] + p[2], s[0] - s[2] + e) for p, s, e in zip(holes, holes[1:] + holes[:1], [0] * (len(holes) - 1) + [360])] or [(a, a + 360, a, a + 360)]:
            m = max(1, round(math.radians(a1 - a0) * r / wide)); cut = [0, *((j + .5) / m for j in range(m)), 1] if holes and (i + odd) % 2 else [j / m for j in range(m + 1)]
            for u, v in zip(cut, cut[1:]):
                p0, p1 = a0 + (a1 - a0) * u, a0 + (a1 - a0) * v; q0, q1 = p0 if u else b0, p1 if v < 1 else b1; f = k.rng.uniform(-.004, .004); e = c / math.radians(p1 - p0) / lo[0]; s = max(1, round((p1 - p0) / bend)); vs, ids = [], []
                for g, end in [(0, 1), *((e + (1 - 2 * e) * j / s, 0) for j in range(s + 1)), (1, 1)]:
                    ids.append([len(vs) + j for j in ((0, 0, 1, 1, 2, 3) if end else range(6))])
                    for o, w in ((-c, -.04), (-c, 1.04), (-deep, 1.04), (-deep, -.04)) if end else ((-c, -.04), (f, h), (f, 1 - h), (-c, 1.04), (-deep, 1.04), (-deep, -.04)):
                        R, z, nr, nz = surf((i + w) / rows); vs.append(C + way((p0 + (p1 - p0) * g) * (1 - w) + (q0 + (q1 - q0) * g) * w) * (R + nr * o) + Z * max(0, z + nz * o))
                k.add(vs, [[p[j], t[j], t[(j + 1) % 6], p[(j + 1) % 6]] for p, t in zip(ids, ids[1:]) for j in range(6)] + [[t[j] for j in (0, 2, 4, 5)] for t in (ids[0], ids[-1])], mat, smooth=True, **q)

def trough(k, a, ea, b, eb, wide, wall, mat="steel", n=8, t=.012, **q):
    """A chute that turns: from a, heading ea, down to b, heading eb. Straight across it is level everywhere. wide: inside, at a and at b. Returns its edge: side -1 or 1, 0 to 1 along it."""
    vs, rims = [], ([], [])
    def foot(s, u):
        p, r = a + ea.cross(Z) * s * wide[0] / 2, b + eb.cross(Z) * s * wide[1] / 2; m = (r - p).length
        p = p * (2 * u ** 3 - 3 * u * u + 1) + r * (3 * u * u - 2 * u ** 3) + ea * m * (u ** 3 - 2 * u * u + u) + eb * m * (u ** 3 - u * u); p.z = a.z + (b.z - a.z) * u; return p
    for i in range(n + 1):
        l, r = foot(-1, i / n), foot(1, i / n); d = (r - l).normalized() * t; h = Z * wall
        vs += [l - d + h, l - d - Z * t, r + d - Z * t, r + d + h, r + h, r, l, l + h]; rims[0].append(l - d / 2 + h); rims[1].append(r + d / 2 + h)
    k.add(vs, [f for i in range(n) for j in range(8) for e in [(j + 1) % 8] for f in ([8 * i + j, 8 * i + e, 8 * i + 8 + e], [8 * i + j, 8 * i + 8 + e, 8 * i + 8 + j])] + [[8 * i + j for j in c] for i in (0, n) for c in ((0, 1, 6, 7), (1, 2, 5, 6), (2, 3, 4, 5))], mat, smooth=True, **q)
    for e in rims: k.pipe(e, .011, mat, n=6, bend=0, **q)
    return foot

def ball(n):
    """n corners scattered evenly over a ball, with no rings or poles that one could see: 2 n - 4 triangles."""
    b = bmesh.new(); [b.verts.new(way(137.508 * i) * math.sqrt(1 - z * z) / 2 + Z * z / 2) for i in range(n) for z in [1 - (2 * i + 1) / n]]; bmesh.ops.convex_hull(b, input=b.verts); b.verts.index_update()
    out = [v.co.copy() for v in b.verts], [[v.index for v in (f.verts if (f.verts[1].co - f.verts[0].co).cross(f.verts[2].co - f.verts[0].co).dot(f.calc_center_median()) > 0 else reversed(f.verts))] for f in b.faces]; b.free(); return out
BALL = {2 * n - 4: ball(n) for n in (6, 12, 20)}

def lump(k, at, size, mat, fine=20, rough=.15, hot=None, **q):
    """A lump of coal, or one worn round in the fire, of 8, 20 or 36 triangles, each flat by itself. at: its middle. hot(p): then each has a heat of its own, about so much at p."""
    r = k.rng.uniform; V, F = BALL[fine]; m = Matrix.Rotation(r(0, math.tau), 3, "Z") @ Matrix.Rotation(r(-.7, .7), 3, "X"); s = Vector((r(.95, 1.1), r(.80, 1), r(.62, .85))) * size; vs = [Vector(at) + m @ Vector((v.x * s.x, v.y * s.y, v.z * s.z)) * r(1 - rough, 1 + rough * .5) for v in V]
    if hot: each = iter([hot(k.frame @ vs[i]) + e for f in F for e in [r(-.07, .07)] for i in f]); q["heat"] = lambda p: next(each)
    k.add([vs[i] for f in F for i in f], [[i, i + 1, i + 2] for i in range(0, 3 * len(F), 3)], mat, loose=True, **q)

def broken(k, at, size, mat="limestone", up=None, **q):
    """A stone fresh from the quarry: flat faces, sharp corners. at: its middle or, with `up`, the place it lies on."""
    r = k.rng.uniform; m = Matrix.Rotation(r(0, math.tau), 3, "Z") @ Matrix.Rotation(r(-.5, .5), 3, "X"); s = Vector((r(.95, 1.25), r(.65, .95), r(.5, .8))) * size / 2; at = Vector(at)
    vs = [m @ Vector((x * s.x * r(.38, 1.05), y * s.y * r(.38, 1.05), z * s.z * r(.45, 1.05))) for z in (-1, 1) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; at = at - up * (min(v.dot(up) for v in vs) + .017) if up else at
    k.add([at + v for v in vs], [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], mat, loose=True, **q)

def build(k):
    C = Vector((1.5, 1.50, 0)); R, zc, dr = 1.18, .871, 1.128; rnd = k.rng.uniform; S = C.y - 1.42; gate = (C.x, S, 0)        # middle and radius of the wall; the dome is part of a ball of radius dr round zc; gate: the space of the door
    left, front, right = 218, 270, 322; spring, sill = 1.02, .58; mouths = [(a, .25, .43) for a in (left, right)]          # degrees, seen from above; where the arch of the door begins, and the sill below it
    def far(deg, zs): s = Z.cross(way(deg)); return lambda p: math.hypot((p - C).dot(s), max(0, p.z - zs))                                       # how far a place is from the middle of an opening
    def lip(deg, r, zs, hot, low=0): d = far(deg, zs); return lambda p: max(.14, hot - 2.8 * max(0, d(p) - r) - 3 * max(0, low - p.z))          # stones are hot at the edge of an opening, above its sill
    warm = lambda p: max(.12, .27 - .5 * min((p - C - way(a) * 1.2 - Z * .5).length for a in (left, right))); soot = lambda p: max(0, *(.75 - 1.9 * (p - C - way(a) * r - Z * z).length for a, r, z in ((left, 1.2, .86), (right, 1.2, .86), (front, 1.0, 1.52))))
    # 1. wall: a stone foot, five courses of brick, a stone cornice with a slope of mortar, the dome on it
    level = lambda r, z0, z1: lambda t: (r, z0 + (z1 - z0) * t, 1, 0)
    def dome(t): a = math.radians(77.3 + (18.6 - 77.3) * t); return dr * math.sin(a), zc + dr * math.cos(a), math.sin(a), math.cos(a)
    ways = [mouths[0], (front, .38, spring), mouths[1]]; blocks = [(left, .25, 9), (front, .580, 9), (right, .25, 9)]
    laid(k, C, level(1.21, 0, .17), 1, .52, "stone", blocks, deep=.14, c=.022, heat=warm, soot=.15); laid(k, C, level(R, .17, spring), 5, .37, cuts=ways, heat=warm, soot=soot)
    laid(k, C, level(1.215, spring, 1.115), 1, .46, "stone", [(front, .580, 9)], deep=.16, c=.020, heat=.12, soot=soot); a = math.degrees(math.asin(.580 / 1.16)); k.lathe([(1.07, 1.10), (1.180, 1.10), (1.180, 1.126), (1.08, 1.168), (1.06, 1.168)], "mortar", at=C, n=44, a0=math.radians(front + a), a1=math.radians(front + 360 - a), closed=True, tone=.5)
    for s in (-1, 1): [k.box((w, d, h), "stone", at=(C.x + s * x, S + .576 - d / 2, z), bevel=.014, heat=.12) for z, h in ((0, .172), (spring - .010, .157)) for x, w, d in ((.4365, .103, .236), (.5415, .117, .210))]          # they close the ring beside the arch, and behind the posts
    laid(k, C, dome, 7, .37, cuts=[(front, .38, spring)], odd=1, heat=.16, soot=soot)
    k.lathe([(0, .002), (1.12, .002)], "dark", at=C, n=30, cap=False)                                                          # closes the inside: what looks in there is dropped
    # 2. fire mouths: a porch of wedge stones, in it the grate with the fire, below it the pit for the ash with a flap for the air
    F, r, zs = 1.44, .19, .43
    for deg, name in ((left, "left"), (right, "right")):
        with k.place(C, deg - 270):
            hot = lip(deg, r, zs, .50); k.arch((0, -F, 0), -Y, r, zs, .15, .11, 7, heat=hot, soot=.12); k.arch((0, .08 - F, 0), -Y, r + .010, zs, F - 1.14, .084, 7, "firebrick", key=False, heat=hot, soot=.12)
            for t, z in [(e * 90 + 90, z) for e in (-1, 1) for z in (.0095, .215)] + [(180 * i / 7, zs) for i in range(8)]:                         # mortar behind each joint: the kit drops its own where it hardly shows, and then the fire shines through
                e = Vector((math.cos(math.radians(t)), 0, math.sin(math.radians(t)))); j = e * (r + .056) + Z * z; k.bar(j + Y * (.016 - F), j - Y * 1.13, .018, .064, "mortar", up=e, edge=0, heat=.16, tone=.5)
            o, d = way(deg), far(deg, zs); deep = lambda a, b: lambda p: a + (b - a) * min(1, max(0, (F - .05 - (p - C).dot(o)) / .41))               # heat a in front, b at the back
            ring = lambda q: [(q, .0035)] + [(q * math.cos(i * math.pi / 14), zs + q * math.sin(i * math.pi / 14)) for i in range(15)] + [(-q, .0035)]
            k.extrude(ring(r + .026) + ring(r + .0045)[::-1], (0, -.98, 0), (0, .088 - F, 0), "firebrick", up=Z, edge=0, smooth=True, heat=lambda p: deep(.36, .64)(p) if d(p) < r + .015 or (p - C).dot(o) > F - .12 else .16, frost=0, tone=.5)          # the lining reaches in under the arch stones: no edge of it shows
            [k.box((2 * r + .02, .04, h), "firebrick", at=(0, -.99, z), bevel=0, heat=q, frost=0) for z, h, q in ((0, .30, .52), (.30, zs + r - .29, .80))]
            for i in range(6): k.box((.024, .40, .045), "cast_iron", at=(-.14 + .056 * i, -1.19, .285), bevel=0, heat=deep(.42, .75), frost=.2)
            k.box((2 * r + .008, .045, .085), "cast_iron", at=(0, .07 - F, .245), bevel=.008, heat=.42, frost=.5); k.box((2 * r + .008, .40, .02), "dark", at=(0, -1.2, .005), bevel=0, heat=lambda p: deep(.30, .55)(p) if p.z > .015 else .1, frost=0)
            bed = lambda x, y: .338 + (.02 + .15 * min(1, y / .30) + .03 * math.cos(x * 9)) * min(1, .35 + y / .10)                                  # how high the coal lies, y behind the front of the grate
            k.add([(-.19 + .38 * i / 6, .095 - F + .056 * j, bed(-.19 + .38 * i / 6, .056 * j) - .022) for j in range(7) for i in range(7)], [[7 * j + i, 7 * j + i + 1, 7 * j + i + 8, 7 * j + i + 7] for j in range(6) for i in range(6)], "dark", heat=lambda p: max(.40, min(.70, .72 - .34 * max(0, 1 - (F - .095 - (p - C).dot(o)) / .10))) * rnd(.82, 1), frost=0, tone=0, loose=True)
            for j in range(7):
                for i in range(6 - j % 2):
                    x, y, q = -.158 + .063 * (i + j % 2 / 2) + rnd(-.018, .018), .010 + .050 * j + rnd(-.018, .018), rnd(.050, .070) if j < 1 else rnd(.058, .108); z = bed(x, y) + rnd(-.016, .010); a, t = max(.58, min(.86, .84 - .30 * max(0, 1 - y / .10))) * rnd(.86, 1), rnd(0, 1); t = 13 if t < .42 else 8 if t < .78 else 4
                    k.ember((x, .095 - F + y, z), (q * rnd(.95, 1.25), q * rnd(.8, 1.05), q * rnd(.65, .95)), lambda p, a=a, t=t, z=z: max(.24, a - t * max(0, p.z - z + .006)), frost=.1)      # a coal is dark where it stands out of the bed and bright below: some black, some dull red, a few bright
            q = Matrix.Rotation(math.radians(14), 3, "X"); k.box((.362, .016, .175), "cast_iron", at=(0, .045 - F, .020), rot=q, bevel=.005, heat=.36, frost=.6); k.rod((-.192, .045 - F, .024), (.192, .045 - F, .024), .012, "steel", n=8)
            with k.place((0, .045 - F, .020), rot=q):
                for x in (-.09, 0, .09): k.box((.026, .003, .09), "dark", at=(x, -.0085, .045), bevel=0, heat=.60, frost=0)
                k.rod((0, -.006, .155), (0, -.045, .155), .008, "steel", n=8); k.lathe([(0, 0), (.016, .004), (.021, .016), (.014, .032), (0, .036)], "timber", at=(0, -.040, .155), rot=(-Y).to_track_quat("Z", "Y").to_matrix(), n=10, cap=False)
                k.rod((.13, -.006, .150), (.13, -.034, .150), .007, "steel", n=8)
            k.rod((.13, .050 - F, .291), (.13, .022 - F, .291), .007, "steel", n=8); k.chain([(.13, .034 - F, .281), (.13, -.013 - F, .171)], .046, .005)                                                                    # it hangs in a chain from the front bar: hooked in shorter, less air
        k.hand(name + " fire mouth", C + way(deg) * F + Z * .5)
    # 3. the door's arch; under the door the lime runs out until its own heap stops it: a steel chute on a wall of brick, then the rollers, which take away what comes
    with k.place(gate):
        hot = lip(front, .28, spring, .46, sill); k.arch((0, .215, 0), -Y, .28, spring, .15, .13, 9, heat=hot, soot=.10); k.arch((0, .305, 0), -Y, .284, spring, .33, .108, 10, "firebrick", key=False, heat=hot, soot=.15); k.brick_wall((-.285, .265, 0), (.285, .265, 0), .566, .12, .17, .24, heat=.2)
        for s in (-1, 1): [k.box((.012, .118, .014), "mortar", at=(s * .3945, .291, z - .007), bevel=0, tone=.5) for z in (.612, .816)]
        k.box((.56, .10, .035), "cast_iron", at=(0, .41, .584), bevel=0, heat=.55, frost=0); k.extrude(arched(.286, .57, spring), (0, .47, 0), (0, .42, 0), "dark", up=Z, edge=0, heat=.88, frost=0)
        hot = lambda p: min(.90, max(.20, .32 + (p.y - S - .17) * 4.2)); a, b = Vector((0, .385, .635)), Vector((0, .150, .510)); k.chute(a, b, .54, .10, heat=lambda p: min(.55, hot(p) * .7)); e = (a - b).normalized(); n = X.cross(e); lie = []
        for f in range(3):                                                                                     # lump upon lump, each as far down as those below let it: x across, s up the slope, h above the steel
            for i in range(6):
                for j in range(8):
                    if rnd(0, 1) > ((.55, .9, 1, 1, 1, 1), (.05, .45, .9, 1, 1, 1), (0, 0, .3, .8, 1, 1))[f][i]: continue
                    q = rnd(.045, .072); x, s, c = ((j + .5 * ((i + f) % 2) + .25 + rnd(-.25, .25)) / 8 - .5) * .48, .028 + .053 * i + rnd(-.012, .012), q * .40; h = max([c * .9] + [z + .60 * math.sqrt((c + w) ** 2 - (x - u) ** 2 - (s - v) ** 2) for u, v, z, w in lie if math.hypot(x - u, s - v) < .8 * (c + w)])
                    if h + c > (.105 if s < .23 else .20): continue                                         # the edge of the door holds back what lies higher
                    lie.append((x, s, h, c)); lump(k, b + X * x + e * s + n * h, q, *LIME[rnd(0, 1) < .3], 36 if s < .20 else 20, .22, heat=hot, frost=max(.35, min(1, 1.6 - s * 6)))
        for i in range(16): q = rnd(.016, .030); lump(k, b + X * rnd(-.24, .24) + e * rnd(.008, .13) + n * q * .28, q, LIME[0][0], 8, .3, heat=hot)                                        # crumbs
        for y, x, q in ((.11, -.215, .060), (.11, -.10, .072), (.11, -.02, .048), (.11, .075, .058), (.11, .19, .070), (.01, -.16, .066), (.01, .12, .060), (.01, .245, .050)): c = q * .42; lump(k, (x, y, .468 + math.sqrt((.032 + c) ** 2 - .0025) - .009), q, *LIME[x > .18], 36, .22, heat=.2)      # each in the dip between two rollers
    k.item_port("-y", 1, "fired goods", "out", deep=.28, fine=True)
    # 4. the iron frame round it: two posts that hold the ends of the bands, a lintel; the door on its two straps, the bar that shuts it, the hole to look through
    with k.place(gate):
        for s in (-1, 1): k.foot((s * .53, .312, 0), .14); k.beam((s * .53, .312, .045), (s * .53, .312, 1.50), .10, "I", "paint", up=Y); k.bolts((s * .53, .2745, 1.535), (s * .53, .2745, 1.595), 2, -Y, .012); k.bolts((s * .506, .262, .940 - s * .005), (s * .554, .262, .940 - s * .005), 2, -Y, .010); [k.bolt((s * .555, .262, z), -Y, .012) for z in (.27, .60)]
        k.beam((-.585, .312, 1.565), (.585, .312, 1.565), .14, "U", "paint", wide=.075, up=Z); k.nameplate((0, .2745, 1.565))
        d = far(front, spring); low = .70; k.casting(arched(.264, low, spring), (0, .272, 0), (0, .235, 0), "cast_iron", up=Z, edge=.006, flange=.035, web=.45, heat=lambda p: .25 + .10 * max(0, 1 - (.264 - d(p)) / .012), frost=.8)          # lined with brick inside: black like its straps, only its rim glows a little where the fire licks round it
        shoe = [(.2355, .772, .27), (.224, .772, .27), (.219, .766, .28), (.219, .744, .33), (.219, .722, .40), (.219, .705, .45), (.226, .698, .47), (.262, .698, .52)]; k.add([(x, y, z) for x in (-.246, .246) for y, z, _ in shoe], [[i, i + 1, i + 9, i + 8] for i in range(7)] + [list(range(8))[::-1], list(range(8, 16))], "cast_iron", heat=lambda p, h={round(z, 3): h for _, z, h in shoe}: h[round(p.z, 3)] if round(p.z, 3) != .698 else .49, frost=.8, tone=.45)          # a shoe along its foot, a strip that can be changed: the lime runs out under it, so that glows
        for x in (-.20, -.068, .068, .20): k.bolt((x, .219, .752), -Y, .010, heat=.26, tone=.6)
        jamb = lambda q: [(q, .722)] + [(q * math.cos(i * math.pi / 14), spring + q * math.sin(i * math.pi / 14)) for i in range(15)] + [(-q, .722)]; k.extrude(jamb(.292) + jamb(.236)[::-1], (0, .304, 0), (0, .277, 0), "cast_iron", up=Z, edge=0, smooth=True, heat=lambda p: .92 - 7 * max(0, d(p) - .264), frost=.2)      # the iron frame it shuts against
        for z in (.86, 1.13):
            k.bar((-.535, .204, z), (.19, .204, z), .050, .016, "paint", up=-Y, heat=.24); k.rod((-.53, .204, z - .034), (-.53, .204, z + .034), .024, "paint", n=12); k.rod((-.53, .204, z - .075), (-.53, .204, z + .075), .013, "steel", n=8)
            for e in (-1, 1): k.box((.055, .085, .022), "cast_iron", at=(-.53, .226, z + e * .050 - .011), bevel=.004)
            for x in (-.17, 0, .15): k.box((.040, .045, .040), "cast_iron", at=(x, .230, z - .020), bevel=0, heat=.3); k.bolt((x, .196, z), -Y, .012)
        z = .995; k.bar((.02, .200, z), (.56, .200, z), .036, .016, "steel", up=-Y); k.box((.040, .045, .036), "cast_iron", at=(.05, .230, z - .018), bevel=0, heat=.3); k.bolt((.05, .192, z), -Y, .014)
        k.box((.05, .085, .020), "cast_iron", at=(.53, .222, z - .040), bevel=.004); k.box((.05, .018, .060), "cast_iron", at=(.53, .182, z - .040), bevel=.004); k.rod((.36, .194, z), (.36, .150, z), .009, "steel", n=8); k.lathe([(0, 0), (.018, .004), (.024, .020), (.018, .038), (0, .044)], "timber", at=(.36, .152, z), rot=(-Y).to_track_quat("Z", "Y").to_matrix(), n=12, cap=False)
        with k.face((-.10, .255, z), -Y): k.lathe([(.026, 0), (.042, 0), (.042, .030), (.026, .030)], "brass", n=16, closed=True); k.lathe([(0, .012), (.028, .012)], "dark", n=12, cap=False, heat=.95, frost=0); k.bar((.031, -.020, .033), (.062, -.066, .033), .016, .005, "brass", up=Z, edge=0); k.lathe([(0, 0), (.036, 0), (.036, .006), (.012, .008), (.010, .016), (0, .017)], "brass", at=(.062, -.066, .030), n=16, cap=False); k.bolt((.031, -.020, .034), Z, .010, "brass")      # its lid, turned aside
    # 5. bands round the wall, bolted to the posts of the door. The lower two meet the porches of the fires: a hoop over each porch, bolted to their turned ends, hands the pull on to the other side
    def band(z, r, a, b, h=.08, t=.022): k.lathe([(r, z - h / 2), (r + t, z - h / 2 + .004), (r + t, z + h / 2 - .004), (r, z + h / 2)], "paint", at=C, n=round((b - a) / 8), a0=math.radians(a), a1=math.radians(b), closed=True, heat=.12)
    band(.935, R + .003, front + 25, front + 335)
    for z, e in ((.27, 14.9), (.60, 12.4)): band(z, R + .003, right + e, left + 360 - e); band(z, R + .003, front + 25, right - e); band(z, R + .003, left + e, front - 25)
    for deg in (left, right):
        with k.place(C, deg - 270):
            u = math.pi / 7; rim = lambda q: [(q, .003), (q, .43)] + [(q / math.cos(u / 2) * math.cos(i * u), .43 + q / math.cos(u / 2) * math.sin(i * u)) for i in range(1, 7)] + [(-q, .43), (-q, .003)]; [k.extrude([a, b, d, c], (0, -1.225, 0), (0, -1.290, 0), "paint", up=Z, edge=0, heat=.15, tone=.4) for a, b, c, d in zip(rim(.300), rim(.300)[1:], rim(.285), rim(.285)[1:])]
            q = [(c * g, -math.sqrt(R * R - c * g * c * g) - y, z + s * g) for c, s, z in [(1, 0, .15)] + [(math.cos(i * math.pi / 14), math.sin(i * math.pi / 14), .43) for i in range(15)] + [(-1, 0, .15)] for g, y in ((.279, .012), (.306, -.022))]; k.add(q, [[i, i + 1, i + 3, i + 2] for i in range(0, 32, 2)], "mortar", heat=.14, tone=.5)          # mortar in the corner between porch and wall
            for s in (-1, 1):
                for z, w in ((.27, 0), (.60, 1.5 * u)): n = Vector((s * math.cos(w), 0, math.sin(w))); q = Vector((s * (.300 - max(0, z - .43) * math.sin(w)) / math.cos(w), -1.21, z)); v = n.cross(Y); k.box((.014, .150, .085), "paint", at=q + n * .006 - v * .0425, rot=Matrix((n, Y, v)).transposed(), bevel=.004); k.bolt(q + n * .013 - Y * .0475, n, .016)
    for z in (.27, .60, .935):
        for deg in (60, 180) if z > .9 else (100,):
            with k.place(C, deg):
                for e in (-1, 1): k.box((.055, .022, .075), "paint", at=(R + .045, e * .032, z - .0375), bevel=.004)
                k.rod((R + .050, -.075, z), (R + .050, .075, z), .010, "steel", n=8)
    # 6. crown: a cast ring that holds the last course, the hopper on it, full of stone
    k.lathe([(.28, 1.88), (.43, 1.88), (.43, 1.955), (.415, 1.975), (.28, 1.975)], "cast_iron", at=C, n=30, closed=True, heat=.2)
    k.lathe([(.29, 1.973), (.40, 1.973), (.40, 1.998), (.345, 2.004), (.340, 2.03), (.465, 2.26), (.495, 2.26), (.495, 2.315), (.455, 2.315), (.30, 2.03)], "paint", at=C, n=30, closed=True, heat=.12)
    for i in range(8): k.bolt(C + way(45 * i + 20) * .375 + Z * 1.998, Z, .015)
    cone = lambda z, o=0: Vector((.340 + (z - 2.03) * .5435 + .8786 * o, 0, z - .4775 * o)); n = Vector((.8786, 0, -.4775))          # four plates, their seams under riveted straps, rivets below the rim, ribs to the ring: as on the bloomery
    for i in range(4):
        with k.place(C, 20 + 90 * i): k.bar(cone(2.052, .004), cone(2.250, .004), .075, .012, "paint", up=n, heat=.12); [k.rivets(cone(2.070, .009) + Y * y, cone(2.235, .009) + Y * y, n, .08) for y in (-.023, .023)]
        for e in (38, 56, 74, 92):
            with k.place(C, e + 90 * i): k.rivet(cone(2.235, -.001), n)
        with k.place(C, 65 + 90 * i): k.extrude([(.350, 1.997), (.396, 1.997), (.396, 2.010), (.413, 2.140), (.394, 2.140)], (0, .007, 0), (0, -.007, 0), "paint", up=Z, edge=0, heat=.15)
    k.heap(C + Z * 2.235, .42, .42, .19, "limestone", 0, (.06, .08), broken=True, soot=.45)
    for i in range(44): p = way(137.5 * i) * .385 * math.sqrt((i + .5) / 44); broken(k, C + p + Z * (2.248 + .19 * (1 - (p.length / .42) ** 1.7)), rnd(.075, .115), soot=.4)      # of the size that comes up the lift
    # 7. lift: from the rollers at the back to the hopper; a slanting board narrows the way to its mouth, a trough turns to the crown
    zl = 3.46; L = Vector((2.73, 2.62, 0)); k.item_port("+y", 0, "charge", "in", deep=.38, arrow=-1)
    with k.on("+y", .5): k.bar((.330, .06, .565), (-.080, .390, .565), .12, .012, "steel", up=(.33, .41, 0))
    with k.on("+y", 3 - L.x, into=3 - L.y):
        k.lift(zl, width=.28, load=lambda at, size: broken(k, Vector(at) + Vector((at[0] * -.08, .008, rnd(.004, .014))), size * rnd(.85, 1.15), soot=.4), drive=1); k.box((.332, .030, .045), "paint", at=(0, .432, zl - .130), bevel=.004)
    a = Vector((L.x, L.y - .428, zl - .055)); o = (a - C); o.z = 0; o.normalize(); b = C + o * .20 + Z * 2.46; edge = trough(k, a, -Y, b, -o, (.27, .22), .12); flat = lambda p: Vector((p.x, p.y, 0))
    for e in (-1, 1):                                                                                             # it stands on the hopper's rim: a strap on each side, bolted to its cheek
        d = lambda u: (edge(1, u) - edge(-1, u)).normalized() * e; u = min((i / 100 for i in range(101)), key=lambda u: abs((flat(edge(e, u) + d(u) * .017) - C).length - .480)); q = edge(e, u) + d(u) * .017
        k.bar(flat(q) + Z * 2.305, q + Z * .085, .050, .012, "paint", up=d(u)); k.bolt(q + d(u) * .006 + Z * .055, d(u), .011); k.box((.050, .062, .012), "paint", at=flat(q) + Z * 2.313, rot=Matrix((d(u), Z.cross(d(u)), Z)).transposed(), bevel=.003)
    for u, s in ((.08, .3), (.24, -.35), (.36, .1), (.51, .4), (.64, -.2), (.85, .25)): d = (edge(0, u + .02) - edge(0, u - .02)).normalized(); broken(k, edge(s, u), rnd(.075, .11), up=d.cross(Z.cross(d)).normalized(), soot=.4)
    for q in (Vector((L.x - .166, L.y - .426, 1.93)), Vector((L.x - .166, L.y - .018, 1.93))): d = q - C; d.z = 0; d.normalize(); k.beam(C + d * .42 + Z * 1.93, q, .045, "L", "paint")
    q = Vector((L.x - .166, L.y - .426, .935)); d = flat(q - C).normalized(); k.bar(C + d * (R + .01) + Z * .935, q, .07, .012, "paint", up=Z)
    # 8. duct and chimney: its flue under a stone lid, a stack of brick on a stone foot, bands, a head that stands out, the damper, a door for the soot
    K = Vector((.32, 2.68, 0)); size = lambda z: .50 - .026 * (z - .34); g = math.degrees(math.atan2(K.y - C.y, K.x - C.x))
    def four(z, h, s, t, mat, flip, bevel=.007, **q):                                                            # a course of four, each with its end against the next one's side
        for i in range(4):
            with k.place(K + Z * z, 90 * i): k.box((s - t - .005, t, h - .005), mat, at=((t if flip else -t) / 2, (t - s) / 2 + rnd(-.004, .004), 0), bevel=bevel, **q)
    with k.place(C, g - 270):
        for i in (0, 1):
            for s in (-1, 1):
                for y, w in ((-1.19, .27), (-1.45, .23)) if i else ((-1.13, .15), (-1.35, .27)): k.box((.12, w, .20), "firebrick", at=(s * .13, y, .21 * i), bevel=.011, heat=.2)
        k.box((.30, .50, .40), "mortar", at=(0, -1.33, 0), bevel=0, tone=.5)
        for y in (-1.20, -1.45): k.box((.446, .245, .075), "stone", at=(0, y, .412), bevel=.018, heat=.15)
    four(0, .17, .60, .22, "stone", 0, .020); four(.17, .17, .56, .2, "stone", 1, .020); k.box((.46, .46, 3.1), "mortar", at=K + Z * .1, bevel=0, taper=.86, tone=.5)
    for i in range(18): z = .34 + i * .1731; four(z, .1731, size(z), .15, "firebrick", i % 2, heat=.12, soot=lambda p: max(0, (p.z - 2.9) * .5))
    four(3.456, .15, .47, .15, "firebrick", 1, soot=.35); four(3.606, .15, .53, .16, "firebrick", 0, soot=.35); four(3.756, .10, .60, .17, "stone", 1, .018, soot=.4); k.lathe([(.198, 3.10), (.268, 3.10), (.268, 3.80), (.198, 3.80)], "mortar", at=K, n=4, a0=math.pi / 4, a1=math.pi * 9 / 4, closed=True, smooth=False, soot=.8); k.box((.24, .24, .05), "dark", at=K + Z * 3.2, bevel=0)
    for z in (1.0, 2.0, 3.0):
        s = size(z) / 2 + .008
        for i in range(4):
            with k.place(K + Z * z, 90 * i): k.bar((-s - .008, -s, 0), (s + .008, -s, 0), .06, .016, "paint", up=-Y); k.bolt((s - .03, -s - .008, 0), -Y, .013)
    with k.face((K.x, K.y - size(1.22) / 2, 1.22), -Y):
        k.box((.36, .11, .030), "cast_iron", at=(0, 0, -.006), bevel=.006); [k.bolt((x, y, .024), Z, .011) for x in (-.155, .155) for y in (-.03, .03)]; k.box((.27, .026, .002), "dark", at=(0, 0, .0235), bevel=0)
        k.box((.255, .012, .21), "steel", at=(0, 0, -.01), bevel=.003); [k.rod((x, 0, .185), (x, 0, .250), .009, "steel", n=8) for x in (-.055, .055)]; k.rod((-.075, 0, .250), (.075, 0, .250), .015, "timber", n=10)
    with k.face((K.x - size(.62) / 2, K.y, .62), -X): k.box((.27, .28, .020), "cast_iron", at=(0, 0, -.004), bevel=.005); k.box((.21, .22, .030), "cast_iron", bevel=.005); [k.rod((-.115, y - .03, .026), (-.115, y + .03, .026), .011, "steel", n=8) for y in (-.07, .07)]; k.box((.05, .02, .042), "steel", at=(.095, 0, 0), bevel=.003)
    k.hand("damper", (K.x, 2.16, 1.22), "-x")
    # 9. for people: the dial for the heat, the switch for the lift and the pipe with its wire
    d = way(236); u = math.radians(68); n = d * math.sin(u) + Z * math.cos(u); p = C + Z * zc + n * dr; k.rod(p - n * .03, p + n * .09, .016, "brass", n=10); k.lathe([(.016, -.03), (.105, -.03), (.105, .010), (.095, .020), (.040, .024), (.030, .050), (.016, .050)], "cast_iron", at=p, rot=n.to_track_quat("Z", "Y").to_matrix(), n=16, closed=True); k.gauge(p + n * .115, -Y * .5 + d * .7 + Z * .30, .08)
    k.switch_post((2.75, 1.97, 0), X, moves="main_switch", needle="load_needle", opens=30); k.hand("switch", (2.98, 1.97, 1.42), "+x")
    x, y, z = L.x + .196, L.y - .454, zl - .16; q = (2.806, 2.060); k.rod((*q, 1.190), (*q, 1.224), .021, "steel", n=6, bevel=0)                            # it leaves the board's box at the bottom, through a gland
    k.pipe([(*q, 1.21), (*q, 1.10), (x, y, 1.10), (x, y, z), (L.x - .26, y, z), (L.x - .355, L.y - .35, z), (L.x - .355, L.y - .35, zl + .098), (L.x - .355, L.y - .22, zl + .098)], .012, "steel", n=6, bend=.05); [k.box((.045, .030, .030), "steel", at=(x - .012, y + .006, q), bevel=.004) for q in (1.5, 2.2, 2.9)]
    k.collide((0, 0, 0), (3, 3, 1.9)); k.collide((0, 2.38, 1.9), (.62, 3, 3.86)); k.collide((1.0, 1.0, 1.9), (2.0, 2.0, 2.50)); k.collide((2.25, 2.12, 1.9), (2.98, 2.66, 3.72))
    return k
