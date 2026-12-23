"""Jaw crusher, 2 x 3 x 2 m; the head of its lift stands .54 above. It breaks lumps of ore into pieces a furnace can use.
The lift at the back tips the ore down a spout into the hopper. From there it falls between two ribbed jaws that stand in a V: the front one is fixed, the back one hangs from the shaft.
The shaft is off centre where the jaw hangs on it, so each turn pushes the jaw forward once: lumps crack, sink, crack again, and leave by the gap at the bottom, onto the chute that slants to the port in front.
The flywheels keep the push going between two bites; the belt from the motor drives the right one, and the weight between their spokes balances the jaw.
Behind the jaw's foot lies the toggle plate, loose in its seats: it hands the push on to the beam across the back, and breaks first if iron gets in. A rod with a spring keeps jaw and toggle together.
The two cast cheeks carry jaws, bearings and hopper; the left one is cut away in front, where the chute goes through.
The motor stands on rails, and the screw behind it pulls the belt tight. In front on the right is the starter: a switch and a meter on slate, and a lamp; the wire comes in on top of its post and goes on in a pipe to both motors."""
CELLS, FAMILY = (2, 3, 2), "break"
import math
from mathutils import Matrix, Vector
from kit import motion

def build(k):
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); rx = lambda deg: Matrix.Rotation(math.radians(deg), 3, "X"); rnd = k.rng.uniform; low = lambda p: max(0, .9 - p.z) * .4
    S, M, bites, b = Vector((1, 1.28, 1.50)), Vector((1.50, 2.50, .63)), 40, .012 * k.style.edge                 # middle of the shaft, middle of the motor, turns of the wheels a minute, bevel of castings
    # 1. ports and lift: boards lead the ore from the port's width into the lift's, which stands .10 nearer to the middle so that it meets the hopper
    k.item_port("+y", 1, "ore", "in", deep=.55); k.item_port("-y", 0, "crushed ore", "out")
    with k.on("+y", 1.40, into=.55): k.lift(2.328, spout=(.91, 1.936))
    with k.on("+y", 1.5):
        for p, q in ((-.322, -.256), (.322, .056)): p, q = Vector((p, .16, .565)), Vector((q, .56, .565)); k.bar(p, q, .12, .012, "steel", up=(q - p).cross(Z))
        for x in (-.35, .35): k.beam((x, .47, .045), (x, .47, .40), .05, "L", up=Y); k.foot((x, .47, 0), .11)
    # 2. skid: rolled beams on timbers; the right one goes on to the back and carries the motor with a shorter one beside it
    timbers = ((.28, .04), (1.06, .04), (1.80, .04), (2.70, .98))
    for y, x in timbers: k.box((1.96 - x, .22, .162), "timber", at=((1.96 + x) / 2, y, 0), bevel=.014)
    for x, y0, y1 in ((.585, .08, 1.96), (1.415, .08, 2.90), (1.75, 1.72, 2.90)):
        k.beam((x, y0, .26), (x, y1, .26), .20, "I", "steel", wide=.16, soot=.25); [k.bolt((x + e * .052, y, .178), Z, .015) for y, _ in timbers if y0 < y < y1 for e in (-1, 1)]
    k.beam((.60, .62, .28), (1.40, .62, .28), .14, "U", "steel", soot=.25)
    # 3. body: cheeks with a flange round the edge and ribs, a front plate, a beam across the back, tie rods
    def cast(outline, profile, mat, **q):                         # outline: (y, z), anticlockwise as seen from the right; profile, from one face to the other: (how far in from the edge, x)
        P = [Vector(p) for p in outline]; n = len(P); E = [(P[(i + 1) % n] - P[i]).normalized() for i in range(n)]; N = [Vector((-E[i - 1].y - E[i].y, E[i - 1].x + E[i].x)) / (1 + E[i - 1].dot(E[i])) for i in range(n)]; m = len(profile) - 1
        k.add([(x, *(P[i] + N[i] * d)) for d, x in profile for i in range(n)], [[j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i] for j in range(m) for i in range(n)] + [list(range(n)), list(range(m * n, m * n + n))], mat, **q)
    upper = [(1.72, .355), (1.72, 1.14), (1.48, 1.39), (1.08, 1.39), (1.08, 1.58), (.64, 1.58)]
    for s, lower in ((-1, [(.64, 1.02), (.93, 1.02), (1.02, .90), (1.02, .355)]), (1, [(.64, .355)])):
        cast(upper + lower, [(d, 1 + s * x) for d, x in ((b, .35), (0, .35 + b), (0, .515 - b), (b, .515), (.030, .515), (.036, .509), (.036, .44))], "paint", soot=low)
        for y, z, h in ((.86, 1.05 if s < 0 else .385, 1.55), (1.10, .385, 1.36), (1.28, .385, 1.36), (1.46, .385, 1.35)): k.box((.062, .045, h - z), "paint", at=(1 + s * .468, y, z), bevel=.010, soot=low)
        for y, z, r in ((.71, 1.13, .018), (.71, 1.30, .018), (.71, 1.47, .018), (1.59, 1.05, .018), (1.59, 1.13, .018), (1.19, .50, .028), (1.60, .50, .028)): k.bolt((1 + s * .439, y, z), X * s, r)
        k.bolts((1 + s * .48, 1.17, .39), (1 + s * .48, 1.54, .39), 2, Z, .017); k.bearing((1 + s * .425, S.y, S.z), X, .05, .112)
    k.box((.72, .08, .555), "paint", at=(1, .71, 1.022), bevel=.012); [k.box((.69, .036, .045), "paint", at=(1, .663, z), bevel=.010) for z in (1.035, 1.520)]; k.nameplate((1, .671, 1.30), wide=.28)
    k.box((.72, .15, .18), "paint", at=(1, 1.59, 1.0), bevel=.014); [k.rod((.50, y, .50), (1.50, y, .50), .020, "steel") for y in (1.19, 1.60)]
    # 4. jaws: a V, .30 wide at the top and .10 at the foot; behind the moving one its toggle, and the rod that pulls it back against a spring
    def teeth(y, z, deg): [k.box((.045, .034, .53), "steel", at=(.72 + i * .0933, y, z), rot=rx(deg), bevel=0) for i in range(7)]
    k.box((.66, .045, .54), "cast_iron", at=(1, .762, 1.03), rot=rx(3), bevel=.006); teeth(.785, 1.03, 3)
    with k.moves("jaw", S, X, motion.swing(2, bites)):
        cast([(.927, 1.022), (1.043, .985)] + [(S.y + .115 * math.cos(a), S.z + .115 * math.sin(a)) for a in [math.radians(d) for d in range(-60, 151, 30)]] + [(1.097, 1.552)], [(b, .667), (0, .667 + b), (0, 1.333 - b), (b, 1.333)], "paint"); teeth(.914, 1.026, -17.5)
        for x in (.78, 1, 1.22): k.box((.04, .07, .32), "paint", at=(x, 1.142, 1.102), rot=rx(-35.4), bevel=.008)
        k.box((.06, .07, .09), "cast_iron", at=(1, 1.055, .925), bevel=.008); k.rod((1, 1.04, .95), (1, 1.93, .95), .014, "steel"); k.rod((1, 1.855, .95), (1, 1.880, .95), .055, "cast_iron", n=16); [k.bolt((1, y, .95), Y, .024) for y in (1.879, 1.903)]
    k.bar((1, 1.085, 1.045), (1, 1.525, 1.085), .52, .036, "cast_iron", up=Z, loose=True); [k.box((.045, .05, .21), "paint", at=(1 + e * .045, 1.672, .88), bevel=.006) for e in (-1, 1)]; k.spring((1, 1.700, .95), (1, 1.852, .95), .040, 5, .008, loose=True)
    # 5. shaft and flywheels: the outline you know it by
    with k.moves("wheels", S, X, motion.turn(bites)):
        k.rod((.05, S.y, S.z), (1.95, S.y, S.z), .05, "steel", n=16); a = .2 + math.tau / 12
        for x in (.19, 1.81): k.flywheel((x, S.y, S.z), X, .48, .14, rim=.095); k.box((.10, .20, .095), "trim", at=(x, S.y + .30 * math.cos(a), S.z + .30 * math.sin(a)), rot=rx(math.degrees(a) - 90), bevel=.012)
        for s in (-1, 1): k.bolt((1 + s * .949, S.y, S.z), X * s, .028)
    # 6. drive: the motor on its rails, the screw that pulls the belt tight, pulley and belt
    k.box((.58, .62, .022), "steel", at=(1.53, M.y, .358), bevel=.004); [k.box((.05, .56, .042), "cast_iron", at=(x, M.y, .379), bevel=.006) for x in (1.405, 1.595)]; k.motor(M, X, .17, .42, .16, drop=.21)
    k.box((.26, .04, .075), "cast_iron", at=(1.50, 2.755, .379), bevel=.006); k.screw((1.50, 2.64, .431), (1.50, 2.80, .431), .013, .025); k.bolt((1.50, 2.80, .431), Y, .020)
    with k.moves("pulley", (1.81, M.y, M.z), X, motion.turn(bites * 4.8)): k.pulley((1.81, M.y, M.z), X, .10, .10)
    k.belt_drive((1.81, S.y, S.z), .482, (1.81, M.y, M.z), .102, X, .085, turns=bites)
    # 7. hopper: flared sheet on the cheeks, two posts under its back, stays to the lift; the ore lies highest under the spout
    def rubble(spot, nu, nv, rise, rough, stones, size):          # a rough bed with stones in it. spot(u, v, h): the place at u, v (0 to 1), h above the floor; rise(u, v): how high it lies there
        grid = [spot(u, v, max(.003, rise(u, v) + rnd(-rough, rough))) for i in range(nu + 1) for j in range(nv + 1) for u, v in [((i + (0 < i < nu) * rnd(-.3, .3)) / nu, (j + (0 < j < nv) * rnd(-.3, .3)) / nv)]]
        facets = [f for i in range(nu) for j in range(nv) for c in [i * (nv + 1) + j] for f in ((c, c + nv + 1, c + nv + 2), (c, c + nv + 2, c + 1))]; k.rng.shuffle(facets)
        for some in (facets[g::5] for g in range(5)): k.add([grid[i] for f in some for i in f], [[i, i + 1, i + 2] for i in range(0, 3 * len(some), 3)], "ore", soot=.3, loose=True)      # corners of their own keep them flat, five shades make them stones
        wide, deep = ((Vector(spot(*p, 0)) - Vector(spot(*q, 0))).length for p, q in (((1, .5), (0, .5)), ((.5, 1), (.5, 0))))
        for i in range(stones): s = rnd(*size); u, v = rnd(s / wide, 1 - s / wide), rnd(s / deep, 1 - s / deep); k.lump(spot(u, v, rise(u, v) + s * .1 - rough * .4), s)      # their own size away from the walls
    def pile(u, v, h): t = (.21 + h) / .36; front = .756 - .30 * t; return (1 + (2 * u - 1) * (.334 + .25 * t), front + (.328 + .82 * t) * v, 1.80 + h)
    k.hopper((1, .92, 1.59), (.66, .32), (1.16, 1.14), .36, shift=(0, .11)); rubble(pile, 17, 17, lambda u, v: .03 + .10 * max(0, 1 - 1.2 * math.hypot(u - .30, v - .70)), .022, 60, (.06, .13)); k.box((.67, .045, .022), "steel", at=(1, .736, 1.572), bevel=.004)
    for s in (-1, 1): k.box((.10, .46, .022), "steel", at=(1 + s * .385, .87, 1.574), bevel=.004); k.beam((1 + s * .40, 1.53, 1.32), (1 + s * .40, 1.53, 1.882), .045, "L", up=Y)
    for x in (.424, .776): k.bar((x, 2.02, 1.80), (.60, 1.53, 1.80), .035, .010, "paint", up=Z)
    # 8. chute: from under the jaws it slants to the port and ends on its rollers; sheet with a rolled edge, crushed ore on it
    floor = lambda y: .512 + (y - .30) * .33 if y < .40 else .545 + (y - .40) * .7455; left = lambda y: .20 + max(0, y - .40) * .8545; right = lambda y: .80 + max(0, y - .40) * .9636
    def sheet(*p): p = [Vector(q) for q in p]; n = (p[1] - p[0]).cross(p[-1] - p[0]).normalized() * .012; m = len(p); k.add(p + [q - n for q in p], [list(range(m)), list(range(m, 2 * m))[::-1]] + [[i, i + m, (i + 1) % m + m, (i + 1) % m] for i in range(m)], "steel")
    for y0, y1 in ((.30, .40), (.40, .95)): sheet((left(y0), y0, floor(y0)), (right(y0), y0, floor(y0)), (right(y1), y1, floor(y1)), (left(y1), y1, floor(y1)))
    for side in (left, right):
        rim = [(.30, .14), (.40, .14)] + ([(.81, .142), (.95, .04)] if side is left else [(.72, .142), (.755, .05), (.95, .03)]); top = [Vector((side(y), y, floor(y) + h)) for y, h in rim]; way = 1 if side is left else -1
        for foot in ((.30, .40), (.40, .95)): sheet(*([(side(y), y, floor(y)) for y in foot] + [p for p in reversed(top) if foot[0] - .001 < p.y < foot[1] + .001])[::way])
        for p, q in zip(top, top[1:3]): k.rod(p, q, .013, "steel", n=8)
    sheet((1.35, .755, 1.0), (1.35, .95, 1.0), top[4], top[3])     # the chute leaves the right end of the jaws too early: this plate leads back in what falls there
    for x, z in ((.585, .355), (.98, .345)): k.beam((x, .62, z), (x, .62, .688), .045, "L", "steel", up=Y)
    def slide(u, v, h): y = .325 + .60 * v - .6 * h; return (left(y) + (right(y) - left(y)) * u, y, floor(y + .6 * h) + .8 * h)      # h square to the floor
    rubble(slide, 18, 22, lambda u, v: .003 if v < .02 else .026, .013, 105, (.028, .058))
    # 9. starter: post, slate with a knife switch and a meter, a lamp that is lit when it runs, the wire on top, the pipe with the wire along the skid to the motor and up to the lift's
    k.foot((1.74, .34, .16), .15); k.beam((1.74, .34, .20), (1.74, .34, 1.80), .07, "O"); k.box((.11, .11, .015), "paint", at=(1.74, .34, 1.795), bevel=.004); k.wire_port("motor", (1.74, .34, 1.81)); k.lamp((1.74, .307, 1.54), (0, -1, 0), .026); k.box((.30, .13, .44), "paint", at=(1.74, .25, 1.0), bevel=.010)
    with k.face((1.74, .186, 1.22), (0, -1, 0)):
        k.box((.25, .38, .014), "slate", bevel=.003); k.gauge((0, .108, .030), Z, .062); [k.box((.022, .030, .034), "brass", at=(x, y, .013), bevel=.003, loose=y > -.1) for x in (-.05, .05) for y in (-.13, -.005)]
        with k.moves("switch", (0, -.13, .035), X, motion.setting(0, -50)):
            tip = Vector((0, -.13 + .15 * math.cos(math.radians(50)), .035 + .15 * math.sin(math.radians(50)))); [k.bar((x, -.13, .035), tip + X * x, .020, .010, "brass", up=X) for x in (-.05, .05)]; k.rod(tip - X * .075, tip + X * .075, .015, "timber", n=10)
    k.hand("switch", (1.74, .05, 1.17))
    k.pipe([(1.81, .23, 1.01), (1.81, .23, .177), (1.54, .23, .177), (1.54, 2.12, .177), (1.54, 2.12, .81), (1.54, 2.45, .81)], .014, "steel", n=8, bend=.06); k.box((.07, .07, .07), "cast_iron", at=(1.54, 2.12, .34), bevel=.008)
    k.pipe([(1.54, 2.10, .374), (1.54, 1.995, .374), (.40, 1.995, .374), (.40, 1.995, 2.06), (.219, 2.10, 2.16), (.219, 2.10, 2.409), (.219, 2.21, 2.409)], .012, "steel", n=6, bend=.05)
    # 10. collision: one box to walk along, the hopper's rim, the head of the lift with its spout
    k.collide((0, 0, 0), (2, 3, 1.9)); k.collide((.38, .42, 1.9), (1.62, 1.64, 2.0)); k.collide((.10, 1.54, 1.9), (.83, 2.46, 2.56))
    return k
