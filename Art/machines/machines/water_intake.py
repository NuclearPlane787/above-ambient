"""Water pump, 2 x 3 x 2 m. It draws water from a hole in the ice or from a river and presses it into the factory's pipes: a centrifugal pump and its motor on one bed.
The motor turns the shaft through a coupling with six pins. In the snail-shaped casing sits a wheel with vanes: it throws the water outwards, and the snail, growing on its way round, turns speed into pressure.
Water comes in at the front, through the strainer pot (its lid comes off with eight nuts, then the basket with the ice and weed is lifted out) and a cone, straight into the middle of the wheel. It leaves at the edge, upwards.
Next comes the non-return valve: its flap lifts as soon as water flows, and the lever with the weight shows it. The swan neck keeps the casing full when the pump stands; in the falling pipe sits the stop valve, whose wheel looks to the front.
A bend with a foot carries that pipe; from there the water goes out at the back.
Before the first start somebody fills the casing through the funnel until water comes from the small tap beside it: a pump full of air lifts nothing. A valve at the far end of the suction pipe, under the ice, holds the water.
Behind the casing: the stuffing box with its gland, which has to drip a little (the rim of the bed catches it), a disc that throws the drops off the shaft, two bearings with oil cups, the coupling under a cage.
Before the rising pipe hang two dials, each on its own copper pipe: above, the vacuum in the cone before the pump; below, the pressure in the neck behind it. In front on the right is the starter; its wire goes on in a steel pipe to the motor, which draws its air through the ribbed ring at its rear end."""
CELLS, FAMILY, TRIANGLES = (2, 3, 2), "move", 23500
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

