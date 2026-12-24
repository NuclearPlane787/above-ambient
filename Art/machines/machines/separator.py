"""Magnetic drum separator, 2 x 3 x 3 m; the head of its lift stands .76 above. It takes crushed ore apart into rich dark ore and worthless pale stone.
The lift at the back fills the long hopper. Under its slot a tray shakes and spreads the ore thin over the whole width of the drum: a wheel with ten bumps on the drum's hub knocks the lever, the lever pushes the tray, leaf springs bring it back.
The drum is a shell of brass, which no magnet holds, and turns towards the front. Inside it, on an axle that stands still, sit six rows of electromagnets, from the top round the front to the bottom; one sees their coils between the spokes.
Bits of magnetic ore stand up in bristling rows before the drum's strips and ride round underneath with them; behind the last magnet they drop. Pale stone isn't held: it rolls off the front onto the sheet below and into the upper chute. What comes in is a mixture of both; the few brown lumps are grown together and go either way.
The blade under the drum's front divides the two; the handwheel at the left sets it by a screw and an arm. The upper chute takes the waste to the right, the lower one passes under it and brings the ore to the left.
The motor behind on the right drives the drum by a long belt. The board on the left post has switch, meter and lamps; pipes lead the current to the magnets' axle, to the motor and up to the lift."""
CELLS, FAMILY, TRIANGLES = (2, 3, 3), "break", 30000
import math
from contextlib import contextmanager
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

class Feed(str): put = None; __call__ = lambda self, at, size: self.put(at, size)                                # the lift's load: a material for its chute and a stone of our own for its buckets

