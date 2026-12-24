"""Overhead line for three bare copper wires, a set of two: `pole` 1 x 1 x 7 m and `bracket` 1 x 1 x 1 m. The game draws the wires; ports a, b, c are where they lie, sideways and in height as far apart on the bracket as on the pole. In depth c is .13 m behind a and b on the pole, in line with them on the bracket.
How the real one works: porcelain keeps the current in the wire. Its two skirts stay dry underneath, so none creeps down over wet or frosted glaze to the steel pin. A copper tie, wound round the neck and over the crown, holds the wire.
  pole     a tarred larch trunk. Nobody can dig in frozen ground, so it stands in a crib of notched balks, filled to the rim with boulders: half a ton. From the crib's corners four struts in iron shoes hold it against the wind and against the pull of the wires; a collar with a bolt keeps their heads in place.
           The cross-arm is let into the trunk, bolted through and held by two flat stays; the third insulator rides on an iron over the zinc cap that keeps the end grain dry. Steel rungs begin above anybody's reach.
           Two wires tap the line and go into the porcelain mouth of a pipe, which bends down so that no water runs in; it leads to the iron switch box at 1.4 m, and from there a thinner pipe goes up to the pole's lamp.
           The handle on the box switches the lamp: down is off, up is on. The copper wire down the left side takes lightning from the cap into the ground.
  bracket  hangs on a wall, the plane y = 1, and takes the line into a building. Two brackets of angle iron carry a steel channel with the insulators; the middle one stands on a mast, and from the plate on its head two ties go back to the wall against the pull of its wire.
           The wires go on into the porcelain mouth of a bent pipe and through the wall; its flange sits on a bar across the two rails."""
FAMILY = "power"
import math
import bmesh
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import X, Y, Z, onto, tau

RIM = .60                                                    # how high the crib is
ARM, HEAD, SPREAD = 6.355, 6.777, .415                       # what the outer insulators and the middle one stand on, and how far the outer ones are from the middle
NECK, TIP = .153, .203                                       # above that: the groove with the tie, and the wire itself
LEVELS, N, TOP = (.05, .40, .80, 1.25, 1.8, 2.5, 3.2, 3.9, 4.6, 5.3, 5.9, 6.4, 6.645, 6.70), 14, 6.70      # the trunk: heights of its rings, corners in each

# ---- the trunk: a little crooked, .15 in radius at the foot, .10 at the top. Everything on it asks where it is ----
def C(z): t = min(max(z, 0), 6.5); return Vector((.5 + .050 * math.sin(math.pi * t / 6.5), .5 - .028 * math.sin(tau * t / 6.5), z))
def R(z): return .15 - .05 * z / TOP
def out(deg): return Vector((math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0))
def on(z, deg, off=0.0):
    """A place on the trunk, off: that far from its skin. 270 is the front, 0 the right."""
    return C(z) + out(deg) * (R(z) + off)

# ---- what both pieces have ----
def curve(points, n=3):
    """A smooth line through the points."""
    P = [Vector(p) for p in points]; Q = [P[0] * 2 - P[1], *P, P[-1] * 2 - P[-2]]; line = []
    for a, b, c, d in zip(Q, Q[1:], Q[2:], Q[3:]): line += [(b * 2 + (c - a) * t + (a * 2 - b * 5 + c * 4 - d) * t * t + (b * 3 - a - c * 3 + d) * t ** 3) / 2 for t in [i / n for i in range(n)]]
    return line + [P[-1]]

def tube(k, points, r, mat, n=8, **q): k.pipe(points, r, mat, n=n, bend=0, **q)
def bent(points, q=.030):
    """The points of a pipe, each corner between them cut."""
    P = [Vector(p) for p in points]; return [P[0]] + [v for a, b, c in zip(P, P[1:], P[2:]) for v in (b + (a - b).normalized() * q, b + (c - b).normalized() * q)] + [P[-1]]
def wire(k, points, n=4, sides=4): tube(k, curve(points, n), .006, "copper", sides, tone=.5)

