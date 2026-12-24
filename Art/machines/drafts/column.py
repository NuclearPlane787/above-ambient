"""Distillation column, 4 x 6 x 16 m, a draft. It splits a mixture, crude oil for example, into a light and a heavy part by boiling it at the foot and cooling it at the top, over and over.
The feed comes in on the left, climbs beside the column and enters it in the middle, on the tray where the mixture inside is like itself.
Liquid runs down over some twenty trays and collects at the bottom. From there it falls by a pipe through the skirt into the reboiler, the thick shell on the right: steam in its tubes boils it, and the vapour goes back up into the column by the wide pipe.
What does not boil runs over a weir at the reboiler's front end and leaves as the heavy part; the steam leaves as condensate.
The vapour rises through the holes of each tray. At every one the heavy part of it condenses into the liquid there and the light part goes on, so at the top nearly nothing but light is left.
The wide jacketed pipe takes that vapour from the top down to the condenser on its steel structure, where cooling water in the tubes makes it liquid. It drops into the reflux drum below; the glass shows how full that is.
The pump under the drum pushes it out: a part leaves as the light product, the rest goes by the thin copper pipe back to the top tray. Without this reflux nothing would wash the heavy part down.
Round platforms at the manholes, caged ladders that change sides, a bridge to the condenser, on top a lifting beam that reaches out past the platforms to let covers and trays down.
Why this size: vapour may rise at about 1 m/s before it carries drops along. 1.24 m across lets some 4 kg/s through, 1 to 1.5 kg/s of product with the usual reflux: right for one works.
Height: twenty trays .5 m apart are 10 m, .5 m more at the feed and the top; the sump needs 1.5 m, and it stands on a 2.3 m skirt, so that liquid runs into the reboiler by itself. That makes 15 m, with the bend and the lifting beam 16.
Floor: 4 x 6 m is column with platforms (3 x 3 m), beside it the reboiler (3.7 m long, its tubes are pulled out to the back), in front the structure. Condenser over drum over pump: each runs into the next by its own weight. The condenser's tubes come out to the right, so its water pipe stands beside the cover."""
CELLS, FAMILY = (4, 6, 16), "chem"
import math
from contextlib import contextmanager
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

