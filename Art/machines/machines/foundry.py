"""Foundry, 4 x 4 x 3 m; the head of its lift stands .4 above. It melts bars and scrap in a pot and casts wheels from it: a tilting crucible furnace with a casting wheel, as in brass and iron foundries about 1920.
Back: the lift brings the metal up, a chute drops it into the pot: a crucible in a steel jacket lined with firebrick. An oil burner low on its left blows a flame round the crucible, which leaves by the gap round its rim. Under it lies a bed of sand, should it break.
Air comes from the blower at the back left, oil runs down from the tank on its stand; both go in through the hollow left trunnion, by a gland in which it turns, so that they stay joined while the pot tips.
Right: worm and worm wheel tip the pot, twice a minute by a motor, or by hand with the cream wheel; a worm holds it wherever it stops.
The spout, iron lined with firebrick, comes down into a deep box, also lined, which two arms of the frames hold; from the box's nozzle an even stream falls into the mould below.
Ten moulding boxes of cast iron, each in two halves, stand on the arms of a wheel that rolls on a ring rail; a pinion on the left drives its toothed ring on by one mould for each pour. The pits have five cores: what comes out is a wheel with spokes. The metal grows solid on its way round the back and the left side.
In front a curved ramp lifts the pin under the mould, the pin lifts the casting out, the slanting blade leads it over the edge onto the slide, and it leaves over the rollers. The empty moulds go on to the next pour.
The switch stands at the front left, with the wire on top of its post; steel pipes take the wires to the four motors.
The wheel moves by one mould and starts again (motion.loop), so that the hot moulds always stand behind the pour and the cold ones before it. The pool in the pot is a part of its own, which stays level; so is the metal in the spout, which hides in its floor until the pot lies over."""
CELLS, FAMILY = (4, 4, 3), "form"
import math
from mathutils import Matrix, Vector, noise
from kit import motion

X, Y, Z, tau, V = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau, Vector
P, C = V((2.94, 3.10, 1.40)), V((2.51, 1.575, 0))                # the middle of the pot's axis: it tips about x, towards the front; the middle of the mould wheel
RM, RO, TOP, AF = .86, 1.08, .67, .63                            # from the wheel's middle to that of a mould and to its outer end; the moulds' upper edge; how far the frames stand from the pot's middle
POUR, STEP, TILT, CYCLE = 60, 36, 66, 2                          # where on the wheel the metal falls, one mould in degrees, how far the pot tips, pours a minute
HOT = (.90, .80, .69, .58, .49)                                  # the metal in the moulds, from the last pour on; the sixth casting is being lifted out, the other moulds are empty
LW = .22                                                         # the lift's width: narrow, so that one looks through between the run that goes up and the one that comes down
def way(deg): return V((math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0))
def radial(o, up=Z): return Matrix((up.cross(o), o.cross(up.cross(o)), o)).transposed()       # a box whose height points along o

def blank(k, at, hot):
    """A casting: a wheel with rim, five spokes and a bored hub, flat on top as the metal stood in its open mould. at: the middle of its underside."""
    q = dict(heat=lambda p: max(.24, hot - .75 * max(0, math.hypot(p.x - at.x, p.y - at.y) - .05) - .5 * max(0, p.z - at.z - .03)), frost=.6, loose=True)
    with k.place(at):
        k.lathe([(.110, .004), (.139, 0), (.146, .008), (.147, .052), (.141, .060), (.112, .060)], "scale", n=20, closed=True, **q); k.lathe([(.019, 0), (.050, 0), (.054, .066), (.019, .066)], "scale", n=12, closed=True, **q)
        for i in range(5): o = way(72 * i + 36); k.box((.040, .046, .068), "scale", at=o * .048 + Z * .032, rot=radial(o), bevel=0, taper=(.86, .9), **q)

def skin(k, rings, mat, first=False, last=False, **q):
    """A part of a closed skin over rings, with a floor at its first or its last ring if asked for."""
    n, m = len(rings[0]), len(rings); k.add([p for r in rings for p in r], [[i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j] for i in range(m - 1) for j in range(n)] + [list(range(n))[::-1]] * first + [[(m - 1) * n + j for j in range(n)]] * last, mat, smooth=True, back=False, **q)

