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
        """A cast plate or block from a to b with any outline, (right, up) anticlockwise as seen from b, its edges rounded: frames, cheeks, brackets, jaws. extrude() is for rolled steel, whose edges are sharp.
        flange: how wide the raised border round it is; between the borders it is thinner, `web` of the whole."""
        a, b = Vector(a), Vector(b); L = (b - a).length; e = min(edge * self.style.edge, L * .3); P = [Vector(p) for p in outline]; n = len(P); E = [(P[(i + 1) % n] - P[i]).normalized() for i in range(n)]
        N = [Vector((-E[i - 1].y - E[i].y, E[i - 1].x + E[i].x)) / max(.25, 1 + E[i - 1].dot(E[i])) for i in range(n)]; s = L * (1 - web) / 2; q = .006
        line = [(e, 0), (0, e), (0, L - e), (e, L)] if not flange else [(flange, s), (flange, q), (flange - q, 0), (e, 0), (0, e), (0, L - e), (e, L), (flange - q, L), (flange, L - q), (flange, L - s)]; m = len(line) - 1
        self.add([(*(P[i] + N[i] * d), z) for d, z in line for i in range(n)], [[j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i] for j in range(m) for i in range(n)] + [list(range(n))[::-1], list(range(m * n, m * n + n))], mat, m=Matrix.Translation(a) @ onto(b - a, up).to_4x4(), **k)

    # ---- fire and steam ----
    def flue(self, at, r, height, mat="paint", rings=None, cap=True, heat=.30, **k):
        """An upright round flue of riveted lengths with a collar at its foot and a cap on legs. at: where it stands. heat: at its foot; it falls off upwards."""
        at = Vector(at); n = rings or max(1, round(height / .55)); s = height / n; warm = lambda p: heat * max(0, 1 - (p.z - .02) / (height * .7)); N = max(14, min(32, round(r * 130)))
        self.lathe([(r + .004, 0), (r * 1.45, 0), (r * 1.45, .018), (r * 1.12, .040), (r + .004, .046)], "cast_iron", at=at, n=N, cap=False, heat=heat, **k); [self.bolt(at + Vector((math.cos(a) * r * 1.28, math.sin(a) * r * 1.28, .018)), Z, .011) for a in [(i + .5) * tau / 6 for i in range(6)]]
        for i in range(n): self.lathe([(r - .012, i * s), (r + .005 * (i % 2), i * s), (r + .005 * (i % 2), (i + 1) * s), (r - .012, (i + 1) * s)], mat, at=at, n=N, closed=True, heat=heat * max(0, 1 - (i + .5) / n * 1.3), **k); i and self.lathe([(r, i * s - .022), (r + .014, i * s - .020), (r + .014, i * s + .020), (r, i * s + .022)], mat, at=at, n=N, cap=False, **k)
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
    def switch_post(self, at, axis=(0, -1, 0), name="power", high=1.42, way="in", mat="paint", board=(.26, .36), post=True, wire=True, **k):
        """Where a person switches a machine on: a post with a small slate board (gauge, two lamps, knife switch) and an insulator on top for the wire. at: middle of its foot on the floor; axis: the way its board looks.
        high: where the board's middle is. post=False: at is the middle of the board's back, on something else. Returns the wire's tip."""
        at, a = Vector(at), Vector(axis).normalized(); w, h = board; top = at + Z * (high + h * .5 + .12) if post else at + Z * (h * .5 + .05); mid = at + Z * high + a * .034 if post else at
        if post: self.foot(at, .16); self.beam(at + Z * .045, top, .065, "O", mat, up=a); self.box((.10, .10, .014), mat, at=top - Z * .004, bevel=.004)
        elif wire: self.box((.10, .10, .014), mat, at=top - a * .0 - Z * .004, bevel=.004); self.box((.05, .02, .12), mat, at=top - Z * .11, bevel=.003)
        with self.face(mid, a):
            self.box((w + .04, h + .04, .045), mat, bevel=.008, **k); self.box((w, h, .012), "slate", at=(0, 0, .043), bevel=.003); [self.bolt((sx * (w / 2 - .022), sy * (h / 2 - .022), .055), (0, 0, 1), .008, "brass") for sx in (-1, 1) for sy in (-1, 1)]
            self.gauge((-w * .17, h * .24, .055), (0, 0, 1), w * .22); [self.lamp((w * .28, h * (.32 - i * .19), .055), (0, 0, 1), .016) for i in (0, 1)]
            for s in (-1, 1): [self.box((.020, .026, .022), "copper", at=(s * w * .15, y, .055), bevel=.002) for y in (-h * .07, -h * .33)]; self.bar((s * w * .15, -h * .33, .072), (s * w * .15, h * .02, .100), .016, .005, "copper", up=(1, 0, 0))
            self.box((w * .42, .020, .016), "timber", at=(0, h * .01, .092), bevel=.003); self.rod((0, h * .01, .100), (0, h * .05, .160), .009, "timber", n=8)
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
            self.rod((.18, y - .02, .27), (g + .06, y - .02, .27), .022, "steel", n=10); self.pulley((g, y - .02, .27), (1, 0, 0), .07, .06); self.belt_drive((g, 0, drop), r * 1.5, (g, y - .02, .27), .07, (1, 0, 0), .045)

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
        for i in range(m + 1): p = a + d * (.012 + (L - .024) * i / m); self.bar(p + n * .026, p + up + n * .026, .036, .020, mat, up=n.cross(u), edge=.002, **k)
        c = max(1, round(H / .9))
        for i in range(c + 1): p = a + up * (.06 + (1 - .12 / H - .06) * i / c) - n * .045; self.beam(p + d * .02, p + d * (L - .02), .09, "L", frame, up=u, edge=0)
        c = max(1, round((L - .2) / 2.6))
        for i in range(c + 1): p = a + d * (.10 + (L - .20) * i / c) - n * .138; self.beam(p + up * .01, p + up * .99, .10, "O", frame, wide=.07, up=n, edge=0)
