"""More parts that machines share, mostly for the larger ones: chutes, flues, valves, snail casings, masts, rope wheels, stairs, roofs. Methods of Kit, as in shared.py.

Metres; `at` is the middle of a part unless it says otherwise. Pictures of all of them: make.py -- kit_heavy front,back,above"""
import math
from mathutils import Matrix, Vector
from . import motion
from .shared import X, Y, Z, onto, tau

class Heavy:
    # ---- ways for things to go ----
    def chute(self, a, b, wide, high=.12, end=None, mat="steel", thick=.010, **k):
        """An open slide of sheet from a to b (the middle of its floor), with cheeks `high` and a rolled rim. end: its width at b, if it narrows. Stones slide from 35 degrees on, castings from 25."""
        a, b = Vector(a), Vector(b); d = (b - a).normalized(); side = Vector((d.y, -d.x, 0)).normalized(); up = side.cross(d); up = up if up.z > 0 else -up; w0, w1 = wide / 2 - .002, (end or wide) / 2 - .002
        self.add([a - side * w0, a + side * w0, b + side * w1, b - side * w1] + [p - up * thick for p in (a - side * w0, a + side * w0, b + side * w1, b - side * w1)], [[0, 1, 2, 3], [7, 6, 5, 4], [4, 5, 1, 0], [5, 6, 2, 1], [6, 7, 3, 2], [7, 4, 0, 3]] if side.cross(d).dot(up) > 0 else [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], mat, **k)
        for s in (-1, 1): p, q = a + side * s * (w0 + .002 - thick * .5), b + side * s * (w1 + .002 - thick * .5); self.bar(p + up * (high / 2 - thick * 1.2), q + up * (high / 2 - thick * 1.2), high, thick, mat, up=side, edge=0, **k); self.rod(p + up * (high - thick), q + up * (high - thick), thick * 1.1, mat, n=6, **k)

    def trough(self, a, going, b, coming, wide, wall=.07, mat="steel", n=8, thick=.012, rim=.011, **k):
        """A chute or runner that turns: from a, where it heads `going`, down to b, where it heads `coming` (the middle of its floor; both directions level). Straight across, it is level everywhere.
        wide: inside, at a and at b. Returns where its floor is: foot(-1 left to 1 right, 0 to 1 along it), for what lies in it."""
        a, b, ea, eb = Vector(a), Vector(b), Vector(going).normalized(), Vector(coming).normalized(); vs, rims = [], ([], [])
        def foot(s, u):
            p, r = a + ea.cross(Z) * s * wide[0] / 2, b + eb.cross(Z) * s * wide[1] / 2; m = (r - p).length
            p = p * (2 * u ** 3 - 3 * u * u + 1) + r * (3 * u * u - 2 * u ** 3) + ea * m * (u ** 3 - 2 * u * u + u) + eb * m * (u ** 3 - u * u); p.z = a.z + (b.z - a.z) * u; return p
        for i in range(n + 1):
            l, r = foot(-1, i / n), foot(1, i / n); d = (r - l).normalized() * thick; h = Z * wall; vs += [l - d + h, l - d - Z * thick, r + d - Z * thick, r + d + h, r + h, r, l, l + h]; rims[0].append(l - d / 2 + h); rims[1].append(r + d / 2 + h)
        self.add(vs, [f for i in range(n) for j in range(8) for e in [(j + 1) % 8] for f in ([8 * i + j, 8 * i + e, 8 * i + 8 + e], [8 * i + j, 8 * i + 8 + e, 8 * i + 8 + j])] + [[8 * i + j for j in c] for i in (0, n) for c in ((0, 1, 6, 7), (1, 2, 5, 6), (2, 3, 4, 5))], mat, smooth=True, **k)
        for e in rims: self.pipe(e, rim, mat, n=6, bend=0, **k)
        return foot

    def fan(self, a, b, n=5, r=.032, mat="paint", **k):
        """Rollers like a fan, from one edge to another that stands at a slant to it: from a port to a die that is turned, for example. a, b: the two edges, each (left end, right end), at the height of the rollers' top."""
        A, B = ([Vector(p) for p in e] for e in (a, b))
        for i in range(n): u = (i + .5) / n; p, q = A[0].lerp(B[0], u) - Z * r, A[1].lerp(B[1], u) - Z * r; e = (q - p).normalized(); self.rod(p + e * .006, q - e * .006, r, "steel", n=10, bevel=0, **k); self.rod(p - e * .034, q + e * .034, r * .35, "steel", n=6, bevel=0)
        for s, p, q in ((-1, A[0], B[0]), (1, A[1], B[1])):
            e = (A[1] - A[0]).normalized() * s; f = (B[1] - B[0]).normalized() * s; p, q = p + e * .013, q + f * .013; self.band([p - Z * .025, q - Z * .025], .026, .20, mat); self.band([p + Z * .082, q + Z * .082], .050, .018, "trim", edge=.005)

    def rollers(self, a, b, wide, gap=.25, r=.045, legs=True, mat="paint", drive=False, **k):
        """A roller table from a to b: the middle of its top at both ends, level or nearly. wide: between its cheeks. drive: a belt on its right turns a small wheel on each roller."""
        a, b = Vector(a), Vector(b); L = (b - a).length; d = (b - a) / L; side = d.cross(Z).normalized(); n = max(2, round(L / gap)); w = wide / 2 + .025
        for i in range(n):
            p = a + d * L * (i + .5) / n - Z * r; self.rod(p - side * (wide / 2 + .002), p + side * (wide / 2 + .002), r, "steel", n=12, **k); self.rod(p - side * (w + .022), p + side * (w + (.075 if drive else .022)), r * .38, "steel", n=8)
            if drive: self.pulley(p + side * (w + .062), side, r * 1.1, .026)
        for s in (-1, 1): self.beam(a + side * s * w - Z * (r * 1.1 + .02), b + side * s * w - Z * (r * 1.1 + .02), max(.12, r * 2.4), "U", mat, wide=.045, up=Z if s * 1 > 0 else -Z)
        if drive:
            for e in (-1, 1): self.bar(a + d * L * .5 / n - Z * (r - e * r * 1.1) + side * (w + .062), b - d * L * .5 / n - Z * (r - e * r * 1.1) + side * (w + .062), .020, .006, "belt", up=Z, edge=0)
        if legs:
            m = max(1, round(L / 1.2)); D = max(.12, r * 2.4)
            for i in range(m + 1):
                p = a + d * (.10 + (L - .20) * i / m)
                for s in (-1, 1): q = p + side * s * w; self.beam((q.x, q.y, .045), (q.x, q.y, p.z - r * 1.1 - .02 - D * .3), .06, "L", mat, up=d if s > 0 else -d); self.foot((q.x, q.y, 0), .13)
                self.bar(p - side * w - Z * (p.z - .16), p + side * w - Z * (p.z - .16), .04, .010, mat, up=d)

    # ---- castings ----
    def casting(self, outline, a, b, mat="paint", up=None, edge=.012, flange=0.0, web=.35, **k):
        """A cast plate or block from a to b with any outline, (right, up) anticlockwise as seen from b, its edges rounded: frames, cheeks, brackets, jaws. extrude() is for rolled steel, whose edges are sharp. `up` is made square to the way from a to b: to lean a plate, use k.face.
        flange: how wide the raised border round it is; between the borders it is thinner, `web` of the whole."""
        a, b = Vector(a), Vector(b); L = (b - a).length; e = min(edge * self.style.edge, L * .3); P = [Vector(p) for p in outline]; n = len(P); E = [(P[(i + 1) % n] - P[i]).normalized() for i in range(n)]
        N = [Vector((-E[i - 1].y - E[i].y, E[i - 1].x + E[i].x)) / max(.25, 1 + E[i - 1].dot(E[i])) for i in range(n)]; s = L * (1 - web) / 2; q = .006
        line = [(e, 0), (0, e), (0, L - e), (e, L)] if not flange else [(flange, s), (flange, q), (flange - q, 0), (e, 0), (0, e), (0, L - e), (e, L), (flange - q, L), (flange, L - q), (flange, L - s)]; m = len(line) - 1
        self.add([(*(P[i] + N[i] * d), z) for d, z in line for i in range(n)], [[j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i] for j in range(m) for i in range(n)] + [list(range(n))[::-1], list(range(m * n, m * n + n))], mat, m=Matrix.Translation(a) @ onto(b - a, up).to_4x4(), **k)

    # ---- timber and angle iron ----
    def balk(self, a, b, wide, high, up=(0, 0, 1), mat="timber", **k):
        """A hewn timber from a to b (the middles of its ends) with cracks along its grain and rings in its ends. high: along `up`, wide: across it. About 130 triangles."""
        a, b = Vector(a), Vector(b); L = (b - a).length; d = (b - a) / L; u = Vector(up); u = (u - d * u.dot(d)).normalized(); r = self.dice("balk", a, b).uniform; w, h = wide / 2, high / 2; k.pop("tone", 0)
        with self.place(a, rot=Matrix((d, u.cross(d), u)).transposed()):
            self.box((L, wide, high), mat, at=(L / 2, 0, -h), bevel=.006, **k)
            def crack(p, q, thick, out, **o):
                """A thin dark mark, widest two fifths along, on the face that looks to `out`."""
                p, q, out = Vector(p), Vector(q), Vector(out); s = (q - p).cross(out).normalized() * thick / 2; m = p.lerp(q, .4); self.add([v + out * .0018 for v in (p, m + s, q, m - s)], [[0, 1, 2, 3]], mat, soot=1, tone=0, back=False, **o)
            for x, e in ((0, -1), (L, 1)):
                s = min(w, h); c = Vector((x, r(-.2, .2) * s, r(-.2, .2) * s)); wild = [r(.88, 1.12) for _ in range(9)]
                for q in (.34, .64): self.add([c * 1 + Vector((e * .0018, math.cos(i * math.tau / 9) * g * wild[i], math.sin(i * math.tau / 9) * g * wild[i])) for g in (s * q, s * q + .005) for i in range(9)], [[i, 9 + i, 9 + (i + 1) % 9, (i + 1) % 9][::e] for i in range(9)], mat, soot=1, tone=0, back=False)
                g = r(0, math.tau)
                for t, l in ((g, .72), (g + r(2, 4), .5)): crack(c, c + Vector((0, math.cos(t), math.sin(t))) * s * l, .010, (e, 0, 0))
            for out, across, far, n in (((0, 0, 1), (0, 1, 0), h, 4), ((0, 1, 0), (0, 0, 1), w, 3), ((0, -1, 0), (0, 0, 1), w, 3)):
                for i in range(n): g = r(.25, .6) * min(L, 1.4); x = r(.02, L - g - .02); y = ((i + r(.2, .8)) / n - .5) * 1.7 * (w if far == h and out[2] else h); p = Vector(out) * far + Vector(across) * y; crack(p + X * x, p + X * (x + g) + Vector(across) * r(-.008, .008), r(.006, .013), out)

    def planks(self, a, b, c, d, rows=1, thick=.045, gap=0, mat="timber", **k):
        """Planks one above the other. a, b, c, d: corners of the wall's inner face as you see it from outside, from the lower left one round to the upper left. gap: how far apart they lie."""
        a, b, c, d = (Vector(p) for p in (a, b, c, d)); u = (b - a).normalized(); n = u.cross(d - a).normalized(); v = n.cross(u); e = gap / (d - a).dot(v)
        for i in range(rows): s, t = i * (1 + e) / rows, (i + 1) * (1 + e) / rows - e; p = (a.lerp(d, s), b.lerp(c, s), b.lerp(c, t), a.lerp(d, t)); self.casting([((r - a).dot(u), (r - a).dot(v)) for r in p], a, a + n * thick, mat, up=v, edge=.010, **k)

    def angle(self, a, b, h, g, long=.10, wide=None, mat="paint", **k):
        """An angle iron. Its outer edge runs from a to b and looks out along h and g; its legs reach back from there, `long` against h and `wide` against g."""
        a, b, h, g = (Vector(p) for p in (a, b, h, g)); w = wide or long; c = h * long / 2 + g * w / 2; first = h.cross(b - a).dot(g) > 0; self.beam(a - c, b - c, long if first else w, "L", mat, wide=w if first else long, up=-h if first else -g, **k)

    # ---- fire and steam ----
    def flue(self, at, r, height, mat="paint", rings=None, cap=True, heat=.30, **k):
        """An upright round flue of riveted lengths with a collar at its foot and a cap on legs. at: where it stands. heat: at its foot; it falls off upwards."""
        at = Vector(at); n = rings or max(1, round(height / .55)); s = height / n; warm = lambda p: heat * max(0, 1 - (p.z - .02) / (height * .7)); N = max(24, min(36, round(r * 130)))
        self.lathe([(r + .004, 0), (r * 1.45, 0), (r * 1.45, .018), (r * 1.12, .040), (r + .004, .046)], "cast_iron", at=at, n=N, cap=False, heat=heat, **k); [self.bolt(at + Vector((math.cos(a) * r * 1.28, math.sin(a) * r * 1.28, .018)), Z, .011) for a in [(i + .5) * tau / 6 for i in range(6)]]
        for i in range(n): self.lathe([(r - .012, i * s), (r + .005 * (i % 2), i * s), (r + .005 * (i % 2), (i + 1) * s), (r - .012, (i + 1) * s)], mat, at=at, n=N, closed=True, heat=heat * max(0, 1 - (i + .5) / n * 1.3), **k); i and self.lathe([(r, i * s - .022), (r + .014, i * s - .020), (r + .014, i * s + .020), (r, i * s + .022)], mat, at=at, n=N, closed=True, **k); [self.rivet(at + Vector((math.cos(a), math.sin(a), 0)) * (r + .013) + Z * i * s, (math.cos(a), math.sin(a), 0), .010, mat) for a in [j * tau / max(8, round(r * 60)) for j in range(max(8, round(r * 60)) if i else 0)]]
        self.lathe([(0, height - .10), (r - .010, height - .10)], "dark", at=at, n=N, cap=False)
        if cap:
            for i in range(3): a = i * tau / 3; o = Vector((math.cos(a), math.sin(a), 0)); self.bar(at + o * (r - .004) + Z * (height - .06), at + o * (r - .004) + Z * (height + r * .75), .022, .008, mat, up=o)
            self.lathe([(0, height + r * 1.10), (r * 1.45, height + r * .70), (r * 1.45, height + r * .66), (0, height + r * .98)], mat, at=at, n=N, cap=False, **k)
        return at + Z * (height + (r * 1.10 if cap else 0))

    def valve(self, at, along, r=.06, up=(0, 0, 1), length=None, mat="cast_iron", name=None, **k):
        """A stop valve in a pipe of radius r: body between two flanges, bonnet, yoke, screw and a cream handwheel that points `up`. length: over both flanges, r * 5 if left out. name: the wheel becomes a part the game can turn."""
        L = length or r * 5; at, u, a = Vector(at), Vector(up).normalized(), Vector(along).normalized(); h = r * 2.0
        with self.face(at, a, u):
            self.lathe([(0, -L / 2), (r * 1.7, -L / 2), (r * 1.7, -L / 2 + r * .32), (r * 1.05, -L / 2 + r * .40), (r * 1.15, -L * .28), (r * 1.55, -L * .10), (r * 1.55, L * .10), (r * 1.15, L * .28), (r * 1.05, L / 2 - r * .40), (r * 1.7, L / 2 - r * .32), (r * 1.7, L / 2), (0, L / 2)], mat, n=18, cap=False, **k)
            for e in (-1, 1): [self.bolt((math.cos(b) * r * 1.38, math.sin(b) * r * 1.38, e * (L / 2 - r * .32)), (0, 0, -e), max(.008, r * .13)) for b in [(i + .5) * tau / 6 for i in range(6)]]
        with self.face(at, u, a):
            self.lathe([(r * .9, r * .9), (r * .9, h - r * .3), (r * 1.35, h - r * .3), (r * 1.35, h), (r * .6, h + r * .25), (r * .45, h + r * .9), (0, h + r * .9)], mat, n=16, cap=False, **k); [self.bolt((math.cos(b) * r * 1.12, math.sin(b) * r * 1.12, h), (0, 0, 1), max(.008, r * .12)) for b in [(i + .5) * tau / 6 for i in range(6)]]
            for e in (-1, 1): self.bar((e * r * .85, 0, h - r * .1), (e * r * .42, 0, h + r * 2.3), r * .34, r * .20, mat, up=(1, 0, 0))
            self.box((r * 1.1, r * .5, r * .34), mat, at=(0, 0, h + r * 2.2), bevel=.004); self.rod((0, 0, h + r * .8), (0, 0, h + r * 3.5), r * .17, "steel", n=8); R = max(.055, r * 1.7)
        def wheel():
            with self.face(at + u * (h + r * 3.2), u, a): self.wheel((0, 0, 0), (0, 0, 1), R)
        if name:
            with self.moves(name, at + u * (h + r * 3.2), u, motion.setting(0, 720), bearing=.05): wheel()
        else: wheel()
        return at + u * (h + r * 3.6)

    # ---- electricity ----
    def switch_post(self, at, axis=(0, -1, 0), name="power", high=1.42, way="in", mat="paint", board=(.26, .36), post=True, wire=True, moves=None, needle=None, opens=51, **k):
        """Where a person switches a machine on: a post with a small slate board (gauge, two lamps, knife switch) and an insulator on top for the wire. at: middle of its foot on the floor; axis: the way its board looks.
        high: where the board's middle is. Its handle stands .19 out from the middle of the post, .27 while it is open (.25 with opens=30), so keep that far from the edge of the cells. post=False: at is the middle of the board's back, on something else. moves, needle: names that make its knife switch and the needle of its gauge parts of their own: while the machine is off the switch is open and the needle down. Returns the wire's tip."""
        at, a = Vector(at), Vector(axis).normalized(); w, h = board; top = at + Z * (high + h * .5 + .12) if post else at + Z * (h * .5 + .05); mid = at + Z * high + a * .034 if post else at
        if post: self.foot(at, .16); self.beam(at + Z * .045, top, .065, "O", mat, up=a); self.box((.10, .10, .014), mat, at=top - Z * .004, bevel=.004)
        elif wire: self.box((.10, .10, .014), mat, at=top - a * .0 - Z * .004, bevel=.004); self.box((.05, .02, .12), mat, at=top - Z * .11, bevel=.003)
        with self.face(mid, a):
            self.box((w + .04, h + .04, .045), mat, bevel=.008, **k); self.box((w, h, .012), "slate", at=(0, 0, .043), bevel=.003); [self.bolt((sx * (w / 2 - .022), sy * (h / 2 - .022), .055), (0, 0, 1), .008, "brass") for sx in (-1, 1) for sy in (-1, 1)]
            self.gauge((-w * .17, h * .24, .055), (0, 0, 1), w * .22, name=needle); [self.lamp((w * .28, h * (.32 - i * .19), .055), (0, 0, 1), .016) for i in (0, 1)]
            for s in (-1, 1): [self.box((.020, .026, .022), "copper", at=(s * w * .15, y, .055), bevel=.002, loose=True) for y in (-h * .07, -h * .33)]
            def knife(): [self.bar((s * w * .15, 0, 0), (s * w * .15, h * .365, 0), .016, .005, "copper", up=(1, 0, 0)) for s in (-1, 1)]; self.box((w * .42, .020, .016), "timber", at=(0, h * .355, -.006), bevel=.003); self.rod((0, h * .355, .004), (0, h * .395, .069), .009, "timber", n=8)
            hinge = (0, -h * .345, .076)
            if moves:
                with self.moves(moves, hinge, X, motion.setting(0, -opens, run=1), bearing=.05), self.place(hinge, rot=Matrix.Rotation(math.radians(opens), 3, "X")): knife()
            else:
                with self.place(hinge): knife()
        return self.wire_port(name, top + Z * .010, Z, way) if wire else top

    def glass_gauge(self, at, axis, high=.34, **k):
        """The glass that shows how high the water stands: a tube between two brass cocks. at: middle of it, on the wall."""
        with self.face(at, axis):
            for e in (-1, 1): y = e * high / 2; self.rod((0, y, -.01), (0, y, .070), .014, "brass", n=10, bevel=0); self.lathe([(0, -.022), (.020, -.022), (.024, -.012), (.024, .012), (.020, .022), (0, .022)], "brass", at=(0, y, .070), rot=onto(Y), n=12, cap=False); self.rod((0, y, .070), (.055, y, .070), .007, "brass", n=6); self.box((.012, .012, .040), "timber", at=(.055, y, .055), bevel=.003)
            self.rod((0, -high / 2, .070), (0, high / 2, .070), .011, "glass", n=10, bevel=0); self.rod((0, -high / 2, .070), (0, -high * .02, .070), .0085, "water", n=8, bevel=0); [self.rod((x, -high / 2, .070), (x, high / 2, .070), .004, "brass", n=5, bevel=0) for x in (-.020, .020)]

    def safety_valve(self, at, r=.045, **k):
        """A valve that opens by itself when the pressure is too high: a stem under a lever with a weight. at: where it stands on the shell; it is as wide as its lever, r * 9, along x."""
        at = Vector(at)
        self.lathe([(r * 1.6, 0), (r * 1.6, .014), (r * .9, .020), (r * .8, r * 1.4), (r * 1.25, r * 2.0), (r * 1.25, r * 3.0), (r * .6, r * 3.4), (r * .25, r * 3.5), (r * .25, r * 4.4), (0, r * 4.4)], "brass", at=at, n=16, cap=False, **k)
        self.bar(at + Vector((-r * 1.3, 0, r * 4.4)), at + Vector((r * 7.0, 0, r * 4.4)), r * .55, .012, "steel", up=Y); self.bar(at + Vector((-r * 1.1, 0, r * 2.2)), at + Vector((-r * 1.1, 0, r * 4.7)), r * .5, .016, "steel", up=Y); self.rod(at + Vector((r * 5.9, -r * .7, r * 4.1)), at + Vector((r * 5.9, r * .7, r * 4.1)), r * 1.5, "cast_iron", n=16)

    # ---- pumps and blowers ----
    def snail(self, at, axis, r, width, mouth=0.0, reach=None, round_=True, mat="paint", eye=True, **k):
        """The casing of a pump (round_: a pipe that grows on its way round) or of a blower (flat sides, a square mouth). at: middle of its wheel; axis: the way its suction eye looks; r: radius of the wheel.
        width: how wide its mouth is; mouth: which way that points, in degrees, seen looking at the eye: 0 right, 90 up, 180 left, 270 down. reach: how far the mouth is from the middle, that way.
        Returns the middle of the mouth and the middle of the eye, where a pipe or a flange goes on; the mouth lies to one side of the wheel."""
        at = Vector(at); rot = onto(axis); th = math.radians(mouth); s1 = width / 2; reach = reach or r * 1.75; N = 26 if round_ else 40; path = []; u, v = Vector((math.cos(th), math.sin(th), 0)), Vector((math.sin(th), -math.cos(th), 0))              # u: out of the mouth; v: from the middle to the mouth's own line
        for i in range(N + 1): t = i / N; b = th - math.pi / 2 - math.tau * (1 - t) * .96; o = Vector((math.cos(b), math.sin(b), 0)); path.append((o, r + (r * .10 + s1) * (.25 + .75 * t), s1 * (.28 + .72 * t)))
        with self.place(at, rot=rot):
            R1 = path[-1][1]
            if round_:
                m = 14; rows = [(o * R, o, s) for o, R, s in path] + [(v * R1 + u * q, v, s1) for q in (reach * .5, reach)]; self.add([c + o * math.cos(j * tau / m) * s + Z * math.sin(j * tau / m) * s for c, o, s in rows for j in range(m)], [[i * m + j, i * m + (j + 1) % m, (i + 1) * m + (j + 1) % m, (i + 1) * m + j] for i in range(len(rows) - 1) for j in range(m)] + [list(range(m))[::-1], [(len(rows) - 1) * m + j for j in range(m)]], mat, smooth=True, **k)
                web = min(r * 1.22, r * 1.02 + s1 * .48); self.lathe([(0, -s1 * .75), (r * .9, -s1 * .75), (r * 1.08, -s1 * .4), (web, -s1 * .26), (web, s1 * .26), (r * 1.08, s1 * .4), (r * .9, s1 * .75), (r * .62, s1 * 1.0), (0, s1 * 1.0)], mat, n=28, cap=False, **k); self.lathe([(0, -s1 * 1.0), (r * .42, -s1 * 1.0), (r * .55, -s1 * .7), (0, -s1 * .7)], mat, n=20, cap=False, **k); [self.bolt((math.cos(b) * r * .98, math.sin(b) * r * .98, s1 * .56), (0, 0, 1), max(.009, r * .05)) for b in [i * tau / 10 for i in range(10)]]
            else:
                out = [((o * (R + s1 * .35 * (.3 + .7 * i / N))).x, (o * (R + s1 * .35 * (.3 + .7 * i / N))).y) for i, (o, R, s) in enumerate(path)]; e = v * (R1 + s1 * .35) + u * reach; f = v * (r * .55) + u * reach; pts = out + [(e.x, e.y), (f.x, f.y)]; g = v * (r * .55) + u * r * .8; pts += [(g.x, g.y)]
                self.extrude(pts, (0, 0, -s1), (0, 0, s1), mat, up=Y, edge=0, **k)
                for z in (-1, 1):                                                                                                           # a rim of angle iron on both edges, and a frame round the mouth
                    P = [Vector((x, y, 0)) for x, y in pts[:N + 2]]; O = [(P[min(i + 1, N + 1)] - P[max(i - 1, 0)]).cross(Z).normalized() for i in range(N + 2)]; O = [o if o.dot(p) > 0 else -o for o, p in zip(O, P)]; c = len(P); rows = [p + o * q + Z * z * (s1 + h) for p, o in zip(P, O) for q, h in ((-.03, -.004), (-.03, .008), (.016, .008), (.016, -.030), (.004, -.030))]
                    self.add(rows, [[i * 5 + j, i * 5 + (j + 1) % 5, (i + 1) * 5 + (j + 1) % 5, (i + 1) * 5 + j] for i in range(c - 1) for j in range(5)] + [list(range(5))[::-1], [(c - 1) * 5 + j for j in range(5)]], mat, **k)
                m, half = (e + f) / 2, (e - f).length / 2; side = (e - f).normalized()
                for q, l, across in ((side * (half + .012), s1 + .024, Z), (-side * (half + .012), s1 + .024, Z), (Z * (s1 + .012), half, side), (-Z * (s1 + .012), half, side)): self.beam(m + q - across * l - u * .020, m + q + across * l - u * .020, .040, "O", mat, wide=.024, up=u, edge=0, **k)
                self.add([m + side * a * (half - .012) + Z * b * (s1 - .012) + u * .002 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))], [[0, 1, 2, 3], [3, 2, 1, 0]], "dark")
            if eye: self.lathe([(r * .60, s1 * .9), (r * .60, s1 * 1.35), (r * .74, s1 * 1.35), (r * .74, s1 * 1.35 + .022), (r * .50, s1 * 1.35 + .022), (r * .50, s1 * .9)], "trim" if not round_ else mat, n=26, cap=False, **k); self.lathe([(0, s1 * 1.0 + .004), (r * .52, s1 * 1.0 + .004)], "dark", n=26, cap=False)
            where = v * (R1 if round_ else (R1 + s1 * .35 + r * .55) / 2) + u * reach
        return at + rot @ where, at + rot @ Vector((0, 0, s1 * 1.35 + .022))

    # ---- masts, ropes and what hangs on them ----
    def lattice(self, a, b, size, top=None, bays=None, leg=.07, brace=.035, mat="paint", up=None, **k):
        """A mast or bridge of four angle irons with crossed braces, from a to b. size: how wide at a (one number, or (x, y)); top: at b, if it narrows."""
        a, b = Vector(a), Vector(b); L = (b - a).length; s0 = size if isinstance(size, tuple) else (size, size); s1 = (top if isinstance(top, tuple) else (top, top)) if top else s0; n = bays or max(1, round(L / (sum(s0 + s1) / 4 * 1.15))); q = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
        with self.place(a, rot=onto(b - a, up)):
            at = lambda i, t: Vector((q[i % 4][0] * (s0[0] + (s1[0] - s0[0]) * t) / 2, q[i % 4][1] * (s0[1] + (s1[1] - s0[1]) * t) / 2, L * t))
            for i in range(4): x, y = q[i]; w = leg / 2; o = [(-x * w, -y * w), (x * w, -y * w), (x * w, y * w), (-x * w, y * w)]; self.beam(at(i, 0), at(i, 1), leg, "L", mat, up=(0, 1, 0) if i in (0, 2) else (1, 0, 0), edge=0, **k)
            for j in range(n + 1):
                t = j / n; g = min(max(t, brace * .5 / L), 1 - brace * .5 / L)
                for i in range(4):
                    out = [(0, -1, 0), (1, 0, 0), (0, 1, 0), (-1, 0, 0)][i]; self.bar(at(i, g), at(i + 1, g), brace, .010, mat, up=out, edge=0, **k)
                    if j < n: self.bar(at(i, t), at(i + 1, t + 1 / n), brace, .010, mat, up=out, edge=0, **k); self.bar(at(i + 1, t) + Vector(out) * .012, at(i, t + 1 / n) + Vector(out) * .012, brace, .010, mat, up=out, edge=0, **k)

    def sheave(self, at, axis, r, rope=.016, mat="trim", spokes=5, **k):
        """A wheel with a groove for a rope of radius `rope`. The rope runs round it at r."""
        g = rope * 1.3; w = g * 2.2; h = max(.035, r * .18)
        with self.face(at, axis):
            self.lathe([(r * .80, -w * .7), (r + g * 1.2, -w), (r + g * 1.2, -g * .9), (r - g * .9, -g * .5), (r - g * .9, g * .5), (r + g * 1.2, g * .9), (r + g * 1.2, w), (r * .80, w * .7)], mat, n=max(20, min(48, round(r * 70))), closed=True, **k); self.lathe([(0, -w * 1.2), (h, -w * 1.2), (h, w * 1.2), (0, w * 1.2)], mat, n=16, cap=False, **k)
            for i in range(spokes): a = i * tau / spokes + .2; o = Vector((math.cos(a), math.sin(a), 0)); self.box((w * .8, max(.03, r * .16), r * .82 - h + .01), mat, at=o * (h - .006), rot=Matrix((Z, o.cross(Z), o)).transposed(), bevel=.006, taper=.75, **k)

    def rope(self, points, r=.014, mat="steel", **k):
        """A rope or cable through the points, tight."""
        k.setdefault("loose", True); self.pipe(points, r, mat, n=6, bend=0, **k)

    def rope_drum(self, at, axis, r, length, rope=.014, mat="cast_iron", gear=True, **k):
        """A winch drum with its rope wound on, a cheek at each end and a gear on the side `axis` points to. Its shaft needs two bearings, .06 beyond the cheeks."""
        n = max(3, round(length * .86 / (rope * 2.1))); s = length * .86 / n; z0 = -length * .43
        with self.face(at, axis):
            self.lathe([(0, z0)] + [p for i in range(n) for p in ((r, z0 + i * s), (r + rope * 1.6, z0 + (i + .3) * s), (r + rope * 1.6, z0 + (i + .7) * s))] + [(r, z0 + n * s), (0, z0 + n * s)], "steel", n=22, cap=False, smooth=False, **k)
            for e in (-1, 1): self.lathe([(0, e * length * .5), (r * 1.55, e * length * .5), (r * 1.55, e * length * .43), (0, e * length * .43)], mat, n=26, cap=False, **k)
            if gear: self.gear((0, 0, length * .5 + .045), (0, 0, 1), r * 1.7, .06, mat=mat, **k)
            self.rod((0, 0, -length * .5 - .12), (0, 0, length * .5 + .19), max(.022, r * .22), "steel", n=12)

    def winch(self, at, axis, r=.14, length=.5, rope=.014, name=None, per_minute=20, mat="paint", **k):
        """A rope drum on a cast bed, a motor turns it by a belt. at: middle of the drum; it stands r + .34 below; axis: along the drum, level. Needs length + .60 by r * 2 + .75 of floor (the motor lies behind). name: the drum turns."""
        at, a = Vector(at), Vector(axis).normalized(); back = a.cross(Z); drop = r + .34; f = at - Z * drop; e = length / 2 + .16
        with self.place(f, rot=Matrix((a, back * -1, Z)).transposed()):
            y = -(r + .30); self.box((length + .56, .16, .10), mat, at=(.06, 0, 0), bevel=.010); self.box((length + .56, .16, .10), mat, at=(.06, y - .02, 0), bevel=.010); [self.box((.12, -y + .10, .08), mat, at=(x, y / 2, .004), bevel=.006) for x in (-e + .004, e + .114)]
            for x in (-e + .06, e + .09): self.box((.09, .20, drop - .19), mat, at=(x, 0, .09), bevel=.010, taper=(1, .7)); self.bearing((x, 0, drop), (1, 0, 0), max(.022, r * .22), .11)
            self.motor((.02, y - .02, .10 + .17), (1, 0, 0), .13, .34, .06, .17); g = length / 2 + .045; self.box((.10, .16, .10), mat, at=(g - .11, y - .02, .09), bevel=.006)
            q = lambda: self.rope_drum((0, 0, drop), (1, 0, 0), r, length, rope, gear=False, **k)
            if name:
                with self.moves(name, (0, 0, drop), (1, 0, 0), motion.turn(per_minute), bearing=.10): q(); self.pulley((g, 0, drop), (1, 0, 0), r * 1.5, .06)
            else: q(); self.pulley((g, 0, drop), (1, 0, 0), r * 1.5, .06)
            self.rod((.18, y - .02, .27), (g + .06, y - .02, .27), .022, "steel", n=10); self.pulley((g, y - .02, .27), (1, 0, 0), .07, .06); self.belt_drive((g, 0, drop), r * 1.5, (g, y - .02, .27), .07, (1, 0, 0), .045, turns=per_minute)

    # ---- buildings' parts ----
    def stairs(self, at, axis, rise, wide=.70, rail=(1, 1), mat="paint", **k):
        """Steps that climb along `axis` (level), each .18 high and .25 deep, between two stringers. at: middle of the foot of the first step, on the floor. Returns the middle of the top edge. rail: hand rail right and left."""
        n = max(1, round(rise / .18)); h = rise / n; d = .25; go = n * d
        with self.face(at, (0, 0, 1), axis):                                                                                            # x right, y the way up the stairs, z up
            for i in range(n - 1): self.box((wide + .016, d + .02, .024), "steel", at=(0, (i + .5) * d, (i + 1) * h - .024), bevel=.003)
            for s in (-1, 1):
                self.bar((s * (wide / 2 + .012), .04, h * .3 + .06 * h / d), (s * (wide / 2 + .012), go - d, rise - h * .7 - .02), .22, .016, mat, up=(1, 0, 0), **k); self.box((.05, .12, .10), mat, at=(s * (wide / 2 + .012), .02, 0), bevel=.004)
                if rail[0 if s > 0 else 1]:
                    x = s * (wide / 2 + .012); m = max(1, round(go / 1.3)); foot = lambda t: Vector((x, t * (go - d), h + t * (rise - h)))
                    for i in range(m + 1): self.rod(foot(i / m) - Z * .14, foot(i / m) + Z * 1.0, .017, mat, n=8)
                    self.rod(foot(0) + Z * 1.0, foot(1) + Z * 1.0, .020, mat, n=8); self.rod(foot(0) + Z * .52, foot(1) + Z * .52, .014, mat, n=8)
        a = Vector(axis).normalized(); return Vector(at) + a * (go - d) + Z * rise

    def roof(self, a, b, up, mat="zinc", frame="paint", seam=.45, **k):
        """One slope of a sheet roof with standing seams on purlins. a, b: its eaves, from left to right as you look at the slope from outside; up: the way from the eaves to the ridge.
        Under it, rafters along `up` at .10 from each end and at most 2.6 apart; their middle lies .138 below the sheet: posts end there."""
        a, b, up = Vector(a), Vector(b), Vector(up); L = (b - a).length; d = (b - a) / L; n = d.cross(up).normalized(); H = up.length; u = up / H; rot = Matrix((d, u, n)).transposed(); m = max(1, round(L / seam))
        self.box((L, H, .012), mat, at=(a + b) / 2 + up / 2, rot=rot, bevel=0, **k)
        for i in range(m + 1): p = a + d * (.012 + (L - .024) * i / m); self.bar(p + n * .026 - u * .003, p + up + n * .026 + u * .003, .036, .020, mat, up=n.cross(u), edge=.002, **k)
        c = max(1, round(H / .9))
        for i in range(c + 1): p = a + up * (.06 + (1 - .12 / H - .06) * i / c) - n * .045; self.beam(p + d * .02, p + d * (L - .02), .09, "L", frame, up=u, edge=0)
        c = max(1, round((L - .2) / 2.6))
        for i in range(c + 1): p = a + d * (.10 + (L - .20) * i / c) - n * .138; self.beam(p + up * .01, p + up * .99, .10, "O", frame, wide=.07, up=n, edge=0)
