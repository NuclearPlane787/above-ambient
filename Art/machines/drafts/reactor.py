"""Stirred reactor with a jacket, 3 x 3 x 4 m, 4.5 cubic metres, up to 6 bar; its motor stands .55 m above the cells. How the real one works, one batch after the other:
1. Two liquids come in at the back, each through a cock of its own, climb behind the frame and enter the head through two nozzles. A powder or a catalyst goes in by hand through the steel funnel. Then its valve and both cocks are shut, for from now on there is pressure.
2. The motor on the head turns the stirrer, by the gears in the flat case down to 60 turns a minute. Between the legs of the stool one sees the shaft with its coupling, and the stuffing box where it goes through the head without letting the pressure out.
3. Water or steam runs through the half pipe that is wound round shell and bottom, in below on the right, out above on the left. First it brings the heat that starts the reaction; then the reaction gives off heat of its own, and the water carries it away. Without it the batch would run hotter and hotter: the gauge tells, and the safety valve opens before the shell gives way.
4. After some hours the valve under the bottom is opened with its long spindle, and the product runs out to the front. The manhole in front is for cleaning; its lid hangs on an arm and swings aside.
Four brackets on the shell stand on two beams of the frame, as such vessels hang in the floor of a chemical works: people work above at the head and below at the drain, so the platform lies a quarter of a metre under the joint of the head.
Why this size: 4.5 cubic metres, three quarters full, make 3 to 4 t in one batch, one or two batches a shift. Such a vessel is hardly taller than wide, so that one stirrer reaches everything: 1.8 m across, a shell of 1.26 m, two dished ends of .38 m.
It is not larger because of the heat: the 7 square metres of wall under the half pipe carry off 100 to 150 kW, and in a larger one the content grows faster than the wall.
Height: 1.15 m under it for valve and drain, 2.0 m vessel, .6 m stool, .8 m gears and motor: 4.55 m. Width: 2.0 m over the rim and half a metre on each side for beams and pipes. Depth: 2.0 m, and .7 m of platform to stand on in front of it."""
CELLS, FAMILY, TRIANGLES = (3, 3, 4), "chem", 10000
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

X, Y, Z, tau = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau
CX, CY, R, LOW, TOP, DISH, DECK, N = 1.5, 1.95, .90, 1.53, 2.79, .38, 2.55, 24      # the vessel's axis, radius, where its shell begins and ends, how deep its ends are dished; the floor of the platform; sides of round shapes

