"""The parts all machines share, so the same thing looks the same everywhere. Each is a method of Kit (kit/parts.py): k.motor(...), k.lift(...).

Metres. `at` is the middle of a part unless it says otherwise, `axis` a direction. Everything can be made inside k.place(...), k.on(side, along) or k.face(at, axis),
which move and turn it with its ports and pivots. Pictures of all of them: make.py -- kit_parts front,back"""
import math
import bmesh
from contextlib import contextmanager
from mathutils import Matrix, Vector
from . import motion

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
tau = math.tau

def onto(axis, up=None):
    """A rotation that takes z onto `axis` and y as near to `up` as it goes. Seen from where the axis points to, x is then to the right."""
    a = Vector(axis).normalized(); u = Vector(up) if up is not None else Z
    if abs(a.dot(u.normalized())) > .999: u = Y if abs(a.y) < .9 else Z
    u = (u - a * u.dot(a)).normalized(); return Matrix((u.cross(a), u, a)).transposed()

def cut(outline, c):
    """Cuts the outer corners of a closed outline (anticlockwise) by c."""
    out, n = [], len(outline)
    for i in range(n):
        a, b, d = (Vector((*outline[j % n], 0)) for j in (i - 1, i, i + 1))
        if c <= 0 or (b - a).cross(d - b).z <= 1e-9: out.append((b.x, b.y)); continue
        for e in (a - b, d - b): q = b + e.normalized() * min(c, e.length * .4); out.append((q.x, q.y))
    return out

def ring(n, r, a0=0.0): return [(r * math.cos(a0 + i * tau / n), r * math.sin(a0 + i * tau / n)) for i in range(n)]

