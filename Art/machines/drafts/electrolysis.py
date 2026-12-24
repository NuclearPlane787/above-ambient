"""Aluminium pot (Hall-Heroult cell), 3 x 8 x 4 m: 50,000 A at 5 V, 250 kW, make about 15 kg of aluminium an hour out of 29 kg of alumina and 7 kg of carbon.
1. The current comes in at the left edge, climbs four bent bars, whose bow gives when the bridge moves, to the two pairs of bars under the bridge, and goes down the 16 rods into the carbon anodes. Clamps hold the rods to the bars.
2. The anodes hang in molten salt of 960 C with alumina dissolved in it. The metal settles on the carbon floor of the trough; the oxygen burns the anodes away from below. Each is of another age, so their rods stand at different heights.
3. Eight steel bars in the carbon floor lead the current out through the right wall; from each a strap goes down to four bars, which lie one on the other and grow longer from top to bottom, since there is more current to carry the nearer it comes to the way out at the right edge. Pots that stand side by side join there: out of one is into the next, same place, same height, same four bars; a cell or more of room between them is for the belt with the anodes and for the ladder.
4. Alumina comes in at the back; a screw in the upright pipe and one along the top bring it to the two hoppers. Every few seconds a chisel on an air cylinder breaks the frozen crust between the anodes, and a pipe drops alumina into the hole.
5. As the anodes burn away, the screws on the four posts let the bridge down. A fresh anode comes in at the back on the left; the hoist on its travelling arm lifts it over the edge of the trough and carries it, turned a quarter, along the left row to its place, once the covers are folded down; on the right they are lifted off and laid on the last one.
6. The pipe on top moves with the bridge; it sucks the fumes from under it and leads them through a sliding sleeve down to the port at the back. Once a day somebody opens the tapping hole: the metal runs out through a brick runner into moulds; their chain carries them up while they harden and drops the ingots on the port in front.
Why this size: 1 A for each cm2 of anode makes 5.4 m2, 16 blocks of .70 x .48 m, two rows of eight 4.2 m long. With .2 m of crust and lining round them the trough is 2.3 x 5.2 m; its ribs, the covers and the bars beside it fill 3 m of width.
Tapping and casting take 1.6 m in front, the two ways in and the pipe out 1.1 m at the back: 8 m. Height: 4 m instead of 3, since an anode with its rod is 1.9 m tall and has to be lifted over the edge, 1.06 m up; the bridge itself ends at 2.5 m, the fume pipe at 3.2 m.
Open: the hoist reaches only the left row. For the right one the fume pipe, the alumina and the platform would have to leave the way round the back, or the anodes come in on both sides."""
CELLS, FAMILY = (3, 8, 4), "chem"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

X, Y, Z, tau = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau
CX, A0, PITCH, LOW = 1.40, 2.13, .53, .205                                 # middle of the pot; where the anodes begin; from one to the next; how high the current bars lie, in and out
TOPS = ((1.40, 1.24, 1.35, 1.18, 1.42, 1.29, 1.21, 1.37), (1.20, 1.37, 1.26, 1.41, 1.17, 1.33, 1.39, 1.24))      # how high each block still stands, left row and right row

