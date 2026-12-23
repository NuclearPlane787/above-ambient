"""Stove, 1 x 1 x 1 m, its flue up to 1.88 m. A cast-iron box stove burns charcoal or wood and warms the room; it is the first thing a player lights.
How the real one works: fuel lies on a grate in a box of cast plates lined with firebrick; a base and a top plate hold the walls between four corner posts with a tie rod in each.
Air comes in through slots low in the door, which a slide behind them opens more or less, and rises through the fire; smoke leaves by the flue at the back of the top.
The damper, a flap on a spindle across the flue, sets the draught: handle upright is open, level is shut, and the notches of the brass quadrant show and hold it.
Front: the door on two hinges, its bars for small panes of mica (clear, so only the bars are built), the slide's brass knob, a latch with a cream one; below it the drawer for the ash
that falls through the grate. The lip before it catches embers, the zinc sheet keeps them off the floor, the brass rail keeps a person off the hot plates; the lifter for the lids hangs on it.
Top: the cooking plate. Its lids lift out, the larger one in three rings for pots of any size.
Back: the stove carries the port on two cast brackets. Its cheeks are castings with a rolled lip, a bearing for each roller and a cream coping, on which the arrow stands, to be read from
both sides. Fuel rolls off the rollers and slides down a steel throat against a flap in the wall, which gives way and falls shut behind it."""
CELLS, FAMILY = (1, 1, 1), "heat"
import math
from mathutils import Matrix, Vector
from kit import motion

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))

# outlines are points (right, up), anticlockwise; a casting is a loft through rings made from them
def oblong(x0, y0, x1, y1, r=0, n=3, inward=False):
    """A rectangle, its corners round, or with a quarter circle cut out of each."""
    if not r: return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    turn = lambda j, i: (j + 1 - i / n if inward else j + 2 + i / n) * math.pi / 2; e = 0 if inward else r
    return [(x + a * e + r * math.cos(turn(j, i)), y + b * e + r * math.sin(turn(j, i))) for j, (x, y, a, b) in enumerate(((x0, y0, 1, 1), (x1, y0, -1, 1), (x1, y1, -1, -1), (x0, y1, 1, -1))) for i in range(n + 1)]

def arch(w, y0, y1, rise, n=8):
    """w wide, from y0 to y1, on top a flat arch that rises by `rise`."""
    R = (w * w / 4 + rise * rise) / (2 * rise); a = math.asin(w / 2 / R); return [(-w / 2, y0), (w / 2, y0)] + [(R * math.sin(a - 2 * a * i / n), y1 - R + R * math.cos(a - 2 * a * i / n)) for i in range(n + 1)]

def boxed(line, x, y0, y1):
    """A rectangle with as many corners as `line`, an arch: a plate with an arched hole lies between the two."""
    n = len(line) - 3; return [(-x, y0), (x, y0), (x, line[2][1]), (x, y1)] + [(line[i][0], y1) for i in range(4, n + 1)] + [(-x, y1), (-x, line[2][1])]

def grown(line, d):
    P = [Vector(p) for p in line]; E = [(q - p).normalized() for p, q in zip(P, P[1:] + P[:1])]; return [tuple(p + Vector((a.y + b.y, -a.x - b.x)) * d / max(.3, 1 + a.dot(b))) for p, a, b in zip(P, E[-1:] + E, E)]

def cut(line, shape):
    """Rings along a line: `shape` is the cut of a moulding, (how far out from the line, how high)."""
    return [[(x, y, h) for x, y in grown(line, d)] for d, h in shape]

def loft(k, rings, mat, closed=False, **q):
    """A casting through rings with the same number of points. closed: the last joins the first, as in a moulding; if not, both ends are filled."""
    n, m = len(rings[0]), len(rings); k.add([p for r in rings for p in r], [[i * n + j, i * n + (j + 1) % n, (i + 1) % m * n + (j + 1) % n, (i + 1) % m * n + j] for i in range(m if closed else m - 1) for j in range(n)] + ([] if closed else [list(range(n))[::-1], [(m - 1) * n + j for j in range(n)]]), mat, **{"smooth": True, **q})

