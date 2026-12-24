"""Converter, 4 x 5 x 6 m; its flue and the head of its lift stand a little higher. It turns pig iron into steel by blowing air through it (Thomas converter, the basic Bessemer type).
The vessel, riveted plates lined with burnt dolomite, hangs in a cast belt on two trunnions. Upright it blows: carbon and phosphorus burn off in a roaring flame at the slanting mouth; then it tips forward and pours.
Back: glowing pigs and lumps of lime ride up the lift and slide down its chute into the mouth; a gate in the chute holds them back while the vessel lies, a cord from its arm ends at the platform. Beside it that platform, behind a heat shield: there a person watches the flame, turns the vessel with the controller and works the blast with the long lever.
Right: the wind comes in low, goes up through a stop valve and a slide valve and enters the hollow trunnion through a gland; a pipe down the vessel's side takes it on to the wind box under the bottom, whose many small holes one sees when the vessel lies.
Left: the large gear on the other trunnion. A worm under it, coupled to a motor on a shelf, turns it: slow, and it holds the vessel where it is when the power fails.
Front: the ladle hangs by its own trunnions in a stand. Slag swims on the steel: it runs off through a spout, freezes in a runner and leaves in cakes on the left. The steel leaves by a nozzle in the ladle's bottom that a stopper rod with a lever opens.
Under it passes an endless chain of iron moulds: links from pin to pin, a mould on every second one, two sprockets with eight teeth at each end. At its head the moulds turn over, the glowing ingots slide out across an apron onto rollers that fall a little towards the port on the right.
Above: the hood hangs on a frame of two columns with arms, catches the sparks, and its flue carries them over the roof."""
CELLS, FAMILY = (4, 5, 6), "heat"
import math
from mathutils import Matrix, Vector, noise
from kit import motion

X, Y, Z, tau = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau
T, L = Vector((2, 2.3, 3.0)), Vector((2, 1.03, 0))                                                   # middle of the trunnions; middle of the ladle

def ring(r, y=0, z=0, tilt=0, n=44):
    """A circle about the vessel's axis, `y` off it, leaning forward by `tilt` degrees."""
    c, s = math.cos(math.radians(tilt)), math.sin(math.radians(tilt)); return [Vector((r * math.cos(i * tau / n), y + r * math.sin(i * tau / n) * c, z + r * math.sin(i * tau / n) * s)) for i in range(n)]

def skin(k, rings, mat, cap=False, **q):
    """A sheet over rings; cap: closed at its last ring."""
    n, m = len(rings[0]), len(rings); k.add([p for r in rings for p in r], [[i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j] for i in range(m - 1) for j in range(n)] + ([[(m - 1) * n + j for j in range(n)]] if cap else []), mat, smooth=True, **q)

def pool(k, at, R, hot, n=26, m=7, wild=.42):
    """Molten steel with slag swimming on it: bright where it is open, dark skins between."""
    P, hs = [Vector(at)], [hot]
    for j in range(1, m + 1):
        for i in range(n): a = (i + .5 * (j % 2)) * tau / n; p = Vector(at) + Vector((math.cos(a), math.sin(a), 0)) * R * j / m; q = noise.noise(p * 8.5) + .5 * noise.noise(p * 19); P.append(p + Z * (.012 * max(0, q) if j < m else 0)); hs.append(max(.34, hot - wild * min(1, max(0, q * 2.6 + .12))))
    each = iter(hs); k.add(P, [[0, 1 + i, 1 + (i + 1) % n] for i in range(n)] + [f for j in range(m - 1) for i in range(n) for a, b, c, d in [(1 + j * n + i, 1 + j * n + (i + 1) % n, 1 + (j + 1) * n + i, 1 + (j + 1) * n + (i + 1) % n)] for f in (([a, c, b], [b, c, d]) if j % 2 else ([a, c, d], [a, d, b]))], "scale", heat=lambda p: next(each), frost=.2, tone=.3, back=False, smooth=True, loose=True)

def ingot(k, at, hot, turn=0.0, rot=None):
    """A cast bar of steel, .36 long: its ends and its top cool first."""
    hs, rings, r = [], [], k.dice("ingot", at).uniform
    for u, w in ((-.180, .84), (-.170, 1), (-.09, 1), (0, 1), (.09, 1), (.170, 1), (.180, .84)):
        rings.append([Vector((x * w, u, z * w)) for x, z in ((-.050, -.052), (.050, -.052), (.060, -.042), (.066, .042), (.056, .052), (-.056, .052), (-.066, .042), (-.060, -.042))]); hs += [hot - .20 * (abs(u) / .18) ** 3 - (.09 if z > 0 else 0) + r(-.06, .04) for z in (-1, -1, -1, 1, 1, 1, 1, -1)]
    each = iter(hs)
    with k.place(at, turn, rot): k.loft(rings, "scale", heat=lambda p: next(each), frost=.4, smooth=False, loose=True)

def cake(k, at, w, hot, turn=0.0, rot=None):
    """A piece of frozen slag as it broke out of the runner: flat, with straight broken edges that still glow below a dark crust."""
    r = k.dice("cake", at).uniform; n = int(r(5, 7.99)); a0 = r(0, tau); P = [(math.cos(a) * w * r(.40, .62), math.sin(a) * w * r(.34, .52)) for a in [a0 + (i + r(-.30, .30)) * tau / n for i in range(n)]]; t = [r(.026, .044) for _ in P]
    hs = [hot + d + r(-.05, .05) for d in (.02, .12, .06, -.13, -.17) for _ in P]; each = iter(hs)
    with k.place(at, turn, rot): k.loft([[Vector((x * q, y * q, h * z)) for (x, y), h in zip(P, t)] for q, z in ((.96, 0), (1, .35), (.95, 1), (.95, 1), (.5, 1.08))], "scale", heat=lambda p: next(each), frost=.5, smooth=False, loose=True)