def build(k):
    rnd = k.dice("electrolysis").uniform
    def plain(size, mat, at, **q): k.box(size, mat, at=at, bevel=0, **q)
    def slab(x0, x1, y0, y1, z0, z1, mat, **q): k.box((x1 - x0, y1 - y0, z1 - z0), mat, at=((x0 + x1) / 2, (y0 + y1) / 2, z0), **{"bevel": 0, **q})
    def rod(a, b, r, mat, n=6, **q): k.rod(a, b, r, mat, n=n, bevel=0, **q)
    def motor(at, axis, r, long):                                              # a small motor: ribs, two end shields, the box its wire goes to
        with k.face(at, axis): k.extrude([(r * (1 if i % 2 else .86) * math.cos(i * tau / 16), r * (1 if i % 2 else .86) * math.sin(i * tau / 16)) for i in range(16)], (0, 0, .035), (0, 0, long - .035), "paint", up=Y, edge=0); rod((0, 0, -.004), (0, 0, long), r * .74, "cast_iron", 8); plain((r * .9, r * .5, long * .42), "paint", (0, r * 1.05, long * .30))
    frames, ribs = ((1.80, .17, 2.63), (7.09, .93, 1.87)), [1.80 + .6125 * i for i in range(1, 9)]           # the end frames: y, and x of their two posts; the one at the back is narrow, so that a fresh anode passes on its left
    # 1. trough: a steel shell on cross beams, upright ribs, a deck plate round its edge, inside it firebrick and carbon
    slab(.24, 2.56, 1.65, 6.85, .20, .985, "paint", heat=.2); [slab(.12, 2.68, y - .06, y + .06, 0, .205, "cast_iron") for y in (1.80, *ribs)]
    for s, x in ((-1, .18), (1, 2.62)): [k.beam((x, y, .20), (x, y, 1.035), .125, "T", "paint", wide=.10, up=X * s, edge=0, heat=.15) for y in ribs]
    for y, s, xs in ((1.59, -1, (.78, 1.46, 2.05)), (6.91, 1, (.75, 1.40, 2.05))): [k.beam((x, y, 0), (x, y, 1.035), .125, "T", "paint", wide=.10, up=Y * s, edge=0, heat=.15) for x in xs]
    for out, top, bot, mat, h, w in (((.10, 2.70, 1.51, 6.99), 1.06, 1.03, "paint", .15, ((.36, 2.44), (1.77, 6.73))), ((.35, 2.45, 1.76, 6.74), 1.046, .95, "firebrick", .3, ((.41, 2.39), (1.82, 6.68))), ((.405, 2.395, 1.815, 6.685), 1.034, .95, "scale", .4, ((.47, 2.33), (1.88, 6.62)))):
        (x0, x1, y0, y1), ((a, b), (c, d)) = out, w; slab(x0, a, y0, y1, bot, top, mat, heat=h); slab(b, x1, y0, y1, bot, top, mat, heat=h); slab(a, b, y0, c, bot, top, mat, heat=h); slab(a, b, d, y1, bot, top, mat, heat=h)
    # 2. crust: plates of frozen salt, between them one sees the melt
    k.add([(.46, 1.87, 1.0), (2.34, 1.87, 1.0), (2.34, 6.63, 1.0), (.46, 6.63, 1.0)], [[0, 1, 2, 3]], "dark", heat=.95, frost=0, loose=True, back=False)
    def crust(x0, x1, y0, y1, nx, ny, z, gap=.011, edge=.0):
        lean, wide = [rnd(-.42, .42) for _ in range(ny + 1)], [rnd(-.42, .42) for _ in range(nx + 1)]
        P = {(i, j): Vector((x0 + (x1 - x0) * (i + (wide[i] if 0 < i < nx else 0)) / nx + (rnd(-.05, .05) if 0 < i < nx else rnd(0, edge) * (1 if i == 0 else -1)), y0 + (y1 - y0) * (j + (lean[j] if 0 < j < ny else 0)) / ny + (rnd(-.055, .055) if 0 < j < ny else 0), 0)) for i in range(nx + 1) for j in range(ny + 1)}
        for i in range(nx):
            for j in range(ny):
                q = [P[i, j], P[i + 1, j], P[i + 1, j + 1], P[i, j + 1]]; c = sum(q, Vector()) / 4; g = gap * rnd(.5, 1.6); q = [p + (c - p).normalized() * g for p in q]; h = z + rnd(-.020, .020)
                k.add([p + Z * .992 for p in q] + [p + (c - p) * .06 + Z * (h + rnd(-.018, .018)) for p in q], [[4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], "concrete", heat=lambda p: .30 if p.z > 1.02 else .80, frost=.1, loose=True, back=False)
    for x0, x1 in ((.462, .64), (2.16, 2.338)): crust(x0, x1, 1.875, 6.625, 1, 18, 1.064, edge=.034)
    crust(.64, 2.16, 1.875, 2.15, 6, 1, 1.068); crust(.64, 2.16, 6.35, 6.625, 5, 1, 1.068); crust(CX - .095, CX + .095, 2.15, 6.35, 1, 12, 1.080)
    for i in range(1, 8): [crust(CX + min(s * .10, s * .77), CX + max(s * .10, s * .77), A0 + PITCH * i - .035, A0 + PITCH * i + .035, 1, 1, 1.066, .010) for s in (-1, 1)]
    # 3. anodes: carbon block with bevelled shoulders, three round studs cast into it, yoke, aluminium rod, clamp with its screw
    def anode(x, y, top, foot, heat=0.0):
        ring = lambda e, z: [(x + u * (.35 - e), y + v * (PITCH / 2 - .025 - e), z) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        k.add(ring(0, foot) + ring(0, top - .045) + ring(.035, top), [[3, 2, 1, 0], [8, 9, 10, 11]] + [[4 * r + i, 4 * r + (i + 1) % 4, 4 * r + 4 + (i + 1) % 4, 4 * r + 4 + i] for r in (0, 1) for i in range(4)], "scale", heat=lambda p: heat if p.z < foot + .05 else 0, frost=.4)
        [rod((x + o, y, top - .01), (x + o, y, top + .10), .045, "cast_iron", 5) for o in (-.20, 0, .20)]; plain((.54, .085, .075), "cast_iron", (x, y, top + .095)); plain((.075, .075, 1.18), "zinc", (x, y, top + .14))
    for s, tops in zip((-1, 1), TOPS):
        for i, t in enumerate(tops):
            y = A0 + PITCH * (i + .5); anode(CX + s * .43, y, t, .99, .5)
            plain((.13, .15, .12), "cast_iron", (CX + s * .449, y, 1.90)); plain((.11, .042, .042), "steel", (CX + s * .555, y, 1.939))
    # 4. bars under the bridge that feed the rods, on white insulators; the bent bars that bring the current from the left edge
    for s in (-1, 1): [slab(CX + s * o - .025, CX + s * o + .025, 1.09, 6.45, 1.84, 2.085, "zinc") for o in (.365, .305)]; [plain((.12, .08, .085), "porcelain", (CX + s * .345, A0 + PITCH * i, 2.078)) for i in (1, 3, 5, 7)]
    for j in range(4): zb, xv, zt, t = LOW + .07 * j, .10 + (3 - j) * .07, 1.845 + .07 * j, .06; k.extrude([(0, zb), (xv + t, zb), (xv + t, zt), (.52, zt), (.60, zt + .10), (.82, zt + .10), (.90, zt), (1.80, zt), (1.80, zt + t), (.90, zt + t), (.82, zt + .10 + t), (.60, zt + .10 + t), (.52, zt + t), (xv, zt + t), (xv, zb + t), (0, zb + t)], (0, 1.37 + j * .003, 0), (0, 1.12 - j * .003, 0), "zinc", up=Z, edge=0)
    k.port("wire", "current in", (0, 1.25, LOW + .135), "-x", way="in"); k.port("wire", "current out", (3, 1.25, LOW + .135), "+x", way="out")
    # the way out on the right: eight steel bars out of the carbon floor, through the wall; on each a strap of thin leaves, down to four bars that lie one on the other. Each of these takes two straps: the stack grows towards the front, where all the current leaves
    bays = [1.80 + .6125 * (i + .5) for i in range(8)]
    for j in range(4): e, z = bays[7 - 2 * j] + .13, LOW + .07 * j; k.extrude([(2.735, 1.12), (3.0, 1.12), (3.0, 1.38), (2.945, 1.38), (2.945, e), (2.735, e)], (0, 0, z), (0, 0, z + .06), "zinc", up=Y, edge=0); slab(2.722, 2.958, e - .60, e - .56, LOW - .012, z + .072, "steel")
    for i, y in enumerate(bays):
        z = LOW + .07 * ((7 - i) // 2) + .058; slab(2.545, 2.715, y - .055, y + .055, .565, .655, "cast_iron", heat=.25)
        k.extrude([(2.628, .652), (2.765, .652), (2.827, .590), (2.827, z), (2.863, z), (2.863, .604), (2.779, .688), (2.628, .688)], (0, y + .08, 0), (0, y - .08, 0), "zinc", up=Z, edge=0, heat=.12)
    for x in (.085, 2.875):
        with k.face((x, 1.109 if x < 1 else 1.118, LOW + .135), -Y, up=X): plain((.15, .16, .012), "paint", (0, 0, -.006)); k.arrow((0, 0, .005), "in", .12)      # which way the current goes: in at the left, out at the right
    for x, y in ((2.84, 1.25), (2.84, 2.95), (2.84, 4.65), (2.84, 6.30), (.17, 1.25)): rod((x, y, LOW - .10), (x, y, LOW + .004), .060, "porcelain", 8); plain((.16, .19, LOW - .095), "cast_iron", (x, y, 0))
    # 5. end frames and bridge: post, jack with its screw, cross head; between the cross heads two beams
    for y, x0, x1 in frames:
        for x in (x0, x1): k.beam((x, y, 0), (x, y, 1.665), .16, "I", "paint", wide=.16, up=X, edge=0); plain((.13, .24, .02), "cast_iron", (x, y, 0)); plain((.21, .21, .16), "cast_iron", (x, y, 1.66), taper=.86); rod((x, y, 1.81), (x, y, 2.137), .034, "steel", 6); plain((.13, .13, .025), "steel", (x, y, 2.112))
        k.beam((x0 - .10, y, 2.305), (x1 + .10, y, 2.305), .34, "I", "paint", wide=.20, edge=0); rod((x0 + .08, y, 1.74), (x1 - .08, y, 1.74), .020, "steel"); rod((x1 - .39, y, 1.74), (x1 - .13, y, 1.74), .085, "paint", 10); rod((x1 - .42, y, 1.74), (x1 - .39, y, 1.74), .060, "cast_iron", 8)
        for s in (-1, 1): plain((.08, .08, .99), "paint", (CX + s * .32, min(y, 6.70), 2.44))
    [plain((.018, .084, .285), "paint", (x, 1.742, 2.163)) for x in (.62, 1.40, 2.18)]
    for s in (-1, 1):
        k.beam((CX + s * .24, 1.80, 2.305), (CX + s * .24, 7.09, 2.305), .30, "I", "paint", wide=.18, edge=0)
        slab(CX + s * .32 - .035, CX + s * .32 + .035, 1.60, 7.93, 3.42, 3.54, "paint")
    k.bar((CX - .32, 6.74, 2.72), (CX - .32, 7.36, 3.43), .05, .03, "paint", up=X, edge=0); slab(CX - .16, CX + .16, 1.88, 6.62, 2.165, 2.180, "paint"); slab(CX - .30, CX + .30, 1.60, 1.66, 3.44, 3.52, "paint")
    # 6. hoppers, crust breakers, and the way of the alumina: port, boot, upright screw, screw along the top
    for y, s in ((3.2, 1), (5.5, -1)):
        plain((.18, .30, .34), "paint", (CX, y, 2.30), taper=(2.44, 2.73)); k.box((.44, .82, .30), "paint", at=(CX, y, 2.635), bevel=.012); plain((.12, .10, .13), "paint", (1.215, y, 2.90)); plain((.18, .10, .06), "paint", (CX, y, 2.925))
        c = y + s * .56; rod((CX, y + s * .12, 2.32), (CX, c - s * .115, 1.42), .032, "steel", 6); plain((.42, .24, .024), "paint", (CX, c, 2.452)); rod((CX, c, 2.40), (CX, c, 2.86), .075, "trim", 10); rod((CX, c, 2.86), (CX, c, 2.90), .092, "cast_iron", 10); plain((.19, .19, .03), "cast_iron", (CX, c, 2.475))
        with k.moves("breaker" + str(1 + (s < 0)), (CX, c, 2.0), (0, 0, -1), motion.slide(.27, 9 + s)): rod((CX, c, 2.78), (CX, c, 1.56), .024, "steel", 8); plain((.030, .05, .30), "steel", (CX, c, 1.32), taper=(2.4, 1.3))
        k.lathe([(0, 0), (.085, 0), (0, .05)], "lime", at=(CX, c - s * .13, 1.07), n=8, frost=.1, loose=True)
    rod((1.18, 7.46, 3.0), (1.18, 2.95, 3.0), .050, "paint", 10); rod((1.18, 7.42, .20), (1.18, 7.42, 2.98), .070, "paint", 10); plain((.20, .20, .20), "paint", (1.18, 7.42, 2.90)); motor((1.18, 7.515, 3.0), Y, .10, .32)
    rod((1.18, 7.42, .40), (1.18, 7.42, 1.72), .092, "paint", 10)              # the bridge goes up and down, and with it the upper pipe: it slides in the lower one
    k.item_port("+y", 1, "alumina", "in", deep=.30, legs=False, fine=True); slab(1.10, 1.84, 7.28, 7.70, 0, .455, "paint", bevel=.012); k.lathe([(0, 0), (.20, 0), (.11, .055), (0, .085)], "lime", at=(1.50, 7.49, .45), n=12); plain((.42, .22, .045), "lime", (1.5, 7.83, .498), taper=(.5, .4)); [plain((.05, .05, .42), "paint", (x, 7.90, 0)) for x in (1.13, 1.87)]
    # 7. fumes: three branches out of the bridge into the pipe on top, down to the port; the upright part slides in a wider one, since the pipe on top moves with the bridge
    k.pipe([(CX, 2.12, 3.10), (CX, 7.12, 3.10), (2.5, 7.12, 3.10), (2.5, 7.12, .5), (2.5, 7.75, .5)], .120, "paint", n=10, bend=.22); [rod((CX, y, 2.17), (CX, y, 3.06), .070, "paint", 8) for y in (2.33, 4.35, 6.38)]
    rod((2.5, 7.12, .76), (2.5, 7.12, 2.22), .141, "paint", 10)
    for p, a in (((CX, 2.12, 3.10), Y), ((2.5, 7.12, 2.22), Z)): p, a = Vector(p), a * .018; rod(p - a, p + a, .165, "cast_iron", 12)
    k.pipe_port("+y", 0, "fumes", "out", deep=.30, stand=False, plain=True); plain((.14, .14, .39), "cast_iron", (2.5, 7.12, 0))
    # 8. covers on the left: two leaves each; three hang folded from the edge, two are shut
    slab(.60, .925, 4.72, 6.74, 1.80, 1.812, "zinc"); k.beam((.60, 4.70, 1.785), (.60, 6.74, 1.785), .05, "L", "paint", edge=0); [k.bar((.205, y, 1.04), (.62, y, 1.775), .04, .03, "paint", up=X, edge=0) for y in (4.715, 6.70)]; rod((.085, 1.93, 1.045), (.085, 6.57, 1.045), .014, "steel")
    d = Vector((.40, 0, .73)).normalized(); up = Vector((-d.z, 0, d.x))
    for i in range(5):
        y = 1.93 + .928 * (i + .5)
        if i < 3: slab(.060, .078, y - .45, y + .45, .60, 1.04, "zinc"); slab(.040, .058, y - .448, y + .448, .61, 1.045, "zinc"); slab(.014, .041, y - .10, y + .10, .70, .725, "steel")
        else: a = Vector((.20, y, 1.058)); k.bar(a, a + d * .412, .90, .018, "zinc", up=up, edge=0); k.bar(a + d * .424, a + d * .838, .90, .018, "zinc", up=up, edge=0); k.bar(a + d * .40 + up * .010, a + d * .436 + up * .010, .88, .022, "steel", up=up, edge=0); q = a + d * .72 + up * .012; plain((.030, .20, .024), "steel", q)
    with k.place((2.8, 0, 0), mirror=True):                                     # the same on the right: the last one is shut, the other four are taken off and lie on it, as one does it; all stand behind a ledge
        slab(.60, .925, 5.64, 6.74, 1.80, 1.812, "zinc"); k.beam((.60, 5.62, 1.785), (.60, 6.74, 1.785), .05, "L", "paint", edge=0); [k.bar((.205, y, 1.04), (.62, y, 1.775), .04, .03, "paint", up=X, edge=0) for y in (5.63, 6.70)]; slab(.108, .120, 1.93, 6.72, 1.055, 1.090, "steel")
        for n in range(5): a = Vector((.20, 6.165 + (rnd(-.03, .03) if n else 0), 1.058)) + up * .021 * n - d * .0115 * n; k.bar(a, a + d * .838, .92, .018, "zinc", up=up, edge=0)
        k.bar(a + d * .40 + up * .010, a + d * .436 + up * .010, .88, .022, "steel", up=up, edge=0); plain((.030, .20, .024), "steel", a + d * .72 + up * .012)
    for pts, x in (([(.985, 1.055), (1.395, 1.055), (1.395, 2.16), (.985, 2.16)], 1.19), ([(1.405, 1.055), (2.57, 1.055), (2.18, 1.80), (1.81, 1.80), (1.81, 2.16), (1.405, 2.16)], 1.70)): k.extrude(pts, (0, 6.737, 0), (0, 6.725, 0), "zinc", up=Z, edge=0); plain((.20, .024, .030), "steel", (x, 6.745, 1.52))      # the rear end; its left part stays open for the fresh anodes
    # 9. the way of the fresh anodes: port, hoist on an arm that turns, on a carriage that runs along the rails
    k.item_port("-x", 0, "anodes", "in", deep=.36, legs=False); [plain((.05, .05, .42), "paint", (x, y, 0)) for x in (.10, .80) for y in (7.14, 7.86)]; slab(.34, .86, 7.12, 7.88, .42, .498, "paint"); anode(.36, 7.5, 1.17, .60)
    plain((.62, .46, .075), "paint", (CX, 7.5, 3.605)); [rod((CX - .40, 7.5 + o, 3.594), (CX + .40, 7.5 + o, 3.594), .055, "cast_iron", 8) for o in (-.16, .16)]; rod((CX, 7.5, 3.67), (CX, 7.5, 3.71), .12, "cast_iron", 6); slab(.26, 1.98, 7.44, 7.56, 3.70, 3.82, "paint"); [slab(1.77 + .085 * i, 1.845 + .085 * i, 7.35, 7.65, 3.585, 3.835, "cast_iron") for i in range(3)]
    rod((.22, 7.5, 3.50), (.52, 7.5, 3.50), .095, "paint", 10); rod((.52, 7.5, 3.50), (.58, 7.5, 3.50), .070, "cast_iron", 8); plain((.10, .08, .14), "cast_iron", (.36, 7.5, 3.57)); rod((.36, 7.5, 3.45), (.36, 7.5, 2.58), .012, "steel"); plain((.11, .05, .13), "cast_iron", (.36, 7.5, 2.46))
    # 10. tapping hole in a cast plate, brick runner, moulds on a rising chain, port
    H = Vector((1.12, 1.65, .77)); k.box((.42, .05, .40), "cast_iron", at=(H.x, 1.635, .57), bevel=.010)
    with k.face((H.x, 1.612, H.z), -Y): k.lathe([(.062, 0), (.135, 0), (.125, .035), (.075, .035)], "firebrick", n=14, closed=True, heat=.5); k.lathe([(.066, .008), (0, .008)], "zinc", n=14, cap=False, heat=1.0, tone=0, back=False)
    a, b = Vector((H.x, 1.615, .700)), Vector((.50, .42, .640)); k.extrude([(-.10, -.055), (.10, -.055), (.10, .055), (.055, .055), (.045, -.015), (-.045, -.015), (-.055, .055), (-.10, .055)], a, b, "firebrick", up=Z, edge=0, heat=.3); k.bar(a.lerp(b, .004) + Z * .002, b + Z * .002 + Vector((-.004, -.008, 0)), .098, .024, "zinc", up=Z, edge=0, tone=0, heat=lambda p: .62 + .32 * (p.y - .42) / 1.19)
    k.bar((H.x, 1.612, H.z - .008), (H.x - .022, 1.565, a.z + .010), .092, .026, "zinc", up=Z, edge=0, tone=0, heat=.95)
    for t in (.22, .80): p = a.lerp(b, t); plain((.09, .09, p.z - .050), "paint", (p.x, p.y, 0))
    rod(b + Vector((-.004, .01, .004)), (.486, .36, .465), .018, "zinc", 6, heat=.62, tone=0, loose=True)
    with k.place((.20, .28, .32), rot=Matrix.Rotation(math.radians(-18.2), 3, "Y")):
        for y in (-.255, .255): slab(-.02, 1.66, y - .02, y + .02, -.13, .085, "paint")
        slab(.0, 1.6, -.23, .23, -.02, .010, "dark")
        with k.moves("moulds", (.8, 0, .03), (1, 0, 0), motion.loop(.18, 6)):
            for i in range(8):                                                          # pans with a rim all round; the first is still empty, the second is being filled, and the metal in them lies level, however they lean
                x = .145 + .18 * i; pan = lambda a, b, z: [(x - a, -b, z), (x + a, -b, z), (x + a, b, z), (x - a, b, z)]; h = .055 if i == 1 else .081
                k.add(pan(.070, .190, .012) + pan(.087, .208, .090) + pan(.068, .190, .090) + pan(.055, .178, .030), [[4 * r + q, 4 * r + (q + 1) % 4, 4 * r + 4 + (q + 1) % 4, 4 * r + 4 + q] for r in range(3) for q in range(4)] + ([] if i else [[12, 13, 14, 15]]), "cast_iron", back=False)
                if i: k.add([(x - .068, -.190, h), (x + .062, -.184, h - .0427), (x + .062, .184, h - .0427), (x - .068, .190, h), (x - .003, 0, h - .016)], [[0, 1, 4], [1, 2, 4], [2, 3, 4], [3, 0, 4]], "zinc", heat=max(.12, .60 - .07 * i), tone=.5, back=False)
        k.box((.26, .54, .27), "paint", at=(.03, 0, -.13), bevel=.02, loose=True); k.box((.27, .54, .32), "paint", at=(1.62, 0, -.15), bevel=.03, loose=True); plain((.012, .46, .13), "dark", (1.757, 0, .0))
        motor((1.62, .265, .02), Y, .085, .30)
    for x, h in ((.26, .25), (1.68, .67)): [plain((.07, .07, h), "paint", (x, y, 0)) for y in (.035, .525)]
    c0, c1 = Vector((1.86, .28, .795)), Vector((2.24, .28, .612)); k.bar(c0, c1, .48, .012, "steel", up=Z, edge=0); [k.bar(c0 + Vector((0, e * .24, .035)), c1 + Vector((0, e * .24, .035)), .09, .012, "steel", up=Y, edge=0) for e in (-1, 1)]
    ingot = lambda at, rot=None: k.box((.115, .41, .065), "zinc", at=at, rot=rot, bevel=0, taper=(.8, .95), loose=True)
    ingot(c0.lerp(c1, .45) + Z * .006, Matrix.Rotation(math.radians(25.7), 3, "Y")); ingot((2.47, .245, .5)); ingot((2.66, .240, .5))
    k.item_port("-y", 2, "aluminium", "out", deep=.46, legs=False); [plain((.05, .05, .42), "paint", (x, y, 0)) for x in (2.145, 2.855) for y in (.10, .39)]
    # 11. platform at the back for the head of the screw, the jacks and the hoist. Its ladder is on the right side, where neither a belt nor a pipe comes
    slab(1.54, 2.97, 7.30, 7.95, 1.70, 1.75, "paint"); [plain((.045, .045, 1.71), "paint", (2.0, y, 0)) for y in (7.325, 7.925)]; [plain((.045, .045, 2.86), "paint", (2.95, y, 0)) for y in (7.48, 7.90)]; [plain((.030, .42, .024), "steel", (2.95, 7.69, .28 * i)) for i in range(1, 7)]
    [plain((.034, .034, 1.10), "paint", (x, y, 1.745)) for x, y in ((1.57, 7.925), (1.57, 7.325), (2.95, 7.325))]
    for z in (2.27, 2.80): [slab(1.555, 2.95, y - .014, y + .014, z, z + .03, "paint") for y in (7.325, 7.925)]; slab(1.556, 1.584, 7.325, 7.92, z + .002, z + .028, "paint"); slab(2.936, 2.964, 7.325, 7.48, z + .002, z + .028, "paint")
    # 12. what the tapper reads and works: volts, and the switch of the jacks; nameplate
    plain((.24, .10, .36), "slate", (2.63, 1.70, 1.22)); k.gauge((2.63, 1.632, 1.46), -Y, .075, name="volts"); rod((2.63, 1.655, 1.30), (2.63, 1.63, 1.30), .035, "brass", 10); rod((2.63, 1.64, 1.30), (2.63, 1.56, 1.37), .010, "steel"); rod((2.63, 1.57, 1.36), (2.63, 1.545, 1.383), .018, "timber")
    k.nameplate((1.755, 1.648, .82), wide=.26)
    k.hand("jacks", (2.63, 1.0, 1.3)); k.hand("tapping hole", (1.6, 1.0, .8)); k.hand("covers", (0, 3.3, 1.0), "-x")
    # 13. collision
    k.collide((0, 0, 0), (3, 8, 1.9)); k.collide((.05, 1.10, 1.9), (2.98, 7.95, 2.5)); k.collide((.90, 1.60, 2.5), (2.65, 7.95, 3.6)); k.collide((.20, 7.2, 2.5), (2.1, 7.87, 3.85)); k.collide((2.60, 7.28, 2.5), (2.98, 7.95, 2.9))
    return k
