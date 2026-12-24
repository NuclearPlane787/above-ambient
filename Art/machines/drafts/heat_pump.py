"""Heat pump, 2 x 4 x 2 m: takes heat from something cool and gives it off warmer, four units of heat for one of electricity.
Left the cold drum: the refrigerant drips over tubes with river water in them and boils at low pressure, some degrees below the water. It takes the heat out of it; so the drum wears a jacket of black foam, and its bare pipes are white with frost.
The gas rises through the thick pipe into the top of the screw compressor. Two rotors like coarse screws turn into each other in a casing of two cylinders grown together, and squeeze it towards the front end: there it is hot and needs only a thin pipe.
The motor drives one of the rotors through the coupling one sees turn in the lantern between them. Oil seals the rotors; the upright separator whirls it out of the gas, and the thin line at its foot brings it back.
Over the top of the separator the gas goes down into the right drum, the warm one, bare and enamelled: it condenses on tubes and gives heat and compression work to the water in them. All that carries heat is copper: the gas pipes, and the outlet in front on the right where the warm water leaves, which is what the machine is for.
The liquid runs out below, rises between the drums to the sight glass (no bubbles: enough refrigerant) and the expansion valve. Behind the valve the pressure falls, the liquid boils and freezes its pipe white, on top of the cold drum. The bulb on the thick pipe tells the valve how far to open.
Water goes in behind and out in front on each side, straight through the tubes, cool on the left, warm on the right; the round covers come off to brush them. A thermometer stands over each outlet: low on the left, high on the right.
In front on the right the panel: a blue-white dial for the pressure on the cold side, a cream one for the warm side, the switch, and the wire on top of its post. A tray carries the motor's wire and the dials' thin pipes over to the table.
Size, as the spec proposed it: a set of about 100 kW on the shaft, 300 kW taken in, 400 given off; such water cooled screw sets are 3 to 4 m long, 1.5 to 2 wide and 1.8 to 2 high. The tubes decide its length (2.4 m, and a water box with a nozzle at each end),
two drums side by side its width, a drum with the compressor and its thick pipe above it its height. The warm drum is shorter, as it works with a larger difference of temperature; that leaves the corner where the separator stands, with room before it to take the cover off."""
CELLS, FAMILY = (2, 4, 2), "air"
import math
from contextlib import contextmanager
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import X, Y, Z, onto, tau