class Shared:
    @contextmanager
    def face(self, at, axis, up=None):
        """The space of something fixed to a surface at `at` that looks along `axis`: x to the right, y up, z out towards whoever looks at it."""
        with self.place(at, rot=onto(axis, up)): yield

    # ---- shapes ----
    def extrude(self, outline, a, b, mat, up=None, edge=.003, **k):
        """A bar from a to b whose cut is `outline`: points (right, up), anticlockwise as seen from b."""
        a, b = Vector(a), Vector(b); L = (b - a).length; p = cut(outline, edge * self.style.edge); n = len(p)
        self.add([(x, y, 0) for x, y in p] + [(x, y, L) for x, y in p], [[i, (i + 1) % n, n + (i + 1) % n, n + i] for i in range(n)] + [list(range(n))[::-1], list(range(n, 2 * n))], mat, m=Matrix.Translation(a) @ onto(b - a, up).to_4x4(), **k)

    def beam(self, a, b, size=.12, kind="I", mat="paint", wide=None, up=None, **k):
        """A rolled profile from a to b, its ends cut square. kind: I, U (open to its right), L, T, O (square tube). size: its height, along `up`; wide: its width, if not the usual: .75 of the height for I, .5 for U, .9 for T, the same for L and O."""
        h, w = size / 2, (wide or size * {"I": .75, "U": .5, "L": 1, "T": .9, "O": 1}[kind]) / 2; t = max(.008, size * .10)
        self.extrude({"I": [(-w, -h), (w, -h), (w, t - h), (t / 2, t - h), (t / 2, h - t), (w, h - t), (w, h), (-w, h), (-w, h - t), (-t / 2, h - t), (-t / 2, t - h), (-w, t - h)],
            "U": [(-w, -h), (w, -h), (w, t - h), (t - w, t - h), (t - w, h - t), (w, h - t), (w, h), (-w, h)], "L": [(-w, -h), (w, -h), (w, t - h), (t - w, t - h), (t - w, h), (-w, h)],
            "T": [(-t / 2, -h), (t / 2, -h), (t / 2, h - t), (w, h - t), (w, h), (-w, h), (-w, h - t), (-t / 2, h - t)], "O": [(-w, -h), (w, -h), (w, h), (-w, h)]}[kind], a, b, mat, up, **k)

    def bar(self, a, b, wide, thick, mat="paint", up=None, **k):
        """A flat bar from a to b; its flat side looks along `up`."""
        self.extrude([(-wide / 2, -thick / 2), (wide / 2, -thick / 2), (wide / 2, thick / 2), (-wide / 2, thick / 2)], a, b, mat, up, **k)

    def band(self, points, wide, high, mat="paint", edge=.003, **k):
        """A bar bent along points that lie level, its corners mitred: cheeks, guides, rims. The points are its middle; wide: across, high: upright."""
        P = [Vector(p) for p in points]; n = len(P); N = [Z.cross(q - p).normalized() for p, q in zip(P, P[1:])]; M = [N[0]] + [(p + q) / max(.3, 1 + p.dot(q)) for p, q in zip(N, N[1:])] + [N[-1]]; c = cut([(-wide / 2, -high / 2), (wide / 2, -high / 2), (wide / 2, high / 2), (-wide / 2, high / 2)], edge * self.style.edge); m = len(c)
        self.add([p + s * x + Z * z for p, s in zip(P, M) for x, z in c], [[i * m + j, i * m + (j + 1) % m, (i + 1) * m + (j + 1) % m, (i + 1) * m + j] for i in range(n - 1) for j in range(m)] + [list(range(m))[::-1], [(n - 1) * m + j for j in range(m)]], mat, **k)

    def screw(self, a, b, r, pitch=.05, mat="steel", n=12, **k):
        """A rod with a real thread."""
        a, b = Vector(a), Vector(b); L = (b - a).length; m = max(2, round((L - pitch) / pitch * n)); d = min(pitch * .32, r * .3); vs, fs = [], []
        for i in range(m + 1):
            t, e = i * tau / n, pitch * .5; z = e + (L - pitch) * i / m
            for rr, dz in ((r - d, -e), (r - d, -e * .45), (r, -e * .15), (r, e * .15), (r - d, e * .45)): vs.append((rr * math.cos(t), rr * math.sin(t), z + dz))
            if i: fs += [[5 * (i - 1) + q, 5 * i + q, 5 * i + q + 1, 5 * (i - 1) + q + 1] for q in range(4)]
        rot = onto(b - a); self.add(vs, fs, mat, m=Matrix.Translation(a) @ rot.to_4x4(), smooth=False, **k); self.rod(a, b, r - d + .001, mat, n=n, **k)

    def coarse_screw(self, a, b, r, lead, starts=4, deep=None, mat="steel", n=11, **k):
        """The screw of a press or a sluice: `starts` ridges side by side, so steep that a wheel's swing drives it. Right-handed. lead: metres it goes in one turn; motion.screw(metres, 360 * metres / lead, ...) moves it, about an axis that points from a to b."""
        a, b = Vector(a), Vector(b); L = (b - a).length; deep = deep or r * .19; m = max(2, round(L / lead * n)); ring_ = [(r - deep * (1 - q), (j + e) / starts) for j in range(starts) for e, q in ((-.32, 0), (-.23, 1), (.23, 1), (.32, 0))]; c = len(ring_)
        self.add([(q * math.cos(tau * (e + L * i / m / lead)), q * math.sin(tau * (e + L * i / m / lead)), L * i / m) for i in range(m + 1) for q, e in ring_], [[i * c + j, i * c + (j + 1) % c, (i + 1) * c + (j + 1) % c, (i + 1) * c + j] for i in range(m) for j in range(c)] + [list(range(c))[::-1], list(range(m * c, m * c + c))], mat, m=Matrix.Translation(a) @ onto(b - a).to_4x4(), smooth=True, **k)

    def spring(self, a, b, r, turns=6, wire=.008, mat="steel", **k):
        a, b = Vector(a), Vector(b); rot = onto(b - a); L = (b - a).length; self.pipe([a + rot @ Vector((r * math.cos(i * tau / 9), r * math.sin(i * tau / 9), L * i / (turns * 9))) for i in range(turns * 9 + 1)], wire, mat, n=5, bend=0, **k)

    def chain(self, points, link=.06, wire=.007, mat="steel", **k):
        """Links along the points, each a quarter turn from the last. Wire of 6 mm and more has round ends (120 triangles a link), thinner is simpler (48)."""
        P = [Vector(p) for p in points]; turn = 0; k.setdefault("loose", True); vs, fs = [], []; h, w = link / 2 - wire, link * .27; m = 5 if wire >= .006 else 4; fine = m == 5
        line = [(math.cos(t) * w, math.sin(t) * w + (h - w) * (1 if j < 6 else -1), math.cos(t), math.sin(t)) for j in range(12) for t in [(j // 6 + j % 6 / 5) * math.pi]] if fine else [(x, z, *Vector((x, z * .6)).normalized()) for x, z in ((w, -h * .55), (w, h * .55), (0, h), (-w, h * .55), (-w, -h * .55), (0, -h))]; n = len(line)
        for a, b in zip(P, P[1:]):
            c = max(1, round((b - a).length / (link * (.77 if fine else .72)))); s = (b - a) / c; rot = onto(s)
            for i in range(c):
                o = a + s * (i + .5); q = rot @ Matrix.Rotation(turn * math.pi / 2, 3, "Z"); turn += 1; f = len(vs)
                for x, z, u, v in line: vs += [o + q @ Vector((x + u * wire * math.cos(e * tau / m), wire * math.sin(e * tau / m), z + v * wire * math.cos(e * tau / m))) for e in range(m)]
                fs += [[f + j * m + e, f + (j + 1) % n * m + e, f + (j + 1) % n * m + (e + 1) % m, f + j * m + (e + 1) % m] for j in range(n) for e in range(m)]
        self.add(vs, fs, mat, smooth=True, **k)

    def bolts(self, a, b, n, axis, r=.013, mat="steel", **k):
        """n bolts in a row from a to b."""
        for i in range(n): self.bolt(Vector(a).lerp(Vector(b), i / (n - 1) if n > 1 else .5), axis, r, mat, **k)

    def rivet(self, at, axis, r=.011, mat="paint", **k):
        r *= self.style.bolt; self.lathe([(r, 0), (r * .72, r * .55), (0, r * .75)], mat, at=at, rot=onto(axis), n=6, cap=False, **{"back": False, **k})

    def rivets(self, a, b, axis, gap=.09, r=.011, mat="paint", **k):
        """A row of rivets from a to b, about `gap` apart."""
        a, b = Vector(a), Vector(b); n = max(1, round((b - a).length / gap)); [self.rivet(a.lerp(b, i / n), axis, r, mat, **k) for i in range(n + 1)]

    def plate(self, at, axis, wide, high, thick=.012, mat="paint", bolts=2, edge=.03, up=None, **k):
        """A plate screwed to a surface: bolts along each upright side."""
        with self.face(at, axis, up):
            self.box((wide, high, thick), mat, bevel=.004, **k)
            for s in (-1, 1): self.bolts((s * (wide / 2 - edge), -high / 2 + edge, thick), (s * (wide / 2 - edge), high / 2 - edge, thick), bolts, (0, 0, 1), .011)

    def drum(self, at, axis, r, length, mat="paint", ends=.12, rings=None, gap=.10, dish=True, **k):
        """A riveted shell: overlapping rings of plate, rivets along every seam, dished ends that stand out by `ends`. at: its middle; length: without the ends."""
        n = rings or max(1, round(length / .8)); N = max(20, min(44, round(r * 48))); s = length / n
        with self.face(at, axis):
            for i in range(n):
                R, z = r + (.010 if i % 2 else 0), -length / 2 + i * s; self.lathe([(R - .02, z), (R, z)] + ([(R, z + .03), (R, z + s - .03)] if n > 1 and not i % 2 else []) + [(R, z + s), (R - .02, z + s)], mat, n=N, cap=False, **k)      # two more loops on the smaller rings, so that the dirt under the larger one's edge stays there
            for i in range(n + 1):                                                                             # a row on the larger ring beside each seam
                z = -length / 2 + i * s; q = i if i < n and (i % 2 or i == 0) else i - 1; R = (r + (.010 if q % 2 else 0)) * (1 + math.cos(math.pi / N)) / 2 - .001; z += .035 if q == i else -.035; m = max(8, round(tau * R / gap))
                for j in range(m): a = j * tau / m; o = Vector((math.cos(a), math.sin(a), 0)); self.rivet(o * R + Z * z, o, .012, mat, **k)
            for e in (-1, 1):
                z = e * length / 2; R = r - .004; self.lathe([(R, z), (R, z + e * .03), (R * .93, z + e * ends * .55), (R * .6, z + e * ends * .9), (0, z + e * ends)] if dish else [(R, z), (R, z + e * .02), (R - .02, z + e * .03), (0, z + e * .03)], mat, n=N, cap=False, **k)

    def hopper(self, at, bottom, top, height, mat="steel", shift=(0, 0), thick=.012, **k):
        """A funnel of sheet with a rolled rim and angle iron riveted over its corners. at: middle of its lower opening; bottom, top: (wide, deep) inside; shift: how far the upper opening lies off the lower."""
        at = Vector(at); q = lambda s, d, z: [at + Vector((x * s[0] / 2 + d[0], y * s[1] / 2 + d[1], z)) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; B, T = q(bottom, (0, 0), 0), q(top, shift, height)
        for i in range(4):
            j = (i + 1) % 4; p = [B[i], B[j], T[j], T[i]]; out = (p[1] - p[0]).cross(p[3] - p[0]).normalized() * thick
            self.add(p + [v + out for v in p], [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], mat, **k); self.rod(T[i] + out * .5, T[j] + out * .5, thick * 1.5, mat, n=8, **k); q = thick * 1.7; self.lathe([(0, -q), (q * .8, -q * .6), (q, 0), (q * .8, q * .6), (0, q)], mat, at=T[i] + (T[i] - (T[0] + T[2]) / 2).normalized() * thick * .6, n=8, cap=False, **k)
            for e in (.2, .5, .8): self.bolt(B[i].lerp(B[j], e) + (p[3] - p[0]).normalized() * .05 + out, out, .012)
            for a, b, c in ((B[i], T[i], B[j]), (B[j], T[j], B[i])):                      # angle iron over the corner, riveted to both sheets
                d = (b - a).normalized(); v = c - a; v = (v - d * v.dot(d)).normalized(); w = min(.050, (B[j] - B[i]).length * .16); o = out.normalized(); f = lambda t, y, z: a + d * t + v * y + o * (thick + z); L = (b - a).length - thick * 1.4
                self.add([f(t, y, z) for t in (.004, L) for y, z in ((-thick * .9, 0), (w, 0), (w, .006), (-thick * .55, .006))], [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], mat, **k); self.rivets(f(.035, w * .58, .005), f(L - .03, w * .58, .005), out, .11, .010, mat, **k)

    # ---- what machines hold ----
    @staticmethod
    def _rock(r):
        """Eight corners and ten faces of a stone broken from the rock, about 1 each way from its middle: its top is turned against its bottom. r: a dice."""
        corners = [Vector((math.cos(t) * r(.90, 1.22), math.sin(t) * r(.90, 1.22), z * r(.62, 1.05))) for z in (-1, 1) for q in range(4) for t in [(q + .25 * z + r(-.16, .16)) * tau / 4]]
        return corners, [[3, 2, 1, 0], [4, 5, 6, 7]] + [f for q in range(4) for f in ([q, (q + 1) % 4, 4 + q], [(q + 1) % 4, 4 + (q + 1) % 4, 4 + q])]

    def lump(self, at, size, mat="ore", **k):
        """A stone broken from the rock, ten faces, no two alike. at: its middle."""
        f = self.dice("lump", at, size).uniform; k.setdefault("loose", True); s = Vector((f(.8, 1.15), f(.7, 1.0), f(.60, .90))) * size / 2; V, F = self._rock(f)
        self.add([(v.x * s.x, v.y * s.y, v.z * s.z) for v in V], F, mat, m=Matrix.Translation(at) @ (Matrix.Rotation(f(0, tau), 3, "Z") @ Matrix.Rotation(f(-.6, .6), 3, "X")).to_4x4(), **{"back": False, **k})

    def heap(self, at, rx, ry, height, mat="ore", n=60, size=(.04, .10), square=False, **k):
        """A mound of broken stone. at: middle of its foot; rx, ry: half its size; square: fills a box instead of a round. n: loose stones on it, `size` metres. For a bed between slanting walls see rubble()."""
        at = Vector(at); top = lambda x, y: height * (1 - (max(abs(x), abs(y)) if square else min(1, math.hypot(x, y))) ** 1.7); m = [max(5, min(15, round(2 * q / (sum(size) * .60)))) for q in (rx, ry)]
        def spot(u, v, h):
            x, y = 2 * u - 1, 2 * v - 1
            if not square: q = max(abs(x), abs(y)) / (math.hypot(x, y) or 1); x, y = x * q, y * q                                          # a square grid pulled into a round one
            return at + Vector((x * rx, y * ry, h))
        def rise(u, v): p = spot(u, v, 0) - at; return top(p.x / rx, p.y / ry) * .95
        self.rubble(spot, rise, m, size, round(n * .4), mat, min(size[1] * .25, height * .25), **k)

    def rubble(self, spot, rise, grid=(10, 10), size=(.04, .10), stones=16, mat="ore", rough=.018, broken=False, **k):
        """A bed of broken stone on any floor: single stones with sharp corners, no two alike, dark gaps between them. spot(u, v, h): the place at u, v (0 to 1 each) and h above the floor; rise(u, v): how high the bed lies there. No stone leaves the floor's edge.
        grid: how many stones lie side by side both ways (12 triangles each, less what nobody sees); stones: loose ones on top, `size` metres; rough: how much higher or lower than its neighbours a stone lies; broken: rock fresh from the rock face, ten faces a stone and every one of another shade, for ore that lies in the open."""
        nu, nv = grid; k.setdefault("loose", True); soot = k.pop("soot", .3); k.pop("tone", 0); place = spot; spot = lambda *q: Vector(place(*q)); r = self.dice("rubble", spot(0, 0, 0), spot(1, 1, 0), nu, nv).uniform; hold = lambda t: min(1, max(0, t)); inside = lambda t, n: min(1 - .003 * n, max(.003 * n, t))          # inside: no two corners of a stone on the same spot of the edge
        wide, deep = ((spot(*p, 0) - spot(*q, 0)).length for p, q in (((1, .5), (0, .5)), ((.5, 1), (.5, 0)))); d = min(wide / nu, deep / nv, .16)
        P = [spot(i / nu, j / nv, max(.001, rise(i / nu, j / nv) - d * .34 - rough * .3)) for i in range(nu + 1) for j in range(nv + 1)]                # what shows between the stones
        turned = (P[nv + 1] - P[0]).cross(P[1] - P[0]).dot(spot(.5, .5, 1) - spot(.5, .5, 0)) < 0; way = (lambda f: f[::-1]) if turned else (lambda f: f)
        rim = [i * (nv + 1) for i in range(nu + 1)] + [nu * (nv + 1) + j for j in range(1, nv + 1)] + [i * (nv + 1) + nv for i in range(nu - 1, -1, -1)] + list(range(nv - 1, 0, -1)); foot = len(P); P += [spot(c // (nv + 1) / nu, c % (nv + 1) / nv, 0) for c in rim]; q = len(rim)
        self.add(P, [way([c, c + nv + 1, c + nv + 2, c + 1]) for i in range(nu) for j in range(nv) for c in [i * (nv + 1) + j]] + [way([rim[i], foot + i, foot + (i + 1) % q, rim[(i + 1) % q]]) for i in range(q)], mat, soot=.80, tone=.0, back=False, **k)
        for i in range(nu):
            for j in range(nv):
                u, v = (i + .5 + r(-.26, .26)) / nu, (j + .5 + r(-.26, .26)) / nv; e = .3 / max(nu, nv); lu, lv = max(1e-4, (spot(hold(u + e), v, 0) - spot(hold(u - e), v, 0)).length / (hold(u + e) - hold(u - e))), max(1e-4, (spot(u, hold(v + e), 0) - spot(u, hold(v - e), 0)).length / (hold(v + e) - hold(v - e)))
                big = r(.80, 1.30); a, b, c = d * big * r(.62, .80), d * big * r(.44, .62), d * big * r(.34, .52); m = Matrix.Rotation(r(0, tau), 3, "Z") @ Matrix.Rotation(r(-.55, .55), 3, "X") @ Matrix.Rotation(r(-.4, .4), 3, "Y"); top = rise(u, v) + r(-1, .6) * rough - c * .35; vs = []
                for z in (-1, 1):
                    for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1)): w = m @ Vector((x * a * r(.55, 1.08), y * b * r(.50, 1.08), z * c * r(.60, 1.10))); vs.append(spot(hold(u + max(-.95 / nu, min(.95 / nu, w.x / lu))), hold(v + max(-.95 / nv, min(.95 / nv, w.y / lv))), max(.001, top + w.z)))
                if not broken: self.add(vs, [way(f) for f in ([3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7])], mat, soot=soot, back=False, **k)
                else: vs = [spot(inside(u + max(-.95 / nu, min(.95 / nu, w.x / lu)), q + 2 + 2 * z), inside(v + max(-.95 / nv, min(.95 / nv, w.y / lv)), 5 - q + z), max(.001, top + w.z)) for z in (-1, 1) for q in range(4) for t in [(q + .25 * z + r(-.16, .16)) * tau / 4] for w in [m @ Vector((math.cos(t) * a * r(.85, 1.40), math.sin(t) * b * r(.95, 1.55), z * c * r(.50, 1.25)))]]; self.add(vs, [way(f) for f in [[3, 2, 1, 0], [4, 5, 6, 7]] + [f for q in range(4) for f in ([q, (q + 1) % 4, 4 + q], [(q + 1) % 4, 4 + (q + 1) % 4, 4 + q])]], mat, soot=min(1, max(0, (soot if not callable(soot) else .3) + r(-.35, .5))), back=False, **k)      # its top is turned against its bottom
        for i in range(stones): s = r(*size); u, v = (r(min(.5, s / d), max(.5, 1 - s / d)) for d in (wide, deep)); self.lump(spot(u, v, rise(u, v) - rough * .3 + s * .06), s, mat, **k)          # their own size away from the walls

    def ember(self, at, size, hot, mat="dark", fine=1, rough=.16, turn=None, wild=.07, crust=(), broken=False, **k):
        """A glowing lump, coal or iron. Every face has a heat of its own: what is white-hot keeps its edges. Dents are hotter, what looks up is cooler. size: three numbers; hot: how hot, a number or a function of the place, .57 to .85;
        fine: 1 for 20 faces, 2 for 80; wild: how much the faces differ; crust: pairs of a direction and how much cooler the side is that looks there; broken: sharp and angular as coke or slag, ten faces."""
        b = bmesh.new(); r = self.dice("ember", at, size).uniform
        if broken: V, F = self._rock(r); V = [b.verts.new(v / 2) for v in V]; [b.faces.new([V[i] for i in t]) for f in F for t in ([f] if len(f) == 3 else [f[:3], [f[0], *f[2:]]])]
        else: bmesh.ops.create_icosphere(b, subdivisions=fine, radius=.5)
        m = turn or Matrix.Rotation(r(0, tau), 3, "Z") @ Matrix.Rotation(r(-.6, .6), 3, "X"); w = {v: 1 if broken else r(1 - rough, 1 + rough * .7) for v in b.verts}; vs, hs = [], []
        for v in b.verts: v.co = Vector(at) + m @ Vector([c * s * w[v] for c, s in zip(v.co, size)])
        b.normal_update(); warm = hot if callable(hot) else lambda p: hot
        for f in b.faces: e = r(-wild, wild) - sum(c * min(1, max(0, f.normal.dot(p) - .7) * 6) for p, c in crust); vs += [v.co.copy() for v in f.verts]; hs += [min(1, max(.2, warm(v.co) + .8 * (1 - w[v]) - .08 * f.normal.z + e)) for v in f.verts]
        b.free(); each = iter(hs); self.add(vs, [[i, i + 1, i + 2] for i in range(0, len(vs), 3)], mat, heat=lambda p: next(each), loose=True, back=False, **{"frost": .1, **k})

    def coal(self, at, size, hot, top=.24, mat="scale", **k):
        """A coal that has burnt for a while: worn round, 80 triangles, for a fire one stands close to. At its foot it is as hot as `hot`, a number or a function of the place; upwards it goes over into a crust, `top`. size: three numbers. A bed of ember() is rougher and costs a third."""
        b = bmesh.new(); r = self.dice("coal", at, size).uniform; bmesh.ops.create_icosphere(b, subdivisions=2, radius=.5); at = Vector(at); m = Matrix.Rotation(r(0, tau), 3, "Z") @ Matrix.Rotation(r(-.4, .4), 3, "X"); warm = hot if callable(hot) else lambda p: hot
        dents = [(Vector((r(-1, 1), r(-1, 1), r(-1, 1))).normalized(), r(-.34, .18)) for _ in range(7)]; vs = [at + m @ Vector([c * s * (1 + sum(h * max(0, v.co.normalized().dot(d)) ** 3 for d, h in dents)) for c, s in zip(v.co, size)]) for v in b.verts]; lo, hi = min(p.z for p in vs), max(p.z for p in vs)
        hs = [warm(p) + (min(top, warm(p)) - warm(p)) * min(1, max(0, ((p.z - lo) / (hi - lo) + r(-.05, .05) - .20) / .55)) ** .8 for p in vs]; fs = [[v.index for v in f.verts] for f in b.faces]; b.free(); each = iter(hs); self.add(vs, fs, mat, heat=lambda p: next(each), smooth=True, loose=True, back=False, **{"frost": .1, **k})

    def billet(self, a, b, r, hot=1.0, mat="timber", sides=9, plates=4, gap=.0045, **k):
        """A log in the fire: charred, its skin cracked into plates along the grain, and in the cracks it glows, most on its underside. a, b: the middles of its ends; r: its radius; hot: how hot the deepest cracks are. About 600 triangles, less what nobody sees."""
        a, b = Vector(a), Vector(b); L = (b - a).length; d = (b - a) / L; e = d.cross(Z).normalized(); f = e.cross(d); w = self.dice("billet", a, b).uniform; k = {"frost": .1, "loose": True, **k}; way = lambda t: e * math.cos(t) + f * math.sin(t); bent = [w(.88, 1.10) for _ in range(sides)]; n = sides * 2
        wave = [(w(60, 110), w(0, tau), w(.10, .24)) for _ in range(sides)]; line = lambda i, x: (i + wave[i % sides][2] * math.sin(wave[i % sides][0] * x + wave[i % sides][1])) / sides; under = lambda p: .5 - .5 * (p - a - d * (p - a).dot(d)).normalized().dot(f)          # line: where a crack runs along it, in turns; under: 0 on its back, 1 below
        self.add([a + d * x + way(tau * i / n) * r * .88 * bent[i // 2] for x in (.004, L - .004) for i in range(n)], [[n + i, n + (i + 1) % n, (i + 1) % n, i] for i in range(n)] + [list(range(n)), list(range(n, 2 * n))[::-1]], "dark", heat=lambda p: hot * (.52 + .48 * under(p)), smooth=True, tone=0, back=False, **k)
        for x, s in ((-.001, 1), (L + .001, -1)):                                                                           # its ends: black too, with a ring of a crack
            for q0, q1 in ((0, .44), (.52, .84)): c = [a + d * x + way(tau * i / n) * r * q * bent[i // 2] for q in (q0, q1) for i in range(n)]; self.add([*c[n:], c[0]] if not q0 else c, [[i, (i + 1) % n, n][::s] for i in range(n)] if not q0 else [[i, n + i, n + (i + 1) % n, (i + 1) % n][::s] for i in range(n)], mat, heat=w(.24, .32), soot=.80, back=False, **k)
        for i in range(sides):
            cut_ = [0] + [(j + .5 * (i % 2) + w(-.34, .34)) / plates * L for j in range(1 - i % 2, plates)] + [L]
            for x0, x1 in zip(cut_, cut_[1:]):
                if x1 - x0 < .012: continue
                x0, x1, g, h = x0 + gap / 2 * (x0 > 0), x1 - gap / 2 * (x1 < L), gap * w(.6, 1.2) / (tau * r) / 2, w(.95, 1.06); u, v, s, t = line(i, x0) + g, line(i, x1) + g, line(i + 1, x1) - g + (i + 1 == sides), line(i + 1, x0) - g + (i + 1 == sides); u, v = line(i, x0) + g, line(i, x1) + g
                if i + 1 == sides: s, t = 1 + line(0, x1) - g, 1 + line(0, x0) - g
                vs = [a + d * x + way(tau * q) * r * c * bent[i] for c in (.86, h) for x, q in ((x0 + w(0, .004), u), (x1 - w(0, .004), v), (x1, (v + s) / 2), (x1 - w(0, .004), s), (x0 + w(0, .004), t), (x0, (u + t) / 2))]; o = w(-.04, .04)
                self.add(vs, [[6, 7, 8, 11], [11, 8, 9, 10]] + [[q, (q + 1) % 6, 6 + (q + 1) % 6, 6 + q] for q in range(6)], mat, heat=lambda p, o=o, lim=r * .90 * bent[i]: .22 + .40 * hot * under(p) ** 1.6 + o if (p - a - d * (p - a).dot(d)).length > lim else hot * (.40 + .5 * under(p)), soot=.82, back=False, **k)

    def embers(self, spot, rise, grid=(6, 4), size=None, hot=.84, mat="dark", **k):
        """A bed of glowing coals on any floor. Some are black where they stand out of the bed, some dull red, a few bright; below and between them it glows. spot, rise and grid as in rubble(); size: of a coal, else as large as the grid asks for; hot: how hot the brightest are, a number or a function of the place. About 25 triangles a coal."""
        nu, nv = grid; r = self.dice("embers", Vector(spot(0, 0, 0)), Vector(spot(1, 1, 0)), nu, nv).uniform; k = {"frost": .1, **k}; place = lambda u, v, h: Vector(spot(u, v, h)); warm = hot if callable(hot) else lambda p: hot; up = (place(.5, .5, 1) - place(.5, .5, 0)).normalized()
        size = size or 1.25 * math.sqrt((place(1, .5, 0) - place(0, .5, 0)).length * (place(.5, 1, 0) - place(.5, 0, 0)).length / nu / nv); edge = lambda t: 1 - .5 * max(0, abs(2 * t - 1) - .7) / .3
        self.rubble(spot, lambda u, v: max(.002, rise(u, v) * edge(u) * edge(v) - size * .26), (nu, nv), (.01, .02), 0, mat, size * .05, heat=lambda p: max(.34, min(.60, warm(p) * .74)) * r(.80, 1), **k)
        for i in range(nu):
            for j in range(nv):
                u, v = (i + .5 + r(-.25, .25)) / nu, (j + .5 + r(-.25, .25)) / nv; q, t = size * r(.72, 1.35), r(0, 1); t = (13 if t < .42 else 8 if t < .78 else 4) * .08 / size; c = place(u, v, max(size * .2, rise(u, v) + size * r(-.22, .06))); a = warm(c) * r(.88, 1)
                self.ember(c, (q * r(.95, 1.25), q * r(.8, 1.05), q * r(.65, .95)), lambda p, a=a, c=c, t=t: max(.24, a - t * max(0, (p - c).dot(up) + size * .07)), mat, **k)

    # ---- masonry ----
    def brick_round(self, at, line, thick=.10, course=.13, wide=.30, mat="firebrick", cuts=(), hole=None, joint=.017, odd=0, **k):
        """Courses of bricks round a vertical axis, bent to it. line: their outside, (radius, height) from the bottom up; bricks lean with it, so a dome or a stack works too. wide, course: how large a brick is, before the style makes it larger.
        cuts: openings, each (direction in degrees, half its width, height where its round top begins; 9 if it has none in this wall): the bricks are cut along them, an arch goes there. hole(angle, height) -> True where whole bricks are left out.
        joint: how deep the bevels are. The bricks touch behind them, so no light gets through; there is no mortar. odd: 1 if the first course is to lie like the second of the wall below."""
        at = Vector(at); P = [Vector(p) for p in line]; D = [0.0]
        for p, q in zip(P, P[1:]): D.append(D[-1] + (q - p).length)
        rows = max(1, round(D[-1] / (course * self.style.brick))); foot = min(p.y for p in P); rough = self.dice("bricks", at, P[0], P[-1]).uniform; way = lambda deg: Vector((math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0))
        def surf(t):
            """Radius, height and the way the wall looks (outwards, up), t of its length from the foot."""
            s = t * D[-1]; i = next((i for i in range(1, len(D)) if s <= D[i] + 1e-9), len(D) - 1); d = (P[i] - P[i - 1]).normalized(); p = P[i - 1] + d * (s - D[i - 1]); return max(.001, p.x), p.y, d.y, -d.x
        half = lambda p, w, zs: math.degrees(math.asin(min(.99, math.sqrt(max(0, w * w - max(0, p[1] - zs) ** 2)) / p[0])))
        for i in range(rows):
            lo, hi = surf(i / rows + 1e-6), surf((i + 1) / rows - 1e-6); h = min(.4, joint / max(1e-6, math.dist(lo[:2], hi[:2]))); r = max(.02, (lo[0] + hi[0]) / 2); n = max(5, round(tau * r / (wide * self.style.brick))); a = ((i + odd) % 2 - .5) * 180 / n
            holes = sorted((c, half(lo, w, zs), half(hi, w, zs)) for c, w, zs in cuts if lo[1] < zs + w)
            for a0, a1, b0, b1 in [(p[0] + p[1], q[0] - q[1] + e, p[0] + p[2], q[0] - q[2] + e) for p, q, e in zip(holes, holes[1:] + holes[:1], [0] * (len(holes) - 1) + [360])] or [(a, a + 360, a, a + 360)]:
                m = max(1, round(math.radians(a1 - a0) * r / (wide * self.style.brick))); cut_ = [0, *((j + .5) / m for j in range(m)), 1] if holes and (i + odd) % 2 else [j / m for j in range(m + 1)]
                for u, v in zip(cut_, cut_[1:]):
                    p0, p1 = a0 + (a1 - a0) * u, a0 + (a1 - a0) * v; q0, q1 = p0 if u else b0, p1 if v < 1 else b1
                    if hole and any(hole(math.radians(p0 + (p1 - p0) * e), (lo[1] + hi[1]) / 2) for e in (.08, .5, .92)): continue
                    f = rough(-.004, .004); e = min(.4, joint / max(1e-6, math.radians(p1 - p0) * lo[0])); s = max(1, round((p1 - p0) / 9)); vs, ids = [], []
                    for g, end in [(0, 1), *((e + (1 - 2 * e) * j / s, 0) for j in range(s + 1)), (1, 1)]:
                        ids.append([len(vs) + j for j in ((0, 0, 1, 1, 2, 3) if end else range(6))])
                        for o, w in ((-joint, -.04), (-joint, 1.04), (-thick, 1.04), (-thick, -.04)) if end else ((-joint, -.04), (f, h), (f, 1 - h), (-joint, 1.04), (-thick, 1.04), (-thick, -.04)):
                            R, z, nr, nz = surf(min(1, max(0, (i + w) / rows))); vs.append(at + way((p0 + (p1 - p0) * g) * (1 - w) + (q0 + (q1 - q0) * g) * w) * max(.001, R + nr * o) + Z * max(foot, z + nz * o))
                    self.add(vs, [[p[j], q[j], q[(j + 1) % 6], p[(j + 1) % 6]] for p, q in zip(ids, ids[1:]) for j in range(6)] + [[q[j] for j in (0, 2, 4, 5)] for q in (ids[0], ids[-1])], mat, smooth=True, **k)

    def brick_wall(self, a, b, height, thick=.14, course=.13, wide=.30, mat="firebrick", hole=None, joint=.010, **k):
        """A straight wall on the line from a to b (its outer face is to the right of that line), in running bond. hole(along, height above a) -> True where there shall be no brick."""
        a, b = Vector(a), Vector(b); d = (b - a).normalized(); L = (b - a).length; out = d.cross(Z); rot = Matrix((d, -out, Z)).transposed(); rows = max(1, round(height / (course * self.style.brick))); c = height / rows; n = max(1, round(L / (wide * self.style.brick))); w = L / n; f = self.dice("bricks", a, b).uniform; gaps = []
        for i in range(rows):
            x = 0.0; first = True
            while x < L - 1e-6:
                e = min(L, x + (w / 2 if first and i % 2 else w)); first = False; m = (x + e) / 2
                if L - e < w * .3: e = L; m = (x + e) / 2
                if not (hole and any(hole(m + q * (e - x) * .42, (i + .5) * c + g * c) for q in (-1, 0, 1) for g in (-.3, .3))): self.box((e - x - joint, thick, c - joint * .8), mat, at=a + d * m - out * (thick / 2 + f(-.003, .004)) + Z * (i * c + joint * .4), rot=rot, bevel=.011, **k)
                x = e
        for i in range(rows):                                                                                                              # mortar, a little behind the face, open where the hole is
            m = max(2, round(L / .12)); run = None
            for j in range(m + 1):
                solid = j < m and not (hole and hole((j + .5) * L / m, (i + .5) * c))
                if solid and run is None: run = j
                if not solid and run is not None:
                    self.box(((j - run) * L / m, thick * .7, c), "mortar", at=a + d * ((run + j) / 2 * L / m) - out * thick * .5 + Z * i * c, rot=rot, bevel=0, tone=.5, **{x: y for x, y in k.items() if x in ("heat", "frost", "soot")}); run = None

    def arch(self, at, axis, r, leg=.4, deep=.18, stone=.14, n=9, mat="stone", key=True, **k):
        """Wedge stones round an opening 2 r wide: upright sides `leg` high, a half circle on top. at: middle of the sill, on the front of the stones."""
        with self.face(at, axis):
            for i in range(n):
                t = math.pi * (i + .5) / n; big = key and i == n // 2; h = stone * (1.3 if big else 1); w0, w1 = (r * math.pi / n - .008), ((r + h) * math.pi / n - .008); o = Vector((math.cos(t), math.sin(t), 0)); s = Vector((-o.y, o.x, 0)); z = .03 if big else 0
                self.box((w0, deep + z, h), mat, at=o * r + Vector((0, leg, (z - deep) / 2)), rot=Matrix((s, o.cross(s), o)).transposed(), bevel=.010, taper=(w1 / w0, 1), **k)
            m = max(1, round(leg / .2)); cool = {x: y for x, y in k.items() if x in ("frost", "soot")}; h = k.get("heat", 0); cool["heat"] = (lambda p: .4 * h(p)) if callable(h) else .4 * h; half = [(r + .012, .012 - deep), (r + stone - .012, .012 - deep), (r + stone - .012, -.012), (r + .012, -.012)]
            self.lathe(half, "mortar", at=(0, leg, 0), n=16, a0=0, a1=math.pi, closed=True, tone=.5, **cool)
            for q in (-1, 1):
                self.box((stone - .028, leg + .01, deep - .028), "mortar", at=(q * (r + stone / 2), (leg + .01) / 2, .014 - deep), bevel=0, tone=.5, **cool)
                for i in range(m): e = .004 if i else 0; self.box((stone, leg / m - .004 - e, deep), mat, at=(q * (r + stone / 2), (i + .5) * leg / m + (e - .004) / 2, -deep), bevel=.012, **k)

    # ---- drives ----
    def flywheel(self, at, axis, r, width=.12, spokes=6, mat="trim", hub=None, rim=.10, turned=.2, **k):
        """A cast wheel with a heavy rim. Its spokes show that it turns."""
        h = hub or max(.045, r * .2); R = r - rim; w = width / 2
        with self.face(at, axis):
            self.lathe([(R, -w), (r - .012, -w), (r, .012 - w), (r, w - .012), (r - .012, w), (R, w), (R - .015, w - .02), (R - .015, .02 - w)], mat, n=max(24, min(48, round(r * 90))), closed=True, **k); self.lathe([(0, -w * 1.25), (h - .01, -w * 1.25), (h, .01 - w * 1.25), (h, w * 1.25 - .01), (h - .01, w * 1.25), (0, w * 1.25)], mat, n=20, cap=False, **k)
            for i in range(spokes): a = turned + i * tau / spokes; o = Vector((math.cos(a), math.sin(a), 0)); q = o.cross(Z); b, c = max(.03, r * .17) / 2, width * .21; self.loft([[o * u + q * (b * g * x) + Z * (c * f * z) for x, z in ((1, .5), (.62, 1), (-.62, 1), (-1, .5), (-1, -.5), (-.62, -1), (.62, -1), (1, -.5))] for u, g, f in ((h - .012, 1.35, 1.25), (h + (R - h) * .14, 1, 1), (h + (R - h) * .86, .72, .85), (R - .004, 1.05, 1.1))], mat, **k)

    def pulley(self, at, axis, r, width=.09, mat="trim", **k):
        """For a flat belt: a crowned rim; above .09 m with holes that show it turns."""
        w = width / 2
        with self.face(at, axis):
            if r < .09: self.lathe([(0, -w), (r * .94, -w), (r, 0), (r * .94, w), (0, w)], mat, n=20, cap=False, **k); [self.bolt((math.cos(a) * r * .55, math.sin(a) * r * .55, e * w), (0, 0, e), .010) for a in (0, tau / 3, 2 * tau / 3) for e in (-1, 1)]; return
            self.lathe([(r * .86, -w), (r * .97, -w), (r, 0), (r * .97, w), (r * .86, w)], mat, n=max(20, min(40, round(r * 100))), closed=True, **k); self.lathe([(0, -w * 1.1), (r * .3, -w * 1.1), (r * .3, w * 1.1), (0, w * 1.1)], mat, n=16, cap=False, **k)
            for i in range(4): a = i * tau / 4 + .3; o = Vector((math.cos(a), math.sin(a), 0)); self.box((width * .3, r * .22, r * .62), mat, at=o * r * .27, rot=Matrix((Z, o.cross(Z), o)).transposed(), bevel=.006, **k)

    def gear(self, at, axis, r, width=.07, teeth=None, mat="cast_iron", hub=None, turned=0.0, **k):
        """r: middle of the teeth. Two gears mesh when their distance is the sum of their r and `teeth` goes with r (the default does)."""
        n = teeth or max(10, round(r * 110)); p = math.pi * r / n; w = width / 2; pts = []
        for i in range(n): c = turned + i * tau / n; pts += [((r + q) * math.cos(c + e), (r + q) * math.sin(c + e)) for q, e in ((-p * .62, -tau / n * .32), (p * .55, -tau / n * .14), (p * .55, tau / n * .14), (-p * .62, tau / n * .32))]
        with self.face(at, axis):
            self.extrude(pts, (0, 0, -w), (0, 0, w), mat, up=Y, edge=0, **k); h = hub or r * .32; self.lathe([(0, -w * 1.5), (h, -w * 1.5), (h, w * 1.5), (0, w * 1.5)], mat, n=16, cap=False, **k)
            for i in range(4 if r > .10 else 0): a = turned + i * tau / 4; [self.lathe([(0, e * (w + .003)), (r * .17, e * (w + .003))], "dark", at=(math.cos(a) * r * .6, math.sin(a) * r * .6, 0), n=12, cap=False) for e in (-1, 1)]

    def belt_drive(self, a, ra, b, rb, axis, width=.07, mat="belt", thick=.009, turns=60, **k):
        """A flat belt round two wheels at a and b. axis, turns: as in the motion of the wheel at a (about the same axis, as often a minute), so that the belt goes with it. Its surface runs in the game: it needs no k.moves."""
        a, b, n = Vector(a), Vector(b), Vector(axis).normalized(); d = b - a; L = d.length; u = d / L; w = n.cross(u); q = math.asin(max(-1, min(1, (ra - rb) / L))); loop = []
        for c, r, s, e in ((a, ra, math.pi / 2 - q, 3 * math.pi / 2 + q), (b, rb, -math.pi / 2 + q, math.pi / 2 - q)):
            m = max(8, round(abs(e - s) * 7)); loop += [(c, (u * math.cos(s + (e - s) * i / m) + w * math.sin(s + (e - s) * i / m)), r) for i in range(m + 1)]
        vs, run, s, last = [], [], 0.0, None
        for c, o, r in loop + loop[:1]:
            p = c + o * r; s += (p - last).length if last else 0; last = p
            for h, x in ((0, -1), (0, 1), (thick, 1), (thick, -1)): vs.append(p + o * h + n * x * width / 2); run.append((s, tau * ra * turns / 60))
        m = len(loop); k.setdefault("loose", True); self.add(vs, [[i * 4 + e, (i + 1) * 4 + e, (i + 1) * 4 + (e + 1) % 4, i * 4 + (e + 1) % 4] for i in range(m) for e in range(4)], mat, along=run, **k)

    def motor(self, at, axis, r=.15, length=.40, shaft=.10, drop=None, mat="paint", heat=.15, **k):
        """An electric motor as they were built before 1930: a smooth cast frame, open at both ends, where arms hold the bearing and the copper of the windings shows. In a draft, which plays later, a closed one with ribs. at: middle of its body; axis: the way its shaft points out;
        drop: how far below the shaft it stands (its feet are made to fit). Returns the tip of the shaft."""
        drop = drop or r * 1.25; b = length / 2; k = dict(k, heat=heat)
        with self.face(at, axis):
            if self.modern: self._ribs(r, b, mat, k)
            else:
                n, m = (22, 4) if r > .12 else (18, 3) if r > .085 else (14, 3); q = r * .76
                self.lathe([(q, -b * .77), (r * .92, -b * .79), (r * .92, -b * .58), (r, -b * .54), (r, b * .54), (r * .92, b * .58), (r * .92, b * .79), (q, b * .77)], mat, n=n, cap=False, **{**k, "back": False})
                for e in (-1, 1):
                    self.lathe([(q + .001, e * b * .772), (q, e * b * .46), (0, e * b * .46)][::e], "dark", n=n, cap=False, **{**k, "back": False}); self.lathe([(q, e * b * .62), (r * .50, e * b * .64), (r * .48, e * b * .455)][::e], "copper", n=12, cap=False, **{"soot": .45, **k, "back": False})
                    self.lathe([(r * .27, e * b * .455), (r * .25, e * b * .94), (r * .17, e * b), (0, e * b)][::e], mat, n=10, cap=False, **{**k, "back": False})
                    for i in range(m): a = tau * (i + .5) / m - math.pi / 2; self.box((r * .62, r * .17, b * .10), mat, at=(math.cos(a) * r * .53, math.sin(a) * r * .53, e * b * .715 - b * .05), rot=Matrix.Rotation(a, 3, "Z"), bevel=0, **k)
            self.box((r * .78, r * .40, b * .62), mat, at=(0, r * 1.08, -b * .31), bevel=.008, **k); self.box((r * 1.75, .022, b * 1.15), mat, at=(0, -drop + .011, -b * .575), bevel=.006, **k)
            for e in (-1, 1):
                self.box((r * .26, max(.02, drop - r * .62), b * .9), mat, at=(e * r * .62, -(drop + r * .62) / 2 + .005, -b * .45), bevel=.006, **k)
                for z in (-1, 1): self.bolt((e * r * .72, .022 - drop, z * b * .5), (0, 1, 0), .012)
            self.rod((0, 0, b * .9), (0, 0, b + shaft), r * .17, "steel", n=12)
        return Vector(at) + Vector(axis).normalized() * (b + shaft)

    def _ribs(self, r, b, mat, k):
        """The body of a closed motor with cooling ribs."""
        n = 18; s = tau / n
        self.extrude([(q * math.cos(i * s + e), q * math.sin(i * s + e)) for i in range(n) for q, e in ((r * .91, -s * .36), (r, -s * .16), (r, s * .16), (r * .91, s * .36))], (0, 0, -b * .62), (0, 0, b * .62), mat, up=Y, edge=0, **k)
        for e in (-1, 1): self.lathe([(0, e * b * .60), (r * .97, e * b * .60), (r * .97, e * b * .72), (r * .80, e * b * .90), (r * .40, e * b * .94), (r * .34, e * b), (0, e * b)], mat, n=22, cap=False, **k)
        for i in range(6): a = i * tau / 6 + .3; self.box((r * .13, r * .30, .004), "dark", at=(math.cos(a) * r * .62, math.sin(a) * r * .62, -b * .925), rot=Matrix.Rotation(a - math.pi / 2, 3, "Z"), bevel=0)

    def bearing(self, at, axis, r=.04, drop=.11, mat="cast_iron", oiler=True, **k):
        """A pillow block that carries a shaft of radius r. at: middle of the shaft; it stands on something `drop` below."""
        with self.face(at, axis):
            R, w = r * 1.75, r * 1.1; self.box((r * 5.6, .024, w * 2.3), mat, at=(0, .012 - drop, -w * 1.15), bevel=.005, **k); self.extrude([(-r * 2.0, .02 - drop), (r * 2.0, .02 - drop)] + [(R * math.cos(i * math.pi / 10), R * math.sin(i * math.pi / 10)) for i in range(11)], (0, 0, -w), (0, 0, w), mat, up=Y, edge=0, **k)
            for e in (-1, 1): self.bolt((e * r * 2.35, .024 - drop, 0), (0, 1, 0), .014)
            if oiler: self.oiler((0, R - .004, 0), (0, 1, 0))

    def oiler(self, at, axis=(0, 0, 1), **k):
        """A brass cup that feeds oil to a bearing."""
        self.lathe([(.007, 0), (.007, .022), (.022, .026), (.025, .034), (.025, .062), (.014, .074), (0, .078)], "brass", at=at, rot=onto(axis), n=12, cap=False, **{"back": False, **k})

    def link(self, a, ra, b, rb, axis, thick=.04, mat="steel", **k):
        """A rod with an eye at each end (a crank rod, a toggle): ra and rb are the eyes."""
        a, b, n = Vector(a), Vector(b), Vector(axis).normalized(); d = (b - a).normalized(); s = n.cross(d); L = (b - a).length
        for p, r in ((a, ra), (b, rb)): self.rod(p - n * thick * .62, p + n * thick * .62, r, mat, n=16, **k); [self.rod(p + n * e * thick * .60, p + n * e * thick * .74, r * .5, "brass", n=10) for e in (-1, 1)]
        self.add([a + d * ra * .7 + s * x * ra * .62 + n * y * thick * .4 for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))] + [b - d * rb * .7 + s * x * rb * .62 + n * y * thick * .4 for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))], [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], mat, **k)

    # ---- standing, and people ----
    def foot(self, at, size=.17, mat="cast_iron", **k):
        """A cast foot under a post, bolted to the floor. at: middle of its underside; what stands on it starts .05 higher."""
        self.box((size, size, .022), mat, at=at, bevel=.006, **k); self.box((size * .78, size * .78, .030), mat, at=Vector(at) + Z * .021, bevel=.008, taper=.93, **k); [self.bolt(Vector(at) + Vector((e * size * .43, e * size * .43, .022)), (0, 0, 1), .010) for e in (-1, 1)]

    def mark(self, at, wide, n=12, face=-Y):
        """The nameplate for pieces that may cost little, like belts: the same two mountains in a ring, with a third of the triangles."""
        h, w = wide * .52, wide / 2; c = h * .19; u, v = w * .92, h * .42
        with self.face(at, face):
            self.box((wide, h, .005), "brass", bevel=0); flat = lambda pts, z, mat, fs=None: self.add([(x, y, z) for x, y in pts], fs or [list(range(len(pts)))], mat, tone=.5, back=False)
            flat([(-u, c - v), (c - u, -v), (u - c, -v), (u, c - v), (u, v - c), (u - c, v), (c - u, v), (-u, v - c)], .0066, "dark"); flat([(r * h * math.cos(i * tau / n), r * h * math.sin(i * tau / n)) for r in (.34, .27) for i in range(n)], .0084, "brass", [[i, (i + 1) % n, n + (i + 1) % n, n + i] for i in range(n)])
            flat([(x * h, y * h) for x, y in ((-.225, -.12), (.225, -.12), (.11, .07), (.05, 0), (-.06, .16))], .0084, "brass"); [flat([(e * .42 * h - .002, -.02 * h), (e * .84 * h, -.02 * h), (e * .84 * h, .02 * h), (e * .42 * h - .002, .02 * h)][::e], .0084, "brass") for e in (-1, 1)]

    def nameplate(self, at, axis=(0, -1, 0), wide=.24, **k):
        """The maker's plate in brass and black enamel: the works' mark, two mountains in a ring. No letters, and nothing that stands for them. Every machine has one, on its front, where a person can see it."""
        h, w = wide * .52, wide / 2
        with self.face(at, axis):
            self.box((wide, h, .0064), "brass", bevel=.002, **k); flat = lambda pts, z, mat: self.add([(x, y, z) for x, y in pts], [list(range(len(pts)))], mat, tone=.5, back=False); u, v, c = w * .92, h * .42, h * .19
            flat([(-u, c - v), (c - u, -v), (u - c, -v), (u, c - v), (u, v - c), (u - c, v), (c - u, v), (-u, v - c)], .0092, "dark"); ring = [(math.cos(a), math.sin(a)) for a in [i * tau / 16 for i in range(16)]]
            self.add([(x * r * h, y * r * h, .0118) for r in (.34, .275) for x, y in ring], [[i, (i + 1) % 16, 16 + (i + 1) % 16, 16 + i] for i in range(16)], "brass", tone=.5, back=False); flat([(x * h, y * h) for x, y in ((-.225, -.12), (.225, -.12), (.11, .07), (.05, .0), (-.06, .16))], .0118, "brass")
            for e in (-1, 1): q = [(.42 * h, -.045 * h), (u - .06 * h, -.012 * h), (u - .06 * h, .012 * h), (.42 * h, .045 * h)]; flat(q if e > 0 else [(-x, y) for x, y in q[::-1]], .0118, "brass")
            for sx in (-1, 1): [self.bolt((sx * wide * .42, sy * h * .36, .006), (0, 0, 1), .010, "brass") for sy in (-1, 1)]

    def lamp(self, at, axis, r=.034, mat="lamp", **k):
        """A signal lamp: a lens in a brass ring, with a groove cut into it, so that it does not turn into a white disc when it is lit. The game lights it. mat: "lamp" cool white, "signal" green; never a warm colour, that means heat."""
        with self.face(at, axis): self.lathe([(r * 1.3, 0), (r * 1.3, .012), (r * 1.12, .026), (r * .98, .026), (r * .98, .010)], "brass", n=16, cap=False, **k); z = lambda q: .010 + r * .72 * (1 - q * q) ** .5; [self.lathe([(r * q, z(q)) for q in cut], m, n=16, cap=False, **k) for m, cut in (("glass", (1, .92, .80)), (mat, (.80, .66, .52)), ("glass", (.52, .40)), (mat, (.40, .2, 0)))]

    def lever(self, foot, tip, r=.012, mat="steel", knob="timber", **k):
        """A hand lever with a knob; it turns about `foot`."""
        foot, tip = Vector(foot), Vector(tip); d = (tip - foot).normalized(); self.rod(foot, tip, r, mat, n=8, **k); self.lathe([(0, -.006), (r * 1.5, 0), (r * 2.1, r * 2), (r * 2.1, r * 5), (r * 1.4, r * 7), (0, r * 7.6)], knob, at=tip - d * r * 3, rot=onto(d), n=12, cap=False, **k)

    def door(self, at, axis, wide=.40, high=.42, mat="cast_iron", frame="paint", heat=0.0, slots=True, hinge=-1, **k):
        """A cast fire door in a frame: strap hinges, a latch, and slots for air that glow when the fire is on. at: its middle, on the wall. hinge: -1 left, 1 right."""
        w, h, b = wide / 2, high / 2, .055
        with self.face(at, axis):
            for e in (-1, 1): self.box((wide + 2 * b, b, .045), frame, at=(0, e * (h + b / 2), 0), bevel=.008, heat=heat * .25, **k); self.box((b, high, .045), frame, at=(e * (w + b / 2), 0, 0), bevel=.008, heat=heat * .25, **k)
            self.box((wide - .008, high - .008, .030), mat, at=(0, 0, .012), bevel=.007, heat=heat * .42, **k); self.box((wide * .60, high * .30, .012), mat, at=(0, high * .09, .041), bevel=.005, heat=heat * .38, **k)
            for y in (high * .34, -high * .16): self.box((wide * .62, .042, .014), mat, at=(hinge * w * .42, y, .040), bevel=.004, heat=heat * .3, **k); self.rod((hinge * (w + b * .45), y - .045, .058), (hinge * (w + b * .45), y + .045, .058), .016, "steel", n=10); self.bolt((hinge * w * .10, y, .053), (0, 0, 1), .011)
            self.box((.13, .034, .024), "steel", at=(-hinge * (w - .012), high * .02, .040), bevel=.004); self.rod((-hinge * (w - .055), high * .02, .05), (-hinge * (w - .055), high * .02, .105), .010, "steel", n=8); self.lathe([(0, 0), (.018, .004), (.024, .020), (.018, .038), (0, .044)], "timber", at=(-hinge * (w - .055), high * .02, .10), n=12, cap=False)
            if slots:
                for i in (-1, 0, 1): self.box((wide * .20, .020, .003), "dark", at=(i * wide * .27, -high * .36, .0415), bevel=0, heat=1.0, frost=0)

    def ladder(self, at, axis, height, wide=.40, off=.16, mat="paint", **k):
        """Two rails and rungs .28 apart. at: middle of its foot on the wall; axis: away from the wall; off: how far before the wall it stands. The rails go 0.9 m higher than what you climb onto only if you make it so."""
        with self.face(at, axis):
            for e in (-1, 1): self.bar((e * wide / 2, 0, off), (e * wide / 2, height, off), .012, .055, mat, up=(1, 0, 0), **k); [self.box((.03, .04, off), mat, at=(e * wide / 2, y, 0), bevel=.004, **k) for y in [.35 + i * (height - .6) / max(1, round(height / 1.6)) for i in range(max(1, round(height / 1.6)) + 1)]]
            for i in range(int((height - .27) / .28) + 1): self.rod((-wide / 2, .22 + i * .28, off), (wide / 2, .22 + i * .28, off), .013, "steel", n=6)

    def railing(self, points, mat="paint", height=1.05, **k):
        """A hand rail and a knee rail on posts, along points at floor height."""
        P = [Vector(p) for p in points]
        for a, b in zip(P, P[1:]):
            n = max(1, round((b - a).length / 1.2)); [self.rod(a.lerp(b, i / n), a.lerp(b, i / n) + Z * height, .019, mat, n=8, **k) for i in range(n + (b == P[-1]))]
            for z in (height, height * .52): self.rod(a + Z * z, b + Z * z, .021 if z == height else .015, mat, n=8, **k)

    def deck(self, lo, hi, z, mat="steel", frame="paint", slats="x", **k):
        """A floor to walk on, its top at z: planks of ribbed plate in a frame. lo, hi: its corners (x, y)."""
        (x0, y0), (x1, y1) = lo, hi; h = .10
        for a, b in (((x0, y0), (x1, y0)), ((x1, y0 + .042), (x1, y1 - .042)), ((x1, y1), (x0, y1)), ((x0, y1 - .042), (x0, y0 + .042))): d = Vector((b[0] - a[0], b[1] - a[1], 0)).normalized(); i = Vector((-d.y, d.x, 0)) * .02; self.beam(Vector((*a, z - h / 2)) + i, Vector((*b, z - h / 2)) + i, h, "U", frame, wide=.04, **k)
        for x in (x0 + .008, x1 - .008): [self.box((.010, .034, h - .010), frame, at=(x, y, z - h + .005), bevel=0, **k) for y in (y0 + .020, y1 - .020)]                    # the ends of the front and back iron are closed
        L, W = (x1 - x0, y1 - y0) if slats == "x" else (y1 - y0, x1 - x0); n = max(1, round((W - .08) / .24)); s = (W - .08) / n
        for i in range(n): c = .04 + (i + .5) * s; self.box((L - .08, s - .008, .022) if slats == "x" else (s - .008, L - .08, .022), mat, at=((x0 + x1) / 2, y0 + c, z - .022) if slats == "x" else (x0 + c, (y0 + y1) / 2, z - .022), bevel=.004, **k)

    # ---- ports: the same shape for the same thing, everywhere ----
    def arrow(self, at, way, size=.13, mat="trim"):
        """Which way things go: made in the space of a port (y runs into the machine), lying flat."""
        s = 1 if way == "in" else -1; h = size / 2; pts = [(-.35 * h, -h), (.35 * h, -h), (.35 * h, .05 * h), (h * .9, .05 * h), (0, h), (-h * .9, .05 * h), (-.35 * h, .05 * h)]; pts = pts if s > 0 else [(-x, -y) for x, y in pts]
        n = len(pts); at = Vector(at); self.add([at + Vector((x, y, z)) for z in (0, .005) for x, y in pts], [list(range(n))[::-1], list(range(n, 2 * n))] + [[i, (i + 1) % n, n + (i + 1) % n, n + i] for i in range(n)], mat, tone=.5)

    def item_port(self, side, cell, name, way, deep=.36, legs=True, arrow=1, floor=0.0, fine=False):
        """Where a belt meets the machine. Rollers level with the belt between two cheeks; "in" opens like a funnel, "out" is straight; a cream arrow shows the way.
        side: "-y" front, "+y" back, "-x", "+x". cell: which cell of that side, 0 is the first from the left as you stand before it. deep: how far in it reaches; there the machine takes over.
        legs: False, True (a pair near the edge) or 2 (one more pair at its inner end; for deep ones). arrow: its plate is on the right (1) or the left (-1), 0: none, the machine has its own. floor: how high the legs stand, on a machine with a bed. fine: plates between the rollers, so that ore, slag and coal don't fall through."""
        from .parts import PORT_HEIGHT as h
        w, r = .32, .032
        with self.on(side, cell + .5):
            n = max(2, round((deep - .02) / .10)); f = min(.20, deep * .6); half = lambda y: w + .012 + (.09 * max(0, 1 - (y - .012) / (f - .012)) if way == "in" else 0)
            for y in [.040 + i * (deep - .08) / (n - 1) for i in range(n)]: self.rod((.006 - half(y), y, h - r), (half(y) - .006, y, h - r), r, "steel", n=10); q = half(y) + (.036 if y > f else .044 if way == "in" else .036); self.rod((-q, y, h - r), (q, y, h - r), .011, "steel", n=6, bevel=0)
            if fine: ys = [.040 + i * (deep - .08) / (n - 1) for i in range(n)]; [self.box((2 * half((p + q) / 2) - .004, q - p - 2 * r - .006, .010), "steel", at=(0, (p + q) / 2, h - .014), bevel=0) for p, q in zip(ys, ys[1:])]
            for s in (-1, 1):
                flare = .09 if way == "in" else 0; a, b, c = Vector((s * (w + .016 + flare), max(.012, .027 * flare / math.hypot(flare, f - .02)), 0)), Vector((s * (w + .016), f, 0)), Vector((s * (w + .016), deep, 0))
                line = [a, b, c] if flare else [a, c]; self.band([p + Z * (h - .025) for p in line], .026, .20); self.band([p + Z * (h + .082) for p in line], .050, .018, "trim", edge=.005)
                for y in ([min(.11, deep * .4)] if legs else []) + ([deep - .08] if legs == 2 else []): x = s * (w + .03); self.beam((x, y, floor + .045), (x, y, h - .10), .05, "L", "paint", up=(0, 1, 0)); self.foot((x, y, floor), .11)
            ys = (.032, f, deep - .012) if way == "in" else (.032, deep - .012); self.extrude([(half(y) + .008, y) for y in ys] + [(-half(y) - .008, y) for y in ys[::-1]], (0, 0, h - .115), (0, 0, h - .103), "paint", up=Y, edge=0); self.box((2 * half(.036) + .010, .020, .05), "paint", at=(0, .036, h - .118), bevel=.004)
            self.port("item", name, (0, 0, h), "-y", way=way)
            if not arrow: return
            y = max(.085, min(max(.17, f + .05), deep - .078)); x = arrow * (w + .108 + (.09 * max(0, 1 - (y - .085) / (f - .012)) if way == "in" else 0)); x = max(-.43, min(.43, x))
            with self.place((x, y, h + .118), rot=Matrix.Rotation(math.radians(28), 3, "X")): self.box((.13, .15, .010), "paint", at=(0, 0, -.010), bevel=.003, frost=.3); self.arrow((0, 0, 0), way, .115)       # it leans, so that one can read it from the front and from above; little frost, or a cream arrow would vanish on it
            self.box((.045, .020, .150), "paint", at=(x, y + .004, h - .040), bevel=.004); q = arrow * (half(y) + .017); self.box((abs(x - q) + .02, .013, .028), "paint", at=((x + q) / 2, y + .004, h - .034), bevel=.003)

    def pipe_port(self, side, cell, name, way, deep=.30, mat="paint", stand=True, r=.125, plain=False, plate="paint"):
        """Where a pipe meets the machine: a cream flange on the edge of the cells, with a raised ring that seals and holes for the bolts, its axis at PORT_HEIGHT. Its arrow stands on a plate over the flange, where one reads it from the front; flat on the pipe the flange would hide it. deep: how far in the stub reaches; plate: what the arrow is painted on; plain, for drafts: no ring and no holes, 130 triangles fewer, and the arrow does lie flat on the pipe."""
        from .parts import PORT_HEIGHT as h
        with self.on(side, cell + .5):
            with self.place((0, 0, h), rot=onto((0, -1, 0))):                                                              # z now points out of the machine
                self.lathe([(r - .002, -.030), (r, -.045), (r, -deep), (0, -deep)], mat, n=24, cap=False); self.lathe([(r - .015, -.004), (r - .015, -.14), (0, -.14)], "dark", n=24, cap=False)
                self.lathe([(r - .016, 0), *([(r * 1.60, 0), (r * 1.62, -.004)] if plain else [(r * 1.17, 0), (r * 1.19, -.005), (r * 1.60, -.005), (r * 1.62, -.009)]), (r * 1.62, -.026), (r - .004, -.036), (r - .016, -.006)], "trim", n=24, closed=True); plain or [self.lathe([(.0145, -.0035), (0, -.0035)], "dark", at=(math.cos(a) * r * 1.40, math.sin(a) * r * 1.40, 0), n=6, cap=False, back=False, loose=True) for a in [(i + .5) * tau / 8 for i in range(8)]]; [self.bolt((math.cos(a) * r * 1.40, math.sin(a) * r * 1.40, -.028), (0, 0, -1), .015) for a in [(i + .5) * tau / 8 for i in range(8)]]
            if stand: self.box((.05, .05, h - r - .045), "paint", at=(0, min(.15, deep * .6), .045), bevel=.005); self.foot((0, min(.15, deep * .6), 0), .13); self.box((.16, .07, .03), "paint", at=(0, min(.15, deep * .6), h - r - .022), bevel=.006)
            if plain: self.box((.13, .14, .010), plate, at=(0, .135, h + r - .003), bevel=.003); self.arrow((0, .135, h + r + .007), way, .11)
            else:
                self.box((.045, .012, .086), "paint", at=(0, .034, h + r * 1.62 - .03), bevel=0)
                with self.place((0, .050, h + r * 1.62 + .085), rot=Matrix.Rotation(math.radians(52), 3, "X")): self.box((.13, .14, .010), plate, at=(0, 0, -.010), bevel=0); self.arrow((0, 0, 0), way, .11)
            self.port("pipe", name, (0, 0, h), "-y", way=way)

    def wire_port(self, name, at, axis=(0, 0, 1), way="in"):
        """Where a wire is fixed: a white insulator with a brass cap. at: the surface it stands on. The wire ends at its tip."""
        with self.face(at, axis):
            self.lathe([(0, 0), (.040, 0), (.040, .012), (.030, .018), (0, .018)], "cast_iron", n=14, cap=False); self.lathe([(.026, .014), (.058, .030), (.062, .044), (.036, .060), (.034, .072), (.050, .084), (.053, .096), (.030, .112), (.024, .130), (0, .134)], "porcelain", n=16, cap=False)
            self.lathe([(.017, .128), (.017, .148), (.011, .152), (.011, .166), (0, .170)], "brass", n=10, cap=False)
        a = Vector(axis).normalized(); tip = Vector(at) + a * .17; i = max(range(3), key=lambda i: abs(a[i])); self.port("wire", name, tip, ("+" if a[i] > 0 else "-") + "xyz"[i], way=way); return tip

    # ---- the lift: what brings things from belt height to the top of a machine ----
    def lift(self, top=None, width=.30, load="ore", spout=None, drive=1, name="lift", heat=0.0, port=None):
        """A bucket lift. Made in the space of a port (x to the right, y into the machine, its front at y 0): with k.on("+y", .5, into=.2): k.lift(2.3, spout=(.75, 2.1)).
        It needs width + .18 by .44 m of floor. Things roll in at the front at PORT_HEIGHT, so an item_port goes before it; best k.item_port(side, cell, ..., deep=.55, legs=2), then into=.55 and port=0.
        port: where the port's middle lies, seen from the lift's: boards then lead things from its .64 m to the lift's mouth. None: no boards.
        spout: where it throws them, (y, z) or, to one side, (x, y, z), seen from its own front; at least as steep as 35 degrees. top: height of the upper wheel's shaft, it ends .23 higher; left out: as high as the spout needs.
        load: what lies in its buckets, or a function (at, size) that makes one lump of it.
        drive: which side its motor is on, 1 right, -1 left, 0 none; its box wants a pipe with the wire (k.pipe, r .012) from the machine's switch.
        Moving parts: <name>_up, <name>_down (buckets) and <name>_wheel."""
        r, lip, cy, zb = .085, .10, .222, .205; w = width / 2; X0, D = w + .026, .444; sx1, y1, z1 = spout if spout and len(spout) == 3 else (0, *(spout or (0, 0)))
        if top is None: top = z1 + .055 + math.hypot(sx1, y1 - cy - .206) * math.tan(math.radians(40))
        n = max(2, round((top - zb) / .30)); p = (top - zb - .11) / n; speed = 30.0                               # metres a minute
        for sx in (-1, 1):                                                                                      # frame
            for y in (.018, D - .018): self.beam((sx * X0, y, .02), (sx * X0, y, top + .02), .036, "L", "paint", up=(0, 1, 0)); self.box((.075, .075, .02), "cast_iron", at=(sx * X0, min(max(y, .04), D - .04), 0), bevel=.004)
            m = max(1, round((top - .6) / .62))
            for i in range(m + 1): z = .60 + (top - .72) * i / m; self.bar((sx * (X0 + .017), .02, z), (sx * (X0 + .017), D - .02, z), .035, .010, "paint", up=(1, 0, 0)); (i < m) and self.bar((sx * (X0 + .011), .03, z), (sx * (X0 + .011), D - .03, z + (top - .72) / m), .028, .008, "paint", up=(1, 0, 0))
            self.box((.016, D - .03, .40), "paint", at=(sx * (w + .010), D / 2, .025), bevel=.003); self.box((.05, .11, .10), "cast_iron", at=(sx * (X0 + .02), cy, top - .05), bevel=.010); self.bolt((sx * (X0 + .046), cy - .035, top - .03), (sx, 0, 0), .011); self.bolt((sx * (X0 + .046), cy + .035, top - .03), (sx, 0, 0), .011)
            cheek = [(cy - .19, -.10), (cy + .19, -.10)] + [(cy + .215 * math.cos(i * math.pi / 10), .215 * math.sin(i * math.pi / 10)) for i in range(11)]
            self.extrude(cheek if sx > 0 else [(-y, z) for y, z in reversed(cheek)], (sx * (w + .004), 0, top), (sx * (w + .012), 0, top), "paint", up=Z, edge=0)
        self.box((width + .02, .012, .30), "paint", at=(0, .014, .02), bevel=.003); self.box((width + .02, .012, .44), "paint", at=(0, D - .010, .02), bevel=.003); self.box((width + .03, D - .02, .012), "paint", at=(0, D / 2, .012), bevel=0)                       # boot
        hood = [(cy + q * math.cos(a), top + q * math.sin(a)) for q in (.215, .207) for a in [math.pi * (.10 + .90 * i / 12) for i in range(13)]]; hood = hood[:13] + hood[13:][::-1]; vs = [(sx * (w + .012), y, z) for sx in (-1, 1) for y, z in hood]; m = 26
        self.add(vs, [[i, (i + 1) % m, m + (i + 1) % m, m + i] for i in range(m)] + [[i, i + 1, 24 - i, 25 - i] for i in range(12)] + [[m + i + 1, m + i, m + 25 - i, m + 24 - i] for i in range(12)], "paint", smooth=True); self.box((width + .02, .010, .10), "paint", at=(0, cy - .212, top - .098), bevel=.002)
        for sx in (-1, 1):                                                                                      # its bands, a clean-out door in its foot, a plate that leads things from the port into the buckets
            x = [sx * (w + .016), sx * (w - .016)][::sx]; arc = [(cy + q * math.cos(a), top + q * math.sin(a)) for q in (.213, .221) for a in [math.pi * (.10 + .90 * i / 12) for i in range(13)]]
            self.add([(u, y, z) for u in x for y, z in arc], [f for i in range(12) for f in ([13 + i, 13 + i + 1, 39 + i + 1, 39 + i], [i, i + 1, 14 + i, 13 + i], [39 + i, 40 + i, 27 + i, 26 + i])] + [[0, 13, 39, 26], [12, 38, 51, 25]], "paint", smooth=False)
            [self.rivet((sx * w, cy + .220 * math.cos(a), top + .220 * math.sin(a)), (0, math.cos(a), math.sin(a)), .007) for a in (.7, 1.57, 2.44)]
        self.box((width * .62, .012, .15), "cast_iron", at=(0, .004, .085), bevel=.004); [self.bolt((s * width * .24, -.002, z), -Y, .010) for s in (-1, 1) for z in (.105, .215)]; self.pipe([(-.035, -.002, .16), (-.035, -.026, .16), (.035, -.026, .16), (.035, -.002, .16)], .006, "steel", n=6, bend=.01)
        self.add([(-w, -.012, .458), (w, -.012, .458), (w, .010, .318), (-w, .010, .318)], [[3, 2, 1, 0]], "steel")
        self.box((width * .56, .012, .066), "cast_iron", at=(0, cy - .220, top - .084), bevel=.003); [self.bolt((s * width * .20, cy - .226, top - .051), (0, -1, 0), .010, "brass") for s in (-1, 1)]
        for sx in (-1, 1):
            for s in (-1, 1): f0, f1 = Vector((sx * (w + .013), cy + s * .062, top)), Vector((sx * (w + .013), cy + s * .210, top)); self.bar(f0, f1, .034, .014, "paint", up=X, edge=0); [self.bolt(f0.lerp(f1, e) + X * sx * .007, (sx, 0, 0), .009) for e in (.3, .8)]
            self.box((.034, .070, .070), "cast_iron", at=(sx * (w + .034), cy, zb - .035), bevel=.005); self.rod((sx * (w + .034), cy, zb + .03), (sx * (w + .034), cy, zb + .165), .008, "steel", n=6, bevel=0); self.box((.044, .080, .014), "cast_iron", at=(sx * (w + .036), cy, zb + .125), bevel=0); self.bolt((sx * (w + .034), cy, zb + .139), Z, .013)      # the lower shaft's bearings slide; a screw keeps the belt tight
        if port is not None:
            for s in (-1, 1): e, g = Vector((port + s * .322, -.35, .565)), Vector((s * (w + .002), -.008, .565)); self.bar(e, g, .12, .012, "steel", up=(g - e).cross(Z))
        a, b = Vector((0, cy, zb)), Vector((0, cy, top)); self.belt_drive(a, r, b, r, -X, width=width - .07, turns=speed / (tau * r)); self.lathe([(0, -w + .02), (r - .002, -w + .02), (r - .002, w - .02), (0, w - .02)], "cast_iron", at=a, rot=onto(X), n=16, cap=False); self.rod((-X0 - .02, cy, zb), (X0 + .02, cy, zb), .018, "steel", n=10)
        cup = [(0, 0), (.055, .012), (lip, .100), (lip - .006, .108), (0, .108)]
        for way, s, tag in ((1, -1, "up"), (-1, 1, "down")):                                                    # full buckets go up in front, empty ones come down behind
            y0 = cy + s * (r + .009)
            with self.moves(f"{name}_{tag}", (0, y0, zb if way > 0 else top), (0, 0, way), motion.loop(round(p, 4), round(speed / p, 1))):
                for i in range(n):
                    z = zb + i * p if way > 0 else top - i * p; shape = [(o, u * way) for o, u in cup]; vs = [(sx * (w - .045), y0 + s * o, z + u) for sx in (-1, 1) for o, u in shape]; c = len(cup)
                    self.add(vs, [list(range(c)), [c + j for j in range(c)][::-1]] + [[j, (j + 1) % c, c + (j + 1) % c, c + j] for j in range(c)], "steel", heat=heat * .3); 
                    if way > 0 and load: [load((x, y0 + s * lip * .48, z + .110), .075) if callable(load) else self.lump((x, y0 + s * lip * .48, z + .110), .075, load, heat=heat) for x in (-w * .45, 0, w * .45)]
                    else: self.box((width - .11, lip * .8, .003), "dark", at=(0, y0 + s * lip * .47, z - .1115 if way < 0 else z + .1085), bevel=0)
        with self.moves(f"{name}_wheel", (0, cy, top), (-1, 0, 0), motion.turn(round(speed / (tau * (r + .005)), 1)), bearing=.09):
            self.lathe([(0, -w + .02), (r - .002, -w + .02), (r - .002, w - .02), (0, w - .02)], "cast_iron", at=b, rot=onto(X), n=16, cap=False); self.rod((-X0 - .075, cy, top), (X0 + .075, cy, top), .018, "steel", n=10)
            if drive: q = -drive * (X0 + .064); self.extrude([(cy + R * math.cos(a), top + R * math.sin(a)) for i in range(12) for R, a in ((.066, i * tau / 12), (.050, i * tau / 12 + .04))], (q - .009, 0, 0), (q + .009, 0, 0), "steel", up=Z, edge=0); self.rod((q - .016, cy, top), (q + .016, cy, top), .030, "cast_iron", n=10, bevel=0)
        if drive:                                                                                               # the pawl of a ratchet on the other end of the shaft: it keeps the full side from running back when the power fails
            q = -drive * (X0 + .064); self.casting([(cy + .062, top - .022), (cy + .074, top - .030), (cy + .126, top + .058), (cy + .108, top + .076), (cy + .088, top + .066)], (q - .009, 0, 0), (q + .009, 0, 0), "trim", up=Z, edge=.003, loose=True); self.rod((-drive * (w + .009), cy + .108, top + .058), (q - drive * .020, cy + .108, top + .058), .010, "steel", n=8, loose=True)
            x = X0 + .075 + .13; self.motor((drive * x, cy, top), (-drive, 0, 0), r=.075, length=.21, shaft=.03, drop=.105); u, v = X0 + .010, x + .10; self.box((v - u, .20, .014), "paint", at=(drive * (u + v) / 2, cy, top - .119), bevel=.003); self.bar((drive * (X0 + .004), .02, top - .31), (drive * (X0 + .004), D - .02, top - .31), .035, .010, "paint", up=X)
            self.lathe([(0, X0 + .044), (.050, X0 + .044), (.062, X0 + .052), (.084, X0 + .056), (.084, X0 + .070), (.074, X0 + .076), (.074, X0 + .104), (0, X0 + .104)], "paint", at=(0, cy, top), rot=onto(X * drive), n=16, cap=False); [self.bolt((drive * (X0 + .056), cy + .073 * math.cos(a), top + .073 * math.sin(a)), (-drive, 0, 0), .009) for a in [(i + .5) * tau / 6 for i in range(6)]]      # its gears: a bucket belt runs slowly
            for y in (cy - .08, cy + .08): self.bar((drive * (X0 + .01), y, top - .30), (drive * (x + .06), y, top - .119), .022, .010, "paint", up=(0, 1, 0)); self.bar((drive * (X0 + .004), y, top - .32), (drive * (X0 + .004), y, top - .10), .024, .008, "paint", up=(1, 0, 0))
        if spout:
            y0, z0 = cy + .206, top - .055; self.box((2 * X0, .030, .045), "paint", at=(0, D - .012, z0 - .070), bevel=.004); wide = width - .015
            if sx1: foot = self.trough((0, y0, z0), Y, (sx1, y1, z1), (sx1 * 1.5, y1 - y0, 0), (wide - .024, wide - .024), .108, heat=heat * .4); length = math.dist((0, y0, z0), (sx1, y1, z1)) * 1.05      # it bends to its side
            else: e, g = Vector((0, y0, z0)), Vector((0, y1, z1)); self.chute(e, g, wide, .12, heat=heat * .4); length = (g - e).length; foot = lambda q, u: e.lerp(g, u) + X * q * (wide / 2 - .012)
            if load in ("ore", "dark", "limestone", "sand", "scale"):
                up = Vector((0, .5, .8)).normalized(); self.rubble(lambda a, b, h: foot((1 - 2 * b) * .9, .10 + a * .88) + up * (h + .001), lambda a, b: .016 * (1 - (2 * b - 1) ** 2), (max(3, round(length / .075)), 3), (.035, .055), 5, load, .012, heat=heat)
        return p
