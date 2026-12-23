"""Jaw crusher, 2 x 3 x 2 m; the head of its lift stands .54 above. It breaks lumps of ore into pieces a furnace can use.
The lift at the back tips the ore down a spout into the hopper. From there it falls between two ribbed jaws that stand in a V: the front one is fixed, the back one hangs from the shaft.
The shaft is off centre where the jaw hangs on it, so each turn pushes the jaw forward once: lumps crack, sink, crack again, and leave by the gap at the bottom, where one sees the ends of both jaws, onto the chute that slants to the port in front.
Every bite pushes the front wall and the beam across the back apart. So the wall is one heavy casting with ribs, deepest in the middle: the bolts with square washers hold its jaw, the others tie it to the cast cheeks left and right.
The cheeks carry bearings and hopper as well; the left one is cut away in front, where the chute goes through.
The flywheels keep the push going between two bites; the belt from the motor drives the right one, and the weight between their spokes balances the jaw.
Behind the jaw's foot lies the toggle plate, loose in its seats: it hands the push on to the beam at the back, and breaks first if iron gets in. A rod with a spring keeps jaw and toggle together.
The motor stands on rails, and the screw behind it pulls the belt tight. In front on the right is the starter: a switch and a meter on slate, and a lamp; the wire comes in on top of its post and goes on in a pipe to both motors."""
CELLS, FAMILY = (2, 3, 2), "break"
import math
from mathutils import Matrix, Vector
from kit import motion