def insulator(k, at, name, n=12, far=False):
    """A steel pin, porcelain with two skirts and a groove, the copper tie round its neck and over its crown. at: what it stands on; far: fewer rings, for those that nobody comes near."""
    at = Vector(at); k.lathe([(0, 0), (.024, 0), (.024, .008), (.013, .016), (0, .016)], "cast_iron", at=at, n=8, cap=False); k.lathe([(.010, .012), (.010, .074)], "steel", at=at, n=8, cap=False, back=False)
    k.lathe([(0, .074), (.020, .072), (.036, .038), (.041, .044), (.033, .078), (.030, .102), (.047, .092), (.050, .100), (.040, .122), (.024, .149), (.024, .157), (.034, .168), (.034, .181), (.026, .193), (0, .198)] if far else [(0, .074), (.020, .072), (.034, .040), (.040, .038), (.041, .046), (.033, .078), (.030, .102), (.046, .092), (.050, .094), (.050, .101), (.040, .122), (.028, .140), (.024, .149), (.024, .157), (.034, .168), (.034, .181), (.026, .193), (0, .198)], "porcelain", at=at, n=n, cap=False)
    k.lathe([(.022, NECK - .007), (.033, NECK), (.022, NECK + .007)], "copper", at=at, n=12, closed=True); tube(k, [at + Vector((x, 0, z)) for x, z in ((.029, .154), (.0375, .167), (.0375, .182), (.028, .1965), (0, .202), (-.028, .1965), (-.0375, .182), (-.0375, .167), (-.029, .154))], .005, "copper", 3)
    k.port("wire", name, at + Z * TIP, "+z", way="both")

def mouth(k, p, d, r):
    """The porcelain at the end of a pipe of radius r, where wires go in. d: the way it looks."""
    k.lathe([(0, -.014), (r + .008, -.014), (r + .009, .008), (r + .018, .030), (r + .013, .040), (r * .7, .034), (0, .034)], "porcelain", at=p, rot=onto(d), n=12, cap=False)

# ---- the pole ----
def trunk(k):
    ring = [[C(z) + out(i * 360 / N) * (R(z) * (1 + .018 * math.cos(2 * i * tau / N + z) + .016 * math.cos(5 * i * tau / N - 2 * z)) - .028 * (z == TOP)) for i in range(N)] for z in LEVELS]
    k.loft(ring, "timber", tone=0, soot=lambda p: .60 + .40 * max(0, 1 - max(0, p.z - .8) / 1.6))       # the tar is thickest at the foot
    def skin(j, f, z, up=.0022): i = next(i for i in range(len(LEVELS) - 1) if z <= LEVELS[i + 1]); t = (z - LEVELS[i]) / (LEVELS[i + 1] - LEVELS[i]); a, b = (ring[i][q % N].lerp(ring[i + 1][q % N], t) for q in (j, j + 1)); return a.lerp(b, f) + out((j + .5) * 360 / N) * up
    r = k.dice("cracks").uniform; knots = ((8, 1.92), (11, 2.45), (4, 2.95), (9, 4.05), (1, 3.75), (12, 4.85), (6, 5.15)); done = [(j, e, z - .04, z + .04) for j, z in knots for e in (0, 1)]
    for i in range(24):                                      # cracks from drying, along the grain, in two lanes on each side; most of them low down, where people see them
        j, lane, z0, w = (i * 5 + 2) % N, i // N % 2, .64 + (i * 1.63 + r(0, .4)) % (5.0 if i % 3 == 0 else 2.1), r(.0016, .0030); z1 = z0 + r(.25, .70); f0, f1 = (.3 + .4 * lane + r(-.1, .1) for _ in range(2)); zs = sorted([z0, z0 + (z1 - z0) * .4, z1] + [z for z in LEVELS if z0 < z < z1]); u = lambda z: (z - z0) / (z1 - z0)
        if any((j, lane) == (a, b) and z0 - .04 < d and c < z1 + .04 for a, b, c, d in done): continue
        done.append((j, lane, z0, z1)); k.add([skin(j, f0 + (f1 - f0) * u(z) + e * w * min(u(z) / .4, (1 - u(z)) / .6) / (tau * R(z) / N), z) for z in zs for e in (-1, 1)], [[2 * q, 2 * q + 1, 2 * q + 3, 2 * q + 2] for q in range(len(zs) - 1)], "dark", tone=0, back=False)
    for j, z in knots:                                       # where branches were: a dark oval, split by a crack
        a, f = r(0, 6), lambda x: .5 + x / (tau * R(z) / N); k.add([skin(j, f(.0185 * math.cos(t) * g), z + .031 * math.sin(t) * g, .0020) for t, g in [(i * tau / 9, 1 + .08 * math.cos(2 * i * tau / 9 + a) + .06 * math.cos(3 * i * tau / 9 + 2 * a)) for i in range(9)]], [list(range(9))], "timber", soot=1, tone=0, back=False)
        k.add([skin(j, f(x), z + y, .0034) for x, y in ((.004, -.046), (.0042, -.004), (-.003, .040), (-.0040, .002))], [[0, 1, 2, 3]], "dark", tone=0, back=False)

