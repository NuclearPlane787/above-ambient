"""Friction screw press, 2 x 2 x 3 m. It squeezes the slag out of a glowing bloom and presses bars into plates and rods.
On a steep screw a heavy wheel lies flat. Above it a shaft turns all the time, driven by a belt, with a steel disc on each side of the wheel. Shifted a finger's breadth, one disc rubs on the wheel's leather
rim and spins it: the screw runs down through the bronze nut in the crown, the ram falls between its guides and strikes. Then the other disc spins the wheel back, and the ram goes up.
The lever in front shifts the shaft (handle up: the ram falls) by a rod, a rocker on the crown's end and a fork in the shaft's collar. The press can do it by itself too: an arm on the ram strikes the two brass collars on that rod.
The work comes in at the back right, turns on a fan of rollers between two curved guides into the line of the dies, turns back on the same in front and leaves there on the left: rough and thick behind the dies, flat in front of them.
The upper die hangs in a dovetail, held by a driven wedge; the lower one, broad as an anvil, is clamped by two bolted strips. Both stand on round bolsters, which can be turned to any line. A heel beside the bar keeps it from slipping to the left,
so the slag can only leave on the right: it piles up in the box bolted to the die, goes over its sill and down a cast runner to its port. What freezes on the way is raked out from the front.
Four long bolts hold bed, columns and crown together against the blow. The oil box in front feeds the nut and both guides, two cups the rocker; the shaft's own bearings, out of reach, are closed and greased.
At the back left the motor on its slide rails, with a screw that pulls the belt tight; beside it the post where the wire arrives, with a closed box under it, and a thin pipe up the column to the switch board and the signal lamp in front. Tongs to set a bar straight hang behind the right column."""
CELLS, FAMILY = (2, 2, 3), "form"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import cut

X, Y, Z, tau = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau
H, R, ZS, ZW = .5, .65, 2.55, 2.385                      # top of the rollers; radius of the flywheel; height of the friction shaft, and of the wheel while the ram is up
FALL, LEAD, STROKES = .22, .198, 12                      # metres the ram falls; metres the screw goes in one turn, so it turns through 400 degrees; strokes a minute
WAY = 38                                                 # degrees: the slant at which the work crosses the machine. From port to port it is only 27, but then no bend fits in between
def slant(x, y, z=0.0): c, s = math.cos(math.radians(WAY)), math.sin(math.radians(WAY)); return Vector((1 + x * c + y * s, 1 - x * s + y * c, z))      # x across the work, y along it towards the back

def loft(k, rows, mat, **q):
    """A skin over rows of points, each row a closed line, and a lid on both ends."""
    c, m = len(rows[0]), len(rows); k.add([p for r in rows for p in r], [[i * c + j, i * c + (j + 1) % c, i * c + c + (j + 1) % c, i * c + c + j] for i in range(m - 1) for j in range(c)] + [list(range(c))[::-1], list(range(m * c - c, m * c))], mat, **dict(dict(smooth=True), **q))

def thread(k, z0, z1, r=.078, deep=.015, starts=4, n=10):
    """The screw of a press: four ridges side by side, so steep that the wheel's swing drives it. Right-handed."""
    m = max(2, round((z1 - z0) / LEAD * n)); ring = [(r - deep * (1 - q), (j + e) / starts) for j in range(starts) for e, q in ((-.32, 0), (-.23, 1), (.23, 1), (.32, 0))]
    loft(k, [[(1 + q * math.cos(tau * (a + z / LEAD)), 1 + q * math.sin(tau * (a + z / LEAD)), z) for q, a in ring] for z in [z0 + (z1 - z0) * i / m for i in range(m + 1)]], "steel")

