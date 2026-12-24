"""Boiler, 3 x 5 x 3 m, its flue up to 3.97 m. It burns coal and makes the steam that heats the factory and drives the engine.
How the real one works (Cornish boiler, mills and collieries, about 1850 to 1930): a long riveted shell, two thirds full of water, lies in a setting of brick. One wide tube runs through it from end to end, and the fire burns
on a grate in the front of that tube. The hot gas goes through it to the back, comes forward in brick flues along both sides of the shell, goes back under it and up the chimney; the slide under the chimney sets the draught: its pin drops into a notched bar.
Coal: from the port into the boot, up the screw in its slanting tube, into the hopper over the fire. In the round box under it a shaft with blades throws the coal in, a little all the time; a person can still fire by hand
through the door below, whose rosette lets in air. Under the door short upright bars keep the fire on its grate; below the sill the ash pit: air goes in there under the grate, and ash is raked out.
Front plate: the glass shows how high the water stands, the dial the pressure; the double rows of rivets hold stays inside, which keep the flat plate from bulging. On the right one motor turns the feed pump
(water in from the port, up through its valve into the shell) and, by the belt, the shaft of the stoker. The screw has a motor of its own behind the boot.
On top: the valve with lever and weight, which opens by itself if the pressure gets too high; the dome, where steam is driest, with its pipe down to the valve and the port on the right; the manhole for cleaning.
The walkway on the left leads to them. Irons stand against the brickwork, because heat pushes it apart. At the back the door through which the flues are swept."""
CELLS, FAMILY = (3, 5, 3), "heat"
import math
from mathutils import Matrix, Vector
from kit import motion

X, Y, Z, tau = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau
C, M, R, T, F = Vector((1.48, 0, 1.35)), Vector((1.48, 0, 1.08)), .78, .36, .70                         # middle of the shell, middle of the furnace tube, their radii, y of the front plate
L0, L1, B0, B1, TOP = .46, 2.50, 1.02, 4.84, 1.35                                                       # the brick setting: left, right, front, back, height

def circle(c, r, n=40, a0=0, a1=360): return [(c.x + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), c.z + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + (a1 - a0 < 360))]

def pane(x0, y0, x1, y1, r=.03, n=3): return [(x + r * math.cos(t), y + r * math.sin(t)) for x, y, q in ((x1 - r, y1 - r, 0), (x0 + r, y1 - r, 1), (x0 + r, y0 + r, 2), (x1 - r, y0 + r, 3)) for t in [(q + i / n) * math.pi / 2 for i in range(n + 1)]]

def holed(k, rings, c, mat, **q):
    """A plate with a hole: rings of (outline, depth) round the point c; the same rays from c meet each outline."""
    x_ = lambda a, b: a[0] * b[1] - a[1] * b[0]; turns = sorted({round(math.atan2(y - c[1], x - c[0]) % tau, 2) % 6.28 for line, _ in rings for x, y in line})
    def far(line, a):
        d, t = (math.cos(a), math.sin(a)), 0
        for p, e in zip(line, line[1:] + line[:1]):
            e, w = (e[0] - p[0], e[1] - p[1]), (p[0] - c[0], p[1] - c[1]); den = x_(d, e)
            if abs(den) > 1e-12 and -1e-6 <= x_(w, d) / den <= 1 + 1e-6: t = max(t, x_(w, e) / den)
        return c[0] + d[0] * t, c[1] + d[1] * t
    k.loft([[(*far(line, a), h) for a in turns] for line, h in rings], mat, closed=True, **q)