def lid(k, edge, hole, mid, mat, **q):
    """A flat plate with a hole: both outlines run anticlockwise round mid."""
    g = lambda p: math.atan2(p.y - mid.y, p.x - mid.x) % tau; A, B = sorted(edge, key=g), sorted(hole, key=g); n, m = len(A), len(B); at = lambda L, i: g(L[i % len(L)]) + tau * (i // len(L)); fs, i, j = [], 0, 0
    while i < n or j < m:
        if j == m or i < n and at(B, j) + math.pi / m >= (at(A, i) + at(A, i + 1)) / 2: fs.append([i % n, (i + 1) % n, n + j % m]); i += 1
        else: fs.append([i % n, n + (j + 1) % m, n + j % m]); j += 1
    k.add(A + B, fs, mat, back=False, **q)

def fin(k, p, s, z0, z1, wide, d, mat, **q):
    """An upright rib on a wall: p: the middle of its foot on the wall, s: along the wall, to the right as one stands before it; d: how far it stands out. Its ends lie against flanges."""
    o = s.cross(Z); k.add([p + s * x + o * y + Z * z for z in (z0, z1) for x, y in ((-wide / 2, -.002), (-wide / 2, d), (wide / 2, d), (wide / 2, -.002))], [[i, i + 1, i + 5, i + 4] for i in range(3)], mat, back=False, **q)

def mould(k, i):
    """One of the ten, made along x from the wheel's middle: a cast-iron moulding box in two halves with flanges and ribs, held together by a hinge towards the hub and two pins at the outer end, a handle on each half; in it tamped sand with a round pit, five cores and a core for the bore; under it the pin that lifts the casting."""
    hot = HOT[i] if i < len(HOT) else 0; out = i == len(HOT); warm = .27 if i < 6 else .14; r0, h0, h1, low, pit, part = .645, .180, .272, TOP - .20, TOP - .085, TOP - .105; R, N, W = .147, 22, .91; m = V((RM, 0, 0)); c = [V((r0, -h0, 0)), V((RO, -h1, 0)), V((RO, h1, 0)), V((r0, h0, 0))]
    edge = [c[j].lerp(c[(j + 1) % 4], t) for j in range(4) for t in (.06, .94)]; own = lambda q, z: [m + (p - m) * q + Z * z for p in edge]; round_ = lambda r, z: [m + way(360 * j / N) * r + Z * z for j in range(N)]
    r = k.dice("mould", i).random; iron = dict(heat=warm, soot=.08 + .30 * r(), tone=r())
    skin(k, [own(q, z) for q, z in ((.985, low), (.985, low + .015), (W, low + .015), (W, part - .015), (1, part - .015), (1, part), (.982, part), (.982, part + .015), (W, part + .015), (W, TOP - .015), (.972, TOP - .015), (.972, TOP))], "cast_iron", **iron)
    lid(k, own(.972, TOP), round_(R + .030, TOP), m, "cast_iron", **iron); skin(k, [round_(R + .030, TOP), round_(R + .004, TOP + .003), round_(R * .95, pit)], "sand", last=True, heat=warm, soot=.25)          # moulding sand, tamped round the pattern
    for a, b, ts in ((0, 1, (.22, .78)), (1, 2, (.27, .73)), (2, 3, (.22, .78))):
        for t in ts: [fin(k, m + (c[a].lerp(c[b], t) - m) * W, (c[b] - c[a]).normalized(), z0, z1, .018, .0125, "cast_iron", **iron) for z0, z1 in ((low + .015, part - .015), (part + .015, TOP - .015))]
    for y in (-.196, .196): k.box((.040, .040, .038), "cast_iron", at=(RO, y, part - .019), bevel=0, heat=warm); k.rod((RO + .008, y, part + .010), (RO + .008, y, part + .052), .0095, "steel", n=5, bevel=0, heat=warm)      # lugs on both halves, a pin through them
    for z in (low + .052, part + .054): k.pipe([(RO - .028, -.062, z), (RO + .026, -.062, z), (RO + .026, .062, z), (RO - .028, .062, z)], .0085, "steel", n=4, bend=0, heat=warm)      # one lifts each half by its handles
    for j in range(5): a = 72 * j; k.extrude([(m.x + r * way(a + e).x, r * way(a + e).y) for r, e in ((.056, 13), (.056, -13), (.109, -26), (.113, 0), (.109, 26))][::-1], (0, 0, pit - .004), (0, 0, TOP - .006), "cast_iron", up=Y, edge=0, heat=max(warm, hot * .45))
    k.rod(m + Z * (pit - .004), m + Z * (TOP - .004), .019, "cast_iron", n=6, bevel=0, heat=max(warm, hot * .45))
    k.box((.026, .080, .040), "cast_iron", at=(RO + .004, 0, low - .018), bevel=0, heat=warm)                      # a nose before the end of the arm: the box cannot slide outwards
    k.box((.036, .130, .056), "cast_iron", at=(r0 - .004, 0, part - .028), bevel=0, heat=warm)                      # towards the hub the halves hang together in a hinge
    if hot:                                                                                                       # the metal: hottest between the spokes and at the hub, where it is thick; its edge freezes first
        n, rings = 16, (.017, .055, .108, .150); rough = k.dice("metal", i).uniform; g = [[max(.30, hot + rough(-.05, .05) - .12 * (r > .14)) for _ in range(n)] for r in rings]; each = iter([h for r in g for h in r])
        k.add([m + way(360 * j / n) * r + Z * (TOP - .017 - .004 * (r > .14)) for r in rings for j in range(n)], [[a * n + j, a * n + (j + 1) % n, (a + 1) * n + (j + 1) % n, (a + 1) * n + j][::-1] for a in range(3) for j in range(n)], "steel", heat=lambda p: next(each), frost=.4, tone=.5, back=False, smooth=True, loose=True)
    k.rod(m + Z * (.27 + .105 * out), m + Z * (TOP + .010 if out else .48), .014, "steel", n=6, bevel=0, loose=True)
    if out: k.lathe([(.114, pit), (.142, pit), (.142, TOP + .018), (.114, TOP + .018)], "steel", at=m, n=18, closed=True, loose=True)      # the ring on the pin that lifts the casting by its rim, past the cores

def melt(k, at, r, n, hot, wild=.34):
    """Liquid metal seen from above, with islands of dark dross. r: a number, or a list of n places that make its edge."""
    rim = [V(p) - V(at) for p in r] if isinstance(r, list) else [way(360 * j / n) * r for j in range(n)]; rows = (.25, .5, .72, .9, 1); vs = [V(at)] + [V(at) + p * q for q in rows for p in rim]
    def heat(p): d = noise.noise(p * 11 + V((3, 1, 7))); return hot - wild * min(1, max(0, d * 3.2 - .15))
    k.add(vs, [[0, 1 + j, 1 + (j + 1) % n] for j in range(n)] + [[1 + a * n + j, 1 + (a + 1) * n + j, 1 + (a + 1) * n + (j + 1) % n, 1 + a * n + (j + 1) % n] for a in range(len(rows) - 1) for j in range(n)], "steel", heat=heat, frost=.2, tone=.5, back=False, smooth=True, loose=True)

def build(k):
    px, py, zt = P; gx = px + .785; zw = zt - .292; yp = py - .83                                                 # worm wheel; height of the worm; where the metal falls: between rim and hub of the casting, not on the core in its middle
    # 1. the metal's way in: rollers, the lift with short bars in its buckets, its spout to the pot's mouth
    def scrap(at, size): r = k.dice("scrap", at).uniform; k.box((size * 1.2, size * .55, size * .5), "cast_iron", at=V(at) - Z * size * .25, rot=Matrix.Rotation(r(0, 3), 3, "Z") @ Matrix.Rotation(r(-.5, .5), 3, "Y"), bevel=0, loose=True, soot=r(0, .6))
    k.item_port("+y", 2, "metal", "in", deep=.38); x0, x1, ye, ze, up = 1.31, px - .265, 3.045, 2.085, 3.205; fl = lambda x: ze + (x1 - x) * .727      # the chute runs straight along x at 36 degrees; fl: its floor
    with k.on("+y", 2.5, into=.38):
        k.lift(up, width=LW, load=scrap); [k.bar((e * .332, -.165, .565), (e * (LW / 2 + .002), -.006, .565), .12, .012, "steel", up=(.159 * e, .180, 0)) for e in (-1, 1)]      # boards that lead the bars from the rollers into the lift
        k.box((LW + .052, .030, .045), "paint", at=(0, .432, up - .128), bevel=.004); k.planks((.106, .436, up - .086), (-.106, .436, up - .086), (-.106, .525, up - .150), (.106, .525, up - .150), 1, .012, mat="steel")
    k.chute((x0, ye, fl(x0)), (x1, ye, ze), .28, .11)
    k.planks((x0 - .004, ye - .140, fl(x0)), (1.72, ye - .140, fl(1.72)), (1.72, ye - .140, fl(1.72) + .11), (x0 - .004, ye - .140, up + .02), 1, .010, mat="steel")      # a higher wall where the bars fall in
    k.planks((x0 + .004, ye + .135, fl(x0) - .012), (x0 + .004, ye - .148, fl(x0) - .012), (x0 + .004, ye - .148, up + .016), (x0 + .004, ye + .135, up + .016), 1, .012, mat="steel")
    for x, y, t in ((1.45, .05, .5), (1.62, -.05, -.2), (1.86, .04, .2), (2.05, -.03, -.35), (2.27, .05, .1), (2.50, -.04, .25)): d = V((1, 0, -.727)).normalized(); k.box((.15, .045, .040), "cast_iron", at=(x, ye + y, fl(x) + .002), rot=Matrix((d, Y, d.cross(Y))).transposed() @ Matrix.Rotation(t, 3, "Z"), bevel=0, loose=True, soot=.3)
    hx = px - AF - .07; hold = fl(hx) - .020; k.beam((hx, py + .17, .95), (hx, py + .17, hold - .02), .045, "L", "paint"); d = V((1, 0, -.727)).normalized(); n = d.cross(Y); k.bar((hx, py + .20, hold), (hx, ye - .15, hold), .06, .012, "paint", up=n); k.box((.075, .075, .040), "cast_iron", at=V((hx, py + .17, hold)) - n * .043, rot=Matrix((d, Y, n)).transposed(), bevel=0); [k.bolt((hx - .026, py + .17, z), -X, .011) for z in (1.0, 1.10)]
    # 2. the pot's frames: one casting each, an A with an arm that reaches out over the moulds; soles, ties, and the bed of sand between them
    for s in (-1, 1):
        x = px + s * AF; k.casting([(py - .42, .085), (py - .25, .085), (py - .055, .92), (py + .055, .92), (py + .25, .085), (py + .42, .085), (py + .17, zt - .113), (py - .17, zt - .113), (py - .2335, .98), (2.09, .89), (2.09, .80), (py - .2835, .74)], (x - .055, 0, 0), (x + .055, 0, 0), "paint", up=Z, flange=.030)
        k.box((.24, 1.02, .09), "paint", at=(x, py, 0)); [k.bolt((x + e * .085, py + f, .09), Z, .0124) for e in (-1, 1) for f in (-.45, .45)]; k.beam((x, py - .215, .40), (x, py + .215, .40), .09, "I", "paint"); k.bearing((x, py, zt), X, .055, .115)
    for f in (-.38, .38): k.beam((px - AF + .11, py + f, .05), (px + AF - .11, py + f, .05), .08, "U", "paint")
    k.loft([k.oblong((px, py, z), w, d, .04) for z, w, d in ((.004, .92, .62), (.13, .96, .66), (.13, .92, .62), (.08, .90, .60))], "cast_iron"); k.loft([k.oblong((px, py, z), w, d, .05) for z, w, d in ((.07, .905, .605), (.095, .86, .56), (.112, .52, .30))], "sand", tone=.5)
    # 3. the pot: jacket, brick rim, crucible with the melt, lip; trunnions; the burner and its pipe; the worm wheel
    with k.moves("pot", P, X, motion.rock(TILT, CYCLE), bearing=.125, mates=("tilting_worm",)), k.place(P):
        low = lambda p: .24 if p.z > zt + .3 else .16; k.lathe([(0, -.50), (.40, -.50), (.445, -.485), (.46, -.45), (.46, .397), (.451, .397), (.451, .27)], "paint", n=32, cap=False, back=False, heat=low)
        gap = math.radians(12.5); k.lathe([(.450, .395), (.488, .398), (.490, .466), (.484, .472), (.450, .472)], "paint", n=28, a0=gap - tau / 4, a1=tau * .75 - gap, closed=True, heat=low, soot=.12)      # its rim, open in front, where the spout goes through
        for u, h, t in ((0, .13, .016), (-.40, .05, .014), (.27, .05, .014)): k.lathe([(.456, u - h / 2), (.460 + t, u - h / 2 + .004), (.460 + t, u + h / 2 - .004), (.456, u + h / 2)], "paint", n=28, closed=True, heat=low); [k.rivet(way(a) * (.460 + t - .002) + Z * u, way(a), .012, back=False) for a in range(0, 360, 45) if u and not (a == 225 and u < 0)]
        o = way(76); [k.bar(o * .462 + Z * a, o * .462 + Z * b, .085, .014, "paint", up=o, heat=low) for a, b in ((-.38, -.06), (.06, .25), (.29, .40))]; [k.rivet(o * .468 + o.cross(Z) * e + Z * u, o, .011, back=False) for e in (-.026, .026) for u in (-.33, -.22, -.11, .11, .20, .345)]      # the strap over the joint of the jacket
        for i in range(1, 13): o = way(i * 360 / 13 - 90); k.box((2 * .338 * math.pi / 13 - .007, .085, .112), "firebrick", at=o * .338 + Z * .434, rot=radial(o), bevel=.010, taper=(.448 / .338, 1), heat=lambda p: max(.22, .60 - 3.6 * max(0, math.hypot(p.x - px, p.y - py) - .34)), frost=.4)      # bricks round the mouth; one is left out for the spout
        k.lathe([(.350, .30), (.29, .30)], "dark", n=30, cap=False, heat=.92, frost=0, back=False); k.lathe([(.350, .42), (.350, .28)], "firebrick", n=30, cap=False, heat=.70, frost=0, back=False)                      # the gap the flame leaves by
        n = 32; dip = lambda j: .045 if abs(j - 24) < 2 else 0; line = ((.303, .28, 0), (.303, .456, 1), (.297, .470, 1), (.272, .470, 1), (.262, .455, 1), (.262, -.03, 0), (.20, -.10, 0), (0, -.10, 0))      # the crucible, deep and open, with a dip in its rim for a lip
        k.add([way(360 * j / n) * r + Z * (z - dip(j) * d) for r, z, d in line for j in range(n)], [[a * n + j, a * n + (j + 1) % n, (a + 1) * n + (j + 1) % n, (a + 1) * n + j] for a in range(len(line) - 1) for j in range(n)], "cast_iron", smooth=True, back=False, heat=lambda p: .60 if p.z > zt + .3 else .50 if p.z > zt - .06 else .41, frost=.2)
        def across(y, line): return [V((x, y, .425 + (y + .27) * .117 + z)) for x, z in line]                      # a cut through the spout: its floor falls outwards, so that it runs empty
        lip = lambda p: max(.24, .66 - 1.5 * max(0, py - .30 - p.y)); us = [(y, g, f, h) for y, g, f, h in ((-.285, .066, .050, .070), (-.50, .070, .050, .075), (-.74, .062, .046, .066))]
        k.loft([across(y, [(-g - .038, h - .014), (-g - .030, -.078), (g + .030, -.078), (g + .038, h - .014), (g + .020, h - .014), (g + .020, -.045), (-g - .020, -.045), (-g - .020, h - .014)]) for (y, g, f, h), y in zip(us, (-.292, -.50, -.734))], "cast_iron", smooth=False, heat=.24, frost=.5)
        k.loft([across(y, [(-g - .020, h), (-g - .020, -.045), (g + .020, -.045), (g + .020, h), (g, h), (f, 0), (-f, 0), (-g, h)]) for y, g, f, h in us], "firebrick", smooth=False, heat=lip, frost=.4)      # the spout: iron outside, thick firebrick inside
        [(k.box((.080, .050, .066), "cast_iron", at=(e * .134, -.474, .398), bevel=.005, heat=.22), k.bolt((e * .146, -.498, .431), -Y, .015)) for e in (-1, 1)]; k.extrude([(-.62, .312), (-.455, .20), (-.455, .345)], (-.018, 0, 0), (.018, 0, 0), "cast_iron", up=Z, heat=.2)      # its lugs on the rim, the rib under it
        for s in (-1, 1):
            with k.face((s * .452, 0, 0), (s, 0, 0)): k.lathe([(0, -.05), (.175, -.05), (.175, .018), (.160, .028), (.088, .036), (.078, .070), (0, .070)], "cast_iron", n=20, cap=False, heat=.2); [k.bolt(way(90 * i + 45) * .130 + Z * .028, Z, .016 if s < 0 else .0124) for i in range(4)]
        k.rod((.50, 0, 0), (.865, 0, 0), .055, "steel", n=14, bevel=0); k.rod((-.75, 0, 0), (-.50, 0, 0), .055, "steel", n=14, bevel=0); k.gear((gx - px, 0, 0), X, .24, .070, hub=.092); k.bolt((.862, 0, 0), X, .034)
        o, u = way(225), -.34; b = o * .56 + Z * u
        with k.face(o * .44 + Z * u, o): k.lathe([(0, -.03), (.098, -.03), (.098, .022), (.066, .030), (.058, .085), (.058, .165), (.072, .168), (.072, .190), (.040, .198), (.036, .225), (0, .225)], "cast_iron", n=18, cap=False, heat=.24); [k.bolt(way(90 * i) * .081 + Z * .022, Z, .012) for i in range(4)]; k.rod((0, 0, .222), (0, 0, .240), .024, "brass", n=10)
        k.pipe([(-.507, 0, .0), (-.507, 0, u), (-.498, -.20, u), b], .031, "copper", n=10, bend=.09, heat=.15); k.lathe([(.030, -.02), (.047, -.02), (.047, .02), (.030, .02)], "cast_iron", at=(-.507, 0, -.16), n=12, closed=True)
        a = way(258) * .458 + Z * -.29
        with k.face(a, way(258)): k.lathe([(.024, -.004), (.050, -.004), (.050, .016), (.024, .016)], "cast_iron", n=14, closed=True); k.lathe([(.026, .004), (0, .004)], "dark", n=12, cap=False, heat=1, frost=0, back=False)      # a hole to look at the flame
        with k.face((0, -.474, 0), -Y): k.box((.30, .175, .030), "cast_iron", at=(0, 0, -.026), bevel=.006)
        k.nameplate((0, -.478, 0), -Y, .27)
    #    the metal: a pool that stays level and sinks while the pot turns round it; a tongue that lies hidden in the spout's thick floor and comes out of it when the pot has tipped far enough. It turns as the pot does, but about a point .14 m lower: that lifts it by 3 cm and draws it outwards
    fall = V((0, -.255, -.4745))
    with k.moves("melt", P + Z * .418, fall, motion.slide(round(fall.length, 4), CYCLE)), k.place(P):
        rim = [way(360 * j / 28) * .297 for j in range(28)]; rim = [p if abs(j - 21) < 2 else V((p.x, max(p.y, -.262), 0)) for j, p in enumerate(rim)]; melt(k, (0, 0, .418), [p + Z * .418 for p in rim], 28, .97, .44); [k.ember(way(a) * r + Z * .421, (s, s * .8, s * .35), h, "scale", wild=.12) for a, r, s, h in ((40, .13, .09, .62), (150, .17, .07, .66), (205, .08, .10, .58), (330, .18, .06, .66))]
    with k.moves("tongue", P + V((0, .2874, -.9578)) * .14, X, motion.rock(TILT, CYCLE)), k.place(P):
        d, n = V((0, -.9932, -.1162)), V((0, -.1162, .9932)); at = lambda u, x, z: V((x, -.27, .425)) + d * u + n * (z - .0235)
        k.loft([[at(u, x * w, z * h - sink) for x, z in ((-1, -1), (1, -1), (1, -.2), (.5, 0), (-.5, 0), (-1, -.2))] for u, w, h, sink in ((-.115, .050, .036, .004), (.10, .050, .036, 0), (.335, .046, .036, 0), (.366, .042, .030, .004), (.392, .032, .020, .014))], "steel", heat=lambda p: .94 - .24 * min(1, abs(p.x - px) / .05) ** 2, frost=.3, tone=.5, loose=True)
    # 4. what tips it: worm, handwheel, motor, on a shelf that is bolted to the right frame and has two legs of its own
    k.box((.20, 1.12, .045), "paint", at=(gx - .010, py + .165, zw - .135)); [(k.beam((gx + .055, y, .045), (gx + .055, y, zw - .13), .06, "L", "paint"), k.foot((gx + .055, y, 0), .13)) for y in (py - .33, py + .66)]
    for y in (-.23, .25): k.bearing((gx, py + y, zw), Y, .026, .09)
    k.motor((gx, py + .53, zw), -Y, .080, .24, .05, .09)
    with k.moves("tilting_worm", (gx, py, zw), -Y, motion.rock(TILT * 26, CYCLE), bearing=.06, mates=("pot",)):
        k.screw((gx, py - .10, zw), (gx, py + .10, zw), .056, .058); k.rod((gx, py - .60, zw), (gx, py + .33, zw), .026, "steel", n=12); k.rod((gx, py + .30, zw), (gx, py + .395, zw), .040, "cast_iron", n=14)
        k.wheel((gx, py - .59, zw), -Y, .155); o = V((.70, 0, .71)) * .155; k.rod(V((gx, py - .60, zw)) + o, V((gx, py - .69, zw)) + o, .013, "timber", n=8)
    k.hand("tilting wheel", (3.99, py - .59, zw), "+x")
    # 5. the pouring box on two bars between the arms: iron outside, brick inside, high in front, so that nothing splashes, and so deep that the end of the spout comes down into it; the stream from its nozzle
    def cup(hx, f0, f1, z, dz=0, r=.05): return [V((p.x, p.y, z + dz * (py - p.y - .49) / .415)) for p in k.oblong((px, py - (f0 + f1) / 2, 0), 2 * hx, f1 - f0, r)]
    k.loft([cup(.115, .545, .885, .752), cup(.172, .497, .899, .86), cup(.188, .490, .905, .925, .16), cup(.174, .504, .891, .930, .16), cup(.10, .572, .868, .80)], "cast_iron", heat=.26); glow = lambda p: max(.32, .84 - 2.4 * max(0, p.z - .91)); k.loft([cup(.176, .502, .893, .920, .16), cup(.174, .504, .891, .946, .16), cup(.150, .530, .866, .942, .16, .035), cup(.102, .570, .870, .80, 0, .03)], "firebrick", closed=True, heat=glow, frost=.3)
    k.loft([cup(h, a, b, z, .16) for h, a, b, z in ((.186, .492, .902, .898), (.204, .484, .920, .900), (.204, .484, .920, .920), (.186, .492, .902, .922))], "cast_iron", closed=True, heat=.26)
    for e in (-.105, 0, .105): k.bar((px + e, py - .896, .855), (px + e, py - .911, 1.056), .024, .024, "cast_iron", up=-Y, heat=.26)
    melt(k, (px, py - .70, .905), cup(.158, .522, .874, .905, 0, .034), 16, .95, .25); k.lathe([(0, .728), (.030, .728), (.052, .734), (.056, .756), (0, .756)], "firebrick", at=(px, yp, 0), n=14, cap=False, heat=.55, frost=.3)
    for y, s in ((py - .455, -1), (py - .950, 1)): k.beam((px - AF + .02, y, .80), (px + AF - .02, y, .80), .07, "L", "paint", up=Z); [k.box((.07, .085, .028), "cast_iron", at=(px + e * .085, y + s * .030, .828), bevel=.004) for e in (-1, 1)]
    with k.moves("stream", (px, yp, .80), -Z, motion.slide(.17, CYCLE)): k.lathe([(0, .781), (.010, .783), (.014, .82), (.019, .901), (0, .901)], "steel", at=(px, yp, 0), n=10, cap=False, heat=1, frost=0, loose=True)
    # 6. the wheel's bed: a cast foot in the middle, a ring rail on ten soles
    k.lathe([(0, 0), (.30, 0), (.30, .035), (.18, .065), (.12, .285), (0, .285)], "paint", at=C, n=16, cap=False)
    k.lathe([(.757, .18), (.813, .18), (.800, .140), (.835, .036), (.735, .036), (.770, .140)], "steel", at=C, n=28, closed=True)
    for i in range(10):
        with k.place(C, 36 * i): k.box((.24, .13, .040), "paint", at=(.785, 0, 0), bevel=0); k.bolt((.872, 0, .040), Z, .012)
    [k.beam(C + way(36 * i + 18) * .24 + Z * .045, C + way(36 * i + 18) * .76 + Z * .045, .05, "O", "paint", wide=.08) for i in range(0, 10, 2)]
    # 7. the wheel: hub, ten arms, a roller under each, the toothed ring, ten moulds
    with k.moves("mould_wheel", C + Z * .3, Z, motion.loop(0, CYCLE, STEP), bearing=.20, mates=("pinion",)):
        k.lathe([(0, .295), (.17, .295), (.18, .310), (.18, .455), (.165, .475), (.11, .480), (.10, .530), (0, .540)], "trim", at=C, n=22, cap=False); k.lathe([(.976, .30), (.976, .372), (.93, .372), (.93, .30)], "cast_iron", at=C, n=40, cap=False, back=False)
        for i in range(10):
            with k.place(C, POUR + STEP / 2 + STEP * i):
                k.loft([[(r, w * y, .468 - h * (1 - z) / 2) for y, z in ((1, .7), (.8, 1), (-.8, 1), (-1, .7), (-1, -1), (1, -1))] for r, w, h in ((.15, .046, .160), (.45, .034, .115), (1.05, .040, .095))], "trim"); mould(k, i)
                k.rod((.753, 0, .240), (.831, 0, .240), .0597, "trim", n=8, bevel=0); k.box((.012, .060, .160), "cast_iron", at=(.835, 0, .220), bevel=0)
        for i in range(80): o = way(4.5 * i); s = Z.cross(o); k.add([C + o * r + s * x + Z * z for z in (.302, .370) for r, x in ((.972, -.0205), (1.022, -.0127), (1.022, .0127), (.972, .0205))], [[0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [4, 5, 6, 7]], "cast_iron", back=False)
        [k.bolt(C + way(60 * i) * .140 + Z * .476, Z, .015) for i in range(6)]; k.oiler(C + Z * .534)
    # 8. its drive: motor, worm box, upright pinion
    q = C - X * 1.125; k.box((.80, .34, .050), "paint", at=q + V((-.25, 0, 0))); [k.bolt(q + V((x, y, .050)), Z, .0124) for x in (-.61, .11) for y in (-.13, .13)]
    k.lathe([(0, .045), (.150, .045), (.150, .062), (.125, .070), (.125, .200), (.105, .222), (.058, .232), (.054, .280), (0, .280)], "paint", at=q, n=20, cap=False); [k.bolt(q + way(90 * i + 45) * .110 + Z * .210, Z, .012) for i in range(4)]; k.rod(q + V((-.20, 0, .150)), q + V((.0, 0, .150)), .062, "paint", n=14, bevel=0); k.rod(q + V((-.225, 0, .150)), q + V((-.195, 0, .150)), .078, "paint", n=16); k.motor(q + V((-.42, 0, .150)), X, .088, .26, .08, .10)
    with k.moves("pinion", q + Z * .335, -Z, motion.turn(1.6), bearing=.07, mates=("mould_wheel",)): k.gear(q + Z * .336, Z, .125, .068, 10, turned=math.radians(18), hub=.05); k.rod(q + Z * .27, q + Z * .41, .030, "steel", n=12); k.bolt(q + Z * .405, Z, .022)
    # 9. the castings' way out: ramp and pin, blade, slide, rollers
    s = POUR + STEP * (len(HOT) + .5); at = C + way(s) * RM; go = (V((2.62, .20, 0)) - at).normalized(); side = Z.cross(go); high = lambda a: .266 + .105 * min(1, max(0, (a - s + 32) / 26))
    arc = [s - 34 + 4.6 * i for i in range(12)]; k.loft([[C + way(a) * r + Z * (high(a) - h) for r, h in ((.862, .030), (.892, .030), (.892, 0), (.862, 0))] for a in arc], "steel", loose=True); [k.box((.030, .040, high(a) - .02), "paint", at=C + way(a) * .880, rot=Matrix.Rotation(math.radians(a), 3, "Z"), bevel=0) for a in (arc[1], arc[4], arc[10])]; [k.box((.09, .09, .02), "paint", at=C + way(a) * .885, rot=Matrix.Rotation(math.radians(a), 3, "Z"), bevel=0) for a in (arc[1], arc[4], arc[10])]
    with k.moves("casting", at + Z * .7, go, motion.loop(.30, CYCLE)): blank(k, at + Z * (TOP + .017), .42)
    edge = at + side * .162; blade = [edge - go * .20 + side * .03, edge - go * .10, edge + go * .392]; k.band([p + Z * (TOP + .060) for p in blade], .016, .092, "steel"); k.band([p + Z * (TOP + .110) for p in blade], .040, .016, "steel")
    post = V((2.965, .50, 0)); k.foot(post, .13); k.beam(post + Z * .05, post + Z * .80, .055, "O", "paint"); [k.bar(post + Z * z, edge + go * t + side * .012 + Z * z, .045, .012, "paint", up=Z) for z, t in ((.745, .20), (.759, -.06))]
    k.item_port("-y", 2, "castings", "out", deep=.26); rim = lambda x: C.y - math.sqrt(1.122 ** 2 - (x - C.x) ** 2); top_ = [2.195 + (2.665 - 2.195) * i / 6 for i in range(7)]; foot = [2.185 + (2.812 - 2.185) * i / 6 for i in range(7)]; sheet = [V((x, rim(x), .652)) for x in top_] + [V((x, .262, .503)) for x in foot]
    k.add(sheet + [p - Z * .014 for p in sheet], [f for i in range(6) for f in ([i, 7 + i, 8 + i, i + 1], [14 + i, 15 + i, 22 + i, 21 + i])] + [[i, i + 1, 15 + i, 14 + i] for i in range(6)] + [[7 + i, 21 + i, 22 + i, 8 + i] for i in range(6)] + [[0, 14, 21, 7], [6, 13, 27, 20]], "steel", heat=.18)
    k.planks(sheet[7] + V((.004, 0, -.018)), sheet[0] + V((.004, 0, -.018)), sheet[0] + V((.004, 0, .09)), sheet[7] + V((.004, 0, .09)), 1, .012, mat="steel"); k.planks(sheet[6] + V((-.004, 0, -.018)), sheet[13] + V((-.004, 0, -.018)), sheet[13] + V((-.004, 0, .105)), sheet[6] + V((-.004, 0, .124)), 1, .014, mat="steel")
    k.pipe([sheet[0] + Z * .09, sheet[7] + Z * .09], .010, "steel", n=6, bend=0); k.beam((2.46, .372, .045), (2.46, .372, .555), .05, "L", "paint", up=Y); k.foot((2.46, .372, 0), .11); k.bar((2.24, .372, .556), (2.72, .372, .556), .04, .010, "paint", up=Z)
    blank(k, V((2.62, .165, .501)), .385)
    # 10. air: the blower, its pipe to the gland on the left trunnion; oil: the tank on its stand, a valve within reach, a copper pipe clipped to the lift
    b = V((.56, py, .50)); mouth, eye = k.snail(b, -Y, .17, .15, 0, .30, round_=False); k.box((.30, .13, .26), "paint", at=(b.x - .02, py, 0), taper=(.8, .9)); k.box((.42, .60, .035), "cast_iron", at=(b.x, py + .16, 0), bevel=.006); [k.bolt((b.x + x, py + y, .035), Z, .0124) for x in (-.17, .17) for y in (-.09, .41)]
    k.box((.22, .26, .355), "paint", at=(b.x, py + .27, .03), bevel=.010, taper=(.86, .9)); k.motor((b.x, py + .27, b.z), -Y, .095, .26, .06, .118)
    with k.face(eye, -Y), k.moves("blower_wheel", (0, 0, -.03), Z, motion.turn(200)):
        k.lathe([(0, -.012), (.012, -.013), (.022, -.022), (.024, -.044), (0, -.044)], "trim", n=14, cap=False)
        for i in range(8): o = way(45 * i); k.box((.026, .007, .058), "trim", at=o * .020 + Z * -.030, rot=radial(o, Z) @ Matrix.Rotation(.7, 3, "Z") @ Matrix.Rotation(math.pi / 2, 3, "Z"), bevel=0)
    with k.face(mouth, X): k.loft([[V((p.x, p.y, z)) for p in k.oblong((0, 0, 0), w, h, r)] for z, w, h, r in ((.001, .182, .224, .006), (.016, .182, .224, .006), (.018, .150, .188, .006), (.130, .094, .094, .046), (.150, .094, .094, .046))], "paint")
    rx = px - AF - .245; k.pipe([mouth + X * .14, (rx, py, mouth.z), (rx, py, zt), (rx + .07, py, zt)], .045, "paint", n=12, bend=.12)
    k.flange(mouth + X * .16, X, .045, "cast_iron")
    with k.face((rx + .055, py, zt), X): k.lathe([(0, 0), (.088, 0), (.088, .026), (.070, .032), (.070, .086), (0, .086)], "cast_iron", n=20, cap=False); [k.bolt(way(60 * i) * .076 + Z * .026, Z, .012) for i in range(6)]
    k.bar((rx + .03, py, .99), (px - AF - .05, py, .99), .05, .012, "paint", up=Z); k.lathe([(.043, -.022), (.054, -.022), (.054, .022), (.043, .022)], "paint", at=(rx, py, .99), n=14, closed=True)
    for x in (1.10, 1.62): k.box((.05, .05, mouth.z - .07), "paint", at=(x, py, .03), bevel=.004); k.box((.13, .11, .022), "cast_iron", at=(x, py, 0), bevel=.005); k.box((.06, .11, .035), "paint", at=(x, py, mouth.z - .062), bevel=.005)
    t = V((.40, 2.32, 1.76))
    with k.face(t, -Y):
        k.lathe([(0, -.336), (.110, -.322), (.170, -.302), (.170, .302), (.156, .302), (.156, .286), (.110, .322), (0, .340)], "paint", n=28, cap=False); st = 360 / 28; head = lambda p, o: k.lathe([(.014, -.001), (.009, .0065), (0, .0080)], "paint", at=p, rot=radial(o), n=5, cap=False, back=False)
        [head(way(2 * st * i) * .170 + Z * z, way(2 * st * i)) for z in (-.274, .274) for i in range(14) if z > 0 or i % 7 < 5]; o = way(3 * st); k.bar(o * .170 - Z * .255, o * .170 + Z * .255, .060, .009, "paint", up=o); [head(o * .1745 + Z.cross(o) * e * .018 + Z * z, o) for e in (-1, 1) for z in (-.120, -.040, .040, .120, .240)]
        for z in (-.19, .19): k.lathe([(.168, z - .020), (.1785, z - .018), (.1785, z + .018), (.168, z + .020)], "cast_iron", n=18, a0=math.radians(-2 * st), a1=math.radians(180 + 2 * st), back=False)
    [(k.box((.036, .040, .050), "cast_iron", at=(t.x + e * .168, t.y + y, 1.648), bevel=0), y < 0 and k.bolt((t.x + e * .173, t.y + y, 1.698), Z, .0124)) for e in (-1, 1) for y in (-.19, .19)]
    [k.box((.31, .05, .13), "paint", at=(t.x, t.y + y, 1.535), bevel=.006) for y in (-.19, .19)]; k.lathe([(0, 0), (.035, 0), (.035, .020), (.046, .024), (.046, .045), (0, .050)], "brass", at=(t.x, t.y - .10, 1.926), n=14, cap=False)
    for sx in (-1, 1):
        for y in (-.19, .19): k.beam((t.x + sx * .135, t.y + y, .045), (t.x + sx * .135, t.y + y, 1.56), .045, "L", "paint", up=(0, 1, 0)); k.foot((t.x + sx * .135, t.y + y, 0), .11)
        k.bar((t.x + sx * .150, t.y - .19, .45), (t.x + sx * .150, t.y + .19, 1.15), .030, .008, "paint", up=X); k.bar((t.x + sx * .150, t.y - .21, .42), (t.x + sx * .150, t.y + .21, .42), .035, .008, "paint", up=X); k.bar((t.x + sx * .150, t.y - .21, 1.18), (t.x + sx * .150, t.y + .21, 1.18), .035, .008, "paint", up=X)
    [k.bar((t.x - w, t.y - .205, a), (t.x + w, t.y - .205, b), h, .008, "paint", up=Y) for w, a, b, h in ((.15, .42, .42, .035), (.15, 1.18, 1.18, .035), (.132, .45, 1.15, .030))]
    oil = V((t.x, t.y + .31, 0)); k.pipe([(t.x, t.y + .25, 1.63), oil + Z * 1.63, oil + Z * 1.12, (t.x, 3.155, 1.12), (rx - .06, 3.155, 1.12), (rx - .06, 3.155, zt), (rx, py + .015, zt)], .013, "copper", n=6, bend=.06); v = oil + Z * 1.34; k.lathe([(0, -.045), (.020, -.045), (.020, -.030), (.030, -.022), (.030, .022), (.020, .030), (.020, .045), (0, .045)], "brass", at=v, n=12, cap=False); k.rod(v, v - X * .055, .012, "brass", n=8, bevel=0)      # a cock with a lever: along the pipe it is open
    with k.moves("oil_cock", v - X * .05, -X, motion.setting(90, 0, run=1), bearing=.03): k.bar(v - X * .053 + Z * .015, v - X * .053 - Z * .120, .018, .010, "brass", up=X)
    k.hand("oil cock", v - X * .05, "-x")
    for x in (1.5 - LW / 2 - .026, 1.5 + LW / 2 + .026): k.box((.040, .040, .030), "cast_iron", at=(x, 3.166, 1.105), bevel=.003)
    # 11. electricity: the switch, and pipes for the wires along the floor and up to the motors
    sw = V((.34, .36, 0)); k.switch_post(sw, -Y, "power", moves="main_switch", needle="load_needle"); k.hand("switch", (sw.x, .02, 1.40)); f, c = .035, .19
    def wire(*p, bend=.05, n=5):
        """A steel pipe for wires, round its corners in three steps, but for flat ones; bend 0: with sharp ones, where nobody comes near."""
        P = [V(q) for q in p]; k.pipe(P[:1] + [q for a, b, c in zip(P, P[1:], P[2:]) for u, v in [((a - b).normalized() * bend, (c - b).normalized() * bend)] for q in ((b + u, b + u * .5 + v * .134, b + u * .134 + v * .5, b + v) if u.dot(v) > -.8 * bend ** 2 else (b,))] + P[-1:], .012, "steel", n=n, bend=0)
    def saddle(x, y): k.box((.05, .05, .030), "cast_iron", at=(x, y, 0), bevel=0)
    mx, yb = .70, 3.74; box = lambda x, y: k.box((.11, .11, .075), "cast_iron", at=(x, y, 0), bevel=.008); wire(sw + V((.055, .03, 1.30)), sw + V((.055, .055, 1.22)), sw + V((.055, .055, f)), (sw.x + .055, C.y - .14, f), (mx, C.y - .14, f)); box(mx, C.y - .14)
    wire((.74, 1.468, .062), (.965, 1.468, .062), (.965, 1.468, .247), (.965, 1.545, .247), bend=.045, n=6); k.box((.044, .030, .020), "cast_iron", at=(.875, 1.468, .050), bevel=0)      # over the motor's bed and close by its side into the box on top
    wire((mx, C.y - .14, f), (mx, 2.78, f), (.95, 2.78, f), (.95, yb, f)); box(.95, yb); [saddle(*p) for p in ((mx, 2.05), (.95, 3.35), (1.80, yb), (2.75, yb))]
    wire((.91, yb, .047), (.685, yb, .047), (.685, py + .27, .047), (.685, py + .27, .604), (.590, py + .27, .604), bend=.045, n=6); k.box((.036, .044, .022), "cast_iron", at=(.678, py + .27, .28), bevel=0)      # up the side of the block that carries the motor
    lx = 1.5 - LW / 2 - .045; wire((.95, yb, f), (lx, yb, f), (lx, 3.635, f + .02), (lx, 3.635, up - .02), (lx - .15, 3.50, up + .06), (lx - .15, 3.42, up + .09), bend=0)
    wire((lx, yb, f), (gx + .024, yb + .004, f), (gx + .024, yb + .004, zw + .11), (gx, yb - .10, zw + .11), bend=0); [k.box((.050, .034, .026), "cast_iron", at=(lx + .006, 3.625, z), bevel=0) for z in (.75, 1.55, 2.35, 2.95)]
    k.collide((0, 0, 0), (4, 4, 1.9)); k.collide((2.42, 2.36, 1.9), (3.46, 3.80, 2.12)); k.collide((1.0, 3.14, 1.9), (2.75, 3.66, 3.36))
    return k