def build(k):
    rnd = k.rng.uniform; front, back, F = .115, .745, Vector((.665, .605, .840))                   # outer faces of the front and back wall, foot of the flue
    # 1. sheet on the floor, four curved legs, base with its lip
    loft(k, cut(oblong(.02, .02, .98, .98, .06), [(-.004, 0), (0, .004), (0, .013), (-.007, .020)]), "zinc"); [k.bolt((x, y, .018), Z, .011) for x in (.075, .925) for y in (.075, .925)]
    for sx in (-1, 1):
        for sy, y in ((-1, .160), (1, .700)):
            o = Vector((sx, sy, 0)).normalized(); s = Vector((-o.y, o.x, 0)); c = Vector((.5 + sx * .355, y, 0))
            loft(k, [[c + o * (r + a * math.cos(t)) + s * b * math.sin(t) + Z * z for t in [i * math.tau / 12 for i in range(12)]] for z, r, a, b in ((.196, 0, .050, .060), (.178, .010, .050, .056), (.158, .022, .044, .044), (.130, .024, .032, .032), (.100, .014, .024, .024), (.072, .004, .019, .019), (.050, .006, .019, .020), (.036, .018, .028, .028), (.026, .024, .033, .032), (.018, .024, .030, .029))], "cast_iron")
    loft(k, cut(oblong(.07, .085, .93, .775, .05), [(-.030, .182), (-.012, .188), (0, .198), (0, .207), (-.010, .214), (-.016, .224)]), "cast_iron", heat=.15)
    lip = [(.5 + math.copysign(abs(math.cos(t)) ** .5, math.cos(t)) * .30, .105 - .087 * abs(math.sin(t)) ** .5) for t in [math.pi * (1 + i / 14) for i in range(15)]]
    loft(k, cut(lip, [(-.010, .188), (0, .196), (0, .212), (-.005, .217), (-.011, .214), (-.017, .206)]), "cast_iron", heat=.15)
    # 2. walls between corner posts: raised fields on the sides, in front an opening for the door
    post = [(0, 0), (.034, 0), (.034, .014), (.028, .022), (.026, .034), (.026, .460), (.028, .472), (.034, .480), (.034, .499), (0, .499)]
    for x in (.128, .872):
        for y in (front + .020, back - .020): k.lathe(post, "paint", at=(x, y, .218), n=14, cap=False, heat=.2)
    for s in (-1, 1):
        with k.face((.5 + s * .392, (front + back) / 2, 0), X * s):
            p = lambda d, r=.012, **q: oblong(-.295 + d, .214 + d, .295 - d, .712 - d, r, **q); f = p(.090, .045, inward=True)
            loft(k, [[(*c, h) for c in line] for line, h in ((p(0), -.03), (p(0), 0), (p(.056), 0), (p(.064), -.010), (f, -.010), (f, -.003), (grown(f, -.010), .004), (grown(f, -.024), .004))], "paint", heat=.22)
    A = arch(.332, .387, .641, .05); soot = lambda p: max(0, .5 - 3 * (p - Vector((.5, front, .70))).length)
    with k.face((.5, front, 0), -Y):
        loft(k, [[(*p, h) for p in line] for line, h in ((oblong(-.375, .214, .375, .712), -.03), (oblong(-.375, .214, .375, .712), 0), (oblong(-.205, .345, .205, .69), 0), (oblong(-.205, .345, .205, .69), -.03))], "paint", closed=True, heat=.24, soot=soot)
        for s in (-1, 1): loft(k, cut(oblong(s * .299 - .034, .268, s * .299 + .034, .668, .015, inward=True), [(0, -.004), (0, .003), (-.006, .009), (-.014, .009)]), "paint", heat=.24)
        # 3. door: a frame with an arched hole, screwed on; in it the door, a moulded ring with bars over the panes and ribs over the slots
        hole = grown(A, .049); loft(k, [[(*p, h) for p in line] for line, h in ((boxed(hole, .245, .324, .704), -.004), (boxed(hole, .245, .324, .704), .008), (boxed(hole, .240, .329, .699), .013), (hole, .013), (hole, -.011), (grown(hole, -.018), -.011), (grown(hole, -.018), -.04))], "cast_iron", closed=True, heat=.28, soot=soot); [k.bolt((x, y, .012), Z, .011) for x in (-.229, .229) for y in (.340, .688)]
        glow = lambda p: max(.30, .35 - .9 * max(0, abs(p.x - .5) - .15, abs(p.z - .52) - .12)); loft(k, cut(A, [(0, -.012), (0, .012), (.010, .014), (.016, .023), (.026, .023), (.032, .015), (.040, .015), (.044, .011), (.044, -.012)]), "cast_iron", closed=True, heat=glow)
        loft(k, cut(A, [(.042, -.0105), (.042, .002), (.051, .002), (.051, -.0105)]), "dark", closed=True, frost=.2, tone=.5)          # a rope in the joint: neither smoke nor light gets out
        k.box((.35, .024, .028), "cast_iron", at=(0, .449, -.010), bevel=.004, heat=.35)
        for x in (-.0555, .0555): k.box((.013, .20, .016), "cast_iron", at=(x, .548, -.004), bevel=.003, heat=.36)
        k.box((.35, .013, .014), "cast_iron", at=(0, .552, -.003), bevel=.003, heat=.36)
        for i in range(5): x = (i - 2) * .0553; k.box((.022, .070, .016), "cast_iron", at=(x, .412, -.006), bevel=.003, heat=.36)
        for i in range(6): x = (i - 2.5) * .0553; k.box((.022, .070, .008), "steel", at=(x + .012, .412, -.016), bevel=0, heat=.38, frost=.3)
        k.box((.35, .012, .008), "steel", at=(0, .442, -.018), bevel=0, heat=.38, frost=.3)
        k.box((.070, .009, .003), "dark", at=(.095, .449, .0165), bevel=0); k.lathe([(.006, .012), (.006, .026), (.013, .030), (.014, .038), (.008, .044), (0, .045)], "brass", at=(.108, .449, 0), n=12, cap=False)
        for y in (.425, .600):                                                                                       # hinges left, latch right
            k.rod((-.226, y - .032, .027), (-.226, y + .032, .027), .013, "steel", n=10); k.rod((-.226, y - .014, .027), (-.226, y + .014, .027), .0165, "cast_iron", n=10, heat=.3); k.box((.060, .030, .0135), "cast_iron", at=(-.196, y, .012), bevel=.004, heat=.3); k.box((.024, .050, .018), "cast_iron", at=(-.232, y, .008), bevel=.004, heat=.28)
        k.lathe([(.017, .010), (.017, .034), (.012, .040), (0, .041)], "steel", at=(.186, .512, 0), n=12, cap=False); k.box((.070, .020, .010), "steel", at=(.206, .512, .022), bevel=.003); k.box((.018, .046, .028), "cast_iron", at=(.234, .512, .010), bevel=.004)
        k.bar((.186, .512, .030), (.186, .446, .034), .020, .010, "steel", up=Z); k.lathe([(.008, 0), (.008, .016), (.018, .022), (.022, .034), (.018, .047), (0, .052)], "trim", at=(.186, .448, .036), n=14, cap=False)
        # 4. ash drawer with its pull
        loft(k, cut(oblong(-.207, .237, .207, .315), [(0, -.004), (0, .006), (-.004, .009), (-.012, .009), (-.018, .014)]), "cast_iron", heat=.2); k.pipe([(-.05, .276, .006), (-.05, .276, .040), (.05, .276, .040), (.05, .276, .006)], .008, "brass", n=8, bend=.02)
    # 5. inside: grate, lining, a bed of glowing charcoal that slopes down to the slots, a log in it
    for i in range(9): k.box((.022, .60, .022), "cast_iron", at=(.18 + i * .08, .43, .330), bevel=0, heat=lambda p: .95 - .8 * p.y, frost=.1)
    hot = lambda p: max(.50, .70 - .8 * max(0, p.z - .40))
    for x, y, w, d, z0, z1 in ((.150, .43, .034, .58, .335, .705), (.850, .43, .034, .58, .335, .705), (.207, .708, .090, .022, .335, .705), (.793, .708, .090, .022, .335, .705), (.5, .704, .494, .030, .612, .705)): k.box((w, d, z1 - z0), "firebrick", at=(x, y, z0), bevel=0, heat=lambda p: hot(p) - .12, frost=.1)
    level = lambda x, y: .350 + min(.100 + .045 * math.sin(math.pi * (y - .15) / .54), .012 + 1.15 * (y - .15), .004 + 2.4 * (.69 - y)); heart = lambda p: 1.0 - 1.7 * math.hypot((p[0] - .5) * .65, p[1] - .22)
    k.rubble(lambda u, v, h: (.155 + .69 * u, .15 + .54 * v, .350 + h), lambda u, v: level(0, .15 + .54 * v) - .350, grid=(17, 13), stones=0, mat="dark", rough=.012, heat=lambda p: max(.40, min(.66, heart(p) * .68)) * rnd(.80, 1), frost=0)
    for i in range(127):                                                                                            # most of them where one looks in; the last two lie on gaps through which one saw the floor
        c = Vector((rnd(.29, .71), rnd(.165, .33), 0) if i < 75 else (rnd(.18, .82), rnd(.30, .67), 0) if i < 125 else ((.296, .190, 0), (.684, .163, 0))[i - 125]); s = rnd(.044, .068) if i < 125 else .076; c.z = level(*c.xy) + s * .14; a, q, w = max(.60, min(.86, heart(c) * .88)) * rnd(.86, 1), rnd(0, 1), level(*c.xy); q = 13 if q < .42 else 8 if q < .78 else 4           # a coal is dark where it stands out of the bed and bright below: some black, some dull red, a few bright
        k.ember(c, (s * rnd(.95, 1.2), s * rnd(.8, 1), s * rnd(.65, .9)), lambda p: max(.24, a - q * max(0, p.z - w + .006)), frost=0)
    a, b, r = Vector((.435, .200, .455)), Vector((.610, .300, .490)), .028; d = (b - a).normalized(); e = d.cross(Z).normalized(); f = e.cross(d); bark = [rnd(.90, 1.08) for _ in range(10)]; off = lambda p: ((p - a) - d * (p - a).dot(d)) / r      # half sunk; whoever stands before the window sees its sawn end in a pane
    loft(k, [[a + (b - a) * t + (e * math.cos(j * math.tau / 10) + f * math.sin(j * math.tau / 10)) * r * q * bark[j] for j in range(10)] for t, q in ((0, .3), (0, .76), (0, .96), (.03, 1), (.35, .97), (.7, 1.02), (1, .97))], "timber", heat=lambda p: .5 + rnd(-.04, .04) if off(p).length < .86 else max(.2, min(.9, .52 - .42 * off(p).dot(f) + rnd(-.08, .08))), frost=.1, soot=lambda p: .2 if off(p).length < .86 else .85, loose=True)
    face = [(.5 + s * .3335, .14 + .29 * (a + b), .338 + .1233 * j, .008, .58 * (b - a) - .006, .117) for s in (-1, 1) for j, c in enumerate(((0, .5, 1), (0, .25, .75, 1), (0, .5, 1))) for a, b in zip(c, c[1:])] + [(x, .6895, .615, .241, .008, .087) for x in (.3765, .6235)]
    for x, y, z, w, d, h in face: k.box((w, d, h), "firebrick", at=(x, y, z), bevel=0, heat=lambda p, e=rnd(-.07, .07): hot(p) + e, frost=.1)                     # its bricks, a little before the mortar; none beside the throat: so little of a joint shows there that the kit drops it, and daylight falls through
    # 6. band, sloping shoulder with the nameplate, cooking plate, lids
    loft(k, cut(oblong(.085, .092, .915, .768, .045), [(-.024, .702), (-.010, .708), (0, .716), (0, .727), (-.008, .735), (-.022, .742)]), "paint", heat=.2, soot=soot)
    foot, head = oblong(.108, front, .892, back, .04), oblong(.148, .180, .852, .715, .035); loft(k, [[(p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t, .736 + .069 * t) for p, q in zip(foot, head)] for t in (0, .11, .25, .5, .75, .87, 1)], "paint", heat=.22)       # corners where it can be seen: dirt and frost are worked out there
    with k.place((.5, front + .0325, .7705), rot=Matrix.Diagonal((.56, .56, .56))): k.nameplate((0, 0, 0), (0, -.069, .065), .24)          # the kit's bolts keep their size on a small plate, so all of it is made smaller
    hob = lambda p: max(.16, .34 - .55 * (p - Vector((.45, .43, .84))).length); loft(k, cut(oblong(.120, .152, .880, .743, .05), [(-.030, .797), (-.014, .801), (-.002, .810), (0, .820), (-.003, .832), (-.012, .840), (-.020, .842)]), "cast_iron", heat=hob); [k.bolt((x, y, .841), Z, .013) for x in (.170, .830) for y in (.202, .693)]
    for x, y, r, cuts in ((.335, .455, .134, (.131, .096, .092, .053, .049, 0)), (.640, .300, .097, (.094, 0))):
        k.lathe([(0, .8436), (r, .8436)], "dark", at=(x, y, 0), n=28, cap=False, heat=.3); k.lathe([(r - .001, .840), (r - .001, .848), (r + .012, .848), (r + .016, .840)], "cast_iron", at=(x, y, 0), n=28, cap=False, heat=hob)
        for a, b in zip(cuts[::2], cuts[1::2]): k.lathe([(a, .841), (a, .848), (a - .004, .852), (b + .004, .852), (b, .848), (b, .841)] if b else [(a, .841), (a, .848), (a - .004, .852), (0, .852)], "cast_iron", at=(x, y, 0), n=28 if a > .06 else 18, closed=bool(b), cap=False, heat=hob)
        k.box((.036, .013, .002), "dark", at=(x, y, .8513), bevel=0)
    # 7. rail before the plates
    k.rod((.135, .045, .722), (.865, .045, .722), .012, "brass", n=12)
    for s in (-1, 1): k.lathe([(.020 * math.sin(i * math.pi / 8), -.020 * math.cos(i * math.pi / 8)) for i in range(9)], "brass", at=(.5 + s * .372, .045, .722), rot=X.to_track_quat("Z", "Y").to_matrix(), n=14, cap=False)
    for x in (.200, .800):
        with k.face((x, .094, .722), -Y): k.lathe([(0, -.010), (.021, -.010), (.021, .004), (.012, .010), (.009, .031), (.016, .036), (.020, .049), (.016, .062), (.008, .068), (0, .069)], "brass", n=14, cap=False)
    x = .760; k.pipe([(x, .029, .575), (x, .029, .739), (x, .061, .739), (x, .061, .700)], .006, "steel", n=8, bend=.016); k.lathe([(0, 0), (.009, .002), (.013, .012), (.011, .045), (.013, .080), (.008, .092), (0, .093)], "timber", at=(x, .029, .497), n=12, cap=False)
    # 8. flue with its seams, and the damper in it
    T = F + Z * .9575; k.lathe([(.063, -1.0175), (.075, -1.0175), (.075, -.5310), (.089, -.5285), (.089, -.4885), (.080, -.4865), (.080, 0), (.063, 0)], "paint", at=T, n=20, closed=True, heat=lambda p: max(0, .26 - .37 * (p.z - .80))); k.lathe([(0, -.014), (.065, -.014)], "dark", at=T, n=20, cap=False)      # as the kit's flue, which gives a thin one only 14 sides
    k.lathe([(.061, -.012), (.082, -.012), (.087, -.006), (.086, .001), (.080, .005), (.061, .005)], "paint", at=T, n=28, closed=True); k.lathe([(0, .0825), (.104, .0535), (.110, .050), (.110, .045), (.104, .044), (0, .073)], "paint", at=T, n=28, cap=False)
    for a in (0, 120, 240): o = Vector((math.cos(math.radians(a)), math.sin(math.radians(a)), 0)); k.bar(T + o * .071 - Z * .06, T + o * .071 + Z * .058, .022, .008, "paint", up=o)
    k.lathe([(.070, 0), (.112, 0), (.112, .018), (.086, .018), (.081, .040), (.079, .046), (.070, .046)], "cast_iron", at=F, n=28, cap=False, heat=.26); [k.bolt(F + Vector((math.cos(a) * .0985, math.sin(a) * .0985, .018)), Z, .0095) for a in [(i + .5) * math.tau / 6 for i in range(6)]]
    for a, r, z0, z1 in ((200, .075, .884, 1.090), (200, .075, 1.190, 1.270), (285, .080, 1.309, 1.780)): o = Vector((math.cos(math.radians(a)), math.sin(math.radians(a)), 0)); p = Vector((F.x, F.y, 0)) + o * r; k.bar(p + Z * z0, p + Z * z1, .028, .006, "paint", up=o, heat=.1); k.rivets(p + o * .0025 + Z * (z0 + .022), p + o * .0025 + Z * (z1 - .022), o, .07, .009)
    D = Vector((F.x, F.y, 1.14)); k.lathe([(.070, -.055), (.090, -.055), (.094, -.050), (.094, -.041), (.084, -.034), (.084, .034), (.094, .041), (.094, .050), (.090, .055), (.070, .055)], "cast_iron", at=D, n=20, closed=True, heat=.15)
    with k.face(D, -Y):
        arc = lambda r, a, b, n: [(r * math.cos(math.radians(a + (b - a) * i / n)), r * math.sin(math.radians(a + (b - a) * i / n))) for i in range(n + 1)]
        for e in (-1, 1): k.lathe([(.024, e * .078), (.024, e * .100), (.018, e * .108), (0, e * .108)], "cast_iron", n=14, cap=False)
        teeth = [(r * math.cos(math.radians(a)), r * math.sin(math.radians(a))) for i in range(10) for c in [80 + (i + .5) * 11] for a, r in ((c - 4.4, .134), (c - .9, .134), (c, .126), (c + .9, .134))]
        k.extrude(teeth + arc(.112, 190, 80, 10), (0, 0, .096), (0, 0, .104), "brass", up=Y, edge=0); [k.bar((0, 0, .099), (.115 * math.cos(math.radians(a)), .115 * math.sin(math.radians(a)), .100), .016, .008, "cast_iron", up=Z) for a in (90, 180)]
    with k.moves("damper", D, -Y, motion.setting(45, -45)):
        l = Vector((-1, 0, 1)).normalized(); k.lathe([(0, -.004), (.057, -.004), (.057, .004), (0, .004)], "cast_iron", at=D, rot=l.cross(Y).to_track_quat("Z", "Y").to_matrix(), n=20, cap=False); k.rod(D + Y * .118, D - Y * .150, .008, "steel", n=10)
        k.rod(D - Y * .112, D - Y * .146, .017, "steel", n=12); k.lever(D - Y * .130, D - Y * .130 + l * .200, .009, knob="trim")
    # 9. the way in: the shared port, a casting round each cheek (seen from behind, the right one is built and mirrored), brackets, the arrow, throat, flap
    with k.place((0, -.006, 0)):                                                                        # 6 mm in: the trim of a short port sticks out that far
        k.item_port("+y", 0, "fuel", "in", deep=.16, legs=False, arrow=0)
        with k.on("+y", .5):
            P = [Vector(p) for p in ((.428, .019, 0), (.336, .096, 0), (.336, .165, 0))]; d = (P[1] - P[0]).normalized(); o = d.cross(Z); m = (o + X) / (1 + o.x); axle = X.to_track_quat("Z", "Y").to_matrix()
            along = lambda shape, line: [[p + e * u * q + Z * (.583 + (z - .583) * q) for u, z in shape] for p, e, q in line]                     # a cut (sideways, height) led along the cheek: it turns the corner in a mitre
            lip = [(.015, .392), (.022, .383), (.023, .374), (.017, .364)]; lip = lip + [(-u, z) for u, z in lip[::-1]] + [(-.015, .556), (-.020, .572), (.020, .572), (.015, .556)]; top = [(.026, .570), (.030, .574), (.030, .588), (.028, .5935), (.0235, .596), (.018, .596)]; top = top + [(-u, z) for u, z in top[::-1]]
            for flip in (False, True):
                with k.place(mirror=flip):
                    loft(k, along(lip, ((P[0], o, 1), (P[1], m, 1), (P[2], X, 1))), "paint"); k.rod(P[0] + Z * .360, P[0] + Z * .572, .020, "paint"); loft(k, along(top, ((P[0] - d * .006, o, .8), (P[0] - d * .001, o, 1), (P[1], m, 1), (P[2], X, 1), (P[2] + Y * .005, X, .8))), "trim")
                    for slope, x, y, e, mat in ((1.195, .403, .040, .452, "paint"), (0, .362, .120, .384, "cast_iron")):                # bearings; the outer one grows out of the slanting cheek
                        loft(k, [[(e - q if q is not None else x - r * c * slope, y + r * c, .468 + r * s) for c, s in [(math.cos(j * math.tau / 14), math.sin(j * math.tau / 14)) for j in range(14)]] for r, q in ((.021, None), (.021, .005), (.017, 0))], mat); k.lathe([(.012, -.002), (.012, .005), (.009, .007), (0, .007)], "brass", at=(e, y, .468), rot=axle, n=12, cap=False)
                    k.casting([(.254, .262), (.254, .548), (.100, .556), (.078, .540), (.078, .404), (.104, .388), (.140, .370), (.172, .340), (.192, .302), (.200, .262)], (.350, 0, 0), (.374, 0, 0), "cast_iron", up=Z, edge=.005, flange=.014, web=.45); [k.bolt((.367, .120, z), X, .010) for z in (.413, .523)]
                    k.box((.050, .012, .284), "cast_iron", at=(.330, .245, .263), bevel=.004); [k.bolt((.322, .239, z), -Y, .012) for z in (.290, .520)]
            with k.face(P[0] + d * .040 + Z * .675, o):                                                 # the arrow stands upright in a brass frame on a cast foot, to be read from both sides
                loft(k, cut(oblong(-.0595, -.0505, .0595, .0505, .012, 2, inward=True), [(0, -.005), (0, .005), (-.004, .008), (-.0132, .006), (-.0132, -.006), (-.004, -.008)]), "brass", closed=True); k.box((.098, .085, .0065), "paint", at=(0, 0, -.0025), bevel=0)
                loft(k, [[(x, h, y) for x, y in oblong(-a, -b, a, b, .007, 2)] for a, b, h in ((.046, .017, -.085), (.046, .017, -.070), (.037, .012, -.066), (.027, .0085, -.057), (.025, .008, -.044))], "cast_iron"); [k.rivet((e, -.070, 0), Y, .0045, "steel") for e in (-.0405, .0405)]
                for z, e in ((.004, 1), (-.0025, -1)):
                    with k.place((0, 0, z), rot=Matrix(((0, 1, 0), (-e, 0, 0), (0, 0, e)))): k.arrow((0, 0, 0), "in", .075)
    k.ports[-1]["at"][1] = 1.0
    U = [(.838, .322, .462, .574), (.766, .240, .405, .613), (.698, .240, .352, .613)]; t = .010                # the throat's stations: y, half its width, height of floor and rim
    loft(k, [[(.5 - w - t, y, r), (.5 - w - t, y, f - t), (.5 + w + t, y, f - t), (.5 + w + t, y, r), (.5 + w, y, r), (.5 + w, y, f), (.5 - w, y, f), (.5 - w, y, r)] for y, w, f, r in U], "steel", smooth=False, heat=lambda p: .5 if p.y < .72 else .2)
    for s in (-1, 1): k.rod((.5 + s * .327, .836, .574), (.5 + s * .248, .768, .611), .010, "steel", n=8)
    with k.face((.5, back, 0), Y):
        i, o = oblong(-.254, .366, .254, .640), oblong(-.375, .214, .375, .712); loft(k, [[(*p, h) for p in line] for line, h in ((o, -.03), (o, 0), (i, 0), (i, -.03))], "paint", closed=True, heat=.22)
        i, o = oblong(-.238, .372, .238, .640), oblong(-.296, .346, .296, .682); loft(k, [[(*p, h) for p in line] for line, h in ((o, -.004), (o, .016), (grown(o, -.005), .021), (i, .021), (i, -.02))], "cast_iron", closed=True, heat=.25); [k.bolt((x, .660, .020), Z, .011) for x in (-.272, .272)]
        k.rod((-.250, .648, .028), (.250, .648, .028), .009, "steel", n=10); [k.box((.018, .030, .022), "cast_iron", at=(x, .650, .018), bevel=.004) for x in (-.240, .240)]
        with k.face((0, .648, .028), (0, -.139, .990), Y):                                                          # hung a little inwards, clear of the floor of the throat
            loft(k, cut(oblong(-.239, -.254, .239, .002), [(-.002, -.006), (0, -.004), (0, .004), (-.002, .006), (-.018, .006), (-.021, .0025)]), "steel", heat=.25)          # a panel outside, plain inside; no gap beside it that daylight could pass
            for x in (-.234, .234): k.bar((x, -.262, .0125), (x, -.020, .0125), .016, .010, "steel", up=Z)          # stops on the throat: it opens inwards only
            for x in (-.13, .13): k.rod((x - .030, 0, 0), (x + .030, 0, 0), .014, "steel", n=12); k.box((.034, .150, .006), "steel", at=(x, -.080, .0025), bevel=.002)
    # 10. what a person works, and where one walks
    k.hand("door", (.5, .03, .52)); k.hand("damper", tuple(D - Y * .130 + l * .17)); k.collide((0, 0, 0), (1, 1, .86)); k.collide((.50, .44, .86), (.78, .72, 1.88))
    return k