def build(k):
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); rad = math.radians
    A, R, x0, x1 = Vector((0, 1.26, 1.90)), .46, .25, 1.53                                                       # the drum: its axis along x, radius, ends
    pol = lambda x, phi, r: Vector((x, A.y - r * math.sin(rad(phi)), A.z + r * math.cos(rad(phi))))             # phi: degrees from the top towards the front, the way the drum turns
    def sheet(*p, mat="steel", t=.012, **q): p = [Vector(v) for v in p]; n = (p[1] - p[0]).cross(p[-1] - p[0]).normalized() * t; m = len(p); k.add(p + [v - n for v in p], [list(range(m)), list(range(m, 2 * m))[::-1]] + [[i, i + m, (i + 1) % m + m, (i + 1) % m] for i in range(m)], mat, **q)
    r = k.dice("ore", 1).uniform
    def stone(p, up, s, mat):                                                                                    # broken stone lying on something, its foot a little sunk, no two alike, 10 triangles. p: where it lies, up: away from there, s: how large
        p, m = Vector(p), onto(up) @ Matrix.Rotation(r(0, 6.28), 3, "Z"); k.add([p + m @ Vector((s * q * math.cos(t) * 1.15, s * q * math.sin(t) * .85, h)) for i in range(8) for t, q, h in [((i % 4 + (.25 if i > 3 else -.25) + r(-.17, .17)) * math.pi / 2, r(.30, .52) if i > 3 else r(.40, .62), s * r(.34, .72) if i > 3 else -.004)]], [[4, 5, 6, 7]] + [f for q in range(4) for f in ([q, (q + 1) % 4, 4 + q], [(q + 1) % 4, 4 + (q + 1) % 4, 4 + q])], mat, loose=True, back=False, soot=r(0, .45))
    def stones(places, mats): [stone(*p, mats[i % len(mats)]) for i, p in enumerate(places)]
    @contextmanager
    def mixed(of, mats):                                                                                         # inside it every single stone of a bed of `of` is of its own kind
        add, d = k.add, k.dice("mixed", of, len(k.v)); k.add = lambda vs, fs, mat, **q: add(vs, fs, d.choice(mats) if mat == of and len(vs) == 8 else mat, **q)
        try: yield
        finally: del k.add
    FEED, PALE, BLACK = ("ore", "scale", "limestone", "scale", "limestone", "ore", "scale", "limestone", "stone"), ("limestone",) * 20 + ("stone",) * 5 + ("sand", "sand", "ore"), ("scale",) * 18 + ("cast_iron",) * 5 + ("rust", "rust")
    # 1. ports and lift: it stands .10 nearer to the middle than its port
    k.item_port("+y", 1, "crushed ore", "in", deep=.55, legs=2); k.item_port("-y", 0, "rich ore", "out", deep=.36, fine=True, arrow=-1); k.item_port("-y", 1, "waste", "out", deep=.36, fine=True)
    load = Feed("ore"); load.put = lambda at, size: stone(Vector(at) - Z * .0015, Z, size * r(.95, 1.15), FEED[int(r(0, 8.99))])
    with k.on("+y", 1.40, into=.55), mixed("ore", FEED): k.lift(spout=(-.29, .93, 2.99), port=.10, load=load)
    # 2. frame: two skids with cross irons, four posts, beams for the bearings, rails for the tray, cross irons under the hopper
    for x, s in ((.12, 1), (1.66, -1)):
        k.beam((x, .80, .08), (x, 1.99, .08), .16, "I", wide=.12, soot=.2)
        for y, top in ((.98, 2.52), (1.84, 2.80)):
            k.box((.13, .17, .016), "paint", at=(x, y, .158), bevel=.004); [k.bolt((x + e * .046, y + f * .070, .174), Z, .012) for e, f in ((-1, -1), (1, 1))]; k.beam((x, y, .17), (x, y, top), .10, "U", wide=.055, up=Y * s)
            for z in (1.695, 1.755, 2.43, 2.49): k.bolt((x - s * .0275, y, z), -X * s, .012)
        k.beam((x, 1.014, 1.725), (x, 1.806, 1.725), .12, "I", wide=.09); k.beam((x, 1.014, 2.46), (x, 1.806, 2.46), .12, "U", wide=.055, up=Z * -s); k.beam((x, 1.318, 2.515), (x, 1.318, 2.735), .05, "O"); k.bearing((x, A.y, A.z), X, .035, .115, oiler=s > 0)
        k.bar((x - s * .0335, 1.00, .32), (x - s * .0335, 1.82, 1.58), .05, .012, up=X); [k.bolt((x - s * .0395, y, z), -X * s, .012) for y, z in ((1.00, .32), (1.82, 1.58))]
        for y, z, h, d in ((.988, 1.17, .07, .06), (.988, 1.42, .07, .06), (1.765, 1.47, .016, .22)): k.box((.074, d, h), "paint", at=(x + s * .058, y, z), bevel=0)              # they hold the trough's side
    for y in (.98, 1.84): k.beam((.17, y, .09), (1.61, y, .09), .12, "U", up=Z, soot=.2)
    for z, h in ((2.46, .12), (1.18, .10)): k.beam((.145, 1.84, z), (1.635, 1.84, z), h, "U", up=-Z)
    k.beam((.095, 1.318, 2.752), (1.685, 1.318, 2.752), .05, "O"); k.beam((.095, 1.772, 2.745), (1.685, 1.772, 2.745), .05, "O")
    for a, b, y in (((.14, .22), (1.64, 1.14), 1.872), ((1.64, .22), (.14, 1.14), 1.884)): k.bar((a[0], y, a[1]), (b[0], y, b[1]), .05, .012, up=Y)
    k.rod((.89, 1.860, .68), (.89, 1.896, .68), .030, "cast_iron", n=12, bevel=0); k.bolt((.89, 1.896, .68), Y, .014)
    for x in (.424, .776): k.bar((x, 1.86, 2.46), (x, 2.03, 2.46), .045, .012, up=Z)
    # 3. trough: side plates that follow the drum, a round back with bands; below, two floors that lead the ore to the front on the left
    fa = lambda y: .535 + .66 * (y - .30); fc = lambda x, y: .9442 + .52 * (x - .97) + .35 * (y - .92); valley = lambda y: .97 + .5962 * (y - .92)
    arc = [(pol(0, p, .487).y, pol(0, p, .487).z) for p in range(136, 229, 11)]; cheek = [(.912, .925), (1.712, 1.43), (1.712, 1.56)] + arc[::-1]
    k.casting([(-y, z) for y, z in reversed(cheek)], (.228, 0, 0), (.206, 0, 0), up=Z, flange=.028, edge=.004); k.casting(cheek, (1.552, 0, 0), (1.574, 0, 0), up=Z, flange=.028, edge=.004)
    ring = lambda a, b, r, q, lo, hi, mat="paint", n=14: k.lathe([(r, a), (q, a), (q, b), (r, b)], mat, at=(0, A.y, A.z), rot=onto(X), n=n, a0=rad(lo), a1=rad(hi), closed=True)
    ring(.206, 1.574, .560, .572, -38, 62); ring(.206, .222, .490, .560, -38, 62); ring(1.558, 1.574, .490, .560, -38, 62); k.rod(pol(.206, -28, .566), pol(1.574, -28, .566), .012, "paint", n=8, bevel=0)
    for x in (.226, .89, 1.554): ring(x - .02, x + .02, .572, .584, -38, 60); [k.rivet(pol(x, -p, .584), pol(0, -p, 1) - pol(0, 0, 0), .010) for p in (40, 68, 96, 121)]
    sheet((1.569, 1.714, 1.40), (.211, 1.714, 1.40), (.211, 1.714, 1.565), (1.569, 1.714, 1.565), mat="paint"); k.rivets((.28, 1.714, 1.535), (1.50, 1.714, 1.535), Y, .30)
    F = lambda x, y: (x, y, fa(y)); C = lambda x, y: (x, y, fc(x, y))
    sheet(F(.211, .30), F(.775, .30), F(.97, .92), F(valley(1.70), 1.70), F(.211, 1.70)); sheet(C(.97, .92), C(1.556, .92), C(1.556, 1.70), C(valley(1.70), 1.70))
    for a, b, h in (((.206, .30), (.206, .925), .12), ((.775, .30), (.97, .92), .10)): p, q = Vector(F(*a)), Vector(F(*b)); d = Vector((0, 0, h)); s = -1 if a[0] < .5 else 1; sheet(*([p, q, q + d, p + d] if s < 0 else [q, p, p + d, q + d])); k.pipe([p + d, q + d], .011, "steel", n=6, bend=0)
    sheet((.224, .92, 1.09), (.97, .92, 1.09), (.97, .92, 1.29), (.224, .92, 1.29)); sheet((.97, .92, .93), (1.556, .92, 1.225), (1.556, .92, 1.29), (.97, .92, 1.29))
    # 4. waste chute: it starts under the front of the drum on the left, falls to the right and turns to the front
    a, b, wall = Vector((.26, .70, 1.43)), Vector((1.5, .30, .54)), .08; foot = k.trough(a, X, b, -Y, (.40, .58), wall, n=14)
    k.box((.012, .424, .093), "steel", at=(.258, .70, 1.417), bevel=0); k.rod((.258, .488, 1.51), (.258, .912, 1.51), .011, "steel", n=6, bevel=0); us = [.265 + i * .046 for i in range(11)]; low = [foot(-1, u) + Z * wall for u in us]; top = [Vector((p.x, .912, 1.28)) for p in low]
    n = [((low[min(i + 1, 10)] - low[max(i - 1, 0)]).cross(top[i] - low[i])).normalized() for i in range(11)]; q = lambda i, u: i + 11 * u; k.add([p - m * d for d in (0, .010) for l in (low, top) for p, m in zip(l, n)], [f for i in range(10) for f in ([i, i + 1, q(i + 1, 1), q(i, 1)], [q(i, 3), q(i + 1, 3), q(i + 1, 2), q(i, 2)], [q(i, 2), q(i + 1, 2), i + 1, i], [q(i, 1), q(i + 1, 1), q(i + 1, 3), q(i, 3)])] + [[0, 11, 33, 22], [10, 32, 43, 21]], "steel", smooth=True)
    e = low[-1]; sheet((e.x, .916, 1.272), e - Z * .010, e + Z * .055, (e.x, .916, 1.345), t=.010); k.box((e.x - 1.545, .010, .075), "steel", at=((e.x + 1.545) / 2, .917, 1.27), bevel=0)      # its cheek on the right
    def under(u): p, q = foot(1, u), foot(-1, u); return p.lerp(q, (.62 - p.y) / (q.y - p.y)) - Z * .008
    edge = [under(u) for u in (.0, .08, .16, .24, .32, .40, .47)]; e = edge[-1].x; sheet((.212, .62, fa(.62) + .115), (e, .62, fa(.62) + .095), *edge[::-1], (.212, .62, 1.44), mat="paint"); k.angle((.212, .618, fa(.62) + .108), (e, .618, fa(.62) + .092), -Y, -Z, .03, .03)
    sheet((.212, .910, fa(.91) + .100), (.212, .634, fa(.634) + .100), (.212, .634, 1.252), (.212, .910, 1.252), mat="paint"); sheet((.212, .852, 1.25), (.212, .634, 1.25), (.212, .634, 1.44), (.212, .852, 1.44), mat="paint"); k.angle((.208, .616, fa(.62) + .10), (.208, .616, 1.442), -X, -Y, .034, .034); k.angle((.210, .640, 1.446), (.210, .852, 1.446), -X, Z, .024, .024)
    k.nameplate((.50, .6205, 1.065)); [k.bolt((x, .6200, z), -Y, .012) for x, z in ((.268, .90), (.268, 1.12), (.268, 1.34), (.78, .90), (.78, 1.04))]
    for p in (foot(.78, .84), foot(-.62, .84), Vector(F(.25, .47)), Vector(F(.75, .47))): k.beam((p.x, .985, .145), (p.x, p.y, p.z - .006), .045, "L", up=X)      # struts from the skid carry their front ends
    # 5. blade: it divides the two streams; a screw with a handwheel swings it by an arm
    tip = pol(0, 138, R + .046); k.rod((.170, .925, 1.30), (1.60, .925, 1.30), .015, "steel", n=10, bevel=0); k.box((1.316, .010, tip.z - 1.30), "steel", at=(.89, .926, 1.30), bevel=.003); [k.box((.022, .055, .055), "cast_iron", at=(x, .925, 1.2725), bevel=.005) for x in (.197, 1.583)]
    k.bolts((.36, .921, 1.350), (1.42, .921, 1.350), 5, -Y, .012); k.bar((.183, .925, 1.31), (.183, .925, 1.045), .036, .012, "steel", up=X); k.box((.034, .034, .040), "brass", at=(.183, .925, 1.04), bevel=.004); k.rod((.183, .56, 1.06), (.183, 1.005, 1.06), .011, "steel", n=8); k.wheel((.183, .560, 1.06), (0, -1, 0), .075); k.box((.075, .035, .055), "cast_iron", at=(.165, .985, 1.0325), bevel=.005); k.box((.046, .034, .055), "cast_iron", at=(.185, .690, 1.0325), bevel=.005)
    k.hand("blade", (.183, .55, 1.06))
    # 6. drum: brass shell with strips that drag the ore along, a cream spider at each end; at the left it runs on the fixed axle, at the right its own shaft carries the pulley
    with k.moves("drum", (.89, A.y, A.z), X, motion.turn(20), mates=("knocker",)):
        c = dict(at=(0, A.y, A.z), rot=onto(X)); k.lathe([(R - .014, x0), (R, x0), (R, x1), (R - .014, x1)], "brass", n=52, closed=True, **c)
        for i in range(16): k.box((x1 - x0 - .02, .016, .010), "steel", at=pol(.89, i * 22.5 - 12, R - .002), rot=Matrix.Rotation(rad(i * 22.5 - 12), 3, "X"), bevel=0)
        for x, s in ((x0 + .008, 1), (x1 - .008, -1)):
            k.lathe([(.385, x), (R - .012, x), (R - .012, x + s * .035), (.385, x + s * .035)][::s], "trim", n=34, closed=True, **c); k.lathe([(0, x - s * (.090 if s > 0 else .03)), (.066, x - s * (.090 if s > 0 else .03)), (.066, x + s * .04), (0, x + s * .04)][::s], "trim", n=20, cap=False, **c)
            for i in range(6): k.box((.026, .060, .345), "trim", at=pol(x + s * .018, i * 60, .055), rot=Matrix.Rotation(rad(i * 60), 3, "X"), bevel=.007 if s > 0 else 0, taper=(1, .72)); [k.bolt(pol(x, i * 60 + e, .416), -X * s, .012) for e in ((18, 42) if s > 0 else (30,))]
        k.extrude([(q * math.cos(rad(u)), q * math.sin(rad(u))) for i in range(10) for u, q in ((36 * i + 2, .1212), (36 * i + 6, .1182), (36 * i + 26, .1051), (36 * i + 34, .1107))], (.172, A.y, A.z), (.200, A.y, A.z), "steel", up=Z, edge=0)      # ten bumps, their outline reckoned from the lever's stroke: its roller follows them and never cuts in
        k.rod((x1 - .06, A.y, A.z), (1.93, A.y, A.z), .035, "steel", n=14); k.pulley((1.85, A.y, A.z), X, .36, .08)
    # 7. what stands still inside: axle, six rows of magnets with their coils, the box where the current comes in
    k.rod((.045, A.y, A.z), (1.44, A.y, A.z), .035, "steel", n=14, bevel=0); k.lathe([(0, .33), (.085, .33), (.085, 1.45), (0, 1.45)], "cast_iron", n=20, cap=False, at=(0, A.y, A.z), rot=onto(X))
    poles = [i * 38 for i in range(6)]
    for p in poles:
        m = Matrix.Rotation(rad(p), 3, "X"); k.box((1.10, .046, .36), "cast_iron", at=pol(.89, p, .06), rot=m, bevel=0); k.box((1.13, .13, .030), "cast_iron", at=pol(.89, p, .405), rot=m, bevel=.008); [k.box((1.15, .104 - .006 * (i % 2), .031), "copper", at=pol(.89, p, .204 + i * .038), rot=m, bevel=0) for i in range(5)]
    k.box((.046, .10, .10), "cast_iron", at=(.046, A.y, A.z - .05), bevel=.007); [k.bolt((.023, A.y + e * .032, A.z + f * .032), -X, .010) for e, f in ((-1, -1), (1, 1))]
    # 8. ore on the drum: it rides with it. Black tufts stand before every second strip, as iron filings do on a magnet; pale stones lie before the strip below and are gone when the front gets steep. Rows and stones move on by one place and begin again
    out = lambda phi: pol(0, phi, 1) - A
    def shard(x, phi, lean, l, g, mat):                                                                          # a splinter that stands on end on the brass and leans by `lean` (along x, along the round); 7 triangles
        o = out(phi); t = o.cross(X); c = pol(x, phi, R - .004); d = (o + X * lean[0] + t * lean[1]).normalized(); v = r(0, 2); ring = lambda h, w: [c + d * h * r(.86, 1.1) + (X * math.cos(v + w + i * 2.0944) + t * math.sin(v + w + i * 2.0944)) * g * (r(.85, 1.25) if not h else r(.35, .80)) for i in range(3)]
        k.add(ring(0, 0) + ring(l / d.dot(o), .7), [[3, 4, 5]] + [f for i in range(3) for f in ([i, (i + 1) % 3, 3 + i], [(i + 1) % 3, 3 + (i + 1) % 3, 3 + i])], mat, loose=True, back=False, soot=r(0, .4))
    knots = [.36 + (i + r(.1, .9)) * 1.06 / 9 for i in range(9)]                                                  # where a row is thickest: a dense middle, every third splinter tall and thin, and others that lean out from it over the brass
    spots = [(.306 + (i + r(.1, .9)) * 1.168 / 30, q, (r(-.4, .4), -q * .1 + r(-.3, .3)), r(.034, .041) if i % 3 else r(.022, .032), r(.014, .019) if i % 3 == 1 else r(.027, .036)) for i in range(30) for q in [r(-1.3, 1.3)]]
    spots += [(max(.30, min(1.48, knots[i % 9] + r(-.075, .075))), e * r(2.4, 5.2), (r(-.6, .6), -e * r(.3, .9)), r(.018, .032), r(.016, .025)) for i in range(33) for e in [1 if i // 9 % 2 else -1]]
    dust = [(.302 + (i + (r(-.4, .4) if 0 < i < 18 else 0)) * 1.176 / 18, e * r(.8, 2.6)) for i in range(19) for e in (-1, 1)]
    with k.moves("rich_rows", (.89, A.y, A.z), X, motion.loop(0, 160, 45)):
        for p in (-3, 42, 87, 132):
            k.add([pol(x, p + q, R + .003) for x, q in dust], [[2 * i + 1, 2 * i + 3, 2 * i + 2, 2 * i] for i in range(18)], "scale", loose=True, back=False, soot=.6)
            [shard(x + r(-.008, .008), p + q + r(-.6, .6), lean, l * r(1.15, 1.75), g * r(1.25, 1.75), BLACK[int(r(7, 23.99))]) for x, q, lean, l, g in spots]
    lie = [(.31 + (i * 5 % 11 + r(.1, .9)) * 1.16 / 11, r(-2.2, 2.2), r(.034, .062)) for i in range(11)]
    with k.moves("waste_stones", (.89, A.y, A.z), X, motion.loop(0, 320, 22.5)):
        for p, many in ((6.5, 11), (29, 10), (51.5, 8), (74, 6)): stones([(pol(x + r(-.024, .024), p + q, R), out(p + q), s * r(.85, 1.15)) for x, q, s in lie[:many]], PALE[14:27])      # some leave it sooner, some later
    # 9. tray: it slides on two rollers, the lever on the left pushes it, the wheel with the bumps knocks the lever
    t0, slope = 2.417, .25; zt = lambda y: t0 + slope * (y - 1.24); way = Vector((0, -1, -slope)).normalized()
    for y in (1.38, 1.62): z = zt(y) - .0127 - .0165 - .0010; k.rod((.11, y, z), (1.67, y, z), .016, "steel", n=10, bevel=0)
    with k.moves("tray", (.89, 1.48, zt(1.48)), way, motion.slide(.02, 200), mates=("knocker",)):
        k.chute((.89, 1.72, zt(1.72)), (.89, 1.24, zt(1.24)), 1.24, .07); k.box((1.23, .010, .075), "steel", at=(.89, 1.717, zt(1.717) - .006), bevel=0); k.rod((.275, 1.50, zt(1.50) + .024), (.168, 1.50, zt(1.50) + .024), .012, "steel", n=8)
        for x in (.42, 1.36): k.bar((x, 1.838, 2.5245), (x, 1.720, 2.588), .045, .008, "steel", up=Z, edge=0, loose=True)
        for y, l, h, g in ((1.52, .267, .030, (16, 3)), (1.705, .190, .086, (9, 2))):
            with mixed("ore", FEED): k.rubble(lambda u, v, q: (.284 + 1.212 * u, y - l * v, zt(y - l * v) + q + .004), lambda u, v: h, g, (.03, .05), 0, "ore", .012, broken=True)
    P, L, T = Vector((.186, 1.50, 2.25)), pol(.186, -65, .1290), Vector((.186, 1.50, zt(1.50) + .024)); k.box((.055, .080, .205), "paint", at=(.120, 1.50, 2.205), bevel=.008); k.rod((.10, P.y, P.z), (.204, P.y, P.z), .014, "steel", n=10); k.bolt((.0925, 1.50, 2.25), -X, .013)
    with k.moves("knocker", P, X, motion.rock(4.6, 200), bearing=.04, mates=("drum", "tray")):
        f = lambda v, w: (v.y + w[0], v.z + w[1])
        k.casting([f(L, (-.012, -.010)), f(L, (.012, -.014)), f(P, (.036, .000)), f(T, (.020, .018)), f(T, (-.020, .018)), f(P, (-.032, .012))], (.178, 0, 0), (.194, 0, 0), "cast_iron", up=Z, edge=.004)
        for v, q, m in ((L, .023, "steel"), (P, .040, "cast_iron"), (T, .028, "cast_iron")): k.rod(v - X * .015, v + X * .015, q, m, n=12, bevel=0)
    # 10. hopper, long and narrow, a gate before its slot; the ore lies highest under the spout
    k.hopper((.89, 1.58, 2.60), (1.18, .16), (1.30, .62), .34, shift=(0, -.06)); k.box((1.18, .010, .085), "steel", at=(.89, 1.487, 2.535), bevel=.003); [(k.box((.05, .012, .11), "cast_iron", at=(x, 1.478, 2.545), bevel=0), k.bolt((x, 1.472, 2.60), -Y, .013)) for x in (.52, 1.26)]
    def pile(u, v, h): t = (.15 + h) / .34; f = 1.50 - .29 * t; return (.89 + (2 * u - 1) * (.585 + .06 * t), f + (1.66 + .17 * t - f) * v, 2.75 + h)
    with mixed("ore", FEED): k.rubble(pile, lambda u, v: .03 + .11 * max(0, 1 - 1.5 * math.hypot(u - .5, (v - .5) * .5)), (10, 4), (.05, .08), 0, rough=.02, broken=True)
    # 11. goods in the two chutes, and the first of them on the rollers
    with mixed("limestone", PALE): k.rubble(lambda u, v, h: foot((1 - 2 * v) * .92, .02 + .955 * u) + Z * (h + .010), lambda u, v: .050 - .014 * min(1, u * 1.6) + .034 * v * max(0, 1 - 1.4 * u), (20, 5), (.035, .06), 0, "limestone", .014, broken=True)
    stones([(foot(-.84 + .21 * i + r(-.05, .05), r(.972, .990)), Z, r(.056, .078)) for i in range(9)], PALE)
    right = lambda y: .775 + .195 * (y - .30) / .62
    with mixed("scale", BLACK): k.rubble(lambda u, v, h: (.214 + (right(.305 + .47 * v) - .012 - .214) * u, .305 + .47 * v - .5 * h, fa(.305 + .47 * v) + .84 * h + .004), lambda u, v: .034, (9, 6), (.035, .06), 0, "scale", .016, broken=True)
    for m, x in ((BLACK, .5), (PALE, 1.5)): stones([((x + r(-.27, .27), y, .5), Z, r(.040, .080)) for i in range(9) for y in [r(.09, .30)]], m)
    stones([(low[i].lerp(top[i], t), n[i], r(.036, .074)) for j in range(32) for i, t in [(int(r(2.6, 9.6)), r(.90, .99) if j < 8 else r(.2, .95) ** 2)]], PALE)      # pale stone from the drum's front on its way into the chute
    # 12. drive: motor on rails on a cast bed, pulley, belt
    M = Vector((1.50, 2.40, .56)); q = lambda w, z, r: k.oblong((1.47, 2.40, z), w, w, r); k.loft([q(.60, 0, .06), q(.60, .035, .06), q(.52, .055, .06), q(.45, .24, .05), q(.50, .27, .05), q(.50, .31, .05)], "paint", soot=.2); [k.bolt((1.47 + e * .265, 2.40 + f * .265, .034), Z, .012) for e in (-1, 1) for f in (-1, 1)]
    for x in (1.41, 1.59): k.box((.05, .46, .042), "cast_iron", at=(x, 2.40, .308), bevel=.006)
    k.motor(M, X, .16, .40, .22, drop=.21)
    with k.moves("pulley", (1.85, M.y, M.z), X, motion.turn(120)): k.pulley((1.85, M.y, M.z), X, .06, .08)
    k.belt_drive((1.85, A.y, A.z), .361, (1.85, M.y, M.z), .061, X, .066, turns=20)
    # 13. board on the left post, the wire on top of it, pipes to the magnets' axle, to the motor and to the lift
    k.box((.125, .032, .20), "paint", at=(.1095, .9155, 1.32), bevel=.004); k.switch_post((.12, .905, 1.42), -Y, "power", post=False, wire=False, board=(.20, .28), moves="main_switch", needle="load_needle"); k.hand("switch", (.12, .74, 1.40))
    k.box((.11, .12, .014), "paint", at=(.12, .98, 2.516), bevel=.004); k.wire_port("power", (.12, .98, 2.529), Z)
    k.pipe([(.12, .917, 2.51), (.12, .917, 1.50)], .012, "steel", n=6); k.pipe([(.064, .915, 1.50), (.064, .915, 1.70), (.064, A.y, 1.70), (.050, A.y, 1.86)], .011, "copper", n=6, bend=.04)
    k.pipe([(.12, .917, 1.34), (.12, .917, .20), (.205, .917, .20), (.205, 1.903, .20), (1.50, 1.903, .20), (1.50, 2.08, .20), (1.50, 2.08, .73), (1.50, 2.36, .73)], .012, "steel", n=6, bend=.05)
    k.pipe([(.205, 1.903, .20), (.12, 1.903, .20), (.12, 1.903, 2.50), (.424, 1.992, 2.50), (.424, 1.992, 3.612), (.219, 2.215, 3.612)], .012, "steel", n=6, bend=.05); k.box((.06, .06, .06), "cast_iron", at=(.205, 1.903, .17), bevel=.007); k.box((.040, .095, .026), "cast_iron", at=(1.50, 2.1175, .277), bevel=0)
    for z in (.75, 2.05, 2.36): k.box((.066, .030, .026), "cast_iron", at=(.12, .917, z), bevel=0)
    for x, y, z, w in ((.12, 1.901, .75, .066), (.12, 1.901, 1.45, .066), (.12, 1.901, 2.15, .066), (.424, 2.000, 2.66, .044), (.424, 2.000, 3.16, .044)): k.box((w, .030, .026), "cast_iron", at=(x, y, z), bevel=0)
    # 14. collision: one box to walk along, drum and hopper, the head of the lift
    k.collide((0, 0, 0), (2, 3, 1.9)); k.collide((.06, .78, 1.9), (1.93, 1.92, 2.97)); k.collide((.10, 1.40, 1.9), (.98, 2.47, 3.77))
    return k