def build(k):
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); tau = math.tau; way = lambda i, n, r, a=0.0: (math.cos((i + a) * tau / n) * r, math.sin((i + a) * tau / n) * r)
    R, H, S, OUT = .125, .5, Vector((.5, 1.2, .5)), 1.5                                 # radius of the pipes, height of ports and shaft, middle of the pump's wheel, where the pipe falls and leaves
    base, top, bed = .06, .16, .248                                                      # tops of the lower course of stones, of the upper one, of the bed inside its rim
    def turned(at, axis, line, mat="paint", n=24, **q):
        with k.face(at, axis): k.lathe(line, mat, n=n, cap=False, **q)
    def head(at, axis, r=.016): k.lathe([(r, 0), (r, r * .85)], "steel", at=at, rot=onto(axis), n=6, smooth=False, back=False)                                 # a nut or the head of a bolt, half the triangles of the kit's
    def joint(at, axis, r=.200, n=8):                                                    # two flanges face to face, the groove between them, bolts through both
        turned(at, axis, [(0, -.028), (r, -.028), (r, -.003), (r - .008, 0), (r, .003), (r, .028), (0, .028)], "cast_iron", 22)
        with k.face(at, axis): [head((*way(i, n, r - .031, .5), e * .0275), (0, 0, e)) for i in range(n) for e in (-1, 1)]
    def tube(points, r=R, mat="paint", n=18, **q): k.pipe(points, r, mat, n=n, bend=0, **q)
    def cock(at, out, up, spout, mat="brass"):                                           # a small tap: screwed in at `at`, it looks along `out`; up: where its handle is; spout: the way the water leaves
        at, d, u = Vector(at), Vector(out).normalized(), Vector(up); c = at + d * .042; h = d.cross(u).normalized(); k.rod(at - d * .015, at + d * .075, .011, mat, n=6, bevel=0); k.lathe([(0, -.024), (.014, -.024), (.020, .019), (.007, .023), (.007, .036)], mat, at=c, rot=onto(u), n=8, cap=False, back=False)
        k.bar(c + u * .036 - h * .034, c + u * .036 + h * .034, .015, .009, mat, up=u, edge=0); q = Vector(spout); k.pipe([at + d * .068, at + d * .090, at + d * .104 + q * .35, at + d * .104 + q * .85, at + d * .086 + q * 1.35] if q.length else [at + d * .068, at + d * .098, at + d * .098 - Z * .030], .010, mat, n=6, bend=0)
    def web(at, out, line): t = Vector(out).cross(Z) * .007; k.extrude(line, Vector(at) - t, Vector(at) + t, "cast_iron", up=Z, edge=0)                  # a rib cast on a body, along `out`; line: (how far out, how high)
    def plug(at, axis, a, b, r=.036): turned(at, axis, [(r, a), (r, b - .006), (r - .006, b), (0, b)], "cast_iron", 10, back=False); q = Vector(axis); head(Vector(at) + q * (b - .001), q, .019)      # a boss with a screwed plug

    # 1. dressed stones in two courses; in the upper one a well where the belly of the casing hangs. The cuts leave whatever stands on them on whole stones
    def course(rows, z, h):
        for y0, y1, *cuts in rows: [k.box((x1 - x0 - .012, y1 - y0 - .012, h), "stone", at=((x0 + x1) / 2, (y0 + y1) / 2, z), bevel=.014) for x0, x1 in zip(cuts, cuts[1:]) if (x0, x1) != (.192, .884)]
    course(((.014, .52, .006, .56, 1.12, 1.66, 1.994), (.52, 1.02, .006, .40, .92, 1.46, 1.994), (1.02, 1.42, .006, .192, .884, 1.25, 1.75, 1.994), (1.42, 1.94, .006, .56, 1.10, 1.60, 1.994), (1.94, 2.46, .006, .40, .90, 1.38, 1.994), (2.46, 2.986, .006, .62, 1.28, 1.994)), 0, base)
    course(((.040, .56, .028, .66, 1.086), (.56, 1.068, .028, .42, 1.086), (1.068, 1.332, .028, .192, .884, 1.086), (1.332, 1.86, .028, .62, 1.086), (1.86, 2.36, .028, .45, 1.086), (2.36, 2.926, .028, .66, 1.086)), base - .002, top - base + .002)
    ring = lambda x0, y0, x1, y1, z: [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]; well = (.182, S.y - .130, .894, S.y + .130)                      # what fills their joints, and the floor of the well
    rings = [ring(.045, .055, 1.955, 2.945, 0), ring(.045, .055, 1.955, 2.945, base - .017), ring(.075, .085, 1.045, 2.88, base - .017), ring(.075, .085, 1.045, 2.88, top - .017), ring(*well, top - .017), ring(*well, .006)]
    k.add([p for r in rings for p in r], [[i * 4 + j, i * 4 + (j + 1) % 4, i * 4 + 4 + (j + 1) % 4, i * 4 + 4 + j] for i in range(len(rings) - 1) for j in range(4)] + [[20, 21, 22, 23]], "mortar", tone=.4)

    # 2. ports
    k.pipe_port("-y", 0, "water in", "in", deep=.34, stand=False); k.pipe_port("+y", 0, "water out", "out", deep=3 - 1.50, stand=False)
    for x, y, z, w in ((S.x, .156, top, .11), (OUT, 2.865, base, .13)): k.foot((x, y, z), w); k.box((.05, .05, H - R - .064 - z), "paint", at=(x, y, z + .045), bevel=0); k.box((.16, .07, .03), "paint", at=(x, y, H - R - .022), bevel=0)
    for at, axis in (((S.x, 0, H), -Y), ((OUT, 3, H), Y)):                               # no frost deep in the bore: it stays black
        with k.face(at, axis): k.lathe([(R - .019, -.030), (R - .019, -.134), (0, -.134)], "dark", n=16, cap=False, back=False, frost=0)

    # 3. strainer pot and the cone to the eye of the pump
    P = Vector((S.x, .43, 0)); joint((S.x, .690, H), Y); joint((S.x, .995, H), Y, .236, 8)
    turned(P, Z, [(0, top - .004), (.194, top - .004), (.194, .184), (.146, .193), (.142, .225), (.168, .31), (.168, .626), (.214, .644), (.214, .668), (.207, .671), (.214, .674), (.214, .694), (.205, .700), (.146, .702), (.120, .716), (0, .730)], "paint", 24)
    for i in range(8): x, y = way(i, 8, .191, .5); head(P + Vector((x, y, .699)), Z, .020); i in (0, 1, 7) or head(P + Vector((x, y, .645)), -Z)
    for i in range(4): x, y = way(i, 4, .171, .5); head(P + Vector((x, y, .184)), Z, .019)
    k.pipe([P + Vector((-.066, 0, .711)), P + Vector((-.066, 0, .782)), P + Vector((.066, 0, .782)), P + Vector((.066, 0, .711))], .010, "steel", n=6, bend=.03)
    cock(P + Vector((-.135, -.047, .240)), (-1, -.35, 0), Z, (0, 0, 0))                  # lets the mud out
    tube([(S.x, .54, H), (S.x, .690, H)]); turned((S.x, .690, H), Y, [(0, 0), (R, .02), (R, .045), (.170, .275), (.170, .304), (0, .304)])

    # 4. casing: the snail, its suction cover, two feet beside the well
    m, _ = k.snail(S, -Y, .25, .26, 90, .44, eye=False)
    turned((S.x, .995, H), Y, [(0, 0), (.170, .01), (.170, .036), (.180, .060), (.206, .078), (.206, .122), (0, .122)], n=28)
    for x, w, a, b in ((.137, .098, .31, .080), (.957, .124, .30, .114)): k.loft([k.oblong((x, S.y, z), u, v, .02, 2) for z, u, v in ((top - .004, w, .30), (top + .026, w, .30), (top + .034, b + .01, .20), (a, b, .13))], "paint"); [head((x, S.y + e * .122, top + .026), Z, .020) for e in (-1, 1)]
    k.casting([(-.785, .690), (-.785, .905), (-.768, .905), (-.690, .800), (-.690, .770)][::-1], (0, S.y - .012, 0), (0, S.y + .012, 0), "paint", up=Z, edge=.004)                       # a web between neck and casing
    F = Vector((S.x, S.y, 0)); turned(F, Z, [(0, .850), (.036, .850), (.036, .880), (.026, .888), (.016, .890), (.016, .985), (0, .985)], "brass", 14)                                  # the funnel to fill it by, with its tap
    k.lathe([(0, -.030), (.018, -.030), (.026, .022), (.012, .028), (.012, .042), (0, .042)], "brass", at=F + Z * .932, rot=onto(-Y), n=12, cap=False); k.bar(F + Vector((-.045, -.040, .932)), F + Vector((.045, -.040, .932)), .018, .010, "brass", up=Y)
    turned(F, Z, [(.012, .975), (.024, .975), (.026, 1.0), (.100, 1.085), (.100, 1.125), (.106, 1.130), (.106, 1.136), (.092, 1.136), (.092, 1.090), (.012, 1.004)], "brass", 16, closed=True)
    cock((.655, S.y, .812), Z, -Y, (0, -.045, 0))                                       # lets the air out

    # 5. rising pipe: non-return valve, two dials; then the swan neck, falling, the stop valve, the bend with a foot, out at the back
    top_, bend = 1.55, (OUT - m.x) / 2; joint(m + Z * .015, Z); V = Vector((m.x, S.y, 1.155)); joint((m.x, S.y, 1.34), Z)
    tube([(m.x, S.y, 1.33)] + [(m.x + bend * (1 - math.cos(math.pi * i / 15)), S.y, top_ + bend * math.sin(math.pi * i / 15)) for i in range(16)] + [(OUT, S.y, 1.43)])
    turned((OUT, S.y, 1.442), Z, [(0, -.014), (.2, -.014), (.2, .014), (0, .014)], "cast_iron", 24); turned((OUT, S.y, .838), Z, [(0, -.014), (.2, -.014), (.2, .014), (0, .014)], "cast_iron", 24); [head(Vector((OUT, S.y, 1.14 + e * .3155)) + Vector((*way(i, 6, .1725, .5), 0)), Z * e) for e in (-1, 1) for i in range(6)]
    k.valve((OUT, S.y, 1.14), Z, R, -Y, .58, name="stop_valve"); W = Vector((OUT, S.y, 1.14))
    with k.face(W, -Y): k.lathe([(.160, .09), (.124, .160), (.120, .180), (.1687, .182), (.1687, .2095), (0, .2095)], "cast_iron", n=16, cap=False, back=False); [head((*way(i, 6, .140, .5), .1825), -Z, .014) for i in (0, 2, 3, 5)]      # the neck under its cover, a flange on it, nuts behind that
    for d in (X, -X, Y): web(W, d, [(.12, -.253), (.152, -.253), (.162, -.162), (.210, -.055), (.210, .055), (.162, .162), (.152, .253), (.12, .253)])
    plug(W, (X + Y).normalized(), .17, .214)
    turned(V, Z, [(0, -.185), (R, -.185), (.135, -.150), (.172, -.075), (.183, 0), (.172, .075), (.135, .150), (R, .172), (0, .172)], "cast_iron", 24)       # non-return valve: body, lid over the flap, spindle, lever with its weight
    with k.face(V - Z * .007, -Y): k.lathe([(0, .09), (.146, .09), (.106, .166), (.104, .186), (.142, .188), (.142, .204), (.136, .206), (.142, .208), (.142, .224), (.100, .234), (.092, .243), (0, .246)], "cast_iron", n=22, cap=False); [head((*way(i, 8, .122, .5), .226), Z, .017) for i in range(8)]; [head((*way(i, 8, .122, .5), .1885), -Z, .015) for i in (0, 3, 4, 7)]
    web(V, Y, [(.11, -.176), (.146, -.176), (.190, -.078), (.199, 0), (.190, .078), (.146, .160), (.11, .160)])
    L = V + Vector((-.250, -.065, .045)); turned(L + X * .115, -X, [(0, 0), (.042, 0), (.042, .050), (.030, .054), (.030, .082), (0, .082)], "cast_iron", 14); k.rod(L + X * .10, L - X * .012, .013, "steel", n=8, bevel=0); plug((V.x, L.y, L.z), X, .13, .196, .040)      # the plug closes the other end of its spindle
    with k.moves("flap_lever", L, X, motion.setting(0, 52, run=1), bearing=.05):
        k.rod(L - X * .018, L + X * .016, .028, "steel", n=10, bevel=0); k.bar(L, L + Y * .235, .032, .013, "steel", up=X); k.rod(L + Vector((-.026, .195, 0)), L + Vector((.026, .195, 0)), .050, "cast_iron", n=12); head(L + Vector((.0255, .195, 0)), X, .015)
    G = Vector((m.x, 1.030, 1.535)); turned((m.x, S.y, 1.46), Z, [(R - .003, -.022), (R + .009, -.022), (R + .009, .022), (R - .003, .022)], "steel", 24, closed=True); k.box((.08, .07, .15), "cast_iron", at=(m.x + .015, 1.062, 1.435), bevel=0)      # the two dials on a board, held by a strap; the works' plate is on the lid of the valve
    k.casting([(-.082, -.142), (-.060, -.164), (.060, -.164), (.082, -.142), (.082, .142), (.060, .164), (-.060, .164), (-.082, .142)], G + Y * .009, G - Y * .009, "paint", up=Z, edge=.004); [head(G + Vector((e * .062, -.009, f * .146)), -Y, .010) for e in (-1, 1) for f in (-1, 1)]
    for z, name, run in ((.076, "vacuum", .32), (-.066, "pressure", .70)):
        k.gauge(G + Vector((0, -.058, z)), -Y, .064, name=name); k.moving[-1]["motion"]["run"] = run; k.rod(G + Vector((0, .005, z)), G + Vector((0, .036, z)), .015, "brass", n=6, bevel=0); turned(G + Vector((-.084, .022, z)), -X, [(0, 0), (.018, 0), (.018, .020), (.012, .025), (0, .025)], "brass", 6, smooth=False)
    k.nameplate(V + Vector((0, -.2455, -.007)), -Y, .155)
    q = Vector((.720, .965, 0)); o = (q - Vector((m.x, S.y, 0))).normalized(); w = Vector((-.853, .522, 0)); p = q + w * .034; N = Vector((m.x, S.y, .855))                                                                  # their pipes run down side by side: one into the neck of the casing, one into the cone
    k.pipe([G + Vector((0, .022, -.066)), (.772, 1.052, 1.469), q + Z * 1.392, q + Z * .855, N + o * .145], .009, "copper", n=6, bend=.05); turned(N + o * .120, o, [(0, 0), (.020, 0), (.020, .028), (.013, .034), (0, .034)], "brass", 6, smooth=False)
    k.pipe([G + Vector((0, .022, .076)), (.735, 1.052, 1.611), p + Z * 1.520, p + Z * .870, (.545, .865, .745), (.515, .865, .63)], .009, "copper", n=6, bend=.05); turned((.515, .865, .62), Z, [(0, 0), (.022, 0), (.022, .040), (.014, .046), (.014, .062), (0, .062)], "brass", 6, smooth=False)
    k.bar(q - o * .117 + Z * .9865, q + o * .006 + Z * .9865, .024, .008, "steel", up=Z, edge=0); k.bar(q - w * .018 + Z * .987, p + w * .018 + Z * .987, .030, .022, "brass", up=Z, edge=0)
    tube([(OUT, S.y, .835), (OUT, S.y, .75)] + [(OUT, S.y + .25 * (1 - math.cos(math.pi * i / 16)), .75 - .25 * math.sin(math.pi * i / 16)) for i in range(1, 9)] + [(OUT, 1.50, H)])
    joint((OUT, 1.49, H), Y)
    turned((OUT, S.y + .02, base - .004), Z, [(0, 0), (.150, 0), (.150, .028), (.095, .040), (.075, .070), (.070, .30), (.085, .44), (0, .44)], "cast_iron", 16); [head((OUT + way(i, 4, .125, .5)[0], S.y + .02 + way(i, 4, .125, .5)[1], base + .023), Z, .019) for i in range(4)]

    def chair(p, h):                                                                     # as under the factory's pipes: a cast chair, a strap over the pipe
        c = lambda q, v: (q * math.cos(math.radians(v)), q * math.sin(math.radians(v))); side = [(.120, .014 - h), (.120, .032 - h), (.072, .056 - h), (.046, .100 - h), (.040, -R - .085), c(R + .030, -58), c(R + .028, -30), (R + .074, -.056), (R + .074, -.022)]
        k.extrude(side + [c(R, -10), c(R * .7, -90), c(R, -170)] + [(-x, z) for x, z in side[::-1]], p - Y * .026, p + Y * .026, "cast_iron", up=Z, edge=0); k.box((.250, .150, .016), "cast_iron", at=p - Z * h, bevel=0, taper=(.95, .92)); k.box((.018, .138, h - R - .055), "cast_iron", at=p - Z * (h - .010), bevel=0, taper=(1, .36)); [head(p + Vector((e * .095, f * .050, .0155 - h)), Z) for e in (-1, 1) for f in (-1, 1)]
        k.extrude([(R + .070, -.0225), (R + .070, -.014), (R + .012, -.014)] + [c(R + .010, 22.5 * i) for i in range(1, 8)] + [(-R - .012, -.014), (-R - .070, -.014), (-R - .070, -.0225)], p - Y * .020, p + Y * .020, "steel", up=Z, edge=0); [head(p + Vector((e * (R + .044), 0, -.0145)), Z) for e in (-1, 1)]
    chair(Vector((OUT, 2.12, H)), H - base); cock((OUT, 1.70, H - R + .004), -Z, X, (0, 0, 0))

    # 6. bed, stool with two bearings, motor
    k.loft([k.oblong((.5, 2.13, z), w, d, .04, 2) for z, w, d in ((top - .005, .71, 1.47), (.180, .71, 1.47), (.188, .60, 1.36), (.226, .60, 1.36), (.236, .66, 1.42), (.262, .66, 1.42), (.262, .612, 1.372), (bed, .604, 1.364))], "paint")
    k.loft([k.oblong((.5, 1.70, z), w, d, .03, 2) for z, w, d in ((bed - .003, .30, .38), (bed + .022, .30, .38), (bed + .032, .20, .30), (.360, .17, .28), (.376, .24, .34), (.396, .24, .34))], "cast_iron")
    [head((.5 + e * .328, y, .1795), Z, .019) for e in (-1, 1) for y in (1.50, 1.92, 2.34, 2.76)]; cock((.202, 1.66, .207), -X, Z, (0, 0, 0))
    turned((.5, 1.315, H), Y, [(0, 0), (.100, 0), (.090, .020), (.082, .028), (.082, .085), (0, .085)], "paint", 16); k.casting([(math.cos(i * tau / 16) * .082, math.sin(i * tau / 16) * .054) for i in range(16)], (.5, 1.424, H), (.5, 1.440, H), "brass", up=Z, edge=0); turned((.5, 1.39, H), Y, [(0, 0), (.044, 0), (.044, .064), (0, .064)], "brass", 16)      # stuffing box and gland: two nuts press the packing round the shaft
    for e in (-1, 1): k.rod((.5 + e * .063, 1.39, H), (.5 + e * .063, 1.468, H), .009, "steel", n=6, bevel=0); head((.5 + e * .063, 1.4395, H), Y, .017)
    k.pipe([(.5, 1.285, .700), (.5, 1.362, .700), (.5, 1.362, .575)], .009, "copper", n=6, bend=.03); turned((.5, 1.294, .700), Y, [(0, 0), (.020, 0), (.020, .018), (0, .018)], "brass", 6, smooth=False); turned((.5, 1.362, .578), Z, [(0, 0), (.020, 0), (.020, .020), (0, .020)], "brass", 6, smooth=False)      # its water keeps air out of the packing
    for y in (1.60, 1.80): k.bearing((.5, y, H), Y, .034, .106)
    M = Vector((.5, 2.41, H)); k.motor(M, -Y, .232, .60, .02, .25, heat=.2)
    k.box((.196, .158, .014), "paint", at=(.5, 2.41, .796), bevel=0); [head((.5 + a * .080, 2.41 + b * .061, .8095), Z, .011) for a in (-1, 1) for b in (-1, 1)]                    # the lid over its terminals
    with k.face(M, Y):                                                                   # its rear end: ten ribs between a ring and the bearing, and behind them, 4 cm deep, the openings for its air
        k.lathe([(.206, .238), (.206, .319), (.198, .329), (.174, .329), (.174, .284)], "paint", n=22, cap=False, back=False, heat=.2); k.lathe([(.180, .2855), (.070, .2855)], "dark", n=22, cap=False, back=False, frost=.2)
        k.lathe([(.088, .284), (.066, .330), (.066, .384), (.056, .394), (0, .394)], "paint", n=16, cap=False, back=False, heat=.2)
        for i in range(10): u = (i + .5) * tau / 10; k.box((.014, .108, .040), "paint", at=(math.cos(u) * .129, math.sin(u) * .129, .285), rot=Matrix.Rotation(u - math.pi / 2, 3, "Z"), bevel=0, heat=.2)
    k.rod((.5, 2.120, H + .036), (.5, 2.120, H + .176), .010, "brass", n=6, bevel=0); k.oiler((.5, 2.120, H + .174), Z); k.oiler((.5, 2.769, H + .063), Z)       # the front cup stands on a pipe, above the cage, where a can gets to it
    turned((.5, 2.262, .764), X, [(.026 + .010 * math.cos(i * tau / 5), .010 * math.sin(i * tau / 5)) for i in range(5)], "steel", 11, closed=True); k.rod((.5, 2.262, .71), (.5, 2.262, .744), .014, "steel", n=6, bevel=0)
    for y in (1.888, 2.066):                                                             # a cage over the coupling: one sees it turn, and no sleeve is caught
        arc = [way(i, 24, 1) for i in range(13)]; k.extrude([(.160, bed - H)] + [(x * .160, z * .160) for x, z in arc] + [(-.160, bed - H), (-.150, bed - H)] + [(x * .150, z * .150) for x, z in arc[::-1]] + [(.150, bed - H)], (.5, y - .014, H), (.5, y + .014, H), "paint", up=Z, edge=0)
        for e in (-1, 1): k.box((.045, .036, .012), "paint", at=(.5 + e * .176, y, bed - .002), bevel=0); head((.5 + e * .182, y, bed + .0095), Z, .0145)
    for i in range(7): x, z = way(i, 12, .161); o = Vector((x, 0, z)); k.bar(Vector((.5, 1.876, H)) + o, Vector((.5, 2.078, H)) + o, .024, .008, "paint", up=o, edge=0)
    with k.moves("shaft", (.5, 1.965, H), -Y, motion.turn(120)):
        k.rod((.5, 1.36, H), (.5, 2.13, H), .032, "steel", n=14, bevel=0); turned((.5, 1.500, H), Y, [(0, -.006), (.064, -.006), (.064, .006), (0, .006)], "trim", 14)
        for e in (-1, 1): turned((.5, 1.965, H), Y * e, [(0, .004), (.125, .004), (.125, .058), (.118, .064), (.062, .067), (.060, .095), (0, .095)], "trim", 20)
        for i in range(6): x, z = way(i, 6, .092); k.rod((.5 + x, 1.89, H + z), (.5 + x, 2.04, H + z), .013, "steel", n=6, bevel=0)

    # 7. starter
    k.switch_post((1.83, .34, base), -Y, "power", high=1.40, moves="switch", needle="load_needle")
    C = base + .016; W = [Vector(p) for p in ((1.915, .285, 1.275), (1.915, .285, C), (1.915, 2.41, C), (1.10, 2.41, C), (1.10, 2.41, top + .016), (.885, 2.41, top + .016), (.885, 2.41, .75), (.584, 2.41, .75))]
    k.pipe(W[:1] + [q for a, b, c in zip(W, W[1:], W[2:]) for u, v in [((a - b).normalized() * .050, (c - b).normalized() * .050)] for q in (b + u, b + u * .5 + v * .134, b + u * .134 + v * .5, b + v)] + W[-1:], .012, "steel", n=6, bend=0); turned((1.915, .285, 1.262), -Z, [(0, 0), (.024, 0), (.024, .018), (0, .018)], "brass", 6, smooth=False)
    for x, y in ((1.915, .75), (1.915, 1.30), (1.915, 1.85), (1.915, 2.32), (1.60, 2.41), (1.25, 2.41)): a = (.05, .024) if y < 2.4 else (.024, .05); k.box((*a, .034), "cast_iron", at=(x, y, base - .002), bevel=0)
    k.box((.060, .030, .024), "cast_iron", at=(1.890, .300, .66), bevel=0); k.box((.075, .026, .022), "cast_iron", at=(.862, 2.41, .238), bevel=0); turned((.588, 2.41, .75), X, [(0, 0), (.024, 0), (.024, .018), (0, .018)], "brass", 6, smooth=False)
    # 8. what a person needs: boards to stand on before switch and wheel, and the bucket for the funnel
    for x in (1.22, 1.62): k.box((.045, .40, .026), "timber", at=(x, .275, base), bevel=0)
    for i in range(5): k.box((.52, .068, .020), "timber", at=(1.42, .110 + i * .082, base + .025), bevel=0)
    B = Vector((.905, .52, top)); turned(B, Z, [(0, 0), (.088, 0), (.122, .236), (.130, .238), (.130, .248), (.118, .248), (.086, .012), (0, .012)], "zinc", 15); turned(B + Z * .16, Z, [(.104, 0), (0, 0)], "water", 15, back=False); k.pipe([B + Vector((.134 * math.cos(t), -.140 * math.sin(t), .243 - .060 * math.sin(t))) for t in [math.pi * i / 6 for i in range(7)]], .006, "steel", n=5, bend=0)      # its handle hangs down in front
    k.hand("switch", (1.83, .06, 1.40)); k.hand("stop valve", (OUT, .46, 1.14))
    k.collide((0, 0, 0), (2, 3, 2))
    return k