def build(k):
    off = lambda p: math.hypot(p.x - M.x, p.z - M.z); warm = lambda p: max(0, .28 - .55 * max(0, off(p) - .38)); soot = lambda p: max(0, .5 - 1.6 * (p - Vector((M.x, F, 1.42))).length)
    # 1. the shell: rings of plate, every second one a little wider, rivets along the seams
    seams = (F + .07, 1.30, 2.05, 2.95, 3.65, 4.30); N = 40
    with k.face((C.x, 0, C.z), Y):
        for i, (a, b) in enumerate(zip(seams, seams[1:])): r = R + .010 * (i % 2); k.lathe([(r - .02, a), (r, a), *([] if i % 2 else [(r, a + .05), (r, b - .05)]), (r, b), (r - .02, b)], "paint", n=N if i else 64, cap=False, heat=.16, soot=soot)
        for y, r in ((.805, R), (1.335, R + .01), (2.015, R + .01), (2.985, R + .01), (3.615, R + .01)):
            for j in range(26):
                a = (j + .5) * tau / 26; o = Vector((math.cos(a), math.sin(a), 0))
                if o.y > (-.75 if y < 1 else -.02): k.rivet(o * (r * (1 + math.cos(math.pi / N)) / 2 - .001) + Z * y, o, .012, heat=.16)
    # 2. its front: a flat plate with a round edge, stays riveted to it, the mouth of the furnace tube in a cast ring
    with k.face((0, F, 0), -Y):
        k.lathe([(R - .006, -.10), (R - .006, -.07), (R - .018, -.034), (R - .042, -.010), (R - .075, 0)], "paint", at=(C.x, C.z, 0), n=64, cap=False, back=False, tone=.5, heat=warm, soot=soot)
        k.add([(x, y, 0) for q in (circle(C, R - .075, 64), circle(M, T + .01, 64)) for x, y in q], [[i, (i + 1) % 64, 64 + (i + 1) % 64, 64 + i] for i in range(64)], "paint", back=False, tone=.5, heat=warm, soot=soot)
        for j in range(30): a = (j + .5) * tau / 30; k.rivet((C.x + .685 * math.cos(a), C.z + .685 * math.sin(a), 0), Z, .012, heat=warm)
        for a in (58, 122):
            a = math.radians(a); o, s = Vector((math.cos(a), math.sin(a), 0)), Vector((-math.sin(a), math.cos(a), 0)); [k.rivet(Vector((C.x, C.z, 0)) + o * r + s * e, Z, .011, heat=warm) for r in (.44, .51, .58) for e in (-.032, .032)]
        k.lathe([(T - .008, -.02), (T - .008, .042), (T, .050), (.415, .050), (.428, .038), (.428, -.004)], "cast_iron", at=(M.x, M.z, 0), n=48, closed=True, heat=lambda p: .29, soot=soot); [k.bolt((M.x + .39 * math.cos(a), M.z + .39 * math.sin(a), .050), Z, .012, heat=.2) for a in [(i + .5) * tau / 12 for i in range(12)]]
        # 3. fire door: a plate across the upper half of the mouth; the door in it is dark iron: the fire shows in the slots of its rosette, which lets in air, and as a thin line round its edge
        mid = (M.x, 1.166); straps = (1.0755, 1.2565); holed(k, [(circle(M, T - .006, 24, -4.6, 184.6), -.015), (circle(M, T - .006, 24, -4.6, 184.6), .028), (pane(M.x - .165, 1.076, M.x + .165, 1.256), .028), (pane(M.x - .165, 1.076, M.x + .165, 1.256), -.03)], mid, "cast_iron", heat=.29, soot=.2)
        hinge = Vector((M.x + .208, 0, .052)); [(k.rod((hinge.x, z - .030, hinge.z), (hinge.x, z + .030, hinge.z), .010, "steel", n=8), [k.box((.040, .012, .034), "cast_iron", at=(hinge.x + .006, z + e * .023, .022), bevel=.003, heat=.25) for e in (-1, 1)]) for z in straps]
        k.box((.030, .050, .036), "cast_iron", at=(M.x - .212, mid[1], .022), bevel=.004, heat=.25, loose=True)
        with k.moves("fire_door", hinge, Y, motion.setting(0, 100, run=0)):
            o, i = pane(M.x - .186, 1.060, M.x + .186, 1.272, .025, 2), circle(Vector((M.x, 0, mid[1])), .070, 12); edge = lambda p: max(abs(p.x - M.x) / .186, abs(p.z - mid[1]) / .106) > .93
            holed(k, [(o, .030), (o, .044), (pane(M.x - .180, 1.066, M.x + .180, 1.266, .022, 2), .050), (i, .050), (i, .030), (pane(M.x - .164, 1.082, M.x + .164, 1.250, .020, 2), .030)], mid, "cast_iron", heat=lambda p: .29 if p.y < F - .036 else .52 if edge(p) else .37, frost=.4)
            k.lathe([(.066, .036), (.066, .056), (.071, .061), (.082, .061), (.087, .052), (.087, .046)], "cast_iron", at=(*mid, 0), n=18, closed=True, heat=.29, frost=.4)
            for j in range(6): a = j * tau / 6 + .26; k.extrude([(mid[0] + r * math.cos(a + e), mid[1] + r * math.sin(a + e)) for r, e in ((.014, -.6), (.070, -.27), (.070, .27), (.014, .6))], (0, 0, .040), (0, 0, .048), "cast_iron", up=Y, edge=0, heat=.32, frost=.4)
            k.lathe([(.020, .038), (.020, .054), (.012, .062), (0, .063)], "brass", at=(*mid, 0), n=12, cap=False)
            for z in straps: k.bar((hinge.x, z, .054), (M.x + .045, z, .054), .024, .009, "cast_iron", up=Z, heat=.28); k.bolt((M.x + .075, z, .058), Z, .010, heat=.28); k.rod((hinge.x, z - .011, hinge.z), (hinge.x, z + .011, hinge.z), .0155, "cast_iron", n=10, heat=.28)
            y = mid[1]; k.bar((M.x - .105, y, .055), (M.x - .222, y, .055), .022, .010, "steel", up=Z); k.rod((M.x - .135, y, .055), (M.x - .135, y, .100), .008, "steel", n=8); k.lathe([(0, -.040), (.012, -.036), (.016, 0), (.012, .036), (0, .040)], "timber", at=(M.x - .135, y, .105), rot=Y.to_track_quat("Z", "Y").to_matrix(), n=10, cap=False)
    # 4. inside: tube, the brick bridge at its end, the grate under the sill, the fire on it behind upright bars; below only fine ash and a few cinders
    with k.face((M.x, F, M.z), Y): k.lathe([(T - .004, 1.24), (T - .004, -.02)], "dark", n=40, cap=False, back=False, heat=lambda p: (.44 if p.y < 1 else .60) if p.z > .93 else .34, frost=.1); k.lathe([(T, 1.20), (0, 1.20)], "firebrick", n=30, cap=False, heat=lambda p: .72 if p.z > .93 else .36, frost=.1)
    for i in range(11): k.box((.030, 1.27, .038), "cast_iron", at=(M.x + (i - 5) * .052, 1.265, .879), bevel=0, heat=lambda p: .33 if p.y < 1 else .45, frost=.1)
    k.add([(M.x + x, y, .9155) for x, y in ((-.306, .80), (-.306, 1.90), (.306, 1.90), (.306, .80))], [[0, 1, 2, 3]], "dark", heat=.60, frost=.1, back=False)
    k.embers(lambda u, v, h: (M.x + (u - .5) * .61, .724 + v * .40, .946 + h), lambda u, v: .052 + .042 * min(1, v * 2.2), (10, 5), hot=.79); k.embers(lambda u, v, h: (M.x + (u - .5) * .61, 1.10 + v * .74, .918 + h), lambda u, v: .120 - .05 * v, (6, 5), hot=.84)
    for i in range(10): k.box((.016, .020, .102), "cast_iron", at=(M.x + (i - 4.5) * .062, F - .006, .953), bevel=0, heat=.29, frost=.3)
    floor, r = lambda x: M.z - math.sqrt((T - .006) ** 2 - (x - M.x) ** 2), k.dice("ash").uniform; ash = lambda x, y: max(floor(x) + .003, .752 + .085 * min(1, (y - .73) / .7) - .10 * (x - M.x) ** 2); m, n = 11, 7
    k.add([(x, y, ash(x, y) + r(-.007, .008)) if j else (x, .708, floor(x) - .004) for i in range(m) for j in range(n) for x, y in [(M.x + (i / (m - 1) - .5) * .54, .735 + .80 * (max(0, j - 1) / (n - 2)) ** 1.4)]], [[i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1] for i in range(m - 1) for j in range(n - 1)], "concrete", back=False, heat=lambda p: .31 + .11 * max(0, min(1, (p.y - .80) / .35)) + r(-.02, .02), frost=.3, soot=lambda p: r(.2, .8))
    for i in range(9): x, y, q = M.x + r(-.17, .17), r(.80, 1.20), r(.020, .032); k.ember((x, y, ash(x, y) + q * .25), (q, q * .8, q * .7), r(.44, .62))
    k.loft([k.oblong((M.x, F - .02, z), w, d, .04) for z, w, d in ((.915, .604, .24), (.923, .622, .268), (.946, .646, .268), (.955, .636, .25))], "cast_iron", heat=.29, soot=.2)
    def coal(spot, rise, grid, size, n):
        """A bed of coal. The loose lumps on it have a sheen on their broken faces, as coal has: `dark` alone is matt as soot."""
        k.rubble(spot, rise, grid, size, 3, "dark", .014); r = k.dice("coal", spot(0, 0, 0)).uniform
        for _ in range(n): s, u, v = r(*size), r(.08, .92), r(.10, .90); k.lump(spot(u, v, rise(u, v) + s * .12), s, "scale", soot=.8)
    # 5. stoker: a round box in which blades throw the coal in, the hopper on it, its shaft with a wheel on the left and the belt on the right
    S = Vector((M.x, .545, 1.392)); box = [(.545, 1.290), (.676, 1.290), (.676, 1.488), (.462, 1.488), (.443, 1.470)] + [(S.y + .102 * math.cos(math.radians(a)), S.z + .102 * math.sin(math.radians(a))) for a in (180, 202, 225, 248)]
    k.casting(box, (M.x - .170, 0, 0), (M.x + .170, 0, 0), "paint", up=Z, edge=.008, flange=.018, web=.93, heat=.24, soot=.2)
    for s in (-1, 1): k.lathe([(0, .150), (.050, .150), (.050, .172), (.034, .178), (.034, .205), (0, .205)], "cast_iron", at=S, rot=(X * s).to_track_quat("Z", "Y").to_matrix(), n=14, cap=False); [k.bolt((M.x + s * .170, y, z), X * s, .010) for y, z in ((.480, 1.466), (.655, 1.466), (.655, 1.312))]
    k.box((.20, .014, .060), "cast_iron", at=(M.x, .444, 1.402), bevel=.004); [k.bolt((M.x + s * .078, .437, 1.432), -Y, .011) for s in (-1, 1)]; k.box((.34, .20, .022), "cast_iron", at=(M.x, .560, 1.484), bevel=.005)
    k.hopper((M.x, .555, 1.502), (.26, .16), (.38, .33), .24, shift=(.035, -.055))
    def pile(u, v, h): t = (.165 + h) / .24; return M.x + .035 * t + (2 * u - 1) * (.128 + .06 * t), .555 - .055 * t + (2 * v - 1) * (.078 + .085 * t), 1.667 + h
    coal(pile, lambda u, v: .03 + .085 * max(0, 1 - 1.5 * math.hypot(u - .35, v - .5)), (6, 5), (.03, .055), 7)
    k.casting([(.706, 1.150), (.706, 1.285), (.478, 1.285), (.478, 1.262), (.560, 1.240), (.660, 1.150)], (1.935, 0, 0), (1.965, 0, 0), "cast_iron", up=Z, edge=.004); k.box((.11, .15, .016), "cast_iron", at=(1.95, .545, 1.276), bevel=.004); k.box((.09, .014, .17), "cast_iron", at=(1.95, .697, 1.135), bevel=.004); [k.bolt((1.95 + s * .030, .690, z), -Y, .011) for s in (-1, 1) for z in (1.158, 1.285)]; k.bearing((1.95, S.y, S.z), X, .020, .100)
    with k.moves("stoker_shaft", S, X, motion.turn(90)):
        k.rod((1.225, S.y, S.z), (2.125, S.y, S.z), .017, "steel", n=12); k.pulley((2.07, S.y, S.z), X, .13, .06)
        with k.face((1.25, S.y, S.z), X): k.lathe([(.078, -.016), (.096, -.018), (.100, 0), (.096, .018), (.078, .016)], "trim", n=20, closed=True); k.lathe([(0, -.022), (.028, -.022), (.028, .022), (0, .022)], "trim", n=12, cap=False); [k.bar((.02 * math.cos(a), .02 * math.sin(a), 0), (.082 * math.cos(a), .082 * math.sin(a), 0), .022, .014, "trim", up=Z, edge=0) for a in [.4 + i * tau / 5 for i in range(5)]]
    # 6. coal: port, boot, the screw in its tube with a long opening, the spout over the hopper; gears and motor at its foot
    k.item_port("-y", 0, "coal", "in", deep=.34, fine=True)          # its inner end lies on the boot, which has legs of its own
    G, E = Vector((.415, .50, .115)), Vector((1.340, .48, 2.060)); d = (E - G).normalized(); long = (E - G).length; at = lambda s: G + d * s; low = Y.cross(d)       # low: across the tube, down and to the right
    k.loft([k.oblong((.480, .50, .150), .21, .20, .03, 2), k.oblong((.50, .50, .475), .690, .335, .03, 2), k.oblong((.50, .50, .475), .665, .310, .025, 2), k.oblong((.480, .50, .175), .18, .17, .02, 2)], "paint", smooth=False); k.band([(.168, .345, .545), (.168, .656, .545), (.832, .656, .545), (.832, .345, .545)], .010, .165, "steel"); k.band([(.156, .350, .478), (.156, .668, .478), (.844, .668, .478), (.844, .350, .478)], .026, .030)
    def heap(u, v, h): t = min(1, (.262 + h) / .30); return .48 + .02 * t + (2 * u - 1) * (.082 + .242 * t), .5 + (2 * v - 1) * (.079 + .070 * t), .437 + h
    coal(heap, lambda u, v: .012 + .050 * (1 - v) + .045 * math.sin(math.pi * u), (10, 5), (.04, .075), 11)
    for x in (.185, .815): k.beam((x, .640, .045), (x, .640, .470), .040, "L", up=Y); k.foot((x, .640, 0), .11)
    tube = [(.073, 0), (.085, 0), (.085, 1), (.073, 1)]; s0, s1, s2 = .20, .78, 1.42
    with k.face(G, d):
        for a, b, a0, a1 in ((s0, s1, 0, 360), (s1, s2, 195, 435), (s2, long, 0, 360)): k.lathe([(r, a + (b - a) * z) for r, z in tube], "paint", n=20 if a1 == 360 else 14, a0=math.radians(a0), a1=math.radians(a1), closed=True)
        for s in (s1, s2, long - .012): k.lathe([(.080, s - .012), (.112, s - .012), (.112, s + .012), (.080, s + .012)], "cast_iron", n=20, closed=True)
        for a in (75, 195): o = Vector((math.cos(math.radians(a)), math.sin(math.radians(a)), 0)) * .079; k.rod(o + Z * s1, o + Z * s2, .009, "steel", n=6)
        for s in (s1 + .213, s1 + .427): k.lathe([(.083, s - .015), (.091, s - .015), (.091, s + .015), (.083, s + .015)], "cast_iron", n=9, a0=math.radians(68), a1=math.radians(202), closed=True)
        k.lathe([(0, long), (.080, long), (.080, long + .008), (.045, long + .014), (.040, long + .050), (0, long + .052)], "cast_iron", n=16, cap=False)
        for i in range(14): k.lump(((-.020, .032)[i % 2], (-.026, -.018)[i % 2], s1 + .035 + i * .043), .070, "scale", soot=.35)
    with k.moves("coal_screw", G, -d, motion.turn(75)), k.face(G, d):
        k.rod((0, 0, .02), (0, 0, long + .03), .016, "steel", n=8); m, p = 53, .125; vs = [(r * math.cos(i * tau / 10), r * math.sin(i * tau / 10), s1 - .01 + p * i / 10 + z) for i in range(m + 1) for r, z in ((.014, -.009), (.071, -.007), (.071, .007), (.014, .009))]; k.add(vs, [[4 * i + j, 4 * i + (j + 1) % 4, 4 * i + 4 + (j + 1) % 4, 4 * i + 4 + j] for i in range(m) for j in range(4)] + [[0, 1, 2, 3][::-1], [4 * m + j for j in range(4)]], "steel", smooth=True)
    # the chute from the tube into the hopper: sheet, square, as wide as the tube, with a flange where it is bolted on and a rim round its mouth
    def square(c, t, a, b, r=.014): u = Y.cross(Vector(t).normalized()); return [Vector(c) + u * x + Y * y for x, y in ((a / 2, r - b / 2), (a / 2, b / 2 - r), (a / 2 - r, b / 2), (r - a / 2, b / 2), (-a / 2, b / 2 - r), (-a / 2, r - b / 2), (r - a / 2, -b / 2), (a / 2 - r, -b / 2))]
    q = at(long - .135); k.loft([square(q + low * .04, low, .19, .150), square(q + low * .118, low, .19, .150), square((1.430, .484, 1.8425), (.608, 0, -.794), .189, .160), square((1.447, .487, 1.752), -Z, .172, .170)], "steel", soot=.25)
    k.loft([square(q + low * z, low, .236, .196) for z in (.106, .122)], "cast_iron"); [k.bolt(q + low * .122 + d * e + Y * f, low, .010) for e in (-.106, .106) for f in (-.05, .05)]; k.loft([square((1.447, .487, z), -Z, .196, .194) for z in (1.776, 1.752)], "cast_iron")
    with k.face(at(1.30), d): k.lathe([(.083, -.018), (.095, -.018), (.095, .018), (.083, .018)], "cast_iron", n=20, closed=True)
    k.bar(at(1.30) + Y * .085, Vector((at(1.30).x, F + .005, at(1.30).z)), .034, .014, "cast_iron", up=X); k.box((.07, .014, .07), "cast_iron", at=(at(1.30).x, F - .006, at(1.30).z - .035), bevel=.003)
    k.lathe([(0, -.062), (.085, -.062), (.100, -.045), (.100, .045), (.085, .062), (0, .062)], "cast_iron", at=G, rot=Y.to_track_quat("Z", "Y").to_matrix(), n=20, cap=False); k.box((.24, .15, .030), "cast_iron", at=(G.x, G.y, 0), bevel=.006); [k.bolt((G.x + s * .098, G.y, .030), Z, .012) for s in (-1, 1)]; [k.bolt(G + Vector((math.cos(a) * .080, -.055, math.sin(a) * .080)), -Y, .010) for a in [(i + .5) * tau / 6 for i in range(6)]]
    k.lathe([(0, 0), (.055, 0), (.048, .10), (0, .10)], "cast_iron", at=at(.045), rot=d.to_track_quat("Z", "Y").to_matrix(), n=14, cap=False); k.motor((G.x, .815, G.z), -Y, .088, .27, .10, drop=.112)
    # 7. feed pump and its motor on one cast bed; the belt to the stoker; the feed pipe with its valve into the shell
    P = Vector((2.665, .5, .5)); k.loft([k.oblong((2.45, .5, z), w, e, .035) for z, w, e in ((0, .70, .32), (.030, .70, .32), (.044, .64, .27), (.300, .61, .235), (.312, .65, .275), (.340, .65, .275))], "paint"); [k.bolt((2.45 + a * .325, .5 + b * .125, .030), Z, .012) for a in (-1, 1) for b in (-1, 1)]
    k.motor((2.34, .5, .5), X, .12, .32, .06, drop=.16); up, eye = k.snail(P, X, .095, .070, mouth=90); k.box((.075, .150, .075), "paint", at=(P.x, .5, .335), bevel=.008)
    k.pipe_port("+x", 0, "water in", "in", deep=.20); k.lathe([(.122, 2.81), (.122, 2.795), (.070, eye.x), (0, eye.x)][::-1], "paint", at=(0, .5, .5), rot=X.to_track_quat("Z", "Y").to_matrix(), n=24, cap=False)
    with k.moves("feed_pump", (2.34, .5, .5), X, motion.turn(234)): k.rod((2.035, .5, .5), (2.20, .5, .5), .019, "steel", n=10); k.pulley((2.07, .5, .5), X, .050, .064); [k.rod((x, .5, .5), (x + .030, .5, .5), .046, "cast_iron", n=14, bevel=0) for x in (2.515, 2.552)]; k.rod((2.50, .5, .5), (2.64, .5, .5), .018, "steel", n=8); [k.bolt((2.515, .5 + .032 * math.cos(a), .5 + .032 * math.sin(a)), -X, .010) for a in (0, tau / 3, 2 * tau / 3)]
    k.belt_drive((2.07, .5, .5), .050, (2.07, S.y, S.z), .13, X, .045, turns=234)
    V, inlet = Vector((P.x, .90, 1.30)), Vector((C.x + .735, .90, 1.62)); k.pipe([up - Z * .01, (P.x, up.y, .86), (P.x, .90, 1.03), V - Z * .07], .032, "paint", n=10, bend=.10); k.pipe([V + Z * .07, (P.x, .90, 1.62), inlet - X * .02], .032, "paint", n=10, bend=.10); k.flange(up + Z * .010, Z, .034, bolts=4); k.valve(V, Z, .032, up=-Y, length=.17); k.flange(inlet + X * .035, X, .034, bolts=4); k.lathe([(.060, -.03), (.052, .024), (0, .024)], "paint", at=inlet, rot=X.to_track_quat("Z", "Y").to_matrix(), n=16, cap=False)
    # 8. what a person reads
    with k.place((.970, F, 1.655), mirror=True):
        k.glass_gauge((0, 0, 0), -Y, .34)
        with k.face((0, 0, 0), -Y): k.rod((0, -.150, .070), (0, .035, .070), .0125, "water", n=10, bevel=0); k.rod((0, .035, .070), (0, .150, .070), .0125, "porcelain", n=10, bevel=0)          # the kit's glass is not clear: so the water shows dark and the steam above it white, as in a real one with a ribbed glass
    k.rod((1.995, F + .01, 1.755), (1.995, F - .115, 1.755), .020, "brass", n=8, bevel=0); k.gauge((1.995, F - .125, 1.755), -Y, .105, name="pressure"); n = Vector((0, -.864, -.504)); k.nameplate(Vector((1.501, .391, 1.646)) + n * .0115, n, .19)          # the plate sits on the front of the hopper, at the height of the eyes
    # 9. brick setting: the side walls run through to front and back, the front wall is cut round the shell; coping, plinth, corner irons
    x0, x1, y0, y1, h = L0 - .106, L1 + .106, B0 - .046, B1 + .106, TOP - .07; k.box((x1 - x0 - .08, y1 - y0 - .08, .054), "mortar", at=((x0 + x1) / 2, (y0 + y1) / 2, 0), bevel=0, tone=.4)          # a course of dressed stones under it, right through at the sides
    for x, *cuts in ((x0 + .12, y0, 1.683, 2.15, 2.617, 3.083, 3.55, 4.017, 4.483, y1), (x1 - .12, y0, 1.683, 2.27, 2.867, 3.333, 4.017, 4.483, y1)): [k.box((.228, b - a - .012, .070), "stone", at=(x, (a + b) / 2, 0), bevel=.014) for a, b in zip(cuts, cuts[1:])]      # the irons stand on whole ones
    for i in range(3): w = (x1 - x0 - .48) / 3; [k.box((w - .012, .228, .070), "stone", at=(x0 + .24 + w * (i + .5), y, 0), bevel=.014) for y in (y0 + .12, y1 - .12)]
    def brick(x0, x1, y0, y1, o, e=.015): k.add([(x, y, h) for g, h in ((0, -e), (e, o)) for x, y in ((x0 + g, y0 + g), (x1 - g, y0 + g), (x1 - g, y1 - g), (x0 + g, y1 - g))], [[4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], "firebrick", back=False)
    def wall(p, q, z, rows, c, n=0):
        """A brick face from p to q (x, y), its outside to the right of that way. Its bricks are faces with slanting edges before a sheet of mortar: a third of the kit's triangles."""
        p, q = Vector((*p, 0)), Vector((*q, 0)); d = q - p; L = d.length; n = n or max(1, round(L / .345)); w = L / n; f, e = k.dice("wall", p, q, z).uniform, .015
        with k.face(p, d.cross(Z), Z):
            k.add([(x, y, -e - .001) for x, y in ((0, z), (L, z), (L, z + rows * c), (0, z + rows * c))], [[0, 1, 2, 3]], "mortar", back=False, tone=.5)
            for i in range(rows):
                cuts = [0] + [w * (j + (.5 if i % 2 else 1)) for j in range(n if i % 2 else n - 1)] + [L]
                for x0, x1 in zip(cuts, cuts[1:]): brick(x0 + .005, x1 - .005, z + i * c + .004, z + (i + 1) * c - .004, f(-.003, .004))
    rows = 7; course = h / rows; wall((L0, B1), (L0, B0), .07, rows, course); wall((L1, B0), (L1, B1), .07, rows, course); wall((L1, B1), (L0, B1), .07, rows, course)
    r, rough, a, b, w = R + .012, k.dice("front").uniform, L0, L1, (L1 - L0) / 6; under = lambda x: C.z - math.sqrt(max(0, r * r - (x - C.x) ** 2)) if abs(x - C.x) < r else 9
    k.extrude([(a + .03, .07), (b - .03, .07), (b - .03, TOP)] + [(C.x + r * math.cos(t), C.z - r * math.sin(t)) for t in [math.pi * i / 24 for i in range(25)]] + [(a + .03, TOP)], (0, B0 + .06, 0), (0, B0 + .014, 0), "mortar", up=Z, edge=0, tone=.5)
    for i in range(rows):
        z0, z1 = .07 + h * i / rows + .004, .07 + h * (i + 1) / rows - .004; line = [a] + [a + w * (j + (.5 if i % 2 else 1)) for j in range(6 if i % 2 else 5)] + [b]; gone = math.sqrt(max(0, r * r - (C.z - z0) ** 2))
        for p, q in zip(line, line[1:]):
            for u, v in ((p, min(q, C.x - gone)), (max(p, C.x + gone), q)) if gone else ((p, q),):
                u, v = u + .005, v - .005
                if v - u < .03: continue
                roof = [(x, min(z1, under(x))) for x in [v + (u - v) * j / 8 for j in range(9)]]; roof = [e for j, e in enumerate(roof) if e[1] > z0 + .006 and (j in (0, 8) or not roof[j - 1][1] == e[1] == roof[j + 1][1])]
                if len(roof) == 2 and roof[0][1] == roof[1][1]:
                    with k.face((0, B0, 0), -Y): brick(u, v, z0, z1, rough(-.003, .004))
                else: k.casting([(u, z0), (v, z0)] + roof, (0, B0 + .07, 0), (0, B0 + rough(-.004, .003), 0), "firebrick", up=Z, edge=.008)
    with k.face((C.x, B0, C.z), -Y): k.lathe([(R - .004, -.02), (R - .004, .050), (R + .012, .050), (R + .012, .013), (R + .080, .013), (R + .080, -.012)], "cast_iron", n=22, a0=math.pi, a1=tau, closed=True); [k.bolt((.838 * math.cos(q), .838 * math.sin(q), .013), Z, .011) for q in [math.pi * (1 + (i + .5) / 8) for i in range(8)]]
    k.rod((.585, .955, .12), (.585, .955, 1.235), .010, "steel", n=6, bevel=0); k.box((.150, .012, .105), "cast_iron", at=(.585, .955, 1.190), bevel=0); [k.box((.014, .088, .014), "cast_iron", at=(.585 + e * .045, .987, 1.178), bevel=0) for e in (-1, 1)]          # the slice, for breaking up the fire and pushing the ash about, hangs by its blade beside the fire
    # 10. chimney block over the end of the shell, its cap, the flue, the slide under it, the door for sweeping
    q0, q1, y0, H = C.x - .875, C.x + .875, 4.16, 2.20; wall((q0, B1), (q0, y0), TOP, 6, .85 / 6); wall((q1, y0), (q1, B1), TOP, 6, .85 / 6); wall((q1, B1), (q0, B1), TOP, 6, .85 / 6); wall((q0, y0), (q1, y0), TOP, 6, .85 / 6, 7)       # 7: so that beside the collar no brick shows only a tiny corner, which the trimming would take away
    with k.face((C.x, y0, C.z), -Y): k.lathe([(R - .004, -.02), (R - .004, .050), (R + .022, .050), (R + .022, .013), (R + .085, .013), (R + .085, -.012)], "cast_iron", n=22, a0=0, a1=math.pi, closed=True)
    k.box((q1 - q0 + .08, B1 - y0 + .08, .075), "stone", at=(C.x, (y0 + B1) / 2, H), bevel=.014); k.flue((C.x, 4.50, H + .075), .165, 1.50, rings=3)
    for s in (-1, 1):
        for i in range(5):
            y, g = (B0 - .03 + (i + .5) * .8, .8) if i < 4 else ((y0 + B1 + .03) / 2, B1 + .03 - y0); near = (R - .015) if i < 4 else .865; far = (C.x - L0 if s < 0 else L1 - C.x) + .03; k.box((far - near, g - .008, .072), "stone", at=(C.x + s * (near + far) / 2, y, TOP - .002), bevel=.012)
    for a, b in ((q0 + .014, .939), (1.021, 1.939), (2.021, q1 - .014)): k.box((b - a, .08, .072), "stone", at=((a + b) / 2, B1 - .01, TOP - .002), bevel=.012)          # it goes on round the back, between the irons; the upper corner irons stand on it
    k.door((C.x, B1 - .003, .52), Y, .40, .42, slots=False)
    # the damper: a plate that slides through a slot in an iron frame, with a handle; its pin lies in one of the notches of the bar beside it
    with k.face((q1, 4.50, 1.750), X):
        k.box((.44, .160, .034), "paint", at=(0, 0, -.004), bevel=.006); k.add([(x, y, .0330) for x, y in ((-.155, -.024), (.155, -.024), (.155, .024), (-.155, .024))], [[0, 1, 2, 3]], "dark", back=False); [k.box((.33, .018, .016), "cast_iron", at=(0, e * .032, .029), bevel=0) for e in (-1, 1)]; [k.bolt((a * .192, b * .055, .030), Z, .012) for a in (-1, 1) for b in (-1, 1)]
        teeth = [.070 + i * .040 for i in range(6)]; k.extrude([(-.31, -.020), (-.02, -.020), (-.02, .020)] + [(-(z + e), y) for z in teeth for e, y in ((-.0075, .020), (-.0075, .004), (.0075, .004), (.0075, .020))] + [(-.31, .020)], (.162, 0, 0), (.174, 0, 0), "steel", up=Y, edge=0)
        with k.moves("damper", (0, 0, 0), Z, motion.shifting(0, .16, run=.5), bearing=.20):
            k.box((.27, .012, .33), "steel", at=(0, 0, -.20), bevel=.003); k.box((.28, .034, .014), "cast_iron", at=(0, 0, .124), bevel=.004); k.rod((.10, .0115, .110), (.196, .0115, .110), .0065, "steel", n=8); k.pipe([(-.06, 0, .130), (-.06, 0, .195), (.06, 0, .195), (.06, 0, .130)], .011, "steel", n=8, bend=.025)
    # 11. irons that hold the brickwork together
    def iron(p, out, high=TOP - .004):
        with k.face(p, out): k.beam((0, .068, .034), (0, high, .034), .080, "U", wide=.070, up=-X, edge=0); k.box((.115, .034, .088), "cast_iron", at=(0, .086, 0), bevel=.005); [k.bolt((0, y, .069), Z, .016) for y in (.30, 1.12, 1.94) if y < high]
    irons = (1.45, 2.85, 4.25); [iron((L0, y, 0), -X) for y in irons]; [iron((L1, y, 0), X) for y in (1.45, 3.10, 4.25)]; [iron((x, B1, 0), Y, H + .004) for x in (.98, 1.98)]
    for x, y, a, b, z0, z1 in ((L0, B0, -1, -1, .068, TOP), (L1, B0, 1, -1, .068, TOP), (L0, B1, -1, 1, .068, TOP), (L1, B1, 1, 1, .068, TOP), (q0, y0, -1, -1, TOP + .06, H + .005), (q1, y0, 1, -1, TOP + .06, H + .005), (q0, B1, -1, 1, TOP + .06, H + .005), (q1, B1, 1, 1, TOP + .06, H + .005)):
        k.angle((x + a * .009, y + b * .009, z0), (x + a * .009, y + b * .009, z1), X * a, Y * b, .085, edge=0)
    # 12. on top: safety valve, dome on its saddle, manhole
    with k.place((C.x, 1.175, C.z + R - .001), 180): k.safety_valve((0, 0, 0), .065, heat=.1)
    over = lambda x, r=R: C.z + math.sqrt(r * r - (x - C.x) ** 2)
    def saddle(y, line, mat="paint", n=22, **q): k.loft([[Vector((C.x + r * math.cos(t), y + r * math.sin(t), over(C.x + r * math.cos(t)) + h)) for t in [i * tau / n for i in range(n)]] for r, h in line], mat, **q)
    D = Vector((C.x, 2.50, 0)); saddle(D.y, ((.335, -.03), (.335, .010), (.328, .016), (.275, .016), (.258, .032), (.244, .070)), n=28, heat=.16)
    for i in range(16): a = (i + .5) * tau / 16; x = .303 * math.cos(a); k.rivet((C.x + x, D.y + .303 * math.sin(a), over(C.x + x) + .015), (x, 0, math.sqrt(R * R - x * x)), .012, heat=.15)
    k.lathe([(.250, 2.02), (.250, 2.47), (.238, 2.52), (.200, 2.560), (.120, 2.592), (0, 2.602)], "paint", at=D, n=28, cap=False, heat=.16); k.lathe([(.246, 2.42), (.258, 2.424), (.258, 2.468), (.246, 2.472)], "paint", at=D, n=28, closed=True, heat=.15); [k.rivet(D + Vector((math.cos(a) * .257, math.sin(a) * .257, 2.446)), (math.cos(a), math.sin(a), 0), .010, heat=.15) for a in [i * tau / 16 for i in range(16)]]
    saddle(3.30, ((.250, -.03), (.250, .012), (.243, .018), (.212, .018), (.205, .030), (.205, .050)), heat=.15); k.lathe([(0, 2.155), (.240, 2.155), (.240, 2.176), (.234, 2.181), (0, 2.196)], "cast_iron", at=(C.x, 3.30, 0), n=22, cap=False); [k.bolt((C.x + .222 * math.cos(a), 3.30 + .222 * math.sin(a), 2.181), Z, .012) for a in [(i + .5) * tau / 10 for i in range(10)]]; k.pipe([(C.x - .07, 3.30, 2.185), (C.x - .07, 3.30, 2.240), (C.x + .07, 3.30, 2.240), (C.x + .07, 3.30, 2.185)], .010, "steel", n=6, bend=.025)
    # 13. steam: from the dome over the shell and down to the valve and the port, in a jacket with bands
    x, r = 2.665, .070; V = Vector((x, 2.5, 1.270)); k.pipe([(C.x + .23, 2.5, 2.33), (x, 2.5, 2.33), V + Z * .14], r, "zinc", n=14, bend=.16); k.pipe([V - Z * .14, (x, 2.5, .60)], r, "zinc", n=14); k.valve(V, Z, .058, up=-Y, name="steam_valve"); k.pipe_port("+x", 2, "steam out", "out", deep=.42)
    k.flange((C.x + .275, 2.5, 2.33), X, .072, bolts=6); k.lathe([(.120, .54), (.096, .640), (.122, .645), (.122, .668), (0, .668)], "paint", at=(x, 2.5, 0), n=20, cap=False)
    for a, o in ((Vector((2.12, 2.5, 2.33)), X), (Vector((2.46, 2.5, 2.33)), X), (Vector((x, 2.5, 1.80)), Z), (Vector((x, 2.5, .90)), Z)): k.lathe([(.066, -.018), (.078, 0), (.066, .018)], "steel", at=a, rot=o.to_track_quat("Z", "Y").to_matrix(), n=16, closed=True, smooth=False)
    k.bar((L1 - .01, 2.5, .90), (x - .07, 2.5, .90), .040, .012, "paint", up=Z)
    # 14. walkway on the left wall, as wide as the chimney block leaves room; struts under it, railing, ladder at its back end
    z = TOP + .165; k.deck((.030, 1.10), (.590, 4.50), z); [k.box((.010, .046, .098), "paint", at=(.030, y, z - .099), bevel=0) for y in (1.121, 4.479)]; k.railing([(.557, 1.125, z), (.055, 1.125, z), (.055, 4.475, z)])
    for y in irons: k.beam((L0 - .055, y, .98), (.075, y, z - .090), .045, "L", up=(-1, 0, 0), edge=0)
    for x in (.075, .415): k.bar((x, 4.535, .0), (x, 4.535, z + .90), .012, .055, up=X); k.box((.05, .09, .016), "cast_iron", at=(x, 4.535, 0), bevel=.004)
    for i in range(5): k.rod((.075, 4.535, .22 + i * .28), (.415, 4.535, .22 + i * .28), .013, "steel", n=6)
    # 15. switch, pipes with the wires, hands, collision
    k.switch_post((2.80, .275, 0), -Y, "power", moves="main_switch", needle="load_needle", opens=30)
    k.pipe([(2.7555, .229, 1.24), (2.7555, .229, .20), (2.66, .348, .20), (2.34, .348, .20), (2.34, .348, .630), (2.34, .475, .630)], .012, "steel", n=6, bend=.05); [k.box((.044, .040, .024), "cast_iron", at=(2.765, .236, z), bevel=0) for z in (.95, .45)]; [k.box((.030, .050, .036), "cast_iron", at=(x, .357, .182), bevel=0) for x in (2.60, 2.42)]; k.box((.036, .034, .022), "cast_iron", at=(2.34, .352, .315), bevel=0)
    k.pipe([(2.34, .525, .630), (2.34, .985, .630), (2.34, .985, .30), (.415, .985, .30), (.415, .85, .30), (.415, .85, .215)], .012, "steel", n=6, bend=.04); [k.box((.030, .034, .034), "cast_iron", at=(x, 1.004, .283), bevel=.003) for x in (.75, 1.48, 2.20)]; k.box((.034, .034, .030), "cast_iron", at=(2.34, 1.004, .46), bevel=.003)
    k.hand("fire door", (M.x, .45, 1.166)); k.hand("steam valve", (2.665, 2.19, 1.27), "+x"); k.hand("switch", (2.80, .05, 1.42))
    k.collide((0, 0, 0), (3, 5, 1.9)); k.collide((C.x - R, F, 1.9), (C.x + R, 4.16, 2.16)); k.collide((C.x - .27, 2.23, 2.16), (C.x + .27, 2.77, 2.60)); k.collide((0, 1.10, 1.9), (.10, 4.60, 2.56)); k.collide((q0 - .04, y0 - .04, 1.9), (q1 + .04, 4.88, 2.28)); k.collide((C.x - .18, 4.32, 2.28), (C.x + .18, 4.68, 3.97))
    return k