def table(k):
    """From the front port round a bend to the dies: rollers like a fan between two guides that narrow and sink on their way. The back one is the same, turned round."""
    t = math.radians(WAY); b = .8 - .5 / math.tan(t); r = b / math.tan(t / 2); arc = r * t; end = arc + .5 / math.sin(t) - b - .41      # the bend begins on the port's last roller, y .20, its corner lies b further; the table's last roller stands .41 before the middle
    def at(s, x, z=0.0): a = min(s / r, t); o = Vector((math.cos(a), -math.sin(a), 0)); return Vector((.5 + r, .2, z)) + o * (x - r) + Z.cross(o) * max(0, s - arc)      # s metres along the middle of the way, x to its right
    for s, left, right, out in ((.16, .248, .262, .318), (.293, .176, .212, .262), (.427, .158, .158, .192), (end, .146, .146, .180)): p, q = at(s, -left, H - .032), at(s, right, H - .032); k.pipe([p, p.lerp(q, .5), q], .032, "steel", n=10, bend=0); k.rod(at(s, -left - .046, H - .032), at(s, out, H - .032), .011, "steel", n=6, bevel=0)
    for line in ([(.164, .234, .082), at(.07, -.309, .076), at(.20, -.238, .066), at(.33, -.178, .056), at(end + .025, -.156, .035)], [(.836, .234, .082), (.8205, .283, .077), (.790, .333, .070), (.767, .383, .064), at(.37, .175, .059), at(end + .025, .156, .035)]):
        line, plate, rim, d = [Vector(p) for p in line], [], [], Y                      # each guide goes on from the end of the port's cheek, mitred at every fold; the third number is its height over the rollers
        for p, q in zip(line, line[1:] + [None]):
            e = (Vector((q.x - p.x, q.y - p.y, 0))).normalized() if q else d; m = (d + e).normalized(); u = m.cross(Z) / m.dot(d); o = Vector((p.x, p.y, H)); d = e
            plate.append([o + u * x + Z * z for x, z in ((-.015, -.127), (.015, -.127), (.015, p.z), (-.015, p.z))]); rim.append([o + u * x + Z * (p.z + z) for x, z in ((-.027, -.011), (.027, -.011), (.027, .005), (.021, .011), (-.021, .011), (-.027, .005))])
        loft(k, plate, "paint"); loft(k, rim, "trim")
    for p, u in ((at(.285, -.196), X), (Vector((.783, .352, 0)), -X)): k.beam((p.x, p.y, .045), (p.x, p.y, H - .115), .045, "L", "paint", up=u); k.foot((p.x, p.y, 0), .10)      # a leg under each guide, where the bend is
    with k.place((1, 1, 0), -WAY): k.box((.37, .045, .024), "paint", at=(0, -.395, .351), bevel=.004); [k.box((.045, .045, .064), "paint", at=(x, -.395, .290), bevel=0) for x in (-.14, 0)]