def build(k):
    C, W, H, A = .52, 1.50, .64, 1.41                             # the cold and the warm drum's middle (x), the height of both, the height of the compressor's axis
    N = 18; HOT = .20                                             # sides of the drums; heat of the warm side

    @contextmanager
    def side(frost, heat=0.0):
        """Everything made inside takes this much frost and heat, parts of the kit too that cannot be told."""
        n = len(k.data)
        try: yield
        finally: k.data[n:] = [(max(h, heat), frost, t, s) for h, _, t, s in k.data[n:]]

    def skin(profile, mat, at, axis=Z, n=16, **q): k.lathe(profile, mat, at=at, rot=onto(axis), n=n, cap=False, back=False, **q)      # a turned shape whose open ends lie inside other parts

    def pipe_port(*what, **q):
        """The kit's port with 18 sides, as the drums, and without the bolts behind its flange: 1,500 triangles less for all four. Dark enamel under the arrow: nobody reads cream on pale blue."""
        lathe = k.lathe; k.bolt, k.lathe = (lambda *a, **b: None), (lambda line, mat, **b: lathe(line, mat, **{**b, "n": min(b["n"], N)}))
        try: k.pipe_port(*what, stand=False, **q)
        finally: del k.bolt, k.lathe
        with k.on(what[0], what[1] + .5): k.add([(x, y, .6335) for x, y in ((-.058, .072), (.058, .072), (.058, .198), (-.058, .198))], [[0, 1, 2, 3]], "slate", back=False)

    def disc(at, axis, R, t=.04, mat="paint", n=12, **q): k.lathe([(0, -t / 2), (R, -t / 2), (R, t / 2), (0, t / 2)], mat, at=at, rot=onto(axis), n=n, cap=False, **q)

    def tube(path, r, mat, n=12, bend=.12, steps=3, rough=0.0, gap=None, rag=0.0, **q):
        """A pipe with rounded bends; the first and the last may use up their whole end leg. rough: how uneven its rind of frost is, with a ring every `gap` metres; rag: how ragged its first end is."""
        P = [Vector(p) for p in path]; L = [P[0]]
        for leg, (a, b, c) in enumerate(zip(P, P[1:], P[2:])):
            s = min(bend, (a - b).length * (.48 if leg else .96), (c - b).length * (.48 if leg < len(P) - 3 else .96)); p, e = b + (a - b).normalized() * s, b + (c - b).normalized() * s
            L += [p * (1 - i / steps) ** 2 + b * 2 * (i / steps) * (1 - i / steps) + e * (i / steps) ** 2 for i in range(steps + 1)]
        L.append(P[-1])
        if gap: L = [a.lerp(b, i / m) for a, b in zip(L, L[1:]) for m in [max(1, round((b - a).length / gap))] for i in range(m)] + [L[-1]]
        rings, up = [], None
        for i, p in enumerate(L):
            t = (L[min(i + 1, len(L) - 1)] - L[max(i - 1, 0)]).normalized(); up = (up - t * up.dot(t)).normalized() if up else t.orthogonal().normalized(); s = t.cross(up); u = k.dice("rind", p).uniform
            rings.append([p + (up * math.cos(j * tau / n) + s * math.sin(j * tau / n)) * ((r + u(-rough, rough)) if i or not rag else r * u(.80, .92)) + (t * u(-rag, rag) if not i else Z * 0) for j in range(n)])
        k.loft(rings, mat, **q)

    def icicles(*what): [k.lathe([(0, -h), (.013, .014)], "lime", at=at, n=5, cap=False, back=False) for *at, h in what]

    along = lambda x, n=N: dict(at=(x, 0, H), rot=onto(Y), n=n, cap=False)      # a turned shape round a drum's axis: its heights are places along y

    # 1. skid of channel iron: two long ones, open to the outside, one across under every load
    with side(.15):
        k.beam((.24, .10, .08), (.24, 3.90, .08), .15, "U", wide=.07, edge=0); k.beam((1.76, 3.90, .08), (1.76, .10, .08), .15, "U", wide=.07, edge=0)
        for y, s in ((.075, 1), (3.925, -1)): k.beam((1 - s * .96, y, .08), (1 + s * .96, y, .08), .154, "U", wide=.07, edge=0)
        for y in (1.0, 2.0, 2.65, 2.95, 3.62): k.beam((.268, y, .08), (1.732, y, .08), .14, "U", wide=.07, edge=0)
        for x, r, ys in ((C, .352, (1.0, 2.95)), (W, .293, (1.0, 2.0))):
            for y in ys: k.casting([(-.25, .148), (.25, .148), (.25, .185)] + [(r * math.cos(math.radians(a)), H + r * math.sin(math.radians(a))) for a in (-35, -72, -108, -145)] + [(-.25, .185)], (x, y - .04, 0), (x, y + .04, 0), "cast_iron", up=Z, edge=0)

    # 2. the cold drum: jacket of black foam with zinc bands, painted flanges, a foam pad on each cover inside its bolts
    with side(1):
        k.lathe([(.36, .79), (.36, 3.21)], "dark", back=False, **along(C))
        for y in (1.25, 2.05, 2.75): k.lathe([(.3635, y - .022), (.3635, y + .022)], "zinc", back=False, **along(C))
        for f, n, step in ((lambda q: q, 24, [(.350, .178), (.350, .214), (.360, .214)]), (lambda q: [(r, 4 - y) for r, y in q[::-1]], N, [(.360, .178)])):
            k.lathe(f([(.33, .25), (.33, .745)]), "dark", back=False, **along(C)); k.lathe(f([(.32, .735), (.390, .735), (.390, .805), (.34, .805)]), "paint", back=False, **along(C, n))
            k.lathe(f([(.25, .178), *step, (.360, .256), (.32, .256)]), "paint", back=False, **along(C, n)); k.lathe(f([(0, .140), (.262, .140), (.268, .182)]), "dark", back=False, **along(C, n))
        for y, s in ((.139, -1), (3.861, 1)): k.box((.045, .014, .52), "zinc", at=(C, y, H - .26), bevel=0); k.box((.52, .008, .045), "zinc", at=(C, y, H - .0225), bevel=0)
        pipe_port("-x", 0, "cool in", "in", deep=.38); pipe_port("-x", 3, "cool out", "out", deep=.38)
    # 3. the warm drum: bare enamel
    with side(.05, HOT):
        k.lathe([(0, .178), (.312, .178), (.312, .214), (.324, .214), (.324, .256), (.27, .256)], "paint", back=False, **along(W, 24)); k.lathe([(.285, .250), (.285, .735), (.352, .735), (.352, .805), (.285, .805)], "paint", back=False, **along(W, 24)); k.lathe([(.300, .790), (.300, 2.195), (.352, 2.195), (.352, 2.265), (.285, 2.265), (.285, 2.744), (.320, 2.744), (.320, 2.822), (0, 2.822)], "paint", back=False, **along(W))
        pipe_port("+x", 2, "warm in", "in", deep=.42); pipe_port("+x", 0, "warm out", "out", deep=.42, mat="copper"); k.nameplate((W, .178, H), wide=.26)
    for x, r, ends in ((C, .309, ((.178, -Y, 8), (3.822, Y, 6))), (W, .280, ((.178, -Y, 8), (2.822, Y, 6)))):
        for y, d, n in ends: [k.bolt((x + r * math.cos((i + .5) * tau / n), y, H + r * math.sin((i + .5) * tau / n)), d, .012, frost=.2) for i in range(n)]

    # 4. the table over both drums: two beams on saddles, a post under the motor's end, two rails along
    with side(.15):
        k.beam((.36, 1.15, 1.07), (1.68, 1.15, 1.07), .10, "I", wide=.09, edge=0); k.beam((.36, 2.65, 1.07), (1.68, 2.65, 1.07), .10, "I", wide=.09, edge=0); k.beam((1.08, 2.65, .14), (1.08, 2.65, 1.026), .08, "O", up=Y, edge=0)
        for x, y, w, z in ((C, 1.15, .30, .93), (C, 2.65, .30, .93), (W, 1.15, .24, .88), (W, 2.65, .24, .88)): k.box((w, .12, 1.026 - z), "cast_iron", at=(x, y, z), bevel=0)
        for x, s in ((.82, 1), (1.18, -1)): k.beam((x, 1.90 - s * .92, 1.162), (x, 1.90 + s * .92, 1.162), .09, "U", wide=.05, edge=0)

    # 5. compressor: two cylinders grown together, three bolted joints round it, a bolted bearing cover before each rotor
    c, R = .12, .15
    def eight(e): q = R + e; end = math.acos(-c / q) - .035; return [(s * (c + q * math.cos(a)), s * q * math.sin(a)) for s in (1, -1) for a in [end * (i / 6 - 1) for i in range(13)]]      # each circle ends where they meet
    def ring(y0, y1, e, **q): k.casting(eight(e), (1, y1, A), (1, y0, A), "paint", up=Z, smooth=True, **q)
    with side(.10, .15):
        ring(1.14, 1.86, 0, edge=0); [ring(y, y + .045, .032, edge=e) for y, e in ((1.12, .005), (1.44, 0), (1.825, 0))]
        for s in (-1, 1): [k.bolt((1 + s * (c + .148 * math.cos(q)), 1.121, A + .148 * math.sin(q)), -Y, .012) for q in (-1.75, -.6, .6, 1.75)]
        for x in (1 - c, 1 + c): skin([(0, -.052), (.056, -.052), (.062, -.016), (.100, -.016), (.100, .004)], "paint", (x, 1.12, A), Y, 14); [k.bolt((x + .081 * math.cos(q), 1.1045, A + .081 * math.sin(q)), -Y, .011) for q in (.785, 2.356, 3.927, 5.498)]
        for y in (1.27, 1.72): k.box((.42, .08, .10), "paint", at=(1, y, 1.202), bevel=0)
        # lantern, motor
        m = 1 - c; skin([(.150, 1.862), (.150, 1.890), (0, 1.890)], "paint", (m, 0, A), Y)
        for a in (45, 135, 225, 315): d = Vector((math.cos(math.radians(a)), 0, math.sin(math.radians(a)))); k.bar(Vector((m, 1.88, A)) + d * .143, Vector((m, 2.16, A)) + d * .143, .055, .018, "paint", up=d, edge=0)
        skin([(0, 2.150), (.190, 2.150), (.190, 2.200), (.178, 2.205), (.178, 2.31), (.14, 2.31)], "paint", (m, 0, A), Y, 14); t = tau / 14
        k.extrude([(q * math.cos(i * t + e), q * math.sin(i * t + e)) for i in range(14) for q, e in ((.152, -t * .36), (.174, -t * .16), (.174, t * .16), (.152, t * .36))], (m, 2.305, A), (m, 2.615, A), "paint", up=Z, edge=0)
        skin([(.14, 2.61), (.178, 2.61), (.178, 2.72), (.150, 2.75), (0, 2.75)], "paint", (m, 0, A), Y, 14); skin([(.118, 2.735), (.118, 2.756), (0, 2.756)], "dark", (m, 0, A), Y, 12); k.box((.15, .15, .085), "paint", at=(m, 2.50, A + .150), bevel=0)
        k.box((.42, .44, .020), "paint", at=(1, 2.47, 1.202), bevel=0); [k.box((.055, .28, .13), "paint", at=(m + e * .115, 2.46, 1.215), bevel=0) for e in (-1, 1)]
        with k.moves("coupling", (m, 2.02, A), Y, motion.turn(200), bearing=.06):
            skin([(.045, 1.885), (.045, 1.975), (.108, 1.975), (.108, 2.065), (.045, 2.065), (.045, 2.155)], "trim", (m, 0, A), Y, 12)
            for i in range(4): a = i * tau / 4; k.box((.030, .110, .024), "steel", at=(m + .100 * math.cos(a), 2.02, A + .100 * math.sin(a)), rot=Matrix.Rotation(math.pi / 2 - a, 3, "Y"), bevel=0)

    # 6. suction: the thick pipe, white with frost, from the top of the cold drum into the top of the compressor
    y = 1.66
    with side(1):
        skin([(.125, 1.44), (.106, 1.575), (.142, 1.575), (.142, 1.625), (.06, 1.625)], "paint", (1, y, 0), Z, 12); skin([(.106, .96), (.106, 1.07), (.142, 1.07), (.142, 1.13), (.08, 1.13)], "paint", (C, y, 0), Z, 12)
        k.rod((1, y, 1.60), (1, y, 1.72), .068, "steel", n=11, bevel=0); tube([(1, y, 1.645), (1, y, 1.88), (C, y, 1.88), (C, y, 1.12)], .087, "lime", n=11, bend=.17, steps=3, rough=.012, gap=.16, rag=.011)
        icicles((.64, y, 1.80, .06), (.70, y - .02, 1.80, .13), (.77, y, 1.80, .08), (.84, y - .01, 1.80, .11), *((C + .134 * math.cos(q), y + .134 * math.sin(q), 1.075, h) for q, h in ((3.3, .06), (4.1, .085), (4.7, .05), (5.4, .07))))

    # 7. pressure: thin copper from the front end to the separator, over its top and down into the warm drum
    sx, sy = 1.52, 3.62
    with side(.05, HOT):
        k.lathe([(0, .150), (.19, .150), (.15, .19), (.22, .37), (.22, 1.46), (.252, 1.46), (.252, 1.53), (.22, 1.53), (.20, 1.65), (.12, 1.73), (0, 1.755)], "paint", at=(sx, sy, 0), n=16, cap=False); k.box((.50, .50, .014), "steel", at=(1.50, sy, .146), bevel=0)
        tube([(1.22, 1.31, A), (1.40, 1.31, A), (1.40, 3.48, A)], .038, "copper", n=10, bend=.10); disc((1.285, 1.31, A), X, .078, .05); disc((1.40, 3.39, A), Y, .078)
        tube([(sx, sy, 1.73), (sx, sy, 1.935), (sx, 1.72, 1.935), (sx, 1.72, .92)], .038, "copper", n=10, bend=.12); disc((sx, sy, 1.79), Z, .078); disc((sx, 1.72, .985), Z, .078); skin([(.055, .92), (.055, .98)], "paint", (sx, 1.72, 0), Z, 10)
        k.box((.046, .040, .82), "paint", at=(1.46, 2.65, 1.115), bevel=0); [k.box((.12, .030, .012), "steel", at=(x, 2.65, z), bevel=0) for x, z in ((1.41, A + .035), (1.51, 1.895))]
        for z in (.62, 1.0): k.rod((sx + .20, sy, z), (sx + .275, sy, z), .014, "brass", n=6, bevel=0)      # how high the oil stands
        k.rod((sx + .262, sy, .60), (sx + .262, sy, 1.02), .011, "glass", n=6, bevel=0); k.rod((sx + .262, sy, .62), (sx + .262, sy, .80), .0125, "brass", n=6, bevel=0)
        # oil: back from the foot of the separator to the rotors
        tube([(1.34, sy, .46), (1.275, sy, .46), (1.275, sy, 1.133), (1.275, 1.56, 1.133), (1.275, 1.56, 1.34), (1.23, 1.56, 1.34)], .012, "copper", n=5, bend=.04, steps=1)

    # 8. liquid: out below the warm drum, up between the drums, sight glass, expansion valve; behind it white with frost into the cold drum
    vy, vz = .92, 1.20
    with side(.05, .15): tube([(W, 1.50, .36), (W, 1.50, .25), (1.045, 1.50, .25), (1.045, vy, .25), (1.045, vy, vz), (.80, vy, vz)], .026, "copper", n=10, bend=.06, steps=1)
    with side(.4):
        turned = dict(at=(0, vy, vz), rot=onto(X), n=10, cap=False)
        k.lathe([(0, .905), (.040, .905), (.040, .985), (0, .985)], "brass", **turned)
        with k.face((.945, vy, vz), -Y): skin([(.050, 0), (.050, .058), (.038, .064), (.036, .050)], "brass", (0, 0, 0), Z, 12); skin([(.038, .054), (0, .054)], "glass", (0, 0, 0), Z, 12)
        k.lathe([(0, .665), (.042, .665), (.042, .690), (.030, .695), (.056, .725), (.056, .800), (.030, .830), (.042, .835), (.042, .860), (0, .860)], "brass", **turned)
        skin([(.028, 1.23), (.028, 1.305), (.080, 1.315), (.080, 1.340), (0, 1.355)], "brass", (.762, vy, 0), Z, 12)
        tube([(.762, vy, 1.35), (.762, vy, 1.42), (.650, 1.06, 1.47), (.615, y - .05, 1.47), (.615, y, 1.45)], .006, "copper", n=5, bend=.05, steps=1); k.rod((.615, y, 1.32), (.615, y, 1.46), .017, "copper", n=8, bevel=0)
    with side(1): k.rod((.675, vy, vz), (.59, vy, vz), .026, "steel", n=8, bevel=0); tube([(.640, vy, vz), (C, vy, vz), (C, vy, .97)], .046, "lime", n=9, bend=.08, rough=.008, gap=.09, rag=.012); skin([(.070, .98), (.070, 1.012), (.04, 1.018)], "paint", (C, vy, 0), Z, 10); icicles((.565, vy, vz - .045, .07), (.60, vy, vz - .04, .04))

    # 9. panel in front on the right: a post with the wire on top, two dials, blue-white for the cold side, cream for the warm one, the switch
    px, py = 1.93, .16
    with side(.15):
        k.beam((px, py - .04, .15), (px, py - .04, 1.845), .06, "O", up=Y, edge=0); k.box((.10, .10, .012), "paint", at=(px - .01, py - .04, 1.840), bevel=0); k.wire_port("power", (px - .01, py - .04, 1.851))
        k.box((.56, .035, .42), "paint", at=(1.695, .080, 1.12), bevel=.008); k.box((.52, .012, .38), "slate", at=(1.695, .060, 1.14), bevel=0); k.box((.40, .05, .28), "paint", at=(1.66, .116, 1.19), bevel=0)
        def dial(x, z, r, face, name, run):
            """The kit's gauge with a coloured face."""
            with k.face((x, .054, z), -Y):
                skin([(r, -.004), (r, .018), (r * .86, .024), (r * .84, .012)], "brass", (0, 0, 0), Z, 16); skin([(r * .86, .0145), (0, .0145)], face, (0, 0, 0), Z, 16)
                for i in range(7): a = math.pi * (1.25 - i * 1.5 / 6); u, v = math.cos(a), math.sin(a); k.add([(u * q * r - v * b * r, v * q * r + u * b * r, .0166) for q, b in ((.56, -.05), (.76, -.05), (.76, .05), (.56, .05))], [[0, 1, 2, 3]], "dark", tone=.5, back=False)
                with k.moves(name, (0, 0, .0155), Z, motion.setting(0, -270, run=run), bearing=r): q = math.radians(135); k.box((r * .08, r * .80, .005), "dark", at=(-math.sin(q) * r * .26, math.cos(q) * r * .26, .0155), rot=Matrix.Rotation(q, 3, "Z"), bevel=0)
        dial(1.565, 1.37, .098, "paint", "cold_pressure", .28); dial(1.825, 1.37, .098, "trim", "warm_pressure", .72)
        disc((1.695, .052, 1.205), Y, .042, .014, "brass")
        with k.moves("main_switch", (1.695, .045, 1.205), Y, motion.setting(0, 60, run=1), bearing=.03): k.rod((1.695, .050, 1.205), (1.695, .022, 1.205), .015, "steel", n=8, bevel=0); k.box((.030, .014, .115), "timber", at=(1.695, .020, 1.165), rot=Matrix.Rotation(math.radians(-30), 3, "Y"), bevel=0)
        # a tray from the panel to the table; in it the wire in its steel pipe, which goes on along the beam and the rail to the motor's box, on its flank the thin pipes to the two dials
        k.beam((1.60, .092, 1.138), (1.60, 1.13, 1.138), .09, "U", wide=.04, up=X, edge=0)
        for at, size in (((1.593, .42, 1.113), (.118, .022, .052)), ((1.593, .82, 1.113), (.118, .022, .052)), ((1.42, 1.16, 1.118), (.022, .044, .036)), ((1.245, 1.70, 1.119), (.094, .022, .036)), ((1.245, 2.20, 1.119), (.094, .022, .036))): k.box(size, "steel", at=at, bevel=0)
        tube([(1.622, .116, 1.21), (1.622, .116, 1.139), (1.622, 1.16, 1.139), (1.2225, 1.16, 1.139), (1.2225, 2.50, 1.139), (1.2225, 2.50, 1.60), (m + .07, 2.50, 1.60)], .012, "steel", n=5, bend=.05, steps=1)
        for path in ([(1.549, .110, 1.21), (1.549, .110, 1.130), (1.549, 1.06, 1.130), (1.549, 1.06, .925)], [(1.549, .128, 1.21), (1.549, .128, 1.146), (1.549, 1.0985, 1.146), (1.549, 1.0985, 1.075), (.70, 1.0985, 1.075), (.70, 1.0985, .945)]): tube(path, .006, "copper", n=5, bend=.03, steps=1)
    k.hand("switch", (1.695, 0, 1.205))

    # 10. a thermometer over each outlet, its foot in the water box: the machine cools on the left and warms on the right
    def thermometer(x, y, z, up, frost, heat):
        """up: how high it has risen, 0 to 1."""
        with side(frost, heat), k.face((x, y, z), -Y):
            k.rod((0, -.06, 0), (0, .075, 0), .017, "brass", n=8, bevel=0); k.extrude([(-.045, .07), (.045, .07), (.045, .365), (.022, .392), (-.022, .392), (-.045, .365)], (0, 0, -.013), (0, 0, .013), "brass", up=Y, edge=0); sheet = lambda w, a, b, d, mat, x=0: k.add([(x - w / 2, a, d), (x + w / 2, a, d), (x + w / 2, b, d), (x - w / 2, b, d)], [[0, 1, 2, 3]], mat, tone=.5, back=False)
            sheet(.070, .082, .358, .0145, "porcelain"); sheet(.016, .110, .120 + .215 * up, .0170, "copper"); skin([(.016, .0170), (0, .0170)], "copper", (0, .108, 0), Z, 8); [sheet(.012, q - .002, q + .002, .0160, "dark", .023) for q in (.120, .174, .228, .281, .335)]
    thermometer(.26, .69, .88, .18, .3, 0); thermometer(1.385, .42, .895, .82, .05, HOT)

    # 11. collision: one box, a person walks round it
    k.collide((0, 0, 0), (2, 4, 1.95))
    return k