def build(k):
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); rad = math.radians; C, R = Vector((1.6, 4.4, 0)), .62             # the column's axis, its radius
    way = lambda deg: Vector((math.cos(rad(deg)), math.sin(rad(deg)), 0)); on = lambda deg, r, z: C + way(deg) * r + Z * z                  # round the column: 0 right, 90 back, 180 left, 270 front
    # ---- parts of few triangles, for a draft ----
    @contextmanager
    def rough(n=10, skip=.13):
        """The kit's own parts with fewer sides, corners and bolts: as they are, seven pipe ports, a switch and a motor alone cost more than a draft may have."""
        lathe, extrude, box, rod = k.lathe, k.extrude, k.box, k.rod                                                                       # sheets get one side only, the one that is seen
        def turned(p, m, **o):
            if m == "dark": p = [(p[0][0] - .0005, -.0006), (0, p[-1][1])]                                                                # the bore of a port: a black cone looks as deep as a black tube
            if m == "trim": p, o = [p[4], p[3], p[1], p[0]], {**o, "closed": False, "cap": False}                                         # the flange of a port: back, rim and front; its inner side lies in the stub
            if m == "porcelain" and len(p) > 5: p = p[::2] + p[-1:]                                                                       # an insulator keeps its two skirts
            big = max(q[0] for q in p); keep = [p[0]]
            for q in p[1:]:
                if math.dist(q, keep[-1]) > big * skip or q[0] < 1e-6: keep.append(q)
            if o.get("closed") and len(keep) > 4 and math.dist(keep[0], keep[-1]) < big * .12: keep.pop()
            if not o.get("closed") and p[0][0] > 0 and keep[-1][1] < keep[0][1] and m != "dark": keep.reverse()
            lathe(keep if len(keep) > 2 else p, m, **{**o, "n": min(6 if big < .03 else n, o.get("n", 24)), "back": bool(o.get("closed")) or p[0][0] == 0, "smooth": not o.get("closed")})
        k.lathe = turned; k.extrude = lambda line, *a, **o: extrude([q for i, q in enumerate(line) if len(line) < 40 or i // 4 % 2 == 0], *a, **{**o, "edge": 0}); k.box = lambda q, m, **o: m == "dark" or box(q, m, **{**o, "bevel": 0}); k.rod = lambda a, b, r, m, **o: rod(a, b, r, m, **{**o, "n": min(6, o.get("n", 12)), "bevel": 0}); k.bolt = lambda *a, **o: None; k.lamp = lambda at, axis, q=.034, *a, **o: k.rod(at, Vector(at) + Vector(axis) * .02, q * 1.2, "lamp")
        try: yield
        finally: del k.lathe, k.extrude, k.box, k.rod, k.bolt, k.lamp
    def bx(lo, hi, mat, **o): k.box([b - a for a, b in zip(lo, hi)], mat, at=((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]), bevel=0, **o)
    def bar(a, b, w, t, up=Z, mat="paint"): k.bar(a, b, w, t, mat, up=up, edge=0)
    def disc(at, axis, r, h=.05, mat="paint", n=0): n = n or (10 if r > .2 else 8); k.lathe([(0, -h / 2), (r, -h / 2), (r, h / 2), (0, h / 2)], mat, at=at, rot=onto(axis), n=n, cap=False)
    def band(at, axis, r, n=10, h=.07, turned=0): k.lathe([(r + .0035, -h / 2), (r + .0035, h / 2)], "steel", at=at, rot=onto(axis), n=n, a0=rad(turned), a1=rad(turned + 360), cap=False, back=False)      # a strap, turned so that its corners lie on those of the pipe under it
    def tube(points, r, mat, n=8, bend=.16, steps=1, **o):                                                                                 # a pipe with rounded bends of `steps` pieces
        P = [Vector(p) for p in points]; L = [P[0]]
        for a, b, c in zip(P, P[1:], P[2:]):
            u, w = a - b, c - b; s = min(bend, u.length * .45, w.length * .45); u, w = u.normalized(), w.normalized(); L += [(b + u * s) * (1 - t) ** 2 + b * 2 * t * (1 - t) + (b + w * s) * t ** 2 for t in [i / steps for i in range(steps + 1)]]
        k.pipe(L + [P[-1]], r, mat, n=n, bend=0, **o)
    def blocks(places, mat="steel", **o):                                                                                                 # many small boxes as one piece. places: (middle, half of it along three ways)
        vs, fs = [], []
        for c, a, b, d in places:
            i = len(vs); vs += [Vector(c) + a * x + b * y + d * z for z in (-1, 1) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; fs += [[i + q for q in f] for f in ([3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7])]
        k.add(vs, fs, mat, **o)
    def studs(at, axis, r, n, s=.026):                                                                                                    # nuts high up, where nobody comes near: four triangles each
        m = onto(axis); vs, fs = [], []
        for a in [i * math.tau / n for i in range(n)]: i = len(vs); vs += [Vector(at) + m @ Vector((math.cos(a) * r + x * s, math.sin(a) * r + y * s, z * s)) for x, y, z in ((-1, -1, 0), (1, -1, 0), (1, 1, 0), (-1, 1, 0), (0, 0, 1.5))]; fs += [[i + q, i + (q + 1) % 4, i + 4] for q in range(4)]
        k.add(vs, fs, "steel", back=False)
    def nuts(at, axis, r, n, s=.020, turned=0.0): m = onto(axis); blocks([(Vector(at) + m @ Vector((math.cos(a) * r, math.sin(a) * r, s * .5)), m @ X * s, m @ Y * s, m @ Z * s * .7) for a in [turned + i * math.tau / n for i in range(n)]])
    def valve(at, along, up, r):                                                                                                          # body, flanges, bonnet, stem, cream handwheel
        at, along, up = Vector(at), Vector(along), Vector(up); s = along.cross(up); [disc(at + along * e * r * 2.1, along, r * 1.8, r * .5, "cast_iron", 7) for e in (-1, 1)]; k.rod(at - along * r * 2, at + along * r * 2, r * 1.3, "cast_iron", n=8, bevel=0); k.rod(at, at + up * r * 4.6, r * .42, "steel", n=6, bevel=0); k.lathe([(r, r * .8), (r, r * 2.0), (r * 1.55, r * 2.0), (r * 1.55, r * 2.6), (r * .35, r * 2.8)], "cast_iron", at=at, rot=onto(up), n=7, cap=False, back=False)
        w = max(.10, r * 1.9); k.lathe([(w - .015, 0), (w + .008, -.014), (w + .008, .014)], "trim", at=at + up * r * 4.3, rot=onto(up), n=9, closed=True); [bar(at + up * r * 4.3 - q * (w - .01), at + up * r * 4.3 + q * (w - .01), .024, t, up, "trim") for q, t in ((along, .012), (s, .020))]
    def rail(points):                                                                                                                     # a railing round corners: three-sided bars, mitred
        P = [Vector(p) for p in points]; N = [Z.cross(q - p).normalized() for p, q in zip(P, P[1:])]; M = [N[0]] + [(p + q) / (1 + p.dot(q)) for p, q in zip(N, N[1:])] + [N[-1]]; m = len(P) - 1
        for a, b in zip(P, P[1:]): n = max(1, round((b - a).length / 1.3)); posts([a.lerp(b, i / n) for i in range(n + (b == P[-1]))], 1.05)
        for h in (1.05, .55): k.add([p + s * x + Z * (h + z) for p, s in zip(P, M) for x, z in ((-.022, -.02), (.022, -.02), (0, .024))], [[i * 3 + j, i * 3 + (j + 1) % 3, i * 3 + 3 + (j + 1) % 3, i * 3 + 3 + j] for i in range(m) for j in range(3)] + [[2, 1, 0], [m * 3, m * 3 + 1, m * 3 + 2]], "paint")
    def posts(feet, h=1.06, w=.026): vs = [f + q * w + Z * e for f in feet for e in (0, h) for q in (way(30), way(150), way(270))]; k.add(vs, [[i + j for j in f] for i in range(0, len(vs), 6) for f in ([0, 1, 2], [3, 4, 5], [0, 1, 4, 3], [1, 2, 5, 4], [2, 0, 3, 5])], "paint")
    def rungs(foot, side, out, n, w=.2):                                                                                                  # three-sided bars
        vs, fs = [], []
        for i in range(n): q = len(vs); vs += [Vector(foot) + Z * (.28 * (i + 1) + z) + side * x + out * y for x in (-w, w) for y, z in ((-.013, -.010), (.013, -.010), (0, .014))]; fs += [[q + j for j in f] for f in ([0, 1, 2], [3, 4, 5], [0, 1, 4, 3], [1, 2, 5, 4], [2, 0, 3, 5])]
        k.add(vs, fs, "steel")
    # ---- 1. the column: pad, skirt with an opening, shell of four lengths, three manholes ----
    k.lathe([(0, 0), (1.0, 0), (1.0, .2), (0, .2)], "concrete", at=C, n=12, cap=False, smooth=False); door, half = 268, 27
    k.lathe([(.66, .19), (.66, 1.62)], "paint", at=C, n=17, a0=rad(door + half), a1=rad(door + 360 - half), cap=False); k.lathe([(.66, 1.62), (.66, 2.36), (.60, 2.42)], "paint", at=C, n=20, a0=rad(door + half), a1=rad(door + half + 360), cap=False)
    [bar(on(door + e * half, .665, .2), on(door + e * half, .665, 1.64), .07, .06, way(door + e * half)) for e in (-1, 1)]; k.lathe([(.63, 1.60), (.70, 1.60), (.70, 1.68), (.63, 1.68)], "paint", at=C, n=4, a0=rad(door - half - 3), a1=rad(door + half + 3), closed=True)
    k.lathe([(.90, .195), (.90, .25), (.60, .25)], "paint", at=C, n=12, cap=False, back=False); blocks([(on(a, .77, .33), way(a) * .09, way(a + 90) * .05, Z * .09) for a in range(22, 382, 45) if abs(a - door) > 25], "paint")
    joints = (7.5, 11.5); k.lathe([(0, 2.27), (R, 2.38)] + [p for z in joints for p in ((R, z - .06), (R + .08, z - .06), (R + .08, z + .06), (R, z + .06))] + [(R, 14.35), (.56, 14.56), (.36, 14.70), (0, 14.75)], "paint", at=C, n=18, cap=False, heat=lambda p: .24 - .012 * (p.z - 2.2))
    for z in (5.85, 9.95, 13.82):
        with k.face(on(188, R - .03, z), way(188)):              # neck, cast cover on eight studs, the hinge it swings on, a handle
            k.lathe([(.25, 0), (.25, .13), (.34, .15)], "paint", n=12, cap=False, back=False); k.lathe([(.34, .15), (.34, .22), (0, .24)], "cast_iron", n=12, cap=False, back=False); studs((0, 0, .222), Z, .285, 8)
            bar((-.36, -.12, .185), (-.36, .12, .185), .05, .05, Z); bar((-.385, 0, .222), (.05, 0, .25), .09, .03, Z); bar((.19, -.09, .25), (.19, .09, .25), .035, .05, Z, "steel")
    with k.face(on(70, R, 2.95), way(70)):                       # the glass of the sump, between two cocks: how high the liquid stands
        [bar((0, y, -.04), (0, y, .10), .045, .045, Y, "brass") for y in (-.42, .42)]; bx((-.05, -.5, .08), (.05, .5, .13), "cast_iron"); [k.add([(-.025, a, .133), (.025, a, .133), (.025, b, .133), (-.025, b, .133)], [[0, 1, 2, 3]], m, back=False) for a, b, m in ((-.46, .04, "water"), (.04, .46, "glass"))]
    # ---- 2. platforms, ladders that change sides, the bridge, the lifting beam ----
    def platform(z, a, b, ra, rb, shut, first=.3):                # deck from a to b degrees, its railing from ra to rb, closed at the ends that `shut` names
        n = round((b - a) / 23.5); q = dict(at=C + Z * z, a0=rad(a), a1=rad(b), n=n, cap=False); k.lathe([(.60, -.10), (1.45, -.10), (1.45, 0)], "paint", back=False, **q); k.lathe([(1.45, 0), (.60, 0)], "steel", back=False, **q); k.add([on(t, x, z + h) for t in (a, b) for x, h in ((.60, -.10), (1.45, -.10), (1.45, 0), (.60, 0))], [[0, 1, 2, 3], [7, 6, 5, 4]], "paint", back=False)
        [k.extrude([(-.03, -.03), (.03, -.03), (0, .035)], on(t, .60, z - .66), on(t, 1.30, z - .06), "paint", up=way(t) * -1, edge=0) for t in [a + (b - a) * (i + first) / 4 for i in range(4)]]
        m = 2 * round((rb - ra) / 47); [k.lathe([(1.42 - s, h - s), (1.42 + s, h - s), (1.42, h + s)], "paint", at=C + Z * z, a0=rad(ra), a1=rad(rb), n=m, closed=True) for h, s in ((1.05, .026), (.55, .020))]
        posts([on(ra + (rb - ra) * i / (m // 2), 1.42, z - .01) for i in range(m // 2 + 1)]); [bar(on(t, .64, z + h), on(t, 1.42, z + h), .04, .04) for t in shut for h in (1.05, .55)]
    platform(4.9, 288, 570, 331, 570, ()); platform(9.0, 334, 612, 334, 612, (612,), .1); platform(13.1, 288, 570, 288, 570, (288,))
    def climb(deg, z0, z1):
        o, t = way(deg), way(deg + 90); f = lambda x, out, z: C + o * (.88 + out) + t * x + Z * z; [bar(f(s * .2, 0, z0 - .003), f(s * .2, 0, z1 + 1.05), .06, .02, t) for s in (-1, 1)]; rungs(f(0, 0, z0), t, o, int((z1 - z0) / .28) + 1)
        [bar(f(0, -.32, z), f(0, -.012, z), .40, .05) for z in (z1 - .35,)]
        cage = [(-.2, 0), (-.34, .16), (-.34, .36), (-.19, .55), (.19, .55), (.34, .36), (.34, .16), (.2, 0)]; lo, hi = z0 + 2.2, z1 + .12; n = 2
        for i in range(n + 1): z = lo + .03 + (hi - lo - .06) * i / n; k.add([f(x, u, z + e) for x, u in cage for e in (-.03, .03)], [[2 * j, 2 * j + 2, 2 * j + 3, 2 * j + 1] for j in range(7)], "paint")
        posts([f(x, u, lo) for x, u in ((-.34, .26), (-.15, .55), (.15, .55), (.34, .26))], hi - lo, .018)
    climb(230, .2, 4.9); climb(316, 4.9, 9.0); climb(230, 9.0, 13.1)
    bx((2.15, 2.07, 4.83), (2.85, 3.62, 4.892), "steel"); [bx((x - .025, 2.05, 4.76), (x + .025, 3.40, 4.884), "paint") for x in (2.14, 2.86)]; bx((2.12, 3.03, 4.8), (2.16, 3.07, 5.935), "paint"); [bar((x, 2.08, z), (x, y, z), .038, .038) for x, y in ((2.14, 3.05), (2.852, 3.71)) for z in (5.41, 5.91)]
    p = on(130, .80, 0); tip = on(148, 1.80, 0); k.rod(p + Z * 13.09, p + Z * 15.86, .05, "paint", n=8, bevel=0); bar(on(130, .58, 14.2), p + Z * 14.2, .06, .06); d = (tip - p).normalized(); bar(p - d * .08 + Z * 15.86, tip + Z * 15.86, .09, .14); bar(p + Z * 15.25, p + d * .55 + Z * 15.82, .05, .05, d.cross(Z)); k.rod(tip + Z * 15.05, tip + d * -.04 + Z * 15.82, .012, "steel", n=5, bevel=0); k.box((.09, .09, .20), "cast_iron", at=tip + Z * 14.92, bevel=0)
    # ---- 3. vapour from the top to the condenser, jacketed; feed on the left ----
    tube([(1.6, 4.4, 14.68), (1.6, 4.4, 15.48), (1.6, 3.42, 15.48), (1.6, 3.42, 7.25), (1.6, 1.2, 7.25), (1.6, 1.2, 6.05)], .20, "zinc", n=10, bend=.42, steps=3, heat=.12)
    disc((1.6, 4.4, 14.86), Z, .32, .08); disc((1.6, 1.2, 6.34), Z, .32, .08)
    for z in (14.0, 11.5, 9.0): band((1.6, 3.42, z), Z, .20, turned=11.7); bar(on(270, .60, z), on(270, .82, z), .07, .07)
    f = on(145, .85, 0); tube([(.197, 4.475, .5), (f.x, f.y, .5), (f.x, f.y, 9.9), on(145, .55, 9.9)], .07, "paint", n=10, bend=.14); disc(on(145, .71, 9.9), way(145), .13); valve((f.x, f.y, 1.15), Z, -X, .07); [bar(on(145, .60, z), on(145, .80, z), .05, .05) for z in (3.2, 7.0)]
    # ---- 4. reboiler: a kettle, its tubes at the back end; liquid in below, vapour out on top, steam in and condensate out at its head, the heavy part over the weir in front ----
    K = 3.5; ring = lambda y, r, z: [(K + r * math.cos(i * math.tau / 14), y, z + r * math.sin(i * math.tau / 14)) for i in range(14)]
    k.loft([ring(2.16, .12, 1.15), ring(2.20, .28, 1.15), ring(2.34, .42, 1.15), ring(4.72, .42, 1.15), ring(5.08, .30, 1.03)], "zinc", heat=.25)
    k.lathe([(0, 5.06), (.38, 5.06), (.38, 5.20), (.30, 5.20), (.30, 5.70), (.38, 5.70), (.38, 5.80), (0, 5.80)], "paint", at=(K, 0, 1.03), rot=onto(Y), n=12, cap=False, heat=.25); nuts((K, 5.80, 1.03), Y, .335, 8, .024)
    [band((K, y, 1.15), Y, .42, 14) for y in (2.62, 3.72)]
    for y in (3.04, 4.02): bx((3.14, y - .11, 0), (3.86, y + .11, .50), "concrete"); bx((3.20, y - .06, .49), (3.80, y + .06, .95), "paint")
    tube([(K, 4.4, 1.50), (K, 4.4, 3.5), (2.15, 4.4, 3.5)], .15, "zinc", n=10, bend=.34, steps=2, heat=.22); disc((K, 4.4, 1.68), Z, .25, .07); disc((2.36, 4.4, 3.5), X, .25, .07); band((K, 4.4, 2.6), Z, .15, turned=45)
    tube([(1.6, 4.4, 2.3), (1.6, 4.4, .42), (K, 4.4, .42), (K, 4.4, .80)], .10, "zinc", bend=.2, heat=.22); disc((2.27, 4.4, .42), X, .19, .06); disc((K, 4.4, .68), Z, .17)
    tube([(K, 2.5, .80), (K, 2.5, .5), (3.80, 2.5, .5)], .07, "zinc", bend=.12, heat=.22); disc((K, 2.5, .70), Z, .13); tube([(K, 5.5, .80), (K, 5.5, .5), (3.80, 5.5, .5)], .06, "zinc", bend=.12, heat=.2)
    tube([(2.5, 5.82, .5), (2.5, 5.56, .5), (2.5, 5.56, 1.9), (K, 5.45, 1.9), (K, 5.45, 1.28)], .075, "zinc", n=10, bend=.16, steps=2, heat=.25); disc((K, 5.45, 1.40), Z, .15); valve((2.5, 5.56, 1.12), Z, Y, .07)
    # ---- 5. the structure: four legs, a deck for the drum, one for the condenser ----
    legs = [(x, y) for x in (.85, 3.2) for y in (.45, 1.95)]
    for x, y in legs: bx((x - .16, y - .16, 0), (x + .16, y + .16, .12), "concrete"); k.beam((x, y, .118), (x, y, 4.72), .16, "I", "paint", wide=.14, up=Y, edge=0)
    for z, x0, x1 in ((2.6, .72, 3.34), (4.9, .55, 3.55)):
        for y in (.45, 1.95): bar((x0, y, z - .115), (x1, y, z - .115), .10, .17)
        for x in ((1.25, 2.75) if z < 3 else (1.25, 2.55)): bar((x, .30, z - .10), (x, 2.10, z - .10), .10, .14)
        for i in range(3): bx((x0, .30 + i * .60, z - .032), (x1, .892 + i * .60, z), "steel")
    for a, b, n in (((.85, 1.95), (3.2, 1.95), Y),):
        for z0, z1 in ((.3, 2.3), (2.75, 4.6)): bar((*a, z0), (*b, z1), .07, .014, n); bar(Vector((*b, z0)) + n * .02, Vector((*a, z1)) + n * .02, .07, .014, n)
    rail([(.75, .97, 2.59), (.75, .32, 2.59), (3.30, .32, 2.59), (3.30, 2.06, 2.59), (.75, 2.06, 2.59), (.75, 1.43, 2.59)])
    rail([(2.14, 2.06, 4.89), (.58, 2.06, 4.89), (.58, .32, 4.89), (3.52, .32, 4.89), (3.52, 2.06, 4.89), (2.86, 2.06, 4.89)])
    [bar((.62, y, 0), (.62, y, 3.6), .06, .02, Y) for y in (1.0, 1.4)]; rungs((.62, 1.2, 0), Y, X, 9); [bar((.62, y, 2.5), (.76, y, 2.5), .05, .02) for y in (1.0, 1.4)]
    # ---- 6. condenser, reflux drum with its glass, cooling water ----
    k.lathe([(0, .50), (.26, .56), (.38, .74), (.38, 2.83), (.47, 2.83), (.47, 2.95), (.38, 2.95), (.38, 3.38), (.47, 3.38), (.47, 3.46), (0, 3.46)], "paint", at=(0, 1.2, 5.75), rot=onto(X), n=12, cap=False); studs((3.459, 1.2, 5.75), X, .425, 8)
    for x in (1.25, 2.55): bx((x - .07, .92, 4.89), (x + .07, 1.48, 5.55), "paint")
    k.lathe([(0, .92), (.24, .97), (.36, 1.12), (.36, 2.88), (.24, 3.03), (0, 3.08)], "paint", at=(0, 1.2, 3.45), rot=onto(X), n=12, cap=False)
    for x in (1.25, 2.75): bx((x - .06, .95, 2.59), (x + .06, 1.45, 3.25), "paint")
    tube([(2.3, 1.2, 5.5), (2.3, 1.2, 3.7)], .08, "paint"); disc((2.3, 1.2, 3.90), Z, .15)
    for z in (3.22, 3.68): k.rod((1.55, 1.0, z), (1.55, .74, z), .018, "brass", n=6, bevel=0); k.box((.06, .06, .07), "brass", at=(1.55, .76, z - .035), bevel=0)
    k.rod((1.55, .76, 3.44), (1.55, .76, 3.66), .019, "glass", n=8, bevel=0); k.rod((1.55, .76, 3.24), (1.55, .76, 3.45), .019, "water", n=8, bevel=0)
    tube([(3.90, .5, .5), (3.66, .5, .5), (3.66, .5, 5.12), (3.17, 1.2, 5.12), (3.17, 1.2, 5.5)], .075, "paint", n=7, bend=.14); tube([(3.90, 1.5, .5), (3.66, 1.5, .5), (3.66, 1.8, 1.05), (3.66, 1.8, 6.45), (3.17, 1.2, 6.45), (3.17, 1.2, 6.0)], .075, "paint", n=7, bend=.14); [disc((3.17, 1.2, z), Z, .14) for z in (5.32, 6.20)]
    [bar((3.2, a, z), (3.66, b, z), .05, .05) for a, b in ((.5, .5), (1.92, 1.8)) for z in (2.36, 4.64)]
    # ---- 7. reflux pump and motor; the copper pipe back to the top and out to the port ----
    a = .52; bx((1.70, .94, 0), (2.85, 1.46, .22), "concrete"); bx((1.76, .99, .21), (2.80, 1.41, .28), "cast_iron")
    k.lathe([(0, 1.86), (.14, 1.86), (.20, 1.91), (.20, 1.99), (.14, 2.04), (.05, 2.09), (0, 2.09)], "paint", at=(0, 1.2, a), rot=onto(X), n=12, cap=False); bx((1.89, 1.09, .27), (2.01, 1.31, .42), "paint")
    tube([(1.45, 1.2, 3.15), (1.45, 1.2, a), (1.90, 1.2, a)], .08, "paint", n=10, bend=.18, steps=2); disc((1.45, 1.2, 3.02), Z, .15); disc((1.82, 1.2, a), X, .14)
    with rough(10, .2): k.motor((2.52, 1.2, a), -X, .16, .40, .06, drop=a - .28)
    with k.moves("coupling", (2.17, 1.2, a), X, motion.turn(120)): k.rod((2.06, 1.2, a), (2.30, 1.2, a), .026, "steel", n=6, bevel=0); disc((2.15, 1.2, a), X, .10, .035, "trim", 10); disc((2.21, 1.2, a), X, .10, .035, "trim", 10); blocks([((2.18, 1.2 + math.cos(q) * .07, a + math.sin(q) * .07), X * .055, Y * .013, Z * .013) for q in (0, math.tau / 3, math.tau * 2 / 3)], "cast_iron")
    tube([(1.95, 1.2, .66), (1.95, 1.2, 2.2), (1.95, 3.68, 2.2), (1.95, 3.68, 14.05), on(295.9, .55, 14.05)], .04, "copper", n=10, bend=.14); disc(on(295.9, .71, 14.05), way(295.9), .095); disc((1.95, 1.2, .76), Z, .10); [bar(on(295.9, .60, z), on(295.9, .80, z), .04, .04) for z in (3.4, 7.9, 12.3)]
    tube([(1.95, 1.2, 1.94), (2.5, 1.2, 1.94), (2.5, .42, 1.94), (2.5, .42, .5), (2.5, .18, .5)], .045, "copper", n=10, bend=.14, steps=2); valve((2.5, .42, 1.15), Z, -Y, .05)
    # ---- 8. ports: each on a cell edge of its own; the switch of the pump ----
    with rough(12, .125):
        for side, cell, name, w, r in (("-x", 1, "feed", "in", .07), ("-y", 2, "light", "out", .045), ("+x", 2, "heavy", "out", .07), ("+y", 1, "steam", "in", .075), ("+x", 5, "condensate", "out", .06), ("+x", 0, "cooling water in", "in", .075), ("+x", 1, "cooling water out", "out", .075)):
            k.pipe_port(side, cell, name, w, deep=.16, stand=False, plain=True)
            with k.on(side, cell + .5): bx((-.028, .07, .04), (.028, .126, .385), "paint"); bx((-.065, .035, 0), (.065, .165, .05), "cast_iron")
            with k.on(side, cell + .5, .5), k.face((0, 0, 0), -Y): k.lathe([(r * .92, -.24), (.125, -.16)], "paint", n=12, cap=False)      # a cone from the thin pipe to the wide end
        k.nameplate((.85, .371, 1.45), wide=.22)
    with rough(7): k.switch_post((3.05, .24, 0), -Y, "motor", high=1.45)
    k.pipe([(3.05, .285, 1.0), (3.05, .285, .06), (2.66, .285, .06), (2.66, .92, .06), (2.66, .92, .70), (2.66, 1.2, .70), (2.57, 1.2, .70)], .014, "steel", n=4, bend=0); k.hand("switch", (3.05, .05, 1.35)); k.hand("light valve", (2.5, .18, 1.15))
    # ---- 9. collision: one box to walk along, above it the structure, the column and its platforms ----
    k.collide((0, 0, 0), (4, 6, 2.2)); k.collide((.5, .28, 2.2), (3.8, 2.12, 6.55)); k.collide((.98, 3.2, 2.2), (2.24, 5.04, 15.7)); k.collide((2.1, 2.1, 4.75), (2.9, 3.6, 5.95)); k.collide((2.2, 4.2, 2.2), (3.7, 4.6, 3.7))
    for z in (4.9, 9.0, 13.1): k.collide((.15, 2.95, z - .1), (3.05, 5.85, z + 1.08))
    return k
