"""Inline pump, 1 x 2 x 1 m: sits in a pipeline and gives the water new pressure on long ways. A booster pump of about 1925, the little sister of the water intake.
The water comes in at the back, swings to the left and up through a cast bend into the eye, the middle of the wheel. The wheel's vanes throw it outwards; the snail grows on its way round and turns speed into pressure.
Its mouth lies below the wheel, exactly in the pipe's line: so the water leaves in front in the same straight line it came in by.
Stop valve behind the mouth: closed for starting, and to shut the pressure side off when somebody mends the pump. The dial behind the port shows the pressure; the cock under it lets one change the dial.
The motor on the right is short and wide, as they were built then. Arms carry its bearings; between them one sees the ends of the windings and, turning, the rotor's fan that draws cold air through. It drives the wheel through a bolted coupling; next come a bearing with its oil cup and the stuffing box, whose two nuts press the packing round the shaft.
A cover with eight nuts closes the casing on each side: with it off one gets at the wheel. Casing, bearing and motor stand on one cast frame of two cheeks, so that the shaft stays straight; a prop carries the bend. The bed under them has a rim: it catches what drips from the packing, and a tap in front lets it out.
The brass cock on top of the snail lets the air out: a wheel that turns in air lifts no water.
Two hewn timbers and two across, held by tie rods, carry all of it, the stands of both ports too; on their ends sit iron shoes with a raised nose, for it is dragged along the line in one piece.
In front on the right the switch, leaning back so that one can read it from above; the wire comes in on top of its post and goes on in a steel pipe to the box on the motor's side."""
CELLS, FAMILY, TRIANGLES = (1, 2, 1), "move", 14000
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import X, Y, Z, onto, tau