def build(k):
    rad, warm = math.radians, dict(heat=.14, frost=.5)
    def place(a, r, z): return Vector((CX + math.cos(rad(a)) * r, CY + math.sin(rad(a)) * r, z))                       # a in degrees, 270 is the front
    def plain(size, mat, at, **q): k.box(size, mat, at=at, bevel=0, **q)
    def rod(a, b, r, mat="steel", n=6, **q): k.rod(a, b, r, mat, n=n, bevel=0, **q)
    def nut(x, y, z): plain((.034, .034, .020), "steel", (x, y, z - .001))
    def turned(x, y, profile, mat, n=12, **q): k.lathe([(0, profile[0][1])] + profile + [(0, profile[-1][1])], mat, at=(x, y, 0), n=n, cap=False, **q)
    def tube(path, r, mat="paint", n=10, bend=0, **o):                                                                          # k.pipe takes four steps for a bend, and without bends it pinches the shorter side of a corner. Here three steps, or a clean mitre; bends of 90 degrees only
        P = [Vector(p) for p in path]; L = [P[0]]
        for a, b, c in zip(P, P[1:], P[2:]): u, w = (a - b).normalized(), (c - b).normalized(); s = min(bend, (a - b).length * .45, (c - b).length * .45); L += [b + (u + w - w * math.cos(t) - u * math.sin(t)) * s for t in (0, tau / 12, tau / 6, tau / 4)] if bend else [b]
        L.append(P[-1]); D = [(q - p).normalized() for p, q in zip(L, L[1:])]; x = D[0].orthogonal().normalized(); y = D[0].cross(x); cut = [L[0] + (x * math.cos(i * tau / n) + y * math.sin(i * tau / n)) * r for i in range(n)]; vs = cut[:]
        for p, d, e in zip(L[1:], D, D[1:] + D[-1:]): cut = [v + d * ((p - v).dot(d + e) / d.dot(d + e)) for v in cut]; vs += cut
        k.add(vs, [[i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j] for i in range(len(L) - 1) for j in range(n)] + [list(range(n))[::-1], [(len(L) - 1) * n + j for j in range(n)]], mat, smooth=True, **o)
    def sheet(pts, a, b, mat="paint", up=Z):                                                                                    # a plate with this outline, whichever way round it is given
        s = sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(pts, pts[1:] + pts[:1])); k.extrude(pts if s > 0 else pts[::-1], a, b, mat, up=up, edge=0)
    def pipe_end(side, cell, name, way, deep=.16):                                                                              # k.pipe_port, also with plain=True, costs more than twice as much: five of those are half a draft. The finished machine takes the kit's
        with k.on(side, cell + .5):
            with k.place((0, 0, .5), rot=onto(-Y)):                                                                             # z points out of the machine
                k.lathe([(.109, 0), (.121, -.032), (.2025, -.028), (.2025, 0)], "trim", n=18, closed=True); k.lathe([(0, -deep), (.123, -deep), (.123, -.028)], "paint", n=14, cap=False, back=False); k.lathe([(.110, -.002), (.110, -.09), (0, -.09)], "dark", n=12, cap=False, back=False)
                for i in range(6): a = (i + .5) * tau / 6; plain((.034, .034, .020), "steel", (math.cos(a) * .165, math.sin(a) * .165, -.048), rot=Matrix.Rotation(a, 3, "Z"))
            plain((.05, .05, .36), "paint", (0, .10, .018)); plain((.13, .13, .022), "cast_iron", (0, .10, 0)); plain((.16, .07, .03), "paint", (0, .10, .355)); plain((.13, .125, .010), "paint", (0, .10, .622)); k.arrow((0, .10, .632), way, .11); k.port("pipe", name, (0, 0, .5), "-y", way=way)
    # 1. slab and frame: four posts, two beams that carry the brackets, one across the front, one low across the back
    k.box((2.52, 2.40, .10), "concrete", at=(1.5, 1.42, 0))
    for x in (.40, 2.60):
        s = 1 if x > CX else -1
        for y in (.34, 2.45): plain((.27, .27, .03), "cast_iron", (x, y, .095)); [nut(x + e * .10, y + e * .10, .125) for e in (-1, 1)]; k.beam((x, y, .12), (x, y, 2.275), .16, "I", wide=.14, up=Y, edge=0)
        k.beam((x, .24, 2.36), (x, 2.62, 2.36), .18, "I", wide=.14, edge=0); sheet([(-s * (CX - .47), 2.28), (-s * (CX - .80), 2.28), (-s * (CX - .47), 1.95)], (CX, .333, 0), (CX, .347, 0))
    k.beam((.465, .34, 2.36), (2.535, .34, 2.36), .17, "I", wide=.12, edge=0); k.beam((.44, 2.45, .90), (2.56, 2.45, .90), .15, "I", wide=.12, edge=0)
    # 2. vessel: bottom, shell, the joint of the head, head; clamps all round the joint; four brackets that stand on the beams
    low = [(R * math.sin(t), LOW - DISH * math.cos(t)) for t in (0, .6157, 1.0, 1.32, math.pi / 2)]
    k.lathe(low + [(R, 2.735), (.985, 2.735), (.985, 2.782), (.966, 2.79), (.985, 2.798), (.985, 2.845)] + [(R * math.sin(t), TOP + DISH * math.cos(t)) for t in (1.42, 1.15, .78, 0)], "paint", at=(CX, CY, 0), n=N, a0=rad(210), a1=rad(570), cap=False, **warm)
    for i in range(20): a = (i + .5) * 18; plain((.075, .060, .155), "cast_iron", place(a, .975, 2.7125), rot=Matrix.Rotation(rad(a), 3, "Z"))
    for s in (-1, 1):
        for y in (CY - .40, CY + .40):
            plain((.44, .24, .022), "paint", (CX + s * .99, y, 2.449)); nut(CX + s * 1.14, y, 2.471)
            for e in (-.08, .08): sheet([(-s * .70, 2.46), (-s * 1.19, 2.46), (-s * 1.19, 2.50), (-s * .70, 2.73)], (CX, y + e - .008, 0), (CX, y + e + .008, 0))
    # 3. jacket: half a pipe, wound round bottom and shell from 300 degrees below, where its inlet is, to 210 degrees above. It begins 12 degrees before the inlet and slopes into the bottom there, so that the inlet meets a whole pipe
    line = low[1:] + [(R, 2.35)]; far = [0]; [far.append(far[-1] + math.hypot(q[0] - p[0], q[1] - p[1])) for p, q in zip(line, line[1:])]; steps = round(6.75 * N); turns = (-1.25, -.8, *range(steps + 1)); vs = []
    for i in turns:
        d = far[-1] * max(i, 0) / steps; full = i > -1; j = max(n for n in range(len(line) - 1) if far[n] <= d + 1e-9); f = (d - far[j]) / (far[j + 1] - far[j]); r, z = (line[j][c] + (line[j + 1][c] - line[j][c]) * f for c in (0, 1)); n = Vector((r / R ** 2, max(-1, min(0, z - LOW)) / DISH ** 2)).normalized(); a = 300 + 360 * i / N; o = place(a, 1, 0) - place(a, 0, 0)
        for u, v in ((-.072, -.019), (-.0402, .0284), (0, .042), (.0402, .0284), (.072, -.019)): v = v if full else -.024; vs.append(place(a, r, z) + (o * n.x + Z * n.y) * v + (o * -n.y + Z * n.x) * u)
    k.add(vs, [[5 * i + j, 5 * i + 5 + j, 5 * i + 6 + j, 5 * i + 1 + j] for i in range(len(turns) - 1) for j in range(4)] + [[len(vs) - 5 + j for j in range(5)]], "steel", smooth=True, back=False, heat=lambda p: .05 + .19 * max(0, min(1, p.z - 1.2)), frost=.4)
    # 4. ports and pipes: what becomes the product runs in olive, the water of the jacket in bare steel
    for s, cell, name in ((1, 0, "feed a"), (-1, 2, "feed b")):
        x, u = CX + s, CX + s * .50; pipe_end("+y", cell, name, "in"); tube([(x, 2.85, .5), (x, 2.70, .5), (x, 2.70, 3.46), (u, 2.38, 3.46), (u, 2.38, 2.96)], .055, bend=.13)
        rod((x, 2.615, 1.10), (x, 2.795, 1.10), .080, "cast_iron", n=10); rod((x, 2.79, 1.10), (x, 2.832, 1.10), .028); k.bar((x + s * .03, 2.822, 1.10), (x - s * .17, 2.822, 1.10), .036, .014, "steel", up=Y, edge=0); rod((x - s * .15, 2.822, 1.10), (x - s * .27, 2.822, 1.10), .019, "timber")      # its cock, shut: the lever lies across the pipe
        rod((u, 2.38, 3.15), (u, 2.38, 3.187), .105, "paint", n=10); rod((u, 2.38, 3.185), (u, 2.38, 3.215), .092, "paint", n=10); plain((.16, .10, .05), "cast_iron", (CX + s * 1.03, 2.66, 2.33)); plain((.05, .16, .04), "cast_iron", (CX + s * 1.035, 2.60, 1.45))
    pipe_end("+x", 1, "jacket in", "in"); tube([(2.85, 1.5, .5), (1.76, 1.5, .5), (1.76, 1.5, 1.09)], .055, "steel", bend=.13); rod((1.76, 1.5, 1.12), (1.76, 1.5, 1.25), .046, "steel", n=10); rod((1.76, 1.5, 1.07), (1.76, 1.5, 1.102), .100, "steel", n=12); rod((1.76, 1.5, 1.10), (1.76, 1.5, 1.13), .088, "steel", n=10)
    pipe_end("-x", 1, "jacket out", "out"); tube([(.613, 1.5, 2.42), (.613, 1.5, 2.15), (.25, 1.5, 2.15), (.25, 1.5, .5), (.15, 1.5, .5)], .055, "steel", bend=.13); rod((.75, 1.52, 2.35), (.613, 1.5, 2.35), .050, "steel", n=10); plain((.05, .05, .08), "cast_iron", (.40, 1.5, 2.195))
    pipe_end("-y", 1, "product", "out"); tube([(CX, CY, .78), (CX, CY, .5), (CX, .15, .5)], .06, bend=.2)
    for x, y, h in ((2.30, 1.5, .355), (CX, 1.0, .345)): plain((.05, .05, h), "paint", (x, y, .098)); plain((.14, .14, .02), "cast_iron", (x, y, .098))
    # 5. bottom valve: its spindle comes forward, so that nobody has to creep under the vessel
    turned(CX, CY, [(.075, 1.17), (.075, 1.07), (.125, 1.07), (.125, 1.01), (.075, .99), (.108, .94), (.108, .87), (.075, .82), (.125, .80), (.125, .75)][::-1], "cast_iron", n=10)
    rod((CX, 1.90, .905), (CX, 1.75, .905), .065, "cast_iron", n=8); rod((CX, 1.79, .905), (CX, 1.742, .905), .092, "cast_iron", n=10); [k.bar((CX + e * .055, 1.76, .905), (CX + e * .03, 1.40, .905), .035, .014, "cast_iron", up=X, edge=0) for e in (-1, 1)]; plain((.10, .03, .045), "cast_iron", (CX, 1.395, .8825)); rod((CX, 1.76, .905), (CX, 1.275, .905), .014)
    with k.moves("bottom_valve", (CX, 1.29, .905), -Y, motion.setting(0, 720), bearing=.05), k.face((CX, 1.29, .905), -Y):
        k.lathe([(.15 + .02 * math.cos(i * tau / 5), .02 * math.sin(i * tau / 5)) for i in range(5)], "trim", n=14, closed=True); plain((.30, .026, .014), "trim", (0, 0, -.007)); plain((.026, .30, .010), "trim", (0, 0, -.005)); rod((0, 0, -.03), (0, 0, .022), .026, "trim", n=8)
    k.hand("bottom valve", (CX, 1.27, .905))
    # 6. on the head: manhole with its lid on an arm, funnel with its valve, gauge, safety valve
    turned(1.76, 1.39, [(.23, 2.88), (.23, 3.205), (.285, 3.205), (.285, 3.238), (.272, 3.24), (.272, 3.275), (.19, 3.305)], "paint", n=16, **warm); [nut(1.76 + math.cos(rad(a)) * .252, 1.39 + math.sin(rad(a)) * .252, 3.277) for a in range(0, 360, 45)]
    rod((2.09, 1.47, 2.85), (2.09, 1.47, 3.47), .022, "paint"); k.bar((2.11, 1.475, 3.47), (1.74, 1.385, 3.47), .045, .025, edge=0); rod((1.76, 1.39, 3.30), (1.76, 1.39, 3.50), .014)
    turned(1.0, 1.47, [(.06, 2.95), (.06, 3.17), (.11, 3.17), (.11, 3.20), (.055, 3.205), (.085, 3.25), (.085, 3.31), (.055, 3.355), (.11, 3.36), (.11, 3.39)], "cast_iron", n=10); k.lathe([(0, 3.38), (.055, 3.38), (.055, 3.47), (.24, 3.70), (.25, 3.72), (.225, 3.72), (.045, 3.50), (0, 3.50)], "steel", at=(1.0, 1.47, 0), n=14, cap=False)
    rod((1.0, 1.42, 3.28), (1.0, 1.355, 3.28), .02); k.bar((1.0, 1.36, 3.28), (.74, 1.36, 3.33), .030, .012, "steel", up=Y, edge=0); rod((.765, 1.36, 3.325), (.655, 1.36, 3.346), .019, "timber"); k.hand("charge", (1.0, 1.25, 3.70))
    tube([(2.02, 1.76, 3.0), (2.02, 1.76, 3.73), (2.02, 1.68, 3.75)], .013, "copper", n=6)
    with k.face((2.02, 1.68, 3.75), -Y):                                                                                # the gauge: its needle stands left while there is no pressure
        k.lathe([(0, -.03), (.09, -.03), (.09, .020), (.077, .020), (.075, .010)], "brass", n=16, cap=False, back=False); k.lathe([(.076, .010), (0, .010)], "porcelain", n=16, cap=False, back=False)
        for i in range(7): c, s = math.cos(rad(225 - 45 * i)), math.sin(rad(225 - 45 * i)); k.add([(c * a - s * b, s * a + c * b, .0118) for a, b in ((.048, -.003), (.066, -.003), (.066, .003), (.048, .003))], [[0, 1, 2, 3]], "dark", back=False)
        with k.moves("pressure", (0, 0, .013), Z, motion.setting(0, -270), bearing=.09): plain((.066, .007, .004), "dark", (-.0205, -.0205, .013), rot=Matrix.Rotation(rad(225), 3, "Z"))
    turned(2.05, 2.14, [(.065, 3.0), (.065, 3.09), (.035, 3.10), (.035, 3.13), (.055, 3.16), (.055, 3.22), (.02, 3.24), (.012, 3.27)], "brass", n=10); k.bar((1.99, 2.14, 3.27), (2.36, 2.14, 3.27), .022, .014, "steel", up=Y, edge=0); k.bar((2.0, 2.14, 3.15), (2.0, 2.14, 3.29), .022, .018, "steel", up=Y, edge=0); rod((2.31, 2.115, 3.25), (2.31, 2.165, 3.25), .055, "cast_iron", n=9)
    # 7. stool with stuffing box, shaft and coupling; the gear case; the motor stands upright on its far end
    turned(CX, CY, [(.31, 3.10), (.31, 3.185), (.12, 3.20), (.09, 3.32)], "paint", n=16); rod((CX, CY, 3.31), (CX, CY, 3.36), .072, "brass", n=10)
    for a in (90, 210, 330): o = place(a, 1, 0) - place(a, 0, 0); k.bar(place(a, .265, 3.18), place(a, .215, 3.76), .085, .045, up=o, edge=0)
    rod((CX, CY, 3.75), (CX, CY, 3.785), .27, "paint", n=16)
    with k.moves("stirrer", (CX, CY, 3.5), Z, motion.turn(60)):
        rod((CX, CY, 3.33), (CX, CY, 3.77), .038, n=10); k.lathe([(0, 3.47), (.13, 3.47), (.13, 3.517), (.112, 3.522), (.13, 3.527), (.13, 3.574), (0, 3.574)], "cast_iron", at=(CX, CY, 0), n=14, cap=False)
        for b in (0, 90, 180, 270): plain((.034, .034, .136), "steel", (CX + math.cos(rad(b)) * .095, CY + math.sin(rad(b)) * .095, 3.454))
    case = lambda g: [(.47 + g, -.12 - g), (.47 + g, .12 + g), (.38 + g, .21 + g)] + [(-.03 + math.cos(rad(a)) * (.25 + g), math.sin(rad(a)) * (.25 + g)) for a in range(75, 286, 35)] + [(.38 + g, -.21 - g)]
    k.extrude(case(0), (CX, CY, 3.78), (CX, CY, 3.91), "paint", edge=0, smooth=True); k.extrude(case(.022), (CX, CY, 3.905), (CX, CY, 3.935), "paint", edge=0, smooth=True); k.casting(case(-.01), (CX, CY, 3.93), (CX, CY, 4.02), edge=.02, smooth=True)
    turned(1.44, CY, [(.075, 4.0), (.075, 4.04), (.04, 4.06)], "cast_iron", n=12); [nut(CX + x, CY + y, 3.935) for x, y in ((.44, -.155), (.44, .155), (-.12, -.232), (-.12, .232))]
    m, r = Vector((1.77, CY, 4.09)), .165; rod(m - Z * .08, m, .20, "cast_iron", n=16)
    k.add([m + Vector((q * math.cos((i + e) * tau / 14), q * math.sin((i + e) * tau / 14), z)) for z in (-.005, .36) for i in range(14) for q, e in ((r * .90, -.34), (r, -.18), (r, .18), (r * .90, .34))], [[i, (i + 1) % 56, 56 + (i + 1) % 56, 56 + i] for i in range(56)], "paint", back=False, heat=.15); k.lathe([(0, .355), (r * 1.02, .355), (r * 1.02, .40), (r * .82, .455), (0, .465)], "paint", at=m, n=16, cap=False, heat=.15); plain((.09, .15, .16), "paint", m + Vector((-.185, 0, .09)))
    # 8. platform, railing, ladder
    f = DECK - .01
    for size, at in (((2.90, .03, .10), (1.5, .235, DECK - .10)), ((2.90, .03, .10), (1.5, .915, DECK - .10)), ((.03, .65, .10), (.065, .575, DECK - .10)), ((.03, .65, .10), (2.935, .575, DECK - .10))): plain(size, "paint", at)
    for i in range(3): plain((2.846, .208, .022), "steel", (1.5, .361 + i * .214, DECK - .026))
    for pts in ([(2.22, .24), (1.15, .24), (.07, .24), (.07, .91), (.90, .91)], [(2.68, .24), (2.93, .24), (2.93, .91), (2.10, .91)]):
        [rod((x, y, f), (x, y, f + 1.05), .019, "paint") for x, y in pts]; [tube([(x, y, f + h) for x, y in pts], r, n=6) for h, r in ((1.06, .022), (.55, .015))]
    for x in (2.25, 2.65): k.bar((x, .065, 0), (x, .065, DECK + 1.0), .055, .014, up=X, edge=0); [plain((.03, .19, .035), "paint", (x, .16, z)) for z in (2.47, 3.45)]
    [rod((2.25, .065, .28 * i + .19), (2.65, .065, .28 * i + .19), .013) for i in range(9)]
    # 9. starter and nameplate on the left post; the wire comes in beside it; a steel pipe takes it on to the motor: behind the starter into the hollow of the post, along the beam, between two clamps over the joint, over the head, up beside a leg of the stool, over the gear case. Clips hold it all the way
    k.bar((.40, .254, 1.05), (.40, .254, 1.74), .30, .014, "cast_iron", up=-Y, edge=0); k.nameplate((.40, .247, 1.64)); plain((.22, .11, .32), "cast_iron", (.40, .195, 1.10)); plain((.24, .022, .34), "paint", (.40, .137, 1.09)); rod((.40, .13, 1.24), (.40, .092, 1.24), .034, "cast_iron", n=8); k.bar((.40, .106, 1.24), (.455, .106, 1.36), .026, .012, "steel", up=-Y, edge=0); rod((.45, .112, 1.35), (.45, .035, 1.35), .016, "timber"); k.hand("switch", (.45, .03, 1.35))
    plain((.245, .12, .014), "paint", (.2725, .34, 1.92)); k.wire_port("power", (.21, .34, 1.932)); tube([(.21, .34, 1.925), (.21, .34, 1.30), (.21, .20, 1.26), (.30, .20, 1.26)], .012, "steel", n=6)
    up = place(210, .325, 0); wire = [Vector(p) for p in ((.379, .24, 1.30), (.379, .34, 1.30), (.379, .34, 2.30), (.379, 1.70, 2.30), (.379, 1.70, 2.90), (.707, 1.734, 2.9595), (.898, 1.754, 3.0735), (up.x, up.y, 3.126), (up.x, up.y, 4.032), (1.556, 1.885, 4.032), (1.556, 1.885, 4.19))]; tube(wire, .012, "steel", n=6)
    for i, f, out in ((1, .30, X), (2, .25, X), (2, .75, X), (5, .5, Z), (6, .55, Z), (8, .5, Z)): a, b = wire[i], wire[i + 1]; plain((.062, .034, .026), "cast_iron", a.lerp(b, f), rot=onto(b - a, out))
    for z, w in ((3.32, .08), (3.66, .11)): plain((w, .036, .024), "cast_iron", place(210, .345 - w / 2, z), rot=Matrix.Rotation(rad(210), 3, "Z"))
    # 10. collision: below, platform, vessel, stool and motor
    k.collide((0, 0, 0), (3, 3, 1.9)); k.collide((.05, .22, 2.45), (2.95, .95, DECK)); k.collide((.33, .95, 1.9), (2.67, 2.95, 3.32)); k.collide((.74, 1.2, 3.32), (2.3, 2.4, 3.75)); k.collide((1.2, 1.68, 3.75), (1.99, 2.2, 4.56))
    return k