def build(k):
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); rx = lambda deg: Matrix.Rotation(math.radians(deg), 3, "X"); rnd = k.rng.uniform; low = lambda p: max(0, .9 - p.z) * .4
    S, M, bites, b = Vector((1, 1.28, 1.50)), Vector((1.50, 2.50, .63)), 40, .012 * k.style.edge                 # middle of the shaft, middle of the motor, turns of the wheels a minute, bevel of castings
    # 1. ports and lift: it stands .10 nearer to the middle than the port, so that its spout meets the hopper
    k.item_port("+y", 1, "ore", "in", deep=.55, legs=2); k.item_port("-y", 0, "crushed ore", "out", deep=.46, fine=True)
    with k.on("+y", 1.40, into=.55): k.lift(2.328, spout=(.91, 1.936), port=.10)
    # 2. skid: rolled beams on hewn timbers, with cracks along the grain and in their ends; the right beam goes on to the back and carries the motor with a shorter one beside it
    def streak(p, q, wide, out, mat="dark", **o): p, q, out = Vector(p), Vector(q), Vector(out); s = (q - p).cross(out).normalized() * wide / 2; m = p.lerp(q, .4); k.add([v + out * .0015 for v in (p, m - s, q, m + s)], [[0, 1, 2, 3]], mat, **o)      # a thin flat mark on a face that looks to `out`
    timbers = ((.28, .04), (1.06, .04), (1.80, .04), (2.70, .98))
    for y, x in timbers:
        k.box((1.96 - x, .22, .162), "timber", at=((1.96 + x) / 2, y, 0), bevel=.005)
        for s, e in ((-1, x), (1, 1.96)):
            k.box((.004, .206, .146), "timber", at=(e, y, .008), bevel=0, soot=.2, tone=0); c, g = Vector((e + s * .0035, y + rnd(-.03, .03), .081)), rnd(0, 6)      # its end: rings of growth, a long crack and a short one from the heart
            rim = [Vector((0, math.cos(i * math.tau / 9), math.sin(i * math.tau / 9))) * rnd(.86, 1.14) for i in range(9)]; [k.add([c + v * q for q in (r, r + .0045) for v in rim], [[i, 9 + i, 9 + (i + 1) % 9, (i + 1) % 9] for i in range(9)], "timber", soot=1, tone=0) for r in (.018, .036, .055)]
            for d, L in ((g, .080), (g + rnd(2, 4), .045)): streak(c, (c.x, max(y - .1, min(y + .1, c.y + math.cos(d) * L * 1.3)), max(.012, min(.15, .081 + math.sin(d) * L))), L * .1, (s, 0, 0))
        for out, n in ((Z, 6), (-Y, 4), (Y, 3)):
            for i in range(n):
                g = rnd(.25, .75) if i % 3 else rnd(.18, .40); at = rnd(x + .02, 1.94 - g); d = -.085 + .17 * (i + rnd(.2, .8)) / n; p, q = ((at, y + d, .162), (at + g, y + d + rnd(-.01, .01), .162)) if out == Z else ((at, y + out.y * .11, .08 + d * .75), (at + g, y + out.y * .11, .08 + d * .75 + rnd(-.01, .01)))
                streak(p, q, rnd(.008, .015), out, "timber", soot=.9, tone=0) if i % 3 else streak(p, q, .006, out)
    for x, y0, y1 in ((.585, .08, 1.96), (1.415, .08, 2.90), (1.75, 1.72, 2.90)):
        k.beam((x, y0, .26), (x, y1, .26), .20, "I", "steel", wide=.16, soot=.25); [k.bolt((x + e * .052, y, .178), Z, .015) for y, _ in timbers if y0 < y < y1 for e in ((-1, 1) if y < .5 else (-1,) if x < 1 else (1,))]
    k.beam((.60, .62, .28), (1.40, .62, .28), .14, "U", "steel", soot=.25)
    # 3. body: cheeks with a flange round the edge and ribs; the front wall lies before them and between them; a beam across the back, tie rods in tubes that keep the cheeks apart
    def cast(outline, profile, mat, **q):                         # outline: (y, z), anticlockwise as seen from the right; profile, from one face to the other: (how far in from the edge, x)
        P = [Vector(p) for p in outline]; n = len(P); E = [(P[(i + 1) % n] - P[i]).normalized() for i in range(n)]; N = [Vector((-E[i - 1].y - E[i].y, E[i - 1].x + E[i].x)) / (1 + E[i - 1].dot(E[i])) for i in range(n)]; m = len(profile) - 1
        k.add([(x, *(P[i] + N[i] * d)) for d, x in profile for i in range(n)], [[j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i] for j in range(m) for i in range(n)] + [list(range(n)), list(range(m * n, m * n + n))], mat, **q)
    upper = [(1.72, .355), (1.72, 1.14), (1.48, 1.39), (1.08, 1.39), (1.08, 1.58), (.64, 1.58)]
    for s, lower in ((-1, [(.64, 1.12), (.86, 1.12), (.99, .90), (.99, .355)]), (1, [(.64, .355)])):
        cast(upper + lower, [(d, 1 + s * x) for d, x in ((b, .35), (0, .35 + b), (0, .515 - b), (b, .515), (.030, .515), (.036, .509), (.036, .44))], "paint", soot=low)
        for y, z, h in ((.86, 1.15 if s < 0 else .385, 1.55), (1.10, .385, 1.36), (1.28, .385, 1.36), (1.46, .385, 1.35)): k.box((.062, .045, h - z), "paint", at=(1 + s * .468, y, z), bevel=.010, soot=low)
        for y, z, r in ((.71, 1.21, .018), (.71, 1.34, .018), (.71, 1.47, .018), (1.59, 1.05, .018), (1.59, 1.13, .018), (1.19, .50, .028), (1.60, .50, .028)): k.bolt((1 + s * .439, y, z), X * s, r)
        k.bolts((1 + s * .48, 1.17, .39), (1 + s * .48, 1.54, .39), 2, Z, .017); k.bearing((1 + s * .425, S.y, S.z), X, .05, .112)
        for x, z in ((.265, 1.235), (.265, 1.455)): k.box((.080, .014, .080), "cast_iron", at=(1 + s * x, .595, z - .040), bevel=0); k.bolt((1 + s * x, .588, z), -Y, .022); k.bolt((1 + s * .43, .600, z), -Y, .017)
        for x, y in ((.185, .530), (.345, .562)): k.box((.040, .61 - y, .38), "paint", at=(1 + s * x, (.61 + y) / 2, 1.155), bevel=.010)
    k.box((.99, .045, .43), "paint", at=(1, .6225, 1.13), bevel=.008); k.box((.72, .090, .45), "paint", at=(1, .687, 1.12), bevel=0); k.nameplate((1, .600, 1.345), wide=.28)
    for z, h in ((1.115, .052), (1.53, .046)): k.casting([(-.50, -.062), (-.22, -.135), (.22, -.135), (.50, -.062), (.50, 0), (-.50, 0)], (1, .645, z), (1, .645, z + h))
    k.box((.72, .15, .18), "paint", at=(1, 1.59, 1.0), bevel=.014); [k.rod((.64, y, .50), (1.36, y, .50), .032, "paint", n=12, bevel=0) for y in (1.19, 1.60)]
    # 4. jaws: a V, .28 wide at the top and .10 at the foot; behind the moving one its toggle, and the rod that pulls it back against a spring
    def jaw(foot, lean, side, long, cut):                         # a ribbed plate of hard steel. foot: the lower edge of its back; side: 1 if its ribs look to the back; cut: the ribs reach down below the back, so that their ends show in front
        t, o = rx(lean) @ Z, rx(lean) @ Y * side; P = [(-.32, 0), (.32, 0), (.32, .015)] + [(.32 - (i + q) * .0914, h) for i in range(7) for q, h in ((.14, .015), (.36, .045), (.64, .045), (.86, .015))] + [(-.32, .015)]; n = len(P)
        k.add([Vector(foot) + X * x + o * h + t * (long if e else -h * cut) for e in (0, 1) for x, h in P], [[i, (i + 1) % n, n + (i + 1) % n, n + i] for i in range(n)] + [list(range(n))[::-1], list(range(n, 2 * n))], "steel")
    jaw((1, .729, 1.075), 0, 1, .485, 1)
    with k.moves("jaw", S, X, motion.swing(2, bites)):
        jaw((1, .897, .938), -18.7, -1, .60, 0)
        cast([(.894, .939), (.953, .945), (.953, .885), (1.045, .885), (1.075, .985)] + [(S.y + .115 * math.cos(a), S.z + .115 * math.sin(a)) for a in [math.radians(d) for d in range(-60, 151, 30)]] + [(1.100, 1.548)], [(b, .667), (0, .667 + b), (0, 1.333 - b), (b, 1.333)], "paint")
        for x in (.78, 1, 1.22): k.box((.04, .07, .32), "paint", at=(x, 1.148, 1.10), rot=rx(-32.3), bevel=.008)
        k.box((.06, .07, .09), "cast_iron", at=(1, 1.060, .905), bevel=.008); k.rod((1, 1.04, .95), (1, 1.93, .95), .014, "steel"); k.rod((1, 1.855, .95), (1, 1.880, .95), .055, "cast_iron", n=16); [k.bolt((1, y, .95), Y, .024) for y in (1.879, 1.903)]
    k.bar((1, 1.105, 1.030), (1, 1.525, 1.085), .52, .036, "cast_iron", up=Z, loose=True); [k.box((.045, .05, .21), "paint", at=(1 + e * .045, 1.672, .88), bevel=.006) for e in (-1, 1)]; k.spring((1, 1.700, .95), (1, 1.852, .95), .040, 4, .009, loose=True)
    for x in (.72, .86, 1.01, 1.13, 1.27): k.lump((x, .790, rnd(1.04, 1.07)), rnd(.09, .10))                        # what the next bite lets go
    # 5. shaft and flywheels: the outline you know it by
    with k.moves("wheels", S, X, motion.turn(bites)):
        k.rod((.05, S.y, S.z), (1.95, S.y, S.z), .05, "steel", n=16); a = .2 + math.tau / 12
        for x in (.19, 1.81): k.flywheel((x, S.y, S.z), X, .48, .14, rim=.095); k.casting([(S.y + r * math.cos(a + e), S.z + r * math.sin(a + e)) for r, e in ((.30, .50), (.30, -.50), (.39, -.50), (.392, -.17), (.392, .17), (.39, .50))], (x - .05, 0, 0), (x + .05, 0, 0), "trim", up=Z)
        for s in (-1, 1): k.bolt((1 + s * .949, S.y, S.z), X * s, .028)
    # 6. drive: the motor on its rails, the screw that pulls the belt tight, pulley and belt
    k.box((.58, .62, .022), "steel", at=(1.53, M.y, .358), bevel=.004); [k.bolt((x, y, .380), Z, .014) for x in (1.355, 1.785) for y in (2.225, 2.775)]; [k.box((.05, .56, .042), "cast_iron", at=(x, M.y, .379), bevel=.006) for x in (1.405, 1.595)]; k.motor(M, X, .17, .42, .16, drop=.21); [k.rod(p + X * (e - .012), p + X * (e + .012), r, "paint", n=22, bevel=0) for p, r, e in ((M, .163, .126), (M, .163, -.126), (Vector((.219, 2.228, 2.328)), .072, .063), (Vector((.219, 2.228, 2.328)), .072, -.063))]      # the last: discs that close both motors' covers against their ribs
    k.box((.26, .04, .075), "cast_iron", at=(1.50, 2.755, .379), bevel=.006); k.rod((1.50, 2.64, .431), (1.50, 2.81, .431), .012, "steel", n=8); [k.bolt((1.50, y, .431), e, .020) for y, e in ((2.775, Y), (2.735, -Y))]
    with k.moves("pulley", (1.81, M.y, M.z), X, motion.turn(bites * 4.8)): k.pulley((1.81, M.y, M.z), X, .10, .10)
    k.belt_drive((1.81, S.y, S.z), .482, (1.81, M.y, M.z), .102, X, .085, turns=bites)
    # 7. hopper: flared sheet on the cheeks, two posts under its back, stays to the lift; the ore lies highest under the spout
    def pile(u, v, h): t = (.21 + h) / .36; front = .756 - .30 * t; return (1 + (2 * u - 1) * (.334 + .25 * t), front + (.328 + .82 * t) * v, 1.80 + h)
    k.hopper((1, .92, 1.59), (.66, .32), (1.16, 1.14), .36, shift=(0, .11)); k.rubble(pile, lambda u, v: .025 + .085 * max(0, 1 - 1.2 * math.hypot(u - .26, v - .74)), (10, 9), (.07, .15), 18, rough=.024); k.box((.67, .045, .022), "steel", at=(1, .736, 1.572), bevel=.004)
    for s in (-1, 1): k.box((.10, .3865, .022), "steel", at=(1 + s * .385, .9068, 1.574), bevel=.004); k.beam((1 + s * .40, 1.53, 1.32), (1 + s * .40, 1.53, 1.882), .045, "L", up=Y); k.box((.10, .10, .014), "paint", at=(1 + s * .405, 1.53, 1.336), rot=rx(-46.2), bevel=.003); k.box((.10, .10, .014), "paint", at=(1 + s * .405, 1.53, 1.8805), rot=rx(34.7), bevel=.003); [k.bolt(Vector((1 + s * .435, 1.53, 1.336)) + rx(-46.2) @ Vector((0, e * .030, .013)), rx(-46.2) @ Z, .010) for e in (-1, 1)]
    [k.lathe([(0, -.021), (.015, -.015), (.021, 0), (.015, .015), (0, .021)], "steel", at=(1 + s * .585, y, 1.9455), n=8) for s in (-1, 1) for y in (.4555, 1.6035)]      # knobs that close the corners of its rim
    for x in (.424, .776): k.bar((x, 2.02, 1.80), (.60, 1.53, 1.80), .035, .010, "paint", up=Z)
    # 8. chute: from under the jaws it slants to the port and ends on its rollers. The jaws reach further to the right than it does: there its side leans out to the cheek, and a wing in front keeps the ore in
    fl = lambda y: .512 + (y - .40) * .735; at = lambda x, y, h=0: Vector((x, y, fl(y) + h)); left = lambda y: min(.66, .20 + max(0, y - .40) * .979); right = lambda y: .80 + max(0, min(y, .70) - .47) * .8696 + max(0, y - .70) * 1.675
    def sheet(*p): p = [Vector(q) for q in p]; n = (p[1] - p[0]).cross(p[-1] - p[0]).normalized() * .012; m = len(p); k.add(p + [q - n for q in p], [list(range(m)), list(range(m, 2 * m))[::-1]] + [[i, i + m, (i + 1) % m + m, (i + 1) % m] for i in range(m)], "steel")
    A, B, C, D, E, F, G = (.20, .40), (.80, .40), (.80, .47), (1.00, .70), (1.335, .90), (.66, .90), (.66, .87); wall = lambda p, q, h=.14, g=.14: sheet(at(*p), at(*q), at(*q, g), at(*p, h))      # the corners of its floor, from the lip round to the left
    sheet(*[at(*p) for p in (A, B, C, D, E, F, G)]); wall(A, G); wall(G, (.66, .912)); wall(D, C); wall(C, B); sheet(at(*D), (1.352, .70, .995), (1.352, .90, .93), at(*E)); sheet((1.352, .70, .995), at(*D), at(*D, .14), (1.352, .70, 1.10)); sheet((.66, .90, .868), (1.352, .90, .868), (1.352, .90, .917), (.66, .90, .917))
    k.pipe([at(*A, .14), at(*G, .14), at(.66, .905, .14)], .012, "steel", n=8, bend=0); k.pipe([at(*B, .14), at(*C, .14), at(*D, .14), (1.352, .70, 1.10)], .012, "steel", n=8, bend=0)
    for x, y, z in ((.585, .60, .355), (.64, .82, .355), (.86, .62, .345)): k.beam((x, y, z), (x, y, fl(y) - .022), .045, "L", "steel", up=Y, edge=0)
    def slide(u, v, h): y0 = .408 + .485 * v; y, z = y0 - .592 * h, fl(y0) + .806 * h; f = min(1, max(0, (z - fl(y)) / (.995 - (y - .70) * .325 - fl(y)))) * min(1, max(0, (y - .70) / .12)); return (left(y) + (right(y) + (1.35 - right(y)) * f - left(y)) * u, y, z)      # h square to the floor
    k.rubble(slide, lambda u, v: .012 + .022 * min(1, v * 4) + .025 * u * v, (12, 11), (.03, .07), 26, rough=.016)
    # 9. starter: post, slate with a knife switch and a meter, a lamp that is lit when it runs, the wire on top, the pipe with the wire along the skid to the motor and up to the lift's
    k.foot((1.74, .34, .16), .15); k.beam((1.74, .34, .20), (1.74, .34, 1.80), .07, "O"); k.box((.11, .11, .015), "paint", at=(1.74, .34, 1.795), bevel=.004); k.wire_port("motor", (1.74, .34, 1.81)); k.lamp((1.74, .307, 1.54), (0, -1, 0), .026); k.box((.30, .13, .44), "paint", at=(1.74, .25, 1.0), bevel=.010)
    with k.face((1.74, .186, 1.22), (0, -1, 0)):
        k.box((.25, .38, .014), "slate", bevel=.003); k.gauge((0, .108, .030), Z, .062, name="load_needle"); [k.box((.022, .030, .034), "brass", at=(x, y, .013), bevel=.003, loose=y > -.1) for x in (-.05, .05) for y in (-.13, -.005)]
        with k.moves("switch", (0, -.13, .035), X, motion.setting(0, -50)):
            tip = Vector((0, -.13 + .15 * math.cos(math.radians(50)), .035 + .15 * math.sin(math.radians(50)))); [k.bar((x, -.13, .035), tip + X * x, .020, .010, "brass", up=X) for x in (-.05, .05)]; k.rod(tip - X * .075, tip + X * .075, .015, "timber", n=10)
    k.hand("switch", (1.74, .05, 1.17))
    k.pipe([(1.81, .23, 1.01), (1.81, .23, .177), (1.54, .23, .177), (1.54, 2.12, .177), (1.54, 2.12, .81), (1.54, 2.45, .81)], .014, "steel", n=8, bend=.06); k.box((.07, .07, .07), "cast_iron", at=(1.54, 2.12, .34), bevel=.008)
    k.bar((.585, 1.90, .364), (.585, 2.012, .364), .05, .008, "steel", up=Z, edge=0); k.pipe([(1.54, 2.10, .374), (1.54, 1.995, .374), (.40, 1.995, .374), (.40, 1.995, 2.06), (.219, 2.10, 2.16), (.219, 2.10, 2.409), (.219, 2.21, 2.409)], .012, "steel", n=8, bend=.05); [(k.box((.066, .032, .026), "cast_iron", at=(.410, 1.994, z), bevel=.003), k.bolt((.430, 1.978, z + .013), -Y, .009)) for z in (.72, 1.27, 1.82)]
    # 10. collision: one box to walk along, the hopper's rim, the head of the lift with its spout
    k.collide((0, 0, 0), (2, 3, 1.9)); k.collide((.38, .42, 1.9), (1.62, 1.64, 2.0)); k.collide((.10, 1.54, 1.9), (.83, 2.46, 2.56))
    return k