def build(k):
    V = lambda *p: Vector(p); R, S, C = .130, .078, 1.08                            # radius of the wheel, half the width of the mouth, where the wheel stands along y
    A = .5 + R * 1.10 + S; T, U = A - .235, .380; E = .5 - S * 1.35 - .022          # height of the shaft, of the motor's table, of the casing's seat; where the eye ends (x)
    way = lambda *p: (lambda t: tuple(sum((V(*q) * w for q, w in zip(p, ((1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3))), V(0, 0, 0))))
    ease = lambda t: t * t * (3 - 2 * t)
    def tube(P, r, mat="paint", n=20, **q):
        """A cast pipe along places P, whose radius may change: r is a list as long as P."""
        P = [Vector(p) for p in P]; D = [(b - a).normalized() for a, b in zip(P, P[1:])]; D = [D[0]] + [(a + b).normalized() for a, b in zip(D, D[1:])] + [D[-1]]
        k.loft([[p + onto(d, Z) @ V(c * math.cos(i * tau / n), c * math.sin(i * tau / n), 0) for i in range(n)] for p, d, c in zip(P, D, r)], mat, **q)
    def nut(at, axis, r=.012, mat="steel"): k.lathe([(r * 1.3, 0), (r * 1.3, r * 1.1)], mat, at=at, rot=onto(axis), n=6, smooth=False, back=False)      # a nut or the head of a bolt, as large as the kit's, a few triangles less
    def joint(at, axis, r, n=6, mats=("cast_iron", "paint"), t=.020, both=(1, 1), turned=.5):
        """Two flanges face to face, a groove between them, bolts through both. mats: the one behind, the one towards `axis`."""
        with k.face(at, axis):
            for s, m, b in zip((-1, 1), mats, both):
                if m: k.lathe([(0, 0), (r - .004, 0), (r, s * .004), (r, s * t), (0, s * t)], m, n=20, cap=False)
                if b: [nut((math.cos(a) * r * .83, math.sin(a) * r * .83, s * t), (0, 0, s), .012) for a in [(i + turned) * tau / n for i in range(n)]]
    # 1. ports: in at the back, out in front, one straight line
    for side, name, go in (("+y", "water in", "in"), ("-y", "water out", "out")):
        k.pipe_port(side, 0, name, go, deep=.24, stand=False)
        with k.on(side, .5): k.box((.05, .05, .234), "paint", at=(0, .144, .141), bevel=0); k.foot((0, .144, .096), .13); k.box((.16, .07, .03), "paint", at=(0, .144, .353), bevel=0); k.box((.634, .17, .092), "timber", at=(0, .144, .004), bevel=.010)      # the kit's stand, on the skid instead of the floor
    # 2. two timbers with iron shoes and two across, held by tie rods, whose nuts one sees; the cast bed on them with a rim that catches drips
    for x in (.12, .88):
        k.balk((x, .1755, .05), (x, 1.8245, .05), .13, .10)
        for y, s in ((0, 1), (2, -1)): k.casting([(y + s * p, z) for p, z in ((.090, .002), (.176, .002), (.176, .108), (.058, .108), (.036, .090), (.036, .050))][::s], (x - .068, 0, 0), (x + .068, 0, 0), "cast_iron", up=Z, edge=.004)      # shoes with a raised nose, as a sledge has. The timber begins beside them: with its corners under the iron all of it would look dark and take no frost
    for y in (.144, 1.856):
        for s, x in ((-1, .0480), (1, .9520)): k.box((.008, .05, .05), "cast_iron", at=(x, y, .030), bevel=0); nut((x + s * .004, y, .055), X * s, .0124)
    k.loft([k.oblong((.5, C, z), w, d, .05) for z, w, d in ((.096, .92, .86), (.138, .92, .86), (.150, .908, .848), (.150, .862, .802), (.136, .852, .792))], "cast_iron", smooth=False)
    for x in (.12, .88):
        for y in (C - .345, C + .345): k.box((.055, .055, .010), "steel", at=(x, y, .134), bevel=0); nut((x, y, .144), Z, .0124)
    y = C - .430; k.rod((.300, y + .004, .117), (.300, y - .050, .117), .010, "brass", n=8, bevel=0); k.rod((.300, y - .044, .124), (.300, y - .044, .088), .009, "brass", n=8, bevel=0); k.rod((.300, y - .022, .117), (.300, y - .022, .140), .007, "brass", n=6, bevel=0); k.box((.050, .011, .009), "brass", at=(.300, y - .022, .138), bevel=0)
    # 3. the frame: two cast cheeks with raised borders, a step for the casing, a higher one for the motor; distance bars between them; table and seat on them
    cheek = [(.300, .134), (.925, .134), (.925, .165), (.900, .195), (.900, T - .048), (.925, T - .018), (.606, T - .018), (.604, U + .012), (.590, U - .018), (.408, U - .018), (.390, .290), (.345, .205), (.300, .165)]
    Q = [V(*q) for q in cheek]; m = len(Q); D = [(b - a).normalized() for a, b in zip(Q, Q[1:] + Q[:1])]; N = [V(-D[i - 1].y - D[i].y, D[i - 1].x + D[i].x) / max(.25, 1 + D[i - 1].dot(D[i])) for i in range(m)]
    for s in (-1, 1): k.loft([[(q.x + n.x * a, C + s * (.130 - b), q.y + n.y * a) for q, n in zip(Q, N)] for a, b in ((.022, .010), (.018, 0), (.006, 0), (0, .006), (0, .030))], "paint", smooth=False)
    for x, z in ((.470, .318), (.780, .270)): k.rod((x, C - .118, z), (x, C + .118, z), .020, "paint", n=8, bevel=0); [nut((x, C + s * .1195, z), Y * s, .0124) for s in (-1, 1)]
    for s in (-1, 1): k.box((.597, .046, .017), "paint", at=(.6225, C + s * .149, .133), bevel=.004); [nut((x, C + s * .152, .150), Z) for x in (.365, .625, .880)]
    k.box((.352, .350, .024), "paint", at=(.776, C, T - .024), bevel=.006); k.box((.190, .280, .022), "paint", at=(.499, C, U - .022), bevel=.006)
    k.loft([k.oblong((.5, C, z), w, d, .02, 1) for z, w, d in ((U - .004, .172, .270), (U + .013, .172, .270), (U + .022, .112, .204), (U + .102, .104, .196))], "paint"); [nut((.5 + a * .068, C + b * .117, U + .012), Z) for a in (-1, 1) for b in (-1, 1)]      # the casing's own foot
    k.loft([k.oblong((.648, C, z), w, d, .010, 1) for z, w, d in ((T - .004, .062, .200), (T + .014, .062, .200), (T + .021, .044, .130), (A - .167, .044, .112), (A - .161, .050, .122), (A - .148, .050, .122))], "paint"); [nut((.648, C + s * .082, T + .013), Z) for s in (-1, 1)]      # the stool under the bearing
    # 4. casing with a bolted cover on each side, valve, the cone to the port in front
    mouth, eye = k.snail((.5, C, A), -X, R, S * 2, 0, .265)
    with k.face((.5, C, A), -X):
        for s, q in ((1, .0635), (-1, -.057)): k.lathe([(.158, s * .016), (.158, s * .056), (.152, s * .062), (.104, q)][::s], "paint", n=24, cap=False, back=False); [nut((math.cos(a) * .138, math.sin(a) * .138, s * .0605), (0, 0, s), .011) for a in [(i + .5) * tau / 8 for i in range(8)]]
    joint(mouth, -Y, R, 6, ("paint", None), both=(1, 0)); k.valve((.5, mouth.y - .156, .5), Y, .078, Z, .312, name="stop_valve"); f = mouth.y - .312; [nut((.5 + math.cos(q) * .088, f + .156 + math.sin(q) * .088, .655), Z, .011) for q in [i * tau / 6 for i in range(6)]]
    joint((.5, f, .5), -Y, R, 6, (None, "paint"), both=(0, 1)); tube([(.5, .225 + (f - .240) * i / 3, .5) for i in range(4)], [.1225 - (.1225 - S) * ease(i / 3) for i in range(4)], n=20)
    for y in (.240, 1.760): k.lathe([(0, -.013), (.1295, -.010), (.1295, .010), (0, .013)], "paint", at=(.5, y, .5), rot=onto(Y), n=20, cap=False)
    # 5. suction: a bend on the eye, a reducer that swings back into the pipe's line; a prop under the bend, a strap over it
    b, r = .155, .080; bend = [(E, C, A)] + [(E - .032 - b * math.sin(a), C + b * (1 - math.cos(a)), A) for a in [i * math.pi / 12 for i in range(7)]]; e = V(*bend[-1]) + Y * .022; bend.append(tuple(e)); tube(bend, [r] * len(bend), n=16)
    joint(eye, -X, .128, 6, ("paint", "cast_iron")); joint(e, Y, .128, 6, ("cast_iron", "paint"))
    go = way(e, e + Y * .26, (.5, 1.52, .5), (.5, 1.78, .5)); tube([go(i / 10) for i in range(11)], [r + (.1225 - r) * ease(max(0, i / 10 - .30) / .70) for i in range(11)], n=16)
    a = 5.0 * math.pi / 16; p = V(E - .032 - b * math.sin(a), C + b * (1 - math.cos(a)), A); d = V(-math.cos(a), math.sin(a), 0)
    with k.place(p, rot=onto(d, Z)):
        k.lathe([(r - .004, -.018), (r + .007, -.018), (r + .007, .018), (r - .004, .018)], "steel", n=16, cap=False, back=False); [(k.box((.032, .008, .034), "steel", at=(s * .075, -.057, -.017), bevel=0), nut((s * .078, -.053, 0), Y, .0115)) for s in (-1, 1)]
        h = p.z - .134; k.casting([(-.068, -h), (.068, -h), (.068, .020 - h), (.026, .075 - h), (.021, -.190), (.091, -.084), (.091, -.060)] + [((r + .003) * math.cos(math.radians(q)), (r + .003) * math.sin(math.radians(q))) for q in (-47, -68, -90, -112, -133)] + [(-.091, -.060), (-.091, -.084), (-.021, -.190), (-.026, .075 - h), (-.068, .020 - h)], (0, 0, -.024), (0, 0, .024), "cast_iron", up=Y, edge=.005)
        k.box((.150, .014, .110), "cast_iron", at=(0, .007 - h, -.055), bevel=0); [nut((s * .052, .0135 - h, z), Y) for s in (-1, 1) for z in (-.040, .040)]
    # 6. stuffing box, bearing, coupling, motor
    with k.face((.5 + S, C, A), X):
        k.lathe([(0, -.004), (.050, -.004), (.050, .010), (.040, .014), (.040, .024), (0, .024)], "paint", n=12, cap=False); k.lathe([(0, .026), (.044, .026), (.044, .034), (.024, .040), (0, .040)], "brass", n=12, cap=False); [k.rod((s * .034, 0, .020), (s * .034, 0, .046), .007, "steel", n=6, bevel=0) for s in (-1, 1)]; [nut((s * .034, 0, .034), (0, 0, 1), .010) for s in (-1, 1)]
    k.bearing((.648, C, A), X, .018, .15); half = .130                                 # half the length of the motor
    with k.moves("shaft", (.702, C, A), -X, motion.turn(120), bearing=.037):
        k.rod((.600, C, A), (.842 + half - .058, C, A), .018, "steel", n=12, bevel=0)
        with k.face((.842, C, A), X): k.lathe([(.103, half - .060), (0, half - .060)], "cast_iron", n=16, cap=False, back=False); [k.box((.036, .015, .024), "trim", at=(math.cos(a) * .082, math.sin(a) * .082, half - .061), rot=Matrix.Rotation(a, 3, "Z"), bevel=0) for a in [i * tau / 7 for i in range(7)]]      # the vanes on the motor's rotor, seen turning between the arms
        with k.face((.702, C, A), X):
            k.lathe([(0, -.023), (.034, -.023), (.036, -.012), (.072, -.011), (.072, -.003), (.066, 0), (.072, .003), (.072, .011), (.036, .012), (.034, .023), (0, .023)], "trim", n=16, cap=False)
            [nut((math.cos(q) * .053, math.sin(q) * .053, s * .011), (0, 0, s), .012) for s in (-1, 1) for q in [i * tau / 3 for i in range(3)]]
    # 7. motor: a smooth round frame, a shield with six arms bolted to each end, bearings in their middle, feet on the table
    warm = dict(heat=.20, back=False)
    with k.face((.842, C, A), X):
        k.lathe([(.158, .004 - half), (.186, -half), (.195, .009 - half), (.195, .034 - half), (.204, .038 - half), (.204, half - .038), (.195, half - .034), (.195, half - .009), (.186, half), (.158, half - .004)], "paint", n=26, cap=False, **warm)
        k.lathe([(.060, half - .056), (.058, half - .010), (.046, half + .006), (0, half + .008)], "paint", n=16, cap=False, **warm); k.lathe([(0, .024 - half), (.040, .024 - half), (.054, .032 - half), (.056, .068 - half)], "paint", n=12, cap=False, **warm); k.oiler((0, .056, half - .004), Y)
        for s, z in ((1, half - .022), (-1, .024 - half)):
            k.lathe([(.160, s * (half - .003)), (.156, s * (half - .066)), (0, s * (half - .066))][::s], "dark", n=26, cap=False, **warm)
            for a in [i * tau / 6 for i in range(6)]: k.box((.114, .024, .014), "paint", at=(math.cos(a) * .108, math.sin(a) * .108, z), rot=Matrix.Rotation(a, 3, "Z"), bevel=0, heat=.20); nut((math.cos(a) * .173, math.sin(a) * .173, s * (half - .0025)), (0, 0, s), .010)
        for s in (-1, 1):                                                                # the ends of the windings, twelve heads on each side
            heads = [(j + .5) * tau / 12 for j in range(12)]; walls = ([4, 5, 6, 7], [3, 7, 6, 2]) + (([0, 4, 7, 3], [1, 2, 6, 5]) if s > 0 else ())
            k.add([(math.cos(a + s * c) * q, math.sin(a + s * c) * q, s * z) for a in heads for z, e in ((half - .067, 0), (half - .032, 1)) for q, c in ((.153 - .003 * e, -.21 + .03 * e), (.153 - .003 * e, .21 - .03 * e), (.112 + .005 * e, .21 - .03 * e), (.112 + .005 * e, -.21 + .03 * e))], [[8 * j + i for i in w] for j in range(12) for w in walls], "copper", soot=.58, **warm)
        for s in (-1, 1):
            k.box((.072, .018, .180), "paint", at=(s * .130, -.227, -.090), bevel=.004, heat=.20); k.extrude([(s * x, y) for x, y in ((.092, -.220), (.168, -.220), (.152, -.127), (.092, -.172))][::s], (0, 0, -.052), (0, 0, .052), "paint", up=Y, edge=0, heat=.20); [nut((s * .130, -.2185, z), Y) for z in (-.073, .073)]
    # 8. what a person reads and works: the dial with its cock, the cock for the air, the plate
    n = V(0, -.80, .60); g = V(.5, .375, .815); k.gauge(g, n, .068, name="pressure"); q = g - n * .045; k.pipe([(.5, .430, .570), (.5, .430, q.z - .03), q], .011, "copper", n=6, bend=.03)
    k.lathe([(0, .580), (.026, .580), (.026, .600), (.014, .606), (.014, .628), (.022, .634), (.022, .668), (.014, .674), (.014, .690), (0, .690)], "brass", at=(.5, .430, 0), n=8, cap=False); k.rod((.5, .430, .651), (.545, .430, .651), .009, "brass", n=8, bevel=0); k.box((.010, .012, .070), "brass", at=(.545, .430, .610), bevel=0)
    t = 1 - 180 / 345.6; top = A + R + (R * .1 + S) * (.25 + .75 * t) + S * (.28 + .72 * t)
    k.lathe([(0, -.010), (.020, -.010), (.020, .008), (.011, .012), (.011, .030), (0, .030)], "brass", at=(.5, C, top), n=8, cap=False); k.rod((.5, C, top + .020), (.462, C, top + .020), .007, "brass", n=8, bevel=0); k.box((.012, .052, .009), "brass", at=(.5, C, top + .029), bevel=0)
    k.nameplate((.484, C - .1202, .228), wide=.16)
    # 9. the switch on its post: the board leans back; the wire to the box on the motor's side in a steel pipe
    P = V(.875, .500, .100); B = V(.875, .403, .620); lean = Matrix.Rotation(math.radians(-25), 3, "X"); u = lean @ Z
    k.foot(P, .125); k.beam(P + Z * .045, (P.x, P.y, .802), .060, "O", up=Y, edge=0); k.box((.10, .10, .014), "paint", at=(P.x, P.y, .798), bevel=0); k.wire_port("power", (P.x, P.y, .811))
    with k.place(B, rot=lean): k.switch_post((0, 0, 0), -Y, board=(.20, .26), post=False, wire=False, moves="main_switch", needle="load_needle", opens=30)
    c, d = B - u * .100 - Y * .002, B + u * .100 - Y * .002; k.casting([(c.y, c.z), (.474, .470), (.474, .755), (d.y, d.z)], (P.x - .022, 0, 0), (P.x + .022, 0, 0), "paint", up=Z, edge=.004)
    z = .735; k.box((.120, .075, .110), "paint", at=(P.x, C - .222, z - .055), bevel=.006, heat=.20); k.box((.130, .060, .009), "paint", at=(P.x, C - .233, z + .054), bevel=0, heat=.20); [nut((P.x + s * .045, C - .233, z + .0625), Z, .010) for s in (-1, 1)]
    k.pipe([(P.x, .526, z), (P.x, C - .255, z)], .012, "steel", n=8, bend=0); [k.rod((P.x, y, z), (P.x, y + .026, z), .020, "cast_iron", n=8, bevel=0) for y in (.528, C - .284)]
    k.hand("switch", (P.x, .02, .62)); k.hand("stop valve", (.02, mouth.y - .156, .90), "-x")
    # 10. collision: one box, a person walks round it
    k.collide((0, 0, 0), (1, 2, 1))
    return k