def build(k):
    C = Vector((1, 1, 0)); across, along = slant(1, 0) - C, slant(0, 1) - C; up = lambda x, y, z=0: C + Vector((x, y, z)); smoke = lambda p: .45 * max(0, 1 - (p - Vector((1, 1, .85))).length / .75); hot = lambda p: max(.18, .44 - .9 * max(0, (p - Vector((1, 1, .55))).length - .16))
    # 1. ports and roller tables
    k.item_port("+y", 0, "hot iron", "in", deep=.24); k.item_port("-y", 0, "pressed iron", "out", deep=.24); table(k)
    with k.place((2, 2, 0), turn=180): table(k)
    k.item_port("+x", 0, "slag", "out", deep=.24, arrow=-1, fine=True)                      # its arrow on the left, out of the column's way
    # 2. bed: a foot, a body with a raised edge and ribs, big nuts on the bolts that hold it down
    k.casting([(-.845, 0), (.845, 0), (.845, .05), (.82, .075), (-.82, .075), (-.845, .05)], up(0, .42), up(0, -.42))
    k.casting([(-.80, .06), (.80, .06), (.80, .30), (-.80, .30)], up(0, .36), up(0, -.36), flange=.045, web=.84, soot=smoke)
    for s in (-1, 1):
        for x in (-.55, 0, .55): k.box((.045, .06, .165), "paint", at=up(x, s * .333, .098), bevel=.008)
        for x in (-.72, 0, .72): k.bolt(up(x, s * .39, .070), Z, .019)
        with k.face(up(s * .796, 0, .19), (s, 0, 0)): k.lathe([(.074, 0), (.074, .012), (.040, .020), (.036, .062), (.058, .067), (.058, .088), (0, .088)], "paint", n=12, cap=False)      # a stub to lift it by, with a collar that keeps the rope on
    # 3. columns, crown, and the four rods that hold them together
    side = [(-.215, .295), (.215, .295), (.215, .35), (.19, .46), (.19, 1.60), (.22, 1.68), (.22, 1.73), (-.22, 1.73), (-.22, 1.68), (-.19, 1.60), (-.19, .46), (-.215, .35)]
    for s in (-1, 1):
        a, b = sorted((s * .42, s * .75)); k.casting(side, up(a, 0), up(b, 0), flange=.045, soot=smoke)
        for z in (.80, 1.24): k.box((.10, .31, .035), "paint", at=up(s * .69, 0, z), bevel=.006)
        for y in (-.10, .10): k.rod(up(s * .67, y, .34), up(s * .67, y, 2.092), .024, "steel", n=10, bevel=0); k.bolt(up(s * .67, y, 2.035), Z, .031); k.bolt(up(s * .67, y, .345), Z, .031)
        k.box((.12, .20, 1.02), "paint", at=up(s * .475, 0, .70), bevel=.008); k.box((.06, .12, .98), "steel", at=up(s * .39, 0, .72), bevel=.006)
    k.casting([(-.81, 1.72), (-.42, 1.72), (-.24, 1.63), (.24, 1.63), (.42, 1.72), (.81, 1.72), (.81, 2.04), (-.81, 2.04)], up(0, .22), up(0, -.22), flange=.045, soot=smoke)
    k.lathe([(0, 1.60), (.175, 1.60), (.188, 1.613), (.188, 2.036), (0, 2.036)], "paint", at=C, n=30, cap=False, soot=smoke)
    for x, z in ((-.60, 1.745), (-.38, 1.716), (.38, 1.716), (.60, 1.745)):
        for s in (-1, 1): k.box((.034, .15, 2.015 - z), "paint", at=up(x, s * .135, z), bevel=.006)
    k.lathe([(0, 1.572), (.128, 1.572), (.134, 1.578), (.134, 1.604), (0, 1.604)], "brass", at=C, n=20, cap=False); k.lathe([(0, 2.03), (.134, 2.03), (.134, 2.055), (.105, 2.070), (0, 2.070)], "brass", at=C, n=20, cap=False)
    for i in range(4): a = i * tau / 4 + .5; k.bolt(up(math.cos(a) * .110, math.sin(a) * .110, 1.573), -Z, .010)
    # 4. brackets for the friction shaft
    arm = [(-.213, 2.03), (.213, 2.03), (.213, 2.072), (.158, 2.076), (.132, 2.16), (.120, 2.442), (-.120, 2.442), (-.132, 2.16), (-.158, 2.076), (-.213, 2.072)]
    for s in (-1, 1): k.casting(arm, up(s * .765 - .0425, 0), up(s * .765 + .0425, 0), flange=.030, web=.45); k.bearing(up(s * .765, 0, ZS), X, .04, .110, oiler=False); [k.bolt(up(s * .765, y, 2.070), Z, .017) for y in (-.186, .186)]
    # 5. the shaft with its two discs, turning all the time
    with k.moves("discs", up(0, 0, ZS), X, motion.turn(90)):
        k.rod(up(-.945, 0, ZS), up(.935, 0, ZS), .04, "steel", n=16); k.pulley(up(-.885, 0, ZS), X, .21, .085)
        for s in (-1, 1):
            with k.face(up(s * (R + .005), 0, ZS), (s, 0, 0)):
                k.lathe([(0, .003), (.430, .003), (.430, .040), (.424, .046), (.394, .046), (.386, .020), (.115, .020), (.105, .050), (0, .050)], "trim", n=36, cap=False); k.lathe([(.07, .005), (.07, 0), (.426, 0)], "steel", n=36, closed=True)
                for i in range(6): a = i * tau / 6; k.box((.034, .29, .024), "trim", at=(math.cos(a) * .245, math.sin(a) * .245, .018), rot=Matrix.Rotation(a - tau / 4, 3, "Z"), bevel=0, taper=(.55, .99))
        k.lathe([(0, -.035), (.062, -.035), (.062, -.015), (.046, -.015), (.046, .015), (.062, .015), (.062, .035), (0, .035)], "steel", at=up(.87, 0, ZS), rot=X.to_track_quat("Z", "Y").to_matrix(), n=14, cap=False)
    # 6. the flywheel, lying flat, and the screw under it
    with k.moves("wheel", up(0, 0, ZW), -Z, motion.screw(FALL, 360 * FALL / LEAD, STROKES)):
        k.flywheel(up(0, 0, ZW), Z, R - .008, .12, spokes=6, rim=.115, hub=.13); k.lathe([(R - .014, -.046), (R, -.046), (R, .046), (R - .014, .046)], "belt", at=up(0, 0, ZW), n=48, closed=True)
        k.lathe([(.078, .070), (.070, .100), (0, .100)], "steel", at=up(0, 0, ZW), n=6, cap=False, smooth=False); thread(k, 1.335, 1.80); thread(k, 2.055, 2.315)
    # 7. the ram between its guides, with the upper die
    with k.moves("ram", up(0, 0, 1.13), -Z, motion.slide(FALL, STROKES)):
        k.casting([(-.23, .98), (.23, .98), (.335, 1.09), (.335, 1.26), (.27, 1.285), (-.27, 1.285), (-.335, 1.26), (-.335, 1.09)], up(0, .16), up(0, -.16), "trim", flange=.040, web=.55, soot=smoke)
        for x in (-.135, 0, .135): [k.box((.030, .062, .245), "trim", at=up(x, y * .118, 1.01), bevel=0, soot=smoke) for y in (-1, 1)]
        k.lathe([(0, 1.27), (.142, 1.27), (.142, 1.298), (.102, 1.304), (.094, 1.345), (0, 1.345)], "cast_iron", at=C, n=24, cap=False); [k.bolt(up(math.cos(a) * .121, math.sin(a) * .121, 1.297), Z, .011) for a in [(i + .5) * tau / 4 for i in range(4)]]
        for s in (-1, 1):
            for y in (-1, 1): k.box((.095, .058, .30), "cast_iron", at=up(s * .365, y * .0935, 1.005), bevel=.006)
            k.bolts(up(s * .365, -.121, 1.055), up(s * .365, -.121, 1.255), 2, -Y, .011)
        a, b = up(.30, -.155, 1.20), up(.66, -.32, 1.20); k.box((.075, .016, .12), "cast_iron", at=up(.297, -.162, 1.12), bevel=.004); k.bolts(up(.297, -.169, 1.142), up(.297, -.169, 1.218), 2, -Y, .010); k.bar(a, b + (a - b).normalized() * .024, .050, .016, "cast_iron", up=(b - a).cross(Z)); k.lathe([(.0145, -.021), (.030, -.021), (.030, .021), (.0145, .021)], "cast_iron", at=b, n=12, closed=True)
        k.lathe([(0, .930), (.243, .930), (.250, .938), (.250, .985), (0, .985)], "cast_iron", at=C, n=28, cap=False)
        [k.bolt(up(math.sin(a) * .208, s * math.cos(a) * .208, .985), Z, .013) for s in (-1, 1) for a in (-.47, 0, .47)]; warm = lambda p: max(.15, .42 - 1.6 * (p.z - .81))
        with k.place(C, -WAY):                                                          # the upper die hangs by its dovetail between two jaws; a wedge, its head in front, holds it
            k.casting(cut([(-.15, .808), (.15, .808), (.15, .882), (.075, .882), (.095, .927), (-.095, .927), (-.075, .882), (-.15, .882)], .008), Y * .10, Y * -.10, "steel", edge=.006, heat=warm); loft(k, [[(x, y, z) for x, z in ((.0788, .888), (.1060, .888), (.1240, .926), (.0958, .926))] for y in (-.150, .092)], "steel", smooth=False, heat=warm)
            for jaw in ([(-.165, .886), (-.0770, .886), (-.0985, .934), (-.165, .934)], [(.1050, .886), (.165, .886), (.165, .934), (.1265, .934)]): k.casting(jaw, Y * .095, Y * -.095, "cast_iron", edge=.005, heat=warm)
    # 8. the lower die, clamped to its bolster by two strips; on it the heel on the left of the bar, and on the right the box for the slag, with a sill where the runner begins
    k.lathe([(0, .29), (.33, .29), (.33, .359), (.322, .367), (0, .367)], "cast_iron", at=C, n=32, cap=False, heat=hot); rnd = k.rng.uniform
    with k.place(C, -WAY):
        k.casting(cut([(-.245, .367), (.245, .367), (.245, .398), (.212, .398), (.212, .497), (-.212, .497), (-.212, .398), (-.245, .398)], .008), Y * .24, Y * -.24, "steel", edge=.006, heat=hot); [k.bolt((x, y, .366), Z, .018) for x in (-.13, .13) for y in (-.283, .283)]
        for s in (-1, 1): k.box((.086, .26, .068), "cast_iron", at=(s * .2575, 0, .364), bevel=.008, heat=hot); [k.bolt((s * .262, y, .431), Z, .017) for y in (-.085, .085)]
        k.box((.068, .30, .072), "cast_iron", at=(-.130, 0, .494), bevel=.008, heat=hot); [k.bolt((-.130, y, .565), Z, .016) for y in (-.122, .122)]
        k.casting([(.096, .490), (.214, .490), (.214, .600), (.160, .594), (.096, .568)], Y * -.106, Y * -.132, "cast_iron", edge=.005, heat=hot); k.casting([(.187, .020), (.214, .020), (.214, .142), (.096, .142), (.096, .116), (.187, .116)], (0, 0, .490), (0, 0, .598), "cast_iron", up=Y, edge=.005, heat=hot)
        k.box((.026, .130, .082), "cast_iron", at=(.200, -.043, .490), bevel=0, heat=hot); [(k.box((.050, .038, .014), "cast_iron", at=(.165, y, .496), bevel=0), k.bolt((.165, y, .510), Z, .012)) for y in (-.149, .159)]
        # the bar: a rough bloom, dark in patches, behind the dies; flat and bright in front of them
        line = [(-.470, .130, .062, .002), (-.452, .172, .084, .001)] + [(y, .180, .088, 0) for y in (-.33, -.10, .10)] + [(.122, .166, .125, .002)] + [(.14 + .047 * i, .150 + rnd(-.012, .012), .176 + rnd(-.012, .010), .007) for i in range(9)] + [(.552, .112, .120, .005)]; rows = []
        for y, w, h, f in line: c = min(w, h) * .18; w /= 2; rows.append([(x + rnd(-f, f), y + rnd(-f, f), H - .003 + z + (rnd(-f, f) if z > .02 else 0)) for x, z in ((-w, c), (-w, h - c), (c - w, h), (0, h + .002), (w - c, h), (w, h - c), (w, c), (w - c, 0), (c - w, 0))])
        def glow(p): q = p - C; x, y = q.x * across.x + q.y * across.y, q.x * along.x + q.y * along.y; return (.95 - .13 * min(1, abs(x) / .085) ** 2 - .10 * min(1, abs(y) / .6) ** 2) * (1 if y < .13 else rnd(.45, 1))
        loft(k, rows, "scale", heat=glow, frost=.9, loose=True)
    # 9. slag: the dies squeeze it into the box, and what comes next pushes it over the sill into the runner and down to the port
    a, b = slant(.200, -.043, .563), Vector((1.782, .5, .512)); m = (b - a).length
    def run(u, x, z): p = a * (2 * u ** 3 - 3 * u * u + 1) + b * (3 * u * u - 2 * u ** 3) + across * m * (u ** 3 - 2 * u * u + u) + X * m * (u ** 3 - u * u); d = (b - a) * 6 * (u - u * u) + across * m * (3 * u * u - 4 * u + 1) + X * m * (3 * u * u - 2 * u); d.z = 0; p.z = a.z + (b.z - a.z) * u + z; return p + d.normalized().cross(Z) * x      # u from 0 at the sill to 1 at the port, x to the right of the way
    half = lambda u: .066 + .019 * u; loft(k, [[run(i / 6, s * (half(i / 6) + x), z) for s, x, z in ((-1, .016, -.016), (1, .016, -.016), (1, .016, .041), (1, .026, .041), (1, .026, .055), (1, 0, .055), (1, 0, 0), (-1, 0, 0), (-1, 0, .055), (-1, .026, .055), (-1, .026, .041), (-1, .016, .041))] for i in range(7)], "cast_iron", heat=lambda p: max(.2, .46 - .5 * (p - a).length))
    # it comes as a paste: a pool in the box, a tongue over the sill, bright, its skin in wrinkles; then it has a crust and breaks into cakes, black on top, red where they broke and in the gaps between
    r = k.dice("slag").uniform; N, M, glow, vs = 22, 9, [], []
    for i in range(N + 1):
        for j in range(M):
            v, e = -.108 + .62 * i / N, 2 * j / (M - 1) - 1; q = max(0, -v / .108); fold = math.sin(tau * (v * 12 + .6 * e * e) + 1.3 * math.sin(v * 19)); end = min(1, (1 - i / N) * 5) ** .5; swell = 1 - abs(e) ** 2.8
            if v < 0: p = slant(.200 + v, -.043 * (1 - q) + .005 * q + e * (.062 + .045 * q), .560 + (.026 - .012 * q) * swell + .0025 * fold)
            else: p = run(v, e * (half(v) - .003), ((.030 - .012 * v) * swell + .0055 * fold * min(1, v / .15) * (1 - e * e)) * end - .003)
            vs.append(p); glow.append(max(.30, .94 - .62 * max(0, v) - .16 * abs(e) ** 3 * (1 - q) - (.24 * min(1, max(0, v) / .25) if fold > .1 else 0) + r(-.04, .04) * (1 + 2 * max(0, v))))
    each = iter(glow); k.add(vs, [[M * i + j, M * i + j + 1, M * i + M + j + 1, M * i + M + j] for i in range(N) for j in range(M - 1)], "scale", smooth=True, heat=lambda p: next(each), loose=True, tone=0)
    k.add([run(.40 + .54 * i / 6, e * (half(.40 + .54 * i / 6) - .002), .004) for i in range(7) for e in (-1, 1)], [[2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2] for i in range(6)], "scale", heat=lambda p: .78 - .42 * min(1, (p - a).length / m), loose=True, tone=0)
    for i in range(9):
        for j in range(3):
            v = min(.955, .415 + .067 * (i + .5 * (j % 2)) + r(-.012, .012)); g = min(1, (v - .41) / .26); q = run(v, (j - 1) * .049 + r(-.006, .006), .016 + r(0, .007)); top = (run(v, .02, 0) - run(v, -.02, 0)).cross(run(v + .02, 0, 0) - run(v, 0, 0)).normalized(); h = .72 - .30 * v + r(-.06, .06)
            k.ember(q, (r(.058, .082), r(.046, .058), r(.022, .034)), lambda p, q=q, top=top, h=h, g=g: h - (3 + 8 * g) * max(0, (p - q).dot(top) + .004), "scale", broken=True, turn=top.to_track_quat("Z", "Y").to_matrix() @ Matrix.Rotation(r(0, tau), 3, "Z") @ Matrix.Rotation(r(-.30, .30), 3, "X"), crust=((top, .06 + .34 * g),), wild=.05, frost=1)
    k.bar(run(.5, -.130, -.027), run(.5, .092, -.027), .050, .024, "paint", up=Z); p = run(.5, -.108, 0); k.beam((p.x, p.y, .310), (p.x, p.y, p.z - .036), .06, "T", "paint", up=Y); k.box((.140, .080, .020), "paint", at=(p.x, p.y + .010, .297), bevel=.005); [k.bolt((p.x + e * .050, p.y + .010, .314), Z, .011) for e in (-1, 1)]
    # 10. motor on slide rails, a screw that pulls the belt tight, the belt up to the shaft; beside it the post for the wire with its box; one pipe to the motor, one on from there up the column, through it to the switch board and the signal lamp in front
    m = Vector((.42, 1.58, .36)); k.casting([(-.22, 0), (.22, 0), (.22, .03), (.175, .055), (.175, .118), (-.175, .118), (-.175, .055), (-.22, .03)], (.20, 1.65, 0), (.64, 1.65, 0), "paint"); [k.box((.05, .34, .038), "cast_iron", at=(m.x + e * .10, 1.64, .114), bevel=.005) for e in (-1, 1)]
    k.box((.27, .035, .070), "cast_iron", at=(m.x, 1.795, .114), bevel=.006); k.rod((m.x, 1.70, .168), (m.x, 1.845, .168), .012, "steel", n=8); k.bolt((m.x, 1.812, .168), Y, .017)
    k.motor(m, -X, .15, .40, .16, drop=.21); k.belt_drive(up(-.885, 0, ZS), .212, (.115, m.y, m.z), .082, X, .075, turns=90)
    with k.moves("pulley", (.115, m.y, m.z), X, motion.turn(236)): k.pulley((.115, m.y, m.z), X, .08, .085)
    w = Vector((.84, 1.79, 0)); k.foot(w, .16); k.beam(w + Z * .045, w + Z * 1.72, .065, "O", "paint", up=Y); k.box((.10, .10, .014), "paint", at=w + Z * 1.716, bevel=.004); k.wire_port("power", w + Z * 1.73, Z, "in")
    k.box((.20, .10, .27), "cast_iron", at=(.80, 1.870, 1.222), bevel=.010); k.box((.17, .014, .24), "cast_iron", at=(.80, 1.924, 1.237), bevel=.004); [k.bolt((.80 + e * .068, 1.930, 1.357 + u * .100), Y, .010) for e in (-1, 1) for u in (-1, 1)]
    k.switch_post((.415, .811, 1.04), -Y, post=False, wire=False); k.hand("switch", (.415, .62, 1.12)); k.pipe([(.76, 1.845, 1.25), (.76, 1.845, .553), (.76, m.y, .553), (.47, m.y, .553)], .012, "steel", n=6, bend=.06); k.rod((.476, m.y, .553), (.494, m.y, .553), .019, "steel", n=6, bevel=0); k.rod((.76, 1.845, 1.226), (.76, 1.845, 1.206), .019, "steel", n=6, bevel=0)
    k.rod((.45, 1.530, .528), (.45, 1.500, .528), .018, "steel", n=6, bevel=0); k.pipe([(.45, 1.51, .528), (.45, 1.203, .528), (.45, 1.203, 1.54)], .010, "steel", n=6, bend=.06); k.rod((.45, 1.18, 1.555), (.45, 1.224, 1.555), .034, "cast_iron", n=10); [k.box((.056, .026, .022), "cast_iron", at=(.45, 1.200, z), bevel=0) for z in (.80, 1.18)]
    # 11. shifting gear: a fork in the shaft's collar, a rocker on the crown's end, a rod down to the lever. The ram's arm strikes the two brass collars on the rod and so turns itself round at the end of each way
    for y in (-.13, .075): k.box((.10, .045, .08), "cast_iron", at=up(.848, y, 1.76), bevel=.008); k.oiler(up(.868, y, 1.837))
    k.rod(up(.87, -.350, 1.80), up(.87, .115, 1.80), .016, "steel", n=10); k.rod(up(.87, -.03, 1.80), up(.87, .03, 1.80), .034, "cast_iron"); k.bar(up(.87, 0, 1.80), up(.87, 0, 2.44), .055, .022, "cast_iron", up=X, edge=.004)
    k.extrude([(-.080, 2.425), (.080, 2.425), (.080, 2.59), (.049, 2.59), (.049, 2.475), (-.049, 2.475), (-.049, 2.59), (-.080, 2.59)], up(.859, 0), up(.881, 0), "cast_iron", up=Z)
    k.bar(up(.895, -.32, 1.80), up(.635, -.32, 1.80), .046, .018, "cast_iron", up=Y, edge=.004); L = Vector((1.66, .68, 0)); k.rod(L + Z * .855, L + Z * 1.84, .011, "steel", n=8); k.bolt(L + Z * 1.822, Z, .013)
    for z in (1.246, .934): k.rod(L + Z * (z - .013), L + Z * (z + .013), .025, "brass", n=10)
    p = Vector((1.66, .765, .83)); k.box((.11, .018, .15), "cast_iron", at=(p.x, .804, .755), bevel=.004); [k.box((.014, .080, .075), "cast_iron", at=(p.x + e * .030, .768, .792), bevel=.004) for e in (-1, 1)]; k.bolts((p.x, .796, .772), (p.x, .796, .888), 2, -Y, .011); k.rod(p - X * .045, p + X * .045, .012, "steel", n=8); k.box((.050, .034, .055), "cast_iron", at=L + Z * .820, bevel=.005)
    with k.moves("lever", p, X, motion.setting(-7, 7)): k.lever(p, (1.66, .25, 1.05), .015); k.hand("lever", (1.66, .25, 1.05))
    # 12. for people: the oil box with its pipes to the nut and the guides, the nameplate, the lamp
    k.box((.16, .080, .105), "brass", at=(1.51, .774, 1.41), bevel=.008); k.box((.172, .090, .014), "cast_iron", at=(1.51, .774, 1.513), bevel=.004); k.rod((1.555, .774, 1.525), (1.555, .774, 1.550), .017, "brass", n=10); [k.rod((x, .736, 1.465), (x, .727, 1.465), .019, "glass", n=10, bevel=0) for x in (1.475, 1.545)]
    for path in ([(1.50, .765, 1.52), (1.50, .765, 1.875), (1.09, .765, 1.875), (1.09, .850, 1.875)], [(1.46, .765, 1.52), (1.46, .765, 1.835), (.60, .765, 1.835), (.60, .765, 1.50), (.60, .945, 1.50)], [(1.435, .775, 1.46), (1.40, .775, 1.46), (1.40, .945, 1.46)]): k.pipe(path, .007, "copper", n=6, bend=.04); [k.rod(Vector(a) - (Vector(a) - Vector(b)).normalized() * o, Vector(a) - (Vector(a) - Vector(b)).normalized() * (o + .018), .013, "brass", n=6, bevel=0) for a, b, o in ((path[0], path[1], .002), (path[-1], path[-2], .010))]
    for x in (.78, 1.02, 1.28): k.box((.020, .042, .028), "brass", at=(x, .777, 1.821), bevel=0)      # clips of the long oil pipe
    with k.face((1.585, 1.19, 1.36), Y):
        for e in (-1, 1): k.pipe([(e * .012, .150, .026 + e * .007), (e * .046, .085, .026 + e * .007), (e * .012, .012, .026 + e * .007), (-e * .030, -.10, .026 + e * .007), (-e * .046, -.58, .026 + e * .007)], .010, "steel", n=6, bend=0)
        k.rod((0, -.012, .010), (0, -.012, .046), .016, "steel", n=8, bevel=0); k.box((.13, .060, .012), "cast_iron", at=(0, -.050, -.002), bevel=.004); [k.bolt((e * .048, -.050, .010), Z, .010) for e in (-1, 1)]; k.rod((0, -.050, 0), (0, -.050, .060), .011, "cast_iron", n=8); k.rod((0, -.050, .056), (0, -.050, .066), .019, "cast_iron", n=10)      # the peg they hang on
    k.nameplate((.415, .81, 1.42)); k.lamp((.415, .811, 1.555), -Y, .024)
    k.collide((0, 0, 0), (2, 2, 1.9)); k.collide((.04, .34, 1.9), (1.96, 1.66, 3))
    return k