def split(k, p, q, w, face):
    """A crack along the grain, on the side of a timber that looks to `face`."""
    p, q, n = Vector(p), Vector(q), Vector(face); e = (q - p).cross(n).normalized() * w / 2; m = p.lerp(q, .4); k.add([v + n * .002 for v in (p, m + e, q, m - e)], [[0, 1, 2, 3]], "dark", tone=0, back=False)

def crib(k):
    """Hewn balks notched into each other at the corners, two more on each side to close it at the floor and at the rim, full of boulders. The kit's balk has rings in its ends and costs twice as much."""
    def hewn(along, side, s, z0, z1, short=False):
        r = k.dice("crib", z0, s, along.x).uniform; o = side * (1 if s > .5 else -1); l0, l1 = (.175, .825) if short else (.014 + r(-.010, .010), .986 + r(-.010, .010)); w, L, m = .110 + (0 if short else r(-.005, .005)), l1 - l0, side * s
        k.box((L, w, z1 - z0) if along is X else (w, L, z1 - z0), "timber", at=m + along * (l0 + l1) / 2 + Z * z0, bevel=.014, soot=r(0, .35), tone=r(.1, .9)); face = m + o * w / 2
        for j in range(1 if short else 2): a, g, z = l0 + r(.08, .55) * L, r(.16, .34) * L, z0 + (j + r(.3, .7)) / (1 if short else 2) * (z1 - z0); split(k, face + along * a + Z * z, face + along * min(a + g, l1 - .03) + Z * (z + r(-.006, .006)), r(.0030, .0050), o)
        if z1 > .59: [split(k, m + side * q + along * (l0 + r(.1, .3) * L) + Z * z1, m + side * (q + r(-.008, .008)) + along * (l0 + r(.45, .7) * L) + Z * z1, r(.0035, .0050), Z) for q in (-.028, .022)]
        for l, e in () if short else ((l0, -1), (l1, 1)):    # the ends have split: cracks from near the heart that open outwards
            c, right, t0, V = m + along * (l + e * .0018) + Z * ((z0 + z1) / 2), Z.cross(along * e), r(0, tau), []
            for i in range(4): t = t0 + i * tau / 4 + r(-.5, .5); u, v = math.cos(t), math.sin(t); far = min(.042 / max(.01, abs(u)), ((z1 - z0) / 2 - .013) / max(.01, abs(v))) * (1 if i < 2 else r(.5, .8)); a, w, d = right * u + Z * v, Z * u - right * v, r(.0028, .0050); V += [c + a * r(.007, .018), c + a * far - w * d, c + a * far + w * d]
            k.add(V, [[i, i + 1, i + 2] for i in range(0, 12, 3)], "dark", tone=0, back=False)
    for s in (.125, .875):
        for z0, z1 in ((0, .180), (.210, .390), (.420, RIM)): hewn(X, Y, s, z0, z1)
        for z0, z1 in ((.105, .285), (.315, .495)): hewn(Y, X, s, z0, z1)
        for z0, z1 in ((0, .075), (.525, RIM - .003)): hewn(Y, X, s, z0, z1, True)
    k.box((.66, .66, .47), "dark", at=(.5, .5, 0), bevel=0, tone=0); k.add([(.17, .17, .515), (.83, .17, .515), (.83, .83, .515), (.17, .83, .515)], [[0, 1, 2, 3]], "stone", tone=0, soot=1, loose=True)       # what shows between the balks, and between the stones
    r, q = k.dice("stones").uniform, ((-1, -1), (1, -1), (1, 1), (-1, 1)); at = [(Vector(q[i // 3]).lerp(Vector(q[(i // 3 + 1) % 4]), i % 3 / 3) * .232, r(-.050, -.015), r(.190, .230)) for i in range(12)] + [(out(a).xy * g, r(.035, .055), r(.120, .150)) for a, g in ((20, .25), (72, .23), (128, .27), (163, .24), (247, .25), (302, .24))]
    for p, z, size in at: boulder(k, (.5 + p.x + r(-.010, .010), .5 + p.y + r(-.010, .010), RIM + z), size)

def boulder(k, at, size):
    """A stone from the field, worn round, with one flat side, no two alike; in three grays, all dark with wet and dirt. 24 points on a rounded block and the skin round them, 44 triangles, less what nobody sees; the kit's lump is a ball of twenty even faces."""
    r, n = k.dice("boulder", at, size).uniform, 24; m = Matrix.Rotation(r(0, tau), 3, "Z") @ Matrix.Rotation(r(-.45, .45), 3, "X") @ Matrix.Rotation(r(-.35, .35), 3, "Y"); half = Vector((r(.95, 1.20), r(.80, 1.0), r(.66, .88))) * size / 2; cut = Vector((r(-1, 1), r(-1, 1), r(.2, 1))).normalized(); b = bmesh.new()
    for i in range(n):
        z = 1 - (2 * i + 1) / n; d = Vector((math.cos(i * 2.39996) * math.sqrt(1 - z * z), math.sin(i * 2.39996) * math.sqrt(1 - z * z), z)); d *= r(.92, 1.06) / sum(abs(c) ** 2.7 for c in d) ** (1 / 2.7); d -= cut * max(0, d.dot(cut) - .74); b.verts.new([c * h for c, h in zip(d, half)])
    bmesh.ops.convex_hull(b, input=b.verts[:]); b.verts.index_update(); V, F = [v.co.copy() for v in b.verts], [[v.index for v in f.verts] for f in b.faces]; b.free()
    k.add([Vector(at) + m @ v for v in V], [f if (V[f[1]] - V[f[0]]).cross(V[f[2]] - V[f[0]]).dot(V[f[0]] + V[f[1]] + V[f[2]]) > 0 else f[::-1] for f in F], ("stone", "concrete", "mortar")[int(r(0, 3))], soot=lambda p: r(.90, 1), tone=r(0, .20), smooth=True, loose=True, back=False)

def struts(k):
    """Four struts from the corners of the crib against the wind and the pull of the wires. Each foot stands in an iron shoe that is bolted to the crib, each head lies along the trunk with a bolt through it, and a collar, drawn together by one bolt in front, keeps the heads from sliding up."""
    z0, z2, zc = RIM + .012, 1.088, 1.114; c = C(z2); base = Vector((c.x, c.y, 0))
    for foot in [Vector((.5 + a * .345, .5 + b * .345, 0)) for a in (-1, 1) for b in (-1, 1)]:
        u, d = (foot - base).normalized(), (foot - base).length; n = u.cross(Z); lies = lambda z: (C(z) - c).dot(u) + R(z) - .012; o0, i0, z3, o2 = d + .058, d - .058, z0 + .050, lies(z2) + .040; lean = (o2 - o0) / (z2 - z3); z1 = z0 + (lies(1.0) - i0) / lean; at = lambda z, back=0.0, e=0: base + u * (o0 + lean * (z - z3) - back) + Z * z + n * e
        k.casting([(i0, z0), (o0, z0), (o0, z3), (o2, z2), (lies(z2), z2), (lies(z1), z1)], base - n * .048, base + n * .048, "timber", up=Z, edge=.006, soot=.35, tone=.55)
        k.extrude([(i0 - .006, RIM - .002), (o0 + .012, RIM - .002), (o0 + .012, z3 + .010), (o0 - .001, z3 + .010), (o0 - .001, z0 + .001), (i0 - .006, z0 + .001)], base - n * .054, base + n * .054, "paint", up=Z, edge=0)
        k.extrude([(o0 + .008, RIM - .002), (o0 + .046, RIM - .002), (o0 + .046, RIM + .009), (o0 + .008, RIM + .009)], base - n * .019, base + n * .019, "paint", up=Z, edge=0); k.bolt(base + u * (o0 + .029) + Z * (RIM + .009), Z, .0124)      # its toe, bolted down on the balk
        k.bolt(base + u * (o0 + .012) + Z * (z0 + .036), u, .0124); k.bolt(at(1.040), (u - Z * lean).normalized(), .0124)
        for e in (-.048, .048): [split(k, at(a, g, e), at(b, g + .006, e), w, n * (1 if e > 0 else -1)) for a, b, g, w in ((.70, .88, .040, .0045), (.84, 1.00, .070, .0035))]
    c, r = C(zc), R(zc); k.lathe([(r - .006, -.023), (r + .015, -.023), (r + .015, .023), (r - .006, .023)], "paint", at=c, n=14, a0=math.radians(275), a1=math.radians(625), closed=True)
    for s in (-1, 1): k.box((.012, .050, .046), "paint", at=(c.x + s * .018, c.y - r - .030, zc - .023), bevel=0); k.bolt((c.x + s * .024, c.y - r - .036, zc), X * s, .0124)
    k.rod((c.x - .014, c.y - r - .036, zc), (c.x + .014, c.y - r - .036, zc), .009, "steel", n=6, bevel=0)

def switch_box(k):
    """The iron box on its board: door, latch, nameplate, and on its right the handle. Returns where its two pipes come out."""
    c = C(1.40); front = c.y - R(1.40) - .021
    k.box((.27, .035, .54), "timber", at=(c.x, front + .0175, 1.18), bevel=.012); [k.bolt((c.x, front, z), -Y, .014) for z in (1.220, 1.670)]; [split(k, (c.x + x, front, a), (c.x + x, front, b), .005, -Y) for x, a, b in ((-.122, 1.24, 1.60), (.120, 1.36, 1.69), (-.060, 1.19, 1.28), (.058, 1.185, 1.265))]
    with k.place((c.x, front, 1.28)):
        k.box((.196, .110, .300), "paint", at=(0, -.052, 0), bevel=.008); k.box((.214, .018, .306), "paint", at=(0, -.113, -.008), bevel=.006); k.box((.224, .142, .012), "paint", at=(0, -.066, .298), bevel=.003); k.box((.172, .012, .252), "paint", at=(0, -.126, .019), bevel=.005); k.nameplate((0, -.132, .183), wide=.135)
        for z in (.050, .245): k.rod((-.108, -.112, z - .024), (-.108, -.112, z + .024), .010, "steel", n=6, bevel=0); k.box((.052, .012, .022), "cast_iron", at=(-.080, -.129, z - .011), bevel=0)
        k.box((.052, .012, .026), "cast_iron", at=(.090, -.132, .100), bevel=0); k.lathe([(0, 0), (.013, 0), (.016, .010), (.010, .020), (0, .020)], "brass", at=(.074, -.137, .113), rot=onto(-Y), n=8, cap=False)
        k.lathe([(0, 0), (.030, 0), (.030, .012), (.019, .018), (.019, .028), (0, .028)], "cast_iron", at=(.096, -.055, .165), rot=onto(X), n=10, cap=False)
        p, d = Vector((.134, -.055, .165)), Vector((0, -.25, -1)).normalized()
        with k.moves("lamp_switch", p, (1, 0, 0), motion.setting(0, -150, run=1), bearing=.04):
            k.lathe([(0, -.012), (.021, -.012), (.021, .010), (0, .010)], "steel", at=p, rot=onto(X), n=8, cap=False); k.bar(p, p + d * .110, .022, .010, "steel", up=X, edge=0); k.lathe([(0, 0), (.012, .002), (.017, .022), (.015, .050), (0, .062)], "timber", at=p + d * .098, rot=onto(d), n=8, cap=False)
        k.hand("switch", p - Y * .1, "-y"); ends = [k.frame @ Vector((x, -.050, .310)) for x in (-.052, .052)]
        for x in (-.052, .052): k.lathe([(.030, .308), (.030, .322), (.024, .326), (.024, .346), (0, .346)], "cast_iron", at=(x, -.050, 0), n=6, cap=False, smooth=False)
    return ends

def clip(k, z, deg, r):
    w, h = r + .008, 2 * r + .009
    with k.face(on(z, deg, -.005), out(deg)): k.extrude([(-w - .016, 0), (w + .016, 0), (w + .016, .012), (w, .012), (w * .6, h), (-w * .6, h), (-w, .012), (-w - .016, .012)], (0, .013, 0), (0, -.013, 0), "cast_iron", up=Z, edge=0)

def lamp(k, p):
    """An enamelled shade, black outside and white inside, and its bulb. p: the end of the pipe it hangs on."""
    with k.place(p):
        k.lathe([(0, .012), (.018, .012), (.018, -.008), (.031, -.020), (.033, -.060), (0, -.060)], "paint", n=10, cap=False); k.lathe([(.135, -.112), (.135, -.104), (.072, -.066), (.030, -.052)], "paint", n=18, cap=False, back=False)
        k.lathe([(.024, -.057), (.070, -.074), (.135, -.112)], "porcelain", n=18, cap=False, back=False); k.lathe([(0, -.158), (.022, -.152), (.036, -.130), (.032, -.104), (.016, -.078), (.014, -.056), (0, -.056)], "lamp", n=10, cap=False)

def pole(k):
    crib(k); trunk(k); struts(k); fed, lit = switch_box(k)
    # the pipe from the line, its mouth bent down, and the thinner one to the lamp, which is its bracket as well
    q, top = .050, on(5.80, 255, .017); neck = [top + Vector((0, -q * (1 - math.cos(t)), q * math.sin(t))) for t in [i * math.pi / 6 for i in range(7)]]; tube(k, bent([fed, fed + Z * .085, on(1.86, 255, .017), on(2.5, 255, .017)]) + [on(z, 255, .017) for z in (3.2, 3.9, 4.6, 5.3)] + neck, .018, "steel", 8); mouth(k, neck[-1], -Z, .018)
    e, foot = out(312), on(3.25, 312, .011); arm = curve([foot, foot + e * .010 + Z * .11, foot + e * .080 + Z * .29, foot + e * .185 + Z * .38, foot + e * .262 + Z * .35, foot + e * .288 + Z * .24]); tube(k, bent([lit, lit + Z * .085, on(1.86, 286, .011), on(2.5, 288, .011)]) + [on(3.0, 300, .011)] + arm, .012, "steel", 8); lamp(k, arm[-1])
    for z in (2.05, 3.2, 4.35, 5.5): clip(k, z, 255, .018)
    clip(k, 2.35, 287.5, .012); clip(k, 3.27, 312, .012)
    # rungs, one left, one right, from above anybody's reach up to where the wires can be reached; the two lowest are round, the others too far away to tell
    for i in range(11): z, s = 2.35 + i * .30, 1 if i % 2 else -1; a = C(z) + X * s * (R(z) - .02); tube(k, [a, a + X * s * .150, a + X * s * .158 + Z * .034], .010, "steel", 10 if i < 2 else 5)
    # the cross-arm: let into the trunk, one bolt right through, two flat stays from its back to the front of the trunk
    y, z = .372, ARM - .055; k.balk((.025, y, z), (.975, y, z), .090, .110); c = C(z); k.box((.062, .008, .062), "paint", at=(c.x, y - .048, z - .031), bevel=0); k.bolt((c.x, y - .052, z), -Y, .016); k.box((.062, .014, .062), "paint", at=(c.x, c.y + R(z) + .002, z - .031), bevel=0); k.bolt((c.x, c.y + R(z) + .009, z), Y, .016)
    low = C(5.95); f = low.y - R(5.95)
    for s, d in ((-1, .003), (1, .0135)): k.bar((.5 + s * .300, y + .049, z - .008), (low.x + s * .012, f - d, 5.94), .036, .010, "paint", up=Y, edge=0); k.bolt((.5 + s * .285, y - .045, z - .022), -Y, .0124); k.bolt((.5 + s * .285, y + .052, z - .022), Y, .0124)
    k.bolt((low.x, f - .017, 5.952), -Y, .014)
    for s, name in ((-1, "a"), (1, "b")): insulator(k, (.5 + s * SPREAD, y, ARM), name, 10, far=True); k.bolt((.5 + s * SPREAD, y, ARM - .110), -Z, .0124)
    # the zinc cap, and over it the iron that carries the middle insulator
    k.lathe([(0, 6.744), (.104, 6.700), (.107, 6.692), (.107, 6.645), (.090, 6.645)], "zinc", at=(.5, .5, 0), n=N, cap=False)
    k.extrude([(-.113, 6.42), (-.100, 6.42), (-.100, HEAD - .012), (.100, HEAD - .012), (.100, 6.42), (.113, 6.42), (.113, HEAD), (-.113, HEAD)], (.5, .5225, 0), (.5, .4775, 0), "paint", up=Z, edge=0); [k.bolt((.5 + s * .113, .5, z), X * s, .0124) for s in (-1, 1) for z in (6.46, 6.58)]
    insulator(k, (.5, .5, HEAD), "c", far=True)
    # the earth wire: from the iron down the left side, under the collar, between two struts and into the ground
    way = lambda z: 188 + 18 * min(1, max(0, (z - 1.1) / .7)); tube(k, [Vector((.384, .488, 6.462)), Vector((.392, .462, 6.43))] + [on(z, way(z), .005) for z in (6.36, 5.9, 5.3, 4.6, 3.9, 3.2, 2.5, 1.8, 1.25, 1.1, .45)], .006, "copper", 4, tone=.5)
    for z in (6.05, 5.2, 4.35, 3.5, 2.65, 1.8, .86):
        with k.face(on(z, way(z), -.004), out(way(z))): k.box((.034, .012, .018), "steel", at=(0, -.006, 0), bevel=0)
    # two wires tap the line
    m = neck[-1]; wire(k, [m + Vector((-.008, 0, -.030)), m + Vector((-.014, -.012, -.095)), (.350, .232, 5.74), (.205, .232, 6.05), (.104, .282, 6.38), (.5 - SPREAD, y - .030, ARM + NECK)], sides=3); wire(k, [m + Vector((.008, 0, -.030)), m + Vector((.016, -.016, -.100)), (.640, .222, 5.74), (.795, .232, 6.05), (.896, .282, 6.38), (.5 + SPREAD, y - .030, ARM + NECK)], sides=3)
    k.collide((.02, .02, 0), (.98, .98, RIM + .02)); k.collide((.20, .20, RIM + .02), (.80, .80, .90)); k.collide((.33, .19, RIM + .02), (.70, .64, 1.70)); k.collide((.37, .34, 1.70), (.69, .64, 6.75))

# ---- the bracket ----
def bracket(k):
    arm, head, F = ARM - 6, HEAD - 6, .20                     # its insulators stand as the pole's do seen from the front, 6 m lower, but all three in one plane
    for s in (-1, 1):
        x = .5 + s * .30; k.bar((x, .994, .002), (x, .994, .87), .064, .012, "paint", up=Y, edge=.002)                     # a rail on the wall, three screws in it
        for z in (.150, .450, .660): k.box((.046, .006, .046), "steel", at=(x, .986, z - .023), bevel=0); k.bolt((x, .984, z), -Y, .016)
        k.angle((x + s * .030, .990, arm - .035), (x + s * .030, .145, arm - .035), Z, X * s, .055)                         # what the arm lies on
        a, b = Vector((x + s * .021, .990, .062)), Vector((x + s * .021, .250, arm - .052)); d = (b - a).normalized(); h = d.cross(X); h = h if h.z > 0 else -h; k.angle(a, b, h, X * s, .042); [k.bolt((x + s * .030, y, arm - .064), X * s, .0124) for y in (.285, .330)]
        k.extrude([(.990, .180), (.990, arm - .037), (.870, arm - .037), (.870, arm - .070), (.955, .180)][::-1], (x + s * .0175 - .0045, 0, 0), (x + s * .0175 + .0045, 0, 0), "paint", up=Z, edge=0); [k.bolt((x + s * .030, y, arm - .062), X * s, .010) for y in (.905, .950)]      # a plate in the corner
        k.bolt((x, F - .018, arm), Z, .0124); k.bolt((x, F + .018, arm), Z, .0124)
        k.bar((.5 + s * .052, F + .042, head - .0155), (x + s * .004, .985, .800), .034, .010, "paint", up=Z, edge=0); [k.bolt((.5 + s * .060, F + .066, z), a, .0124) for z, a in ((head, Z), (head - .0205, -Z))]; k.bolt((x + s * .004, .964, .800), -Y, .0124); k.bolt((x - s * .008, .964, .040), -Y, .0124); [k.box((.050, .026, .050), "paint", at=(x + s * d, .977, z), bevel=0) for d, z in ((.004, .775), (-.004, .012))]       # the tie, and the feet of both on the rail
    k.beam((.025, F, arm - .0175), (.975, F, arm - .0175), .080, "U", "paint", wide=.035, up=Y)
    k.box((.120, .070, .010), "paint", at=(.5, F, arm), bevel=0); [k.bolt((.5 + s * .044, F, arm + .010), Z, .0124) for s in (-1, 1)]; k.beam((.5, F, arm + .008), (.5, F, head - .008), .056, "T", "paint", wide=.050, up=-Y, edge=0); k.extrude([(-.040, F - .040), (.040, F - .040), (.096, F + .050), (.096, F + .092), (-.096, F + .092), (-.096, F + .050)], (.5, 0, head - .010), (.5, 0, head), "paint", up=Y, edge=0); k.box((.050, .010, .050), "paint", at=(.5, F - .034, head - .055), bevel=0)      # the mast, and the plate on its head that both ties are bolted to; its lip is bent down over the mast
    k.bolt((.5, F - .039, head - .034), -Y, .0124); k.extrude([(-.092, arm), (.092, arm), (.092, arm + .066), (.030, arm + .150), (-.030, arm + .150), (-.092, arm + .066)], (.5, F - .024, 0), (.5, F - .034, 0), "paint", up=Z, edge=0); k.nameplate((.5, F - .034, arm + .042), wide=.120); k.bolt((.5, F - .034, arm + .122), -Y, .010)
    for s, name in ((-1, "a"), (1, "b")): insulator(k, (.5 + s * SPREAD, F, arm), name, 16); k.bolt((.5 + s * SPREAD, F, arm - .008), -Z, .0124)
    insulator(k, (.5, F, head), "c", 16)
    # the way through the wall: the pipe's flange sits on a bar across both rails
    k.bar((.170, .983, .580), (.830, .983, .580), .110, .010, "paint", up=Y, edge=0); [k.bolt((.5 + s * .30, .978, z), -Y, .0124) for s in (-1, 1) for z in (.555, .605)]
    q, c = .075, Vector((.5, .700, .580)); neck = [c + Vector((0, q * (1 - math.sin(t)), -q * (1 - math.cos(t)))) for t in [i * math.pi / 10 for i in range(6)]]; tube(k, [(.5, .999, .580)] + neck + [c - Z * .115], .034, "paint", 10); mouth(k, c - Z * .115, -Z, .034)
    k.lathe([(.029, 0), (.082, 0), (.082, .010), (.076, .014), (.050, .016), (.044, .034), (.029, .034)], "cast_iron", at=(.5, .978, .580), rot=onto(-Y), n=16, closed=True); k.lathe([(0, 0), (.028, 0)], "dark", at=(.5, .9996, .580), rot=onto(Y), n=12, cap=False, back=False); [k.bolt((.5 + math.cos(t) * .063, .963, .580 + math.sin(t) * .063), -Y, .010) for t in [(i + .5) * tau / 4 for i in range(4)]]
    m = c - Z * .145
    for s in (-1, 1): wire(k, [(.5 + s * SPREAD, F + .030, arm + NECK), (.5 + s * .330, .360, .452), (.5 + s * .170, .545, .372), (.5 + s * .055, .655, .350), m + X * s * .014])
    wire(k, [(.5, F + .030, head + NECK), (.5, .400, .850), (.5, .520, .640), (.5, .595, .440), (.5, .650, .352), m - Y * .010]); k.collide((.02, .14, 0), (.98, 1, 1))      # the middle wire goes down in a wide curve: bare copper stays clear of the iron

PIECES = {"pole": dict(cells=(1, 1, 7), build=pole, triangles=7000), "bracket": dict(cells=(1, 1, 1), build=bracket, triangles=5000, floor=False)}
LAYOUT = [("pole", (0, 0, 0), 0), ("pole", (0, 5, 0), 0), ("bracket", (2, 1, 0), 0)]