def build(k):
    r_ = k.dice("converter").uniform; rx = lambda deg: Matrix.Rotation(math.radians(deg), 3, "X"); ry = lambda deg: Matrix.Rotation(math.radians(deg), 3, "Y"); low = lambda p: max(0, .5 - p.z * .5)
    # 1. base: dressed stones under the stands, a lower course under the casting place
    for x0, y0, w, d, h, rows, soot in ((.22, 1.46, 3.56, 2.14, .16, 5, lambda p: .35 if 1.2 < p.x < 2.8 else .1), (.42, .195, 2.62, 1.265, .10, 3, .2)):
        k.box((w - .06, d - .05, h - .017), "mortar", at=(x0 + w / 2, y0 + d / 2, 0), bevel=0, tone=.4, soot=.3); n = round(w / .60)
        for j in range(rows):
            cuts = [0] + [(i + (.5 if j % 2 else 1)) * w / n + k.dice("stone", h, i, j).uniform(-.05, .05) for i in range(n if j % 2 else n - 1)] + [w]; cuts = [c for i, c in enumerate(cuts) if i in (0, len(cuts) - 1) or .24 < c < w - .24]
            for a, b in zip(cuts, cuts[1:]): k.box((b - a - .012, d / rows - .012, h), "stone", at=(x0 + (a + b) / 2, y0 + d / rows * (j + .5), 0), bevel=.014, soot=soot)
    # 2. stands: two cast A-frames with a bearing on top of each
    A = [(-.80, .20), (-.44, .20), (-.17, 1.86), (-.07, 2.04), (.07, 2.04), (.17, 1.86), (.44, .20), (.80, .20), (.34, 2.46), (.34, 2.71), (-.34, 2.71), (-.34, 2.46)]
    for x in (.58, 3.42):
        s = -1 if x < 2 else 1
        k.casting([(T.y + y, z) for y, z in A], (x - .13, 0, 0), (x + .13, 0, 0), up=Z, edge=.014, flange=.05, web=.40, soot=low); k.casting([(T.y + y, z) for y, z in ((-.37, .84), (.37, .84), (.335, 1.06), (-.335, 1.06))], (x - .06, 0, 0), (x + .06, 0, 0), up=Z, edge=.010, soot=low)
        k.box((.34, .82, .05), "paint", at=(x, T.y, 2.70), bevel=.010); k.bearing((x, T.y, T.z), X, .12, .25, oiler=False); k.box((.270, .47, .007), "dark", at=(x, T.y, T.z - .0035), bevel=0); k.lathe([(0, 0), (.030, 0), (.030, .030), (.022, .038), (0, .040)], "brass", at=(x, T.y, T.z + .205), n=12, cap=False)
        for e in (-1, 1): k.box((.22, .095, .10), "cast_iron", at=(x, T.y + e * .243, T.z - .052), bevel=.012); [(k.bolt((x + i * .062, T.y + e * .247, T.z + .046), Z, .023), k.rod((x + i * .062, T.y + e * .247, T.z + .05), (x + i * .062, T.y + e * .247, T.z + .098), .014, "steel", n=8)) for i in (-1, 1)]
        for e in (-1, 1): n_ = Vector((0, e * 2.26, .46)).normalized(); [k.rivets((x + i * .098, T.y + e * .745, .46), (x + i * .098, T.y + e * .365, 2.33), n_, .13, .017) for i in (-1, 1)]
        for e in (-1, 1): k.box((.38, .44, .046), "cast_iron", at=(x, T.y + e * .62, .157), bevel=.008, soot=.2); [k.bolt((x + i * .150, T.y + e * .62 + j * .175, .202), Z, .018) for i in (-1, 1) for j in (-1, 1)]; [k.bolt((x + i * .10, T.y + e * .355, 2.75), Z, .017) for i in (-1, 1)]
    # 3. the vessel with all that turns with it, made about the middle of its trunnions
    N, gear = 56, .70; mouth = Vector((0, -.335, 1.45)); lean = 31; out = Vector((0, -math.sin(math.radians(lean)), math.cos(math.radians(lean)))); M = lambda r, d: ring(r, *(mouth + out * d)[1:], lean); deep = lambda p: (p - T - mouth).dot(out)
    nose = lambda p: max(.10, min(.52, .50 + .44 * deep(p)))
    with k.moves("vessel", T, X, motion.rock(105, .7), bearing=.125, mates=("worm",)), k.place(T):
        k.loft([ring(.72, z=-1.10), ring(.855, z=-.86), ring(.972, z=-.60), ring(.988, z=-.62), ring(1.0, z=-.45), ring(1.0, z=.42), ring(.92, z=.42), ring(.90, z=-.55), ring(.64, z=-1.10)], "paint", closed=True, heat=.14, soot=lambda p: .25 * max(0, 3 - p.z))                            # lower courses of plate
        k.loft([ring(1.012, z=.38), ring(1.012, z=.50), ring(.975, -.015, .70, 3), ring(.885, -.06, .90, 9), ring(.765, -.13, 1.07, 16), ring(.68, -.13, 1.03, 16), ring(.90, z=.5), ring(.90, z=.38)], "paint", closed=True, heat=lambda p: min(.27, nose(p)), soot=lambda p: min(.55, max(0, p.z - 3.4) * .8))
        k.loft([ring(.782, -.122, 1.05, 15.5), ring(.70, -.18, 1.16, 21), ring(.59, -.25, 1.29, 26), ring(.49, -.305, 1.395, 30), M(.452, 0), M(.40, 0), ring(.52, -.25, 1.27, 26), ring(.70, -.122, 1.03, 15.5)], "cast_iron", closed=True, heat=nose, soot=.35)
        k.lathe([(.446, -.055), (.482, -.055), (.490, -.047), (.490, .004), (.482, .012), (.446, .012)], "cast_iron", at=mouth, rot=rx(lean), n=44, closed=True, heat=.43); [k.bolt(mouth + rx(lean) @ Vector((math.cos(a) * .488, math.sin(a) * .488, -.022)), rx(lean) @ Vector((math.cos(a), math.sin(a), 0)), .014, heat=.4) for a in [i * tau / 12 for i in range(12)]]      # the ring that holds the lining
        W = [(.315, -.304, 1.399, 31), (.37, -.27, 1.30, 27), (.48, -.20, 1.15, 20), (.62, -.11, .98, 12), (.72, -.03, .76, 5), (.78, 0, .50, 0), (.78, 0, .24, 0), (.78, 0, -.02, 0), (.78, 0, -.30, 0)]
        skin(k, [M(.44, -.02), M(.44, .030), M(.42, .046), M(.35, .046), M(.325, .028), *(ring(*w) for w in W)], "firebrick", cap=True, back=False, heat=lambda p: .86 if p.z < T.z - .29 else max(.46, min(.60, .48 - .12 * deep(p))), soot=.45, frost=.3, tone=.4)
        vs, hs = [], []
        for i in range(len(W) - 1):                                                                    # its bricks, each with a heat of its own, dark joints between them
            for c in range(1 if i < 2 else 2):
                m = 1 if i < 2 else 2; w0, w1 = ([p + (q - p) * (c + e) / m for p, q in zip(W[i], W[i + 1])] for e in (.07, .95)); n = round(tau * w0[0] / .24); shift = (i * 2 + c) % 2 / 2
                for j in range(n):
                    hot = r_(-.07, .06)
                    for h in (0, 1):
                        for w, e in ((w0, h), (w0, h + 1), (w1, h + 1), (w1, h)): t = (j + shift + .035 + .465 * e) * tau / n; a, d = math.radians(w[3]), w[0] - .006; vs.append((d * math.cos(t), w[1] + d * math.sin(t) * math.cos(a), w[2] + d * math.sin(t) * math.sin(a))); hs.append(hot + min(.84, .50 + .24 * (mouth - Vector(vs[-1])).dot(out)) - r_(0, .05) - .30 * min(1, max(0, 2.6 * noise.noise(Vector(vs[-1]) * 3.1) - .15)))
        each = iter(hs); k.add(vs, [[i, i + 1, i + 2, i + 3] for i in range(0, len(vs), 4)], "firebrick", heat=lambda p: next(each), soot=.4, frost=.2, back=False)
        for q, r in ((1, 0), (6, .26), (12, .52)): [k.lathe([(0, 0), (.042, 0)], "dark", at=(math.cos(i * tau / q) * r, math.sin(i * tau / q) * r, -.2975), n=10, heat=.3, frost=.2, back=False) for i in range(q)]                                    # the holes the wind comes through
        p0, p1 = M(.322, .034)[33] + Y * .035, Vector((0, -.05, -.292)); f = Vector((0, p1.z - p0.z, p0.y - p1.y)).normalized(); f = f if f.y > 0 else -f; rows = []        # steel on its way out: it lies against the front wall, from the bottom to the lip, so that one sees it only while the vessel lies
        for w, hw, d in ((.440, .035, .040), (.418, .085, .054), (.385, .105, .058), (.350, .135, .054)): rows.append([mouth + out * (d - .012 * abs(j / 4 - 1) ** 3) + rx(lean) @ Vector((x, -math.sqrt(w * w - x * x) + .012 * noise.noise(Vector((x * 30, w, 0))), 0)) for j in range(9) for x in [.02 + hw * (j / 4 - 1)]])
        for i in range(2 * len(W) - 1):
            r, y, z, a = [q + (s - q) * (i % 2) / 2 for q, s in zip(W[i // 2], W[min(i // 2 + 1, len(W) - 1)])]; r -= .010; a = math.radians(a); s = -(Vector((0, y, z)) - p0).dot(f) / (r * (math.cos(a) * f.y + math.sin(a) * f.z)); s = max(-1, min(1, s)); hw = r * math.sqrt(max(.0004, 1 - s * s)); rows.append([Vector((hw * (j / 4 - 1), y + r * s * math.cos(a), z + r * s * math.sin(a))) for j in range(9)])
        k.add([p + f * .010 * noise.noise(p * 9) for q in rows for p in q], [[9 * i + j, 9 * i + j + 1, 9 * i + 10 + j, 9 * i + 9 + j] for i in range(len(rows) - 1) for j in range(8)], "scale", heat=lambda p: max(.40, .98 - .55 * min(1, max(0, 3.0 * noise.noise((p - T) * 7.5) + .10))), frost=.2, tone=.3, back=False, smooth=True, loose=True)
        for i, g in enumerate((214, 238, 300, 318)): a = math.radians(g); k.ember(mouth + rx(lean) @ Vector((math.cos(a) * .395, math.sin(a) * .395, .044)), (r_(.10, .17), r_(.07, .10), r_(.035, .05)), r_(.46, .56), "scale", frost=.6, turn=rx(lean) @ Matrix.Rotation(a + math.pi / 2, 3, "Z"), rough=.22)       # iron frozen on the lip
        for r, y, z, t, m in ((.988, 0, -.575, 0, 40), (1.011, 0, .435, 0, 40), (.756, -.139, 1.083, 17, 30)):
            for i in range(m): a = i * tau / m; o = Vector((math.cos(a), math.sin(a) * math.cos(math.radians(t)), math.sin(a) * math.sin(math.radians(t)))); k.rivet(Vector((0, y, z)) + o * r, o, .015, "paint" if r > .8 else "cast_iron", heat=.12 if r > .8 else .3, back=False)
        for a in (55, 125, 235, 305):                                                                 # upright seams: a strap with two rows of rivets
            with k.place((0, 0, 0), a):
                k.bar((1.004, 0, .205), (1.012, 0, .405), .11, .016, up=X, heat=.12); [k.rivet((1.017, e * .032, z), X, .013, back=False) for e in (-1, 1) for z in (.25, .31, .37)]; k.bar((.998, 0, -.56), (1.004, 0, -.205), .11, .016, up=X, heat=.12); [k.rivet((1.009, e * .032, z), X, .013, back=False) for e in (-1, 1) for z in (-.51, -.44, -.37, -.30)]
        k.lathe([(.995, -.21), (1.11, -.21), (1.12, -.20), (1.12, -.16), (1.065, -.14), (1.065, .14), (1.12, .16), (1.12, .20), (1.11, .21), (.995, .21)], "cast_iron", n=48, closed=True)                                                         # the belt, with ribs between its flanges
        for i in range(24):
            if i % 12 in (0, 1, 11): continue
            with k.place((0, 0, 0), i * 15): k.box((.056, .034, .306), "cast_iron", at=(1.088, 0, -.153), bevel=0)
        for i in range(8):                                                                             # the bottom comes off: lugs on the shell, bolts with wedges
            with k.place((0, 0, 0), 22.5 + 45 * i): k.box((.11, .09, .12), "cast_iron", at=(.795, 0, -1.03), bevel=.008); k.rod((.812, 0, -1.215), (.812, 0, -.845), .020, "steel", n=8); k.box((.07, .022, .045), "steel", at=(.812, 0, -.912), bevel=0); k.bolt((.812, 0, -1.185), -Z, .024)
        k.lathe([(0, -1.19), (.845, -1.19), (.86, -1.175), (.86, -1.11), (.845, -1.095), (0, -1.095)], "cast_iron", n=44, cap=False, heat=.26)
        k.lathe([(0, -1.42), (.30, -1.42), (.50, -1.385), (.545, -1.335), (.545, -1.235), (.62, -1.235), (.62, -1.185), (0, -1.185)], "paint", n=36, cap=False, heat=.2); [k.bolt((math.cos(a) * .585, math.sin(a) * .585, -1.235), -Z, .017) for a in [i * tau / 16 for i in range(16)]]
        for q, r in ((1, 0), (6, .23)): [(k.lathe([(0, -.022), (.044, -.022), (.052, -.014), (.052, .02), (0, .02)], "cast_iron", at=(math.cos(i * tau / q) * r, math.sin(i * tau / q) * r, -1.42), n=12, cap=False), k.bolt((math.cos(i * tau / q) * r, math.sin(i * tau / q) * r, -1.442), -Z, .014, "brass")) for i in range(q)]
        for e in (-1, 1):                                                                              # trunnions
            with k.face((0, 0, 0), (e, 0, 0)): k.lathe([(0, .96), (.345, .96), (.36, .975), (.36, 1.10), (.345, 1.125), (.235, 1.135), (.175, 1.20), (.165, 1.235), (.12, 1.24), (.12, 1.61 if e > 0 else 1.80), (.11, 1.62 if e > 0 else 1.81), (0, 1.62 if e > 0 else 1.81)], "cast_iron", n=30, cap=False); [k.bolt((math.cos(a) * .30, math.sin(a) * .30, 1.122), Z, .020) for a in [(i + .5) * tau / 10 for i in range(10)]]
        k.pipe([(1.15, 0, -.10), (1.15, 0, -1.29), (.50, 0, -1.29)], .070, "paint", n=16, bend=.17, heat=.1); [k.flange((1.15, 0, z), Z, .070, "cast_iron") for z in (-.215, -.80)]; k.flange((.64, 0, -1.29), X, .070, "cast_iron")
        with k.face((-1.72, 0, 0), X):                                                                # the gear: a toothed ring on a cream wheel with six spokes
            q = math.pi * gear / N; pts = [(rr, i * tau / N + e) for i in range(N) for rr, e in ((gear - q * .62, -tau / N * .32), (gear + q * .55, -tau / N * .14), (gear + q * .55, tau / N * .14), (gear - q * .62, tau / N * .32))]
            k.loft([[Vector(((rr if o else .575) * math.cos(a), (rr if o else .575) * math.sin(a), z)) for rr, a in pts] for o, z in ((1, -.05), (1, .05), (0, .05), (0, -.05))], "cast_iron", closed=True); k.flywheel((0, 0, 0), Z, .59, .085, 6, hub=.18, rim=.075)
            [k.bolt((math.cos(a) * .612, math.sin(a) * .612, e * .05), (0, 0, e), .013) for a in [i * tau / 12 for i in range(12)] for e in (-1,)]
    # 4. what turns it: a worm under the gear, coupled to a motor; both stand on a shelf that brackets and the column behind carry
    pitch = tau * gear / N; w = Vector((T.x - 1.72, T.y, T.z - gear - .0836)); y0 = T.y - pitch * 3.25
    with k.moves("worm", w, -Y, motion.rock(105 * N, .7), bearing=.04): k.screw((w.x, y0, w.z), (w.x, y0 + 7 * pitch, w.z), .085, pitch); k.rod((w.x, 1.79, w.z), (w.x, 2.875, w.z), .035, "steel", n=14); k.rod((w.x, 2.84, w.z), (w.x, 2.915, w.z), .066, "cast_iron", n=16); [k.bolt((w.x + math.cos(a) * .044, 2.84, w.z + math.sin(a) * .044), -Y, .011) for a in (0, tau / 3, 2 * tau / 3)]
    for y in (1.90, 2.72): k.bearing((w.x, y, w.z), Y, .035, .13, oiler=False)
    k.rod((w.x, 2.918, w.z), (w.x, 2.955, w.z), .066, "cast_iron", n=16); k.motor((w.x, 3.155, w.z), -Y, .115, .32, .06, .13); k.box((.36, 1.68, .05), "paint", at=(.28, 2.55, w.z - .18), bevel=.008); k.box((.18, .09, .10), "paint", at=(.475, 3.345, w.z - .274), bevel=.006)
    for y in (1.94, 2.66): k.casting([(.12, w.z - .176), (.12, w.z - .22), (.455, w.z - .52), (.455, w.z - .176)], (0, y + .02, 0), (0, y - .02, 0), up=Z, edge=.006)
    # 5. the frame that carries the hood: two columns behind the stands, arms to the front with a brace under each, beams across
    for x in (.58, 3.42):
        k.foot((x, 3.40, .157), .24); k.beam((x, 3.40, .205), (x, 3.40, 5.352), .14, up=Y, soot=low); k.beam((x, 3.50, 5.42), (x, 1.00, 5.42), .14); k.beam((x, 3.36, 4.30), (x, 2.36, 5.36), .08, "O", wide=.07)
        for y, z in ((3.325, 4.24), (2.32, 5.342)): k.box((.09, .16 if z > 5 else .014, .014 if z > 5 else .20), "paint", at=(x, y, z - (0 if z > 5 else .06)), bevel=.003)
    for y in (1.10, 3.02, 3.40): k.beam((.586, y, 5.42), (3.414, y, 5.42), .11, "I", wide=.09)
    # 6. the hood: sheet, a stiff rim, a band; it is higher behind, where the chute comes in. Two rods in front and two brackets behind hang it on the beams
    mid = lambda off, z: k.oblong((2, 1.94, z), 1.06 + 2 * off, 1.00 + 2 * off, .22 + off); top = lambda r: k.oblong((2, 2.0, 5.725), 2 * r, 2 * r, r); warm = lambda p: .24 * max(0, min(1, (5.6 - p.z) * 1.6)); lip = .30
    def low_(off, dz): return [m + (b - m) * (.58 - lip * (m.y - 1.10) - dz) / (.58 + lip * (b.y - m.y)) for m, b in zip(mid(off, 5.50), k.oblong((2, 2.03, 4.92), 1.70 + 2 * off, 1.86 + 2 * off, .16 + off))]
    k.loft([low_(-.016, 0), low_(.034, 0), low_(.034, .065), low_(0, .08), mid(0, 5.50), mid(.016, 5.495), mid(.016, 5.55), mid(-.012, 5.555), top(.315), top(.295), mid(-.030, 5.535), mid(-.016, 5.50)], "paint", closed=True, heat=warm, soot=lambda p: .45 * max(0, min(1, (5.45 - p.z) * 2.2)))
    for x in (1.34, 2.66): k.rod((x, 1.095, 4.95), (x, 1.095, 5.37), .014, "steel", n=8); k.box((.07, .06, .05), "cast_iron", at=(x, 1.09, 4.955), bevel=.006); [k.bolt((x, 1.095, z), e, .020) for z, e in ((5.475, Z), (4.955, -Z))]
    for x in (1.54, 2.46): k.bar((x, 3.01, 5.412), (x, 2.44, 5.475), .07, .014, up=X); k.box((.09, .014, .09), "paint", at=(x, 2.452, 5.435), bevel=.003); [k.bolt((x + e * .028, 2.462, 5.48), Y, .011) for e in (-1, 1)]
    for i in range(4):                                                                                  # rivets where the sheets meet the rim
        n = 9; P = low_(0, .115); p, q = P[4 * i + 3], P[(4 * i + 4) % 16]; o = (q - p).cross(mid(0, 5.5)[4 * i + 3] - p).normalized(); [k.rivet(p.lerp(q, (j + .5) / n), o, .013, back=False) for j in range(n)]
    k.flue((2, 2.0, 5.718), .30, .92, heat=.25)
    # 7. pig iron, still glowing, and lime for the slag: port, lift, and the chute over the mouth
    def pig(at, size):
        d = k.dice("pig", at); lime = d.random() < .16
        if abs(at[0]) < .01: return
        if lime: k.lump(at, size * 1.05, "lime", heat=.1)
        else: k.box((size * .74, size * 1.45, size * .62), "scale", at=Vector(at) - Z * size * .32, rot=Matrix.Rotation(d.uniform(-.16, .16), 3, "Z") @ ry(d.uniform(-14, 14)), bevel=0, taper=(.66, .90), heat=lambda p, h=d.uniform(.54, .66): h - (.12 if p.z > at[2] else 0), frost=.5, loose=True)
    k.item_port("+y", 2, "pig iron", "in", deep=.55, legs=2, fine=True); end = Vector((2, 2.15, 4.80))
    with k.on("+y", 2.5, into=.55): k.lift(spout=(-.5, 4.45 - end.y, end.z), port=0, load=pig, heat=.7)
    a, b, g = Vector((1.5, 4.45 - .428, end.z + math.hypot(.5, 1.872) * math.tan(math.radians(40)))), end, Vector((.75, -1.872, 0)).normalized()
    def slide(s, u):                                                                                    # the floor of the lift's chute, s from -1 to 1 across it
        p, r = a - Y.cross(Z) * s * .1305, b + g.cross(Z) * s * .1305; m = (r - p).length; q = p * (2 * u ** 3 - 3 * u * u + 1) + r * (3 * u * u - 2 * u ** 3) - Y * m * (u ** 3 - 2 * u * u + u) + g * m * (u ** 3 - u * u); q.z = a.z + (b.z - a.z) * u; return q
    for i in range(11):
        u = .07 + .044 * i; e = (-.52, .52, 0)[i % 3] + r_(-.08, .08); p = slide(e, u); d = (slide(e, u + .03) - slide(e, u - .03)).normalized(); c = (slide(e + .3, u) - slide(e - .3, u)).normalized(); n = c.cross(d).normalized(); lie = Matrix((d.cross(n), d, n)).transposed() @ Matrix.Rotation(r_(-.40, .40), 3, "Z")
        if i % 6 == 4: k.lump(p + n * .020, .085, "lime", heat=.1)
        else: k.box((.062, .125, .048), "scale", at=p + n * -.003, rot=lie, bevel=.008, taper=(.66, .90), heat=r_(.52, .66), frost=.5, loose=True)
    for x, y, t in ((1.40, 4.80, .3), (1.59, 4.72, -.5), (1.47, 4.60, 1.2), (1.63, 4.88, 1.7), (1.34, 4.66, -1.0)): k.box((.062, .125, .048), "scale", at=(x, y, .501), rot=Matrix.Rotation(t, 3, "Z"), bevel=.008, taper=(.66, .90), heat=r_(.50, .64), frost=.5, loose=True)
    u = 1 - .87 / 1.872; q = slide(0, u); d = (slide(0, u + .02) - slide(0, u - .02)).normalized(); c = (slide(.3, u) - slide(-.3, u)).normalized(); n = c.cross(d).normalized(); k.box((.23, .022, q.z - .021 - 5.47), "cast_iron", at=(q.x, 3.02, 5.472), rot=Matrix.Rotation(math.atan2(d.x, -d.y), 3, "Z"), bevel=.002); k.box((.25, .07, .012), "cast_iron", at=(q.x, 3.035, 5.471), rot=Matrix.Rotation(math.atan2(d.x, -d.y), 3, "Z"), bevel=.003)      # a saddle under the chute, on the beam behind the hood
    lie = Matrix((d.cross(n), d, n)).transposed(); tip = q + lie @ Vector((-.185, -.02, .325)); hook = Vector((2.16, 3.975, 3.68)); w = (hook - tip).normalized()             # over it a gate: it holds the iron back while the vessel lies. A cord from its arm goes down to the platform
    with k.place(q, rot=lie):
        for s in (-1, 1): k.bar((s * .152, 0, -.031), (s * .152, 0, .240), .045, .012, up=X)
        k.bar((-.158, 0, -.025), (.158, 0, -.025), .045, .012, up=Z)
        with k.moves("charge_gate", (0, 0, .215), X, motion.setting(0, 70, run=0), bearing=.03): k.rod((-.205, 0, .215), (.175, 0, .215), .012, "steel", n=8); k.box((.226, .012, .200), "cast_iron", at=(0, 0, .012), bevel=.003); k.link((-.185, 0, .215), .022, (-.185, -.02, .325), .016, X, .014, "trim")
    k.rope([tip, hook], .007); k.rod(hook - w * .36, hook - w * .24, .016, "timber", n=10)
    # 8. the platform: from here the vessel is turned and the flame watched
    k.deck((2.02, 3.93), (3.78, 4.90), 2.60)
    for x in (2.09, 3.71):
        for y in (4.00, 4.83): k.foot((x, y, 0), .18); k.beam((x, y, .045), (x, y, 2.51), .10, "I", up=Y); k.bar((x, y + (.05 if y < 4.5 else -.05), 2.02), (x, y + (.36 if y < 4.5 else -.36), 2.51), .05, .012, up=X)
    k.railing([(2.05, 4.02, 2.6), (2.05, 4.87, 2.6), (3.75, 4.87, 2.6), (3.75, 4.66, 2.6)])
    for i in range(3): k.box((.458, .014, 1.02), "steel", at=(2.275 + .468 * i, 3.948, 2.61), bevel=.003, soot=lambda p: .5 * max(0, 3.4 - p.z)); [k.bolt((2.275 + .468 * i + e * .19, 3.941, z), -Y, .013) for e in (-1, 1) for z in (2.72, 3.12, 3.52)]
    for x in (2.065, 2.509, 2.977, 3.425): k.beam((x, 3.975, 2.59), (x, 3.975, 3.66), .045, "L", up=Y)
    k.beam((2.04, 3.975, 3.67), (3.455, 3.975, 3.67), .05, "O"); k.railing([(3.455, 3.975, 2.6), (3.75, 3.975, 2.6), (3.75, 4.20, 2.6)])
    for e in (-1, 1): k.bar((3.945, 4.43 + e * .20, .0), (3.945, 4.43 + e * .20, 3.62), .055, .014, up=Y); k.box((.19, .05, .05), "paint", at=(3.86, 4.43 + e * .20, 2.53), bevel=.004); k.bar((3.945, 4.43 + e * .20, 3.60), (3.752, 4.43 + e * .22, 3.60), .05, .014, up=Z); k.box((.10, .10, .02), "cast_iron", at=(3.94, 4.43 + e * .20, 0), bevel=.004)      # the ladder
    for i in range(9): k.rod((3.945, 4.23, .24 + i * .28), (3.945, 4.63, .24 + i * .28), .014, "steel", n=6)
    k.chain([(3.75, 4.215 + .445 * i / 8, 3.56 - .10 * (1 - (i / 4 - 1) ** 2)) for i in range(9)], .066, .0055)                          # across the ladder's opening
    c = Vector((2.70, 4.13, 2.60)); O = lambda w_, d_, r, z: k.oblong((c.x, c.y, z), w_, d_, r)            # the controller: a drum with contacts in a cast case, its crank on the lid
    k.loft([O(.40, .30, .05, 2.595), O(.40, .30, .05, 2.625), O(.33, .24, .10, 2.64), O(.31, .22, .10, 3.46), O(.36, .27, .12, 3.475), O(.36, .27, .12, 3.505), O(.22, .16, .07, 3.535)], "paint"); k.box((.20, .012, .56), "cast_iron", at=(c.x, c.y + .115, 2.78), bevel=.004); [k.bolt((c.x + e * .08, c.y + .120, z), Y, .012, "brass") for e in (-1, 1) for z in (2.82, 3.30)]
    with k.moves("tilt_handle", (c.x, c.y, 3.53), Z, motion.setting(-70, 70), bearing=.06): k.rod((c.x, c.y, 3.52), (c.x, c.y, 3.60), .022, "brass", n=10); k.link((c.x, c.y, 3.585), .034, (c.x, c.y + .19, 3.585), .024, Z, .024, "trim"); k.rod((c.x, c.y + .19, 3.58), (c.x, c.y + .19, 3.70), .016, "timber", n=10)
    f = Vector((3.565, 4.12, 2.97)); g = Vector((3.605, T.y + .13, 2.60)); k.box((.16, .30, .03), "cast_iron", at=(f.x, f.y, 2.597), bevel=.005); [k.casting([(f.y - .10, 2.62), (f.y + .10, 2.62), (f.y + .03, 3.01), (f.y - .03, 3.01)], (f.x + e * .045 - .008, 0, 0), (f.x + e * .045 + .008, 0, 0), up=Z, edge=.004) for e in (-1, 1)]      # the blast lever; a rod goes from its foot to the slide valve
    with k.moves("blast_lever", f, X, motion.setting(0, -16), bearing=.20): k.lever(f - Z * .20, f + Vector((0, .03, .76)), .015, "trim"); k.rod(f - X * .07, f + X * .07, .016, "steel", n=10)
    k.rod(f - Z * .19 + X * .02 - Y * .01, g, .011, "steel", n=8); k.lathe([(.084, -.06), (.150, -.06), (.150, -.035), (.115, -.030), (.115, .030), (.150, .035), (.150, .06), (.084, .06)], "cast_iron", at=(3.725, T.y, 2.66), n=22, closed=True); k.rod((3.58, T.y, 2.66), (3.86, T.y, 2.66), .020, "steel", n=10); k.bar((3.605, T.y - .01, 2.665), (3.605, T.y + .145, 2.595), .036, .014, "steel", up=X); k.rod((3.59, g.y, g.z), (3.625, g.y, g.z), .015, "brass", n=8)
    # 9. the wind: port, stop valve, slide valve worked from the platform, the gland on the hollow trunnion, a gauge on the platform
    k.pipe_port("+x", 2, "air", "in", deep=.21); v = Vector((3.725, 2.5, 0)); k.pipe([(3.95, 2.5, .5), (v.x, 2.5, .5), (v.x, 2.5, 1.95), (v.x, T.y, 2.42), (v.x, T.y, T.z), (3.60, T.y, T.z)], .085, "paint", n=18, bend=.13); wheel = k.valve((v.x, 2.5, 1.17), Z, .085, up=Y, name="stop_valve"); [k.flange((v.x, 2.5, 1.17 + e * .2275), Z, .085, "cast_iron") for e in (-1, 1)]
    with k.face((0, T.y, T.z), X): k.lathe([(.10, 3.575), (.175, 3.575), (.185, 3.585), (.185, 3.615), (.175, 3.625), (.125, 3.625), (.115, 3.655), (.10, 3.655)], "brass", n=26, closed=True); [k.bolt((math.cos(i * tau / 6) * .152, math.sin(i * tau / 6) * .152, 3.625), Z, .015) for i in range(6)]
    g = Vector((3.18, 3.985, 4.16)); k.rod((g.x, g.y, 3.68), (g.x, g.y, 4.06), .016, "paint", n=8); k.box((.05, .05, .03), "cast_iron", at=(g.x, g.y, 4.05), bevel=.004); k.gauge(g, (0, 1, .12), .085, name="blast_pressure"); k.pipe([(g.x, 3.93, 4.15), (g.x, 3.925, 4.05), (g.x, 3.925, 2.46), (3.50, 3.925, 2.46), (3.50, 2.95, 2.46), (3.72, 2.60, 2.46), (3.72, 2.37, 2.46)], .012, "copper", n=6, bend=.05); k.rod((g.x, 3.925, 4.15), (g.x, 3.96, 4.15), .012, "copper", n=6); [k.box((.045, .035, .02), "brass", at=(g.x, 3.932, z), bevel=.003) for z in (2.80, 3.30)]; k.box((.05, .035, .02), "brass", at=(3.487, 3.36, 2.452), bevel=.003); [k.box((.022, .034, .068), "brass", at=(x, 3.932, 2.447), bevel=.003) for x in (3.25, 3.44)]
    # 10. the ladle: riveted plate and firebrick, two trunnions in a stand of four posts that steps over the chain; stopper, nozzle
    B, zt = 1.09, 1.42; k.lathe([(0, B), (.355, B), (.38, B + .025), (.434, 1.62), (.355, 1.62), (0, 1.60)], "cast_iron", at=L, n=40, cap=False, heat=.24, soot=.2); notch = math.degrees(math.atan2(.6, -.8)); gap = dict(at=L, n=38, a0=math.radians(notch + 11), a1=math.radians(notch + 349), closed=True)          # from here up the wall has a notch, through which the slag runs off
    k.lathe([(.434, 1.62), (.4425, 1.698), (.376, 1.698), (.376, 1.62)], "cast_iron", heat=.24, soot=.2, **gap); k.lathe([(.355, 1.622), (.355, 1.75), (.365, 1.762), (.425, 1.762), (.437, 1.75), (.437, 1.70), (.370, 1.70), (.370, 1.622)], "firebrick", **{**gap, "a0": math.radians(notch + 10), "a1": math.radians(notch + 350)}, heat=lambda p: max(.34, .62 - 2.3 * max(0, p.z - 1.665)) if (p - L).xy.length < .39 else .32, soot=.4)
    k.lathe([(.438, 1.700), (.466, 1.704), (.468, 1.738), (.438, 1.742)], "cast_iron", heat=.2, **gap)
    for z in (1.18, 1.55): R = .38 + .065 * (z - B - .025) / .605; k.lathe([(R - .004, z - .03), (R + .014, z - .03), (R + .020, z + .03), (R + .002, z + .03)], "paint", at=L, n=40, closed=True); [k.rivet(L + Vector((math.cos(a) * (R + .016), math.sin(a) * (R + .016), z)), (math.cos(a), math.sin(a), 0), .012, back=False) for a in [i * tau / 24 for i in range(24)]]
    pool(k, L + Z * 1.665, .358, .96, wild=.20)
    for i in range(15): a, q = 2.4 * i + .6, r_(.075, .135); o = Vector((math.cos(a), math.sin(a), 0)) * .285 * math.sqrt((i + .6) / 15); k.ember(L + o + Z * 1.669, (q, q * r_(.6, .85), .024), r_(.36, .47), "scale", frost=.4, rough=.24, wild=.06)
    for e in (-1, 1):
        k.lathe([(0, .38), (.13, .38), (.13, .425), (.07, .455), (.05, .46), (.05, .66), (.075, .66), (.075, .68), (0, .68)], "cast_iron", at=L + Z * zt, rot=ry(90 * e), n=18, cap=False); x = L.x + e * .54
        k.casting([(L.y - .13, 1.315), (L.y + .13, 1.315), (L.y + .10, 1.46), (L.y + .05, 1.46), (L.y + .049, 1.42), (L.y + .025, 1.374), (L.y - .025, 1.374), (L.y - .049, 1.42), (L.y - .05, 1.46), (L.y - .10, 1.46)], (x - .04, 0, 0), (x + .04, 0, 0), "cast_iron", up=Z, edge=.006)
        k.beam((x, .51, 1.26), (x, 1.69, 1.26), .12, "I", wide=.10)
        for y in (.56, 1.64): z = .10 if y < 1 else .157; k.foot((x, y, z), .17); k.beam((x, y, z + .045), (x, y, 1.202), .09, "I", up=Y, soot=low); k.bar((x, y + (.05 if y < 1 else -.05), .92), (x, y + (.30 if y < 1 else -.30), 1.20), .05, .012, up=X)
    k.beam((1.49, .56, 1.25), (2.51, .56, 1.25), .11, "U", wide=.06); k.beam((1.49, 1.64, 1.25), (2.51, 1.64, 1.25), .11, "U", wide=.06, up=-Z); k.nameplate((2.16, .53, 1.25), wide=.21)
    n_ = Vector((1.82, 1.05, 0)); k.lathe([(0, B + .01), (.095, B + .01), (.095, B - .012), (.062, B - .020), (.056, B - .034), (0, B - .034)], "cast_iron", at=n_, n=18, cap=False, heat=.2); k.lathe([(.048, B - .030), (.034, B - .055), (.016, B - .055), (.016, B - .030)], "firebrick", at=n_, n=14, closed=True, heat=lambda p: .42 + 9 * max(0, B - .030 - p.z)); [k.bolt(n_ + Vector((math.cos(a) * .078, math.sin(a) * .078, B - .014)), -Z, .013, heat=.2) for a in [(i + .5) * tau / 4 for i in range(4)]]
    with k.moves("pour", n_ + Z * .94, Z, motion.shifting(0, .056, run=1)): k.lathe([(0, .934), (.024, .934), (.015, .944), (.0125, .960), (.0135, .992), (0, .992)], "scale", at=n_, n=10, cap=False, heat=.97, frost=.1, loose=True)      # it hides in the mould's steel while the machine is off
    with k.moves("stopper", (n_.x, .62, 1.5), Z, motion.shifting(0, .015), bearing=.03, mates=("stopper_lever",)):                       # it goes up as far as its lever lifts it; its rod goes over the rim to a slide outside
        for i in range(3): k.lathe([(0, 0), (.040, 0), (.045, .008), (.045, .068), (.040, .076), (0, .076)], "firebrick", at=n_ + Z * (1.62 + .076 * i), n=14, cap=False, heat=.62 - .13 * i, frost=.4)
        k.pipe([n_ + Z * 1.84, n_ + Z * 1.955, (n_.x, .62, 1.955), (n_.x, .62, 1.10)], .016, "steel", n=10, bend=.06)
    for z in (1.20, 1.60): k.box((.06, .16, .035), "cast_iron", at=(n_.x, .68, z), bevel=.005)
    q = Vector((n_.x + .045, .56, 1.135)); [k.box((.012, .05, .10), "cast_iron", at=(q.x + e * .028, q.y, 1.105), bevel=.003) for e in (-1, 1)]; k.box((.09, .06, .014), "cast_iron", at=(q.x, q.y, 1.184), bevel=.003)
    with k.moves("stopper_lever", q, X, motion.setting(0, 14), bearing=.10): k.lever(q + Vector((0, .085, -.012)), q + Vector((0, -.31, .045)), .013); k.rod((n_.x - .025, .622, 1.126), (n_.x + .065, .622, 1.126), .011, "steel", n=8); k.rod(q - X * .036, q + X * .036, .012, "steel", n=8)
    # 11. slag: over a spout in the ladle's side, down a runner in which it freezes, out in cakes
    k.item_port("-x", 3, "slag", "out", deep=.36, fine=True); d = Vector((-.8, .6, 0)); run = k.trough(L + d * .362 + Z * 1.636, d, Vector((.33, 1.47, .535)), -X, (.12, .17), .055, "cast_iron", n=12, heat=lambda p: max(.12, .46 - .9 * (p - L - Z * 1.64).length + .28)); vs, glow = [], []; NN, MM = 34, 7
    for i in range(NN + 1):
        for j in range(MM):
            t, e = .86 * i / NN, 2 * j / (MM - 1) - 1; fold = math.sin(tau * (t * 14 + .55 * e * e) + 1.2 * math.sin(t * 17)); grow = min(1, t / .2); high = (.046 - .012 * t) * (1 - abs(e) ** 2.6) + .006 * fold * grow * (1 - e * e); stop = min(1, (1 - i / NN) * 5) ** .5
            vs.append(run(e * .92, t) + Z * (high * stop - .003)); glow.append(max(.32, .93 - .56 * t - .18 * abs(e) ** 3 - (.12 * grow if fold > 0 else 0) + r_(-.03, .03)))
    each = iter(glow); k.add(vs, [[MM * i + j, MM * i + j + 1, MM * i + MM + j + 1, MM * i + MM + j] for i in range(NN) for j in range(MM - 1)], "scale", smooth=True, heat=lambda p: next(each), frost=.3, tone=0, back=False)
    for u, e, q, h in ((.885, .20, .105, .50), (.935, -.34, .095, .46), (.975, .36, .085, .42)):
        d = (run(e, u + .01) - run(e, u - .01)).normalized(); n = (run(e + .2, u) - run(e - .2, u)).cross(d).normalized(); n = n if n.z > 0 else -n; cake(k, run(e, u) - n * .002, q, h, 0, Matrix((d.cross(n), d, n)).transposed())
    for x, y, z, q, h in ((.245, 1.40, 0, .17, .47), (.17, 1.60, 0, .17, .43), (.095, 1.43, 0, .14, .40), (.30, 1.67, 0, .12, .45), (.12, 1.28, 0, .12, .37), (.080, 1.72, 0, .11, .34), (.205, 1.49, .037, .12, .49)): cake(k, (x, y, .4975 + z), q, h, x * 4000)
    q = run(0, .52); d = (run(0, .55) - run(0, .49)).normalized(); c = (run(.5, .52) - run(-.5, .52)).normalized(); n = c.cross(d).normalized(); n = n if n.z > 0 else -n; k.box((.05, .05, q.z - .188), "paint", at=(q.x, q.y, .157), bevel=.004); k.foot((q.x, q.y, .157), .11); k.box((.180, .12, .016), "cast_iron", at=q - Z * .010 - n * .017, rot=Matrix((c, n.cross(c), n)).transposed(), bevel=.003)
    [k.box((.014, .07, .060), "cast_iron", at=q + c * s * .092 - Z * .010 - n * .016, rot=Matrix((c, n.cross(c), n)).transposed(), bevel=0) for s in (-1, 1)]
    # 12. the chain of moulds: links of one length, pin to pin, a mould on every second one, sprockets with eight teeth. Full ones go right under the ladle, turn over at the head and come back empty below
    p, zc, ys, xt, xh, rate = .12, .70, 1.05, .80, 2.72, 5; Rp = p / 2 / math.sin(math.pi / 8); o = k.oblong; chain = [a + b for a in ("links_", "link_on_", "sprocket_", "link_off_", "moulds_", "mould_on_", "mould_over_", "mould_off_") for b in ("head", "tail")]
    pin = lambda s: Vector((s * p, 0, Rp)) if s <= 0 else Vector(((4 - s) * p, 0, -Rp)) if s >= 4 else Vector((math.sin(s * tau / 8), 0, math.cos(s * tau / 8))) * Rp; mid_ = lambda j: (pin(j) + pin(j + 1)) / 2; way = lambda j: 0 if j < 0 else 180 if j > 3 else 22.5 + 45 * j            # pin 0 stands on top of the wheel, pin 4 below; link j goes from pin j to the next, way: how far it has turned
    eye = [(s * p / 2 + math.cos(a) * .020, math.sin(a) * .020) for s, b in ((1, -90), (-1, 90)) for a in [math.radians(b + 45 * i) for i in range(5)]]; teeth = [(math.cos(a) * r, math.sin(a) * r) if c is None else (math.cos(a) * Rp + math.cos(a + c) * .0275, math.sin(a) * Rp + math.sin(a + c) * .0275) for i in range(8) for a, r, c in [(i * tau / 8, 0, math.radians(c)) for c in (-100, -140, 180, 140, 100)] + [((i + .5) * tau / 8 + e, .177, None) for e in (-.09, .09)]]
    def link():
        for s in (-1, 1):
            with k.place((0, s * .236, 0), s * 3.8): k.extrude(eye, (0, .0037, 0), (0, -.0037, 0), "steel", edge=0)
            k.lathe([(.026, 0), (.026, .028), (0, .028)], "steel", at=(p / 2, s * .242, 0), rot=rx(-90 * s), n=10, cap=False, back=False)
    def mould(full):
        k.loft([o((0, 0, .012), .190, .41, .02, 1), o((0, 0, .138), .218, .441, .02, 1), o((0, 0, .144), .238, .451, .02, 1), o((0, 0, .160), .238, .451, .02, 1), o((0, 0, .160), .182, .395, .02, 1), o((0, 0, .045), .130, .350, .02, 1)], "cast_iron", smooth=False, heat=.26 if full else .1); k.box((.05, .468, .014), "steel", at=(0, 0, 0), bevel=0); [k.box((.075, .030, .050), "cast_iron", at=(0, s * .217, -.006), bevel=0) for s in (-1, 1)]
        if full: h = iter([.60] * 8 + [.64] * 8 + [.90 - .04 * (j % 3) for j in range(8)] + [.86] * 8); k.loft([o((0, 0, .09), .156, .372, .02, 1), o((0, 0, .126), .172, .386, .02, 1), o((0, 0, .134), .126, .338, .03, 1), o((0, 0, .137), .05, .20, .02, 1)], "scale", heat=lambda p: next(h), frost=.3, loose=True)
    def turning(name, a, b, rate, make):
        """What goes from the place of link a to that of link b in one cycle, about the one point that lies as far from both."""
        g, h, w = mid_(a), mid_(b), way(b) - way(a); d = h - g
        with k.moves(name, (g + h) / 2 + Vector((d.z, 0, -d.x)) / 2 / math.tan(math.radians(w / 2)), Y, motion.loop(0, rate, w), bearing=.02, mates=chain), k.place(g, rot=ry(way(a))): make()
    for e, x in (("head", xh), ("tail", xt)):
        with k.place((x, ys, zc), rot=ry(180 * (x == xt))):
            with k.moves("links_" + e, (0, 0, 0), X, motion.loop(p, 2 * rate), mates=chain):
                for j in range(-16, -1):
                    with k.place(mid_(j)): link()
            with k.moves("sprocket_" + e, (0, 0, 0), Y, motion.loop(0, 2 * rate, 45), bearing=.05, mates=chain):
                for j in range(3):
                    with k.place(mid_(j), rot=ry(way(j))): link()
                for s in (-1, 1): k.extrude(teeth, (0, s * .255 + .010, 0), (0, s * .255 - .010, 0), "cast_iron", edge=0); k.rod((0, s * .225, 0), (0, s * .284, 0), .052, "cast_iron", n=14); [k.lathe([(0, 0), (.021, 0)], "dark", at=(math.cos((i + .5) * tau / 4) * .092, s * .2670, math.sin((i + .5) * tau / 4) * .092), rot=rx(90 * -s), n=10, back=False) for i in range(4)]
                k.rod((0, -.43 if x == xh else -.37, 0), (0, .37, 0), .030, "steel", n=12)
            with k.moves("moulds_" + e, (0, 0, 0), X, motion.loop(2 * p, rate), mates=chain):
                for j in range(-16, -3, 2):
                    with k.place(mid_(j)): mould(x == xh and j > -9)
            turning("link_on_" + e, -1, 0, 2 * rate, link); turning("link_off_" + e, 3, 4, 2 * rate, link); turning("mould_on_" + e, -2, 0, rate, lambda: mould(x == xh)); turning("mould_over_" + e, 0, 2, rate, lambda: mould(x == xh)); turning("mould_off_" + e, 2, 4, rate, lambda: mould(False))
    for s in (-1, 1):
        y = ys + s * .325; k.beam((xt - .12, y, zc - .14), (xh + .13, y, zc - .14), .12, "U", up=Z * -s, soot=.15); [k.bearing((x, y, zc), Y, .030, .08, oiler=s < 0) for x in (xt, xh)]
        k.bar((xt + .14, ys + s * .263, zc + Rp - .0325), (xh - .14, ys + s * .263, zc + Rp - .0325), .036, .010, "steel", up=Z); k.bar((xt + .14, ys + s * .272, zc - Rp - .0325), (xh - .14, ys + s * .272, zc - Rp - .0325), .056, .010, "steel", up=Z)
        for x in (1.04, 1.52, 2.00, 2.48): k.box((.05, .020, Rp + .049), "paint", at=(x, ys + s * .289, zc - .085), bevel=.003)
        for x in (.88, 1.76, 2.62): k.foot((x, y, .10), .14); k.beam((x, y, .145), (x, y, zc - .194), .07, "O", soot=low)
    # its drive: a motor with its gears in a round case, straight on the shaft of the head
    k.loft([k.oblong((xh + .005, .435, z), w_, d_, c_) for z, w_, d_, c_ in ((.097, .17, .52, .03), (.125, .17, .52, .03), (.150, .145, .47, .04), (.33, .115, .40, .04), (.50, .130, .43, .04), (.525, .172, .49, .03), (.552, .172, .49, .03))], "paint", soot=low); [k.bolt((xh + .005 + e * .055, y, .125), Z, .013) for e in (-1, 1) for y in (.20, .67)]; k.box((.13, .085, .06), "paint", at=(xh, .585, .55), bevel=.006); k.motor((xh, .37, zc), Y, .095, .25, .03, .15); k.lathe([(0, 0), (.115, 0), (.130, .012), (.130, .088), (.115, .10), (.05, .104), (0, .104)], "paint", at=(xh, .635, zc), rot=rx(90), n=24, cap=False); [k.bolt((xh + math.cos(a) * .105, .531, zc + math.sin(a) * .105), -Y, .012) for a in [i * tau / 8 for i in range(8)]]
    # 13. steel: the apron, a table of rollers that falls a little, the port
    k.chute((3.050, ys, .600), (3.235, ys, .535), .44, .07); k.box((.030, .40, .026), "paint", at=(3.185, ys, .518), bevel=.003); k.rollers((3.5, .475, .502), (3.5, 1.40, .530), .58, .135, .032); k.item_port("-y", 3, "steel", "out", deep=.46)
    k.box((.70, .020, .16), "paint", at=(3.5, 1.415, .44), bevel=.004); k.bar((3.843, .474, .540), (3.843, 1.407, .568), .18, .014, up=X); k.bar((3.843, .474, .634), (3.843, 1.407, .662), .034, .016, "trim", up=Z); [k.bolt((3.849, y, .470 + .03 * y), X, .014) for y in (.60, .72, 1.18, 1.30)]
    for y, x, t, h in ((1.02, 3.46, 4, .84), (.64, 3.52, -5, .80), (.20, 3.49, 3, .74)): ingot(k, (x, y, .553 + max(0, y - .475) * .0303), h, t)
    # 14. for people: the main switch, pipes with the wires to all motors
    k.switch_post((.64, .40, .10), -Y, "power", high=1.32, moves="main_switch", needle="load_needle"); k.hand("switch", (.64, .10, 1.42)); k.hand("stopper", (n_.x + .045, .05, 1.19)); k.hand("stop valve", (3.98, 2.94, 1.17), "+x"); k.hand("controller", (2.70, 4.40, 3.60), "+y"); k.hand("charge gate", (2.20, 4.40, 4.00), "+y")
    k.pipe([(.70, .42, .113), (2.70, .42, .113)], .012, "steel", n=6, bend=0)
    k.pipe([(.64, .44, .113), (.46, .44, .113), (.46, 1.44, .113), (.46, 1.44, .172), (.33, 1.50, .172), (.33, 3.52, .172), (.50, 3.52, .172), (.50, 3.52, 2.52), (.30, 3.40, 2.52), (.28, 3.22, 2.42), (.28, 3.22, 2.34)], .012, "steel", n=6, bend=.05)
    k.pipe([(.50, 3.525, 2.4), (.50, 3.525, 5.52), (1.119, 4.05, 5.75), (1.119, 4.05, 6.55), (1.119, 4.23, 6.55)], .012, "steel", n=6, bend=.05); [k.bar((1.335, 4.026, z), (1.106, 4.050, z), .030, .009, up=Z) for z in (5.90, 6.35)]      # clipped to the frame of the lift
    k.pipe([(2.70, 4.09, 2.60), (2.70, 4.07, 2.46), (2.155, 4.07, 2.46), (2.155, 4.07, .10), (2.155, 3.612, .10), (.40, 3.612, .10), (.40, 3.612, .172), (.40, 3.52, .172), (.33, 3.52, .172)], .012, "steel", n=6, bend=.05)
    [k.box((.05, .05, .024), "cast_iron", at=(.515, 3.505, z), bevel=.003) for z in (.70, 1.50, 3.10, 3.95, 4.80)]
    # 15. collision
    k.collide((0, 0, 0), (4, 5, 1.9)); k.collide((.08, .55, 1.9), (3.92, 3.85, 4.75)); k.collide((.45, .95, 4.75), (3.55, 3.55, 5.72)); k.collide((1.55, 1.55, 5.72), (2.45, 2.45, 6.98)); k.collide((.95, 3.4, 1.9), (1.95, 4.5, 6.75)); k.collide((2.0, 3.9, 1.9), (4.0, 4.95, 3.7))
    return k
