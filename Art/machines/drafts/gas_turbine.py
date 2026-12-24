"""Gas turbine with its generator, 3 x 9 x 3 m, about 4 MW of electricity; its exhaust stack stands 1 m above the cells. From the front to the back:
Air is sucked through the pleated filter panels into the intake house and runs down the smooth bell-mouth; behind the wire guard turns the first row of blades. When hoarfrost closes the cloth, somebody folds the middle panel aside like a bellows, and the turbine breathes past the filters: so it stands here. A pipe with hot air from the compressor keeps ice off the bell-mouth.
Twelve rows of blades in the slim casing press the air to ten times its pressure, a fifth of its volume and 330 C. The casing is split in the middle: its upper half can be lifted off.
Eight burner cans stand round the waist. The ring pipe, held by three brackets, gives each its fuel through a thin branch; the sight glasses show the flame. The gas leaves them 900 C hot and drives three rows of blades in the short wide casing behind. Two thirds of that work go back through the shaft into the compressor, one third turns the generator.
The gas is still 500 C hot. The lagged box turns it up into the stack, or, when the lever beside the duct is pulled down, to the port at the side, where a boiler can use it.
The shaft goes on through the box to the gears, 10000 turns a minute down to 1500, and by a coupling to the generator with its air cooler on top. The small motor on the left spins it all up to start, through a gear case of its own; the pump on the right brings the oil from the tank in the skid.
Why this size: 4 MW need 20 kg of air a second. The filters let it through at 2.5 m/s, that takes 7 m2: the house fills the front, 2.9 x 2.6 m. The stack carries 44 m3 of hot gas a second at 45 m/s: 1 m square.
Height: the shaft lies 1.55 m up, so that the cans clear the skid and a person looks straight into the bell-mouth. The first wheel is .77 m across; a real one of this output has .5, but it would hardly be seen.
Length: house 1.2, compressor 1.0, cans .9, turbine .6, exhaust 1.4, gears and coupling 1.0, generator 2.8 m. That makes 9 instead of 8 m: a generator of 4 MW at 1500 turns is no shorter. Real sets of this output on one skid are 9 to 11 m long, 2.5 m wide, 3 to 3.5 m high without the stack."""
CELLS, FAMILY = (3, 9, 3), "power"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

X, Y, Z, tau = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau
CX, CZ, GZ = 1.40, 1.55, 1.16                                             # the turbine's shaft; the generator's lies lower, the gears are between them

def build(k):
    C = Vector((CX, 0, CZ)); out = lambda a: Vector((math.cos(math.radians(a)), 0, math.sin(math.radians(a))))
    def plain(size, mat, at, **q): k.box(size, mat, at=at, bevel=0, **q)
    def turned(profile, mat, n=20, z=CZ, **q): k.lathe(profile, mat, at=(CX, 0, z), rot=onto(Y), n=n, **q)                      # round the shaft: (radius, place along y)
    def rod(a, b, r, mat, n=6, **q): k.rod(a, b, r, mat, n=n, bevel=0, **q)
    # 1. skid: two channels, a deck over the oil tank, stiffeners
    k.beam((.40, 1.10, .18), (.40, 8.93, .18), .36, "U", wide=.12, edge=0); k.beam((2.40, 8.93, .18), (2.40, 1.10, .18), .36, "U", wide=.12, edge=0)
    plain((1.92, 7.74, .30), "paint", (CX, 5.02, .05)); plain((2.0, .06, .34), "paint", (CX, 8.89, .005))
    for i in range(4): [plain((.07, .03, .29), "paint", (CX + s * 1.015, 2.4 + i * 1.9, .035)) for s in (-1, 1)]
    # 2. intake house: a frame with filter panels, a window before the bell-mouth, the instruments on the right
    for x in (.10, 2.90): [plain((.10, .10, 2.84), "paint", (x, y, .01)) for y in (.10, 1.14)]; [plain((.19, .19, .025), "cast_iron", (x, y, 0)) for y in (.10, 1.10)]
    for x in (.63, 2.17): plain((.06, .070, 2.42), "paint", (x, .10, .40))
    plain((2.84, 1.06, .07), "paint", (1.5, .62, .37)); plain((2.82, .08, .07), "paint", (1.5, .10, 2.78)); plain((2.94, 1.17, .11), "paint", (1.5, .62, 2.84), taper=(.97, .90)); [plain((.045, 1.04, .030), "paint", (x, .62, 2.945)) for x in (.79, 1.5, 2.21)]
    for z in (1.20, 2.02): plain((.52, .08, .06), "paint", (.375, .10, z)); plain((.74, .08, .06), "paint", (2.53, .10, z)); [plain((.08, .96, .06), "paint", (x, .62, z)) for x in (.10, 2.90)]
    [plain((.08, .96, .06), "paint", (x, .62, 2.782)) for x in (.10, 2.90)]
    for z in (.76, 2.32): plain((1.50, .08, .06), "paint", (CX, .10, z))
    # the middle panel folds up like a bellows between two rails. It stands open: past frozen filters the air comes in here
    for z in (.832, 2.308): rod((.65, .060, z), (2.15, .060, z), .012, "steel", 4)
    k.extrude([(1.945 + .05 * i + q, y) for i in range(4) for q, y in ((0, .075), (.015, .045))] + [(2.145, .075), (2.145, .085), (1.945, .085)], (0, 0, .836), (0, 0, 2.304), "limestone", up=Y, edge=0)
    plain((.034, .080, 1.47), "paint", (1.928, .060, .836)); rod((1.928, .018, 1.14), (1.928, .018, 1.40), .015, "timber"); plain((.024, .030, .10), "brass", (.672, .060, 1.22))            # the bar a hand pulls it by, and the catch it closes on
    k.hand("bypass", (CX, 0, 1.3))
    def pleats(w, h, n): k.extrude([(w * (i / n - 1) / 2, .012 if i % 2 else .060) for i in range(2 * n + 1)] + [(w / 2, .085), (-w / 2, .085)], (0, 0, -.01), (0, 0, h + .01), "limestone", up=Y, edge=0)      # a filter panel, pleated cloth; made for a wall that looks to -y
    with k.place((.375, .06, .44)): pleats(.46, 2.34, 4)                    # from the sill to the roof: the bars run across before them
    for z, h in ((.44, .76), (2.08, .70)):
        with k.place((2.53, .06, z)): pleats(.68, h, 6)
    for side, along in (("-x", 9 - .62), ("+x", .62)):
        with k.on(side, along, .44, .06): pleats(.96, 2.34, 6)
    with k.place((CX, .06, .44)): pleats(1.50, .32, 11)
    with k.place((CX, .06, 2.38)): pleats(1.50, .40, 11)
    plain((2.84, .05, 2.45), "paint", (1.5, 1.145, .40)); [plain((.05, .05, 2.42), "paint", (x, 1.187, .41)) for x in (.42, .80, 2.02, 2.46)]
    # the instruments: exhaust temperature, turns, oil
    plain((.68, .05, .76), "slate", (2.53, .085, 1.26)); k.gauge((2.53, .042, 1.80), -Y, .11, name="exhaust_temperature"); k.nameplate((2.53, .060, 1.345), wide=.26)
    for x in (2.36, 2.70):
        with k.face((x, .060, 1.54), -Y): rod((0, 0, 0), (0, 0, .028), .075, "brass", 12); k.add([(.060 * math.cos(q * tau / 12), .060 * math.sin(q * tau / 12), .0305) for q in range(12)], [list(range(12))], "porcelain", back=False); k.add([(-.006, -.012, .0325), (.006, -.012, .0325), (.034, .040, .0325), (.028, .044, .0325)], [[0, 1, 2, 3]], "dark", back=False)
    rod((2.53, .062, 1.50), (2.53, .046, 1.50), .032, "brass", 10); rod((2.53, .050, 1.50), (2.53, .030, 1.585), .009, "steel"); rod((2.53, .033, 1.575), (2.53, .022, 1.620), .016, "timber")            # the starting lever
    k.hand("start", (2.53, 0, 1.55))
    # 3. bell-mouth, guard, first row of blades
    turned([(.395, .72), (.395, .54), (.425, .43), (.50, .34), (.60, .30), (.67, .325), (.67, .41)], "trim", 32, cap=False, back=False); turned([(0, .70), (.43, .70), (.43, 1.14), (0, 1.14)], "dark", 12)
    [turned([(r - .008, y - .005), (r + .008, y - .005), (r, y + .008)], "steel", n, closed=True) for r, n in ((.44, 26), (.23, 18), (.055, 8)) for y in (.130 + (r - .03) * .281,)]
    for i in range(8): o = out(22.5 + 45 * i); rod(C + o * .050 + Y * .136, C + o * .635 + Y * .306, .008, "steel", 3)
    with k.moves("blades", C + Y * .60, Y, motion.turn(60), bearing=.17):
        turned([(0, .34), (.065, .365), (.125, .45), (.155, .55), (.155, .66), (0, .66)], "paint", 14); rod(C + Y * .65, C + Y * .74, .05, "steel", 4)
        nose = lambda r: .34 + .385 * r if r < .065 else .365 + 1.417 * (r - .065) if r < .125 else .45 + 3.333 * (r - .125)
        vs = []        # a painted spiral on the nose shows that it turns
        for j in range(15): r, w = .016 + .094 * j / 14, .013 * min(1, .4 + j / 5, .15 + (14 - j) / 3); vs += [C + out(230 * j / 14) * (r + s * w) + Y * (nose(r + s * w) - (.012 if j < 14 else .003)) for s in (-1, 1)]
        fs = [[2 * j, 2 * j + 1, 2 * j + 3, 2 * j + 2] for j in range(14)]; k.add(vs, fs if (vs[11] - vs[10]).cross(vs[13] - vs[10]).y < 0 else [f[::-1] for f in fs], "trim", tone=.5, back=False)
        for i in range(16):
            a = 360 * i / 16; o = out(a); t = Y.cross(o); vs = []
            for r, chord, lean, thick in ((.148, .100, 24, .016), (.386, .115, 56, .009)): c = Y * math.cos(math.radians(lean)) - t * math.sin(math.radians(lean)); m = o.cross(c); vs += [C + Y * .605 + o * r + c * chord / 2 * p + m * thick / 2 * q for p, q in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            k.add(vs, [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], "zinc")
    # 4. compressor: slim, tapering, split in the middle
    R = lambda y: .46 - (y - 1.25) * .09
    turned([(0, 1.16), (.56, 1.16), (.56, 1.24), (R(1.26), 1.26)] + [p for y in (1.56, 1.84) for p in ((R(y), y - .03), (R(y) + .035, y), (R(y), y + .03))] + [(R(2.13), 2.13), (.52, 2.15), (.52, 2.22), (0, 2.22)], "paint", 14)
    for s in (-1, 1):
        p = [(s * x, y) for x, y in ((.30, 1.23), (R(1.23) + .10, 1.23), (R(2.16) + .10, 2.16), (.30, 2.16))]; k.extrude(p[::s], (CX, 0, CZ - .035), (CX, 0, CZ + .035), "paint", up=Y, edge=0); [k.bolt((CX + s * (R(y) + .068), y, CZ + .034), Z, .012) for y in (1.42, 1.98)]
    k.extrude([(-.50, .34), (.50, .34), (.34, 1.30), (-.34, 1.30)], (CX, 1.40, 0), (CX, 1.29, 0), "paint", up=Z, edge=0)
    k.pipe([(1.62, 1.92, 1.78), (1.86, 1.92, 2.08), (1.86, 1.15, 2.08)], .045, "zinc", n=7, bend=.10, heat=.2)
    for y, z in ((3.40, CZ + .65), (5.56, 1.96)): k.lathe([(.034, -.011), (.060, -.011), (.047, .013)], "steel", at=(CX, y, z + .040), rot=onto(X), n=7, closed=True, smooth=False)      # lifting eyes: the upper half of each casing comes off
    # 5. burner cans round the waist, the ring pipe and its branches
    turned([(0, 2.20), (.55, 2.20), (.55, 2.29), (.47, 2.30), (.47, 3.12), (0, 3.12)], "cast_iron", 16, heat=.18, frost=.3)
    for i in range(8):
        o = out(22.5 + 45 * i); h, e = C + o * .76 + Y * 2.09, C + o * .42 + Y * 3.14; d = (e - h).normalized(); L = (e - h).length
        with k.face(h, d): k.lathe([(0, -.05), (.065, 0), (.185, 0), (.185, .045), (.150, .050), (.150, .60), (.100, .80), (.100, L), (0, L)], "steel", n=10, cap=False, heat=lambda p: .10 + .12 * max(0, min(1, (p.y - 2.1))), frost=.3)
        k.pipe([C + o * .965 + Y * 2.50, C + o * .94 + Y * 1.95, h - d * .035], .013, "copper", n=5, bend=0)
        if i in (0, 3):                                                      # sight glasses: one to the floor on the left, one to the platform
            q = Matrix.Rotation(math.radians(-42), 3, d) @ (o - d * o.dot(d)).normalized()      # clear of the fuel branch: on the left it looks down to the floor, on the right up to the platform
            with k.face(h + d * .30 + q * .146, q): k.lathe([(.056, 0), (.050, .045), (.036, .045), (.036, .020)], "brass", n=8, cap=False, back=False); k.lathe([(0, .022), (.037, .022)][::-1], "dark", n=8, cap=False, heat=.8, frost=0, back=False)
    turned([(.97 + .033 * math.cos(j * tau / 5), 2.50 + .033 * math.sin(j * tau / 5)) for j in range(5)], "copper", 24, closed=True)
    for a in (0, 90, 180): o = out(a); q = C + o * .97 + Y * 2.5; plain((.084, .084, .084), "steel", q - Z * .042); k.bar(q, C + o * .645 + Y * 3.10, .050, .014, "steel", up=o, edge=0)            # clamps and flat bars to the flange of the turbine
    # fuel: from the port up through the stop valve into the ring
    T, t = C + out(200) * .97 + Y * 2.5, out(290); k.pipe_port("-x", 6, "fuel", "in", deep=.36, plain=True); k.lathe([(0, 0), (.078, 0), (.078, .052), (.056, .078), (0, .078)], "cast_iron", at=(.285, 2.5, .59), n=10, cap=False)            # the end of the stub catches dirt and water, the branch goes up before it
    k.pipe([(.285, 2.5, .62), (.285, 2.5, T.z), (T.x - .01, 2.5, T.z)], .042, "steel", n=7, bend=.10); rod(T - t * .075, T + t * .075, .054, "cast_iron", 8)
    k.lathe([(0, -.10), (.085, -.10), (.085, -.070), (.060, -.066), (.060, .066), (.085, .070), (.085, .10), (0, .10)], "cast_iron", at=(.285, 2.5, .95), n=8, cap=False); rod((.285, 2.5, .95), (.06, 2.5, .95), .013, "steel"); rod((.245, 2.5, .95), (.16, 2.5, .95), .038, "cast_iron", 8)
    with k.face((.075, 2.5, .95), -X): k.lathe([(.082, -.010), (.104, -.010), (.104, .010), (.082, .010)], "trim", n=14, closed=True); [plain((.18, .018, .014), "trim", (0, 0, -.006 - i * .003), rot=Matrix.Rotation(.4 + i * math.pi / 3, 3, "Z")) for i in range(3)]
    # 6. turbine casing: short and wide, on two legs that give way when it grows with the heat
    turned([(0, 3.08), (.67, 3.08), (.67, 3.17), (.61, 3.18), (.61, 3.36), (.65, 3.40), (.61, 3.44), (.61, 3.62), (.69, 3.63), (.69, 3.72), (0, 3.72)], "cast_iron", 20, heat=.25, frost=.1)
    for s in (-1, 1): plain((.09, .24, 1.28), "paint", (CX + s * .70, 3.40, .34)); [k.bolt((CX + s * .744, y, 1.52), X * s, .012) for y in (3.33, 3.47)]
    # 7. exhaust: a cone, the lagged box, the stack; the duct to the port
    hot = dict(heat=.28, frost=.1); turned([(0, 3.70), (.60, 3.70), (.72, 3.94), (0, 3.94)], "zinc", 18, **hot)
    rib = lambda z, w, d: [(z - .03, w, d), (z - .03, w + .07, d + .07), (z + .03, w + .07, d + .07), (z + .03, w, d)]
    k.loft([k.oblong((CX, 4.5, z), w, d, .06, n=1) for z, w, d in [(.46, 1.50, 1.16)] + rib(.80, 1.50, 1.16) + rib(1.50, 1.50, 1.16) + [(2.10, 1.50, 1.16), (2.45, 1.06, 1.00)] + rib(3.22, 1.06, 1.00) + [(3.92, 1.06, 1.00), (3.92, 1.14, 1.08), (3.99, 1.14, 1.08), (3.99, .98, .92), (3.76, .98, .92), (2.48, .98, .92)]], "zinc", soot=lambda p: .9 if 2.4 < p.z < 3.8 and abs(p.x - CX) < .50 and abs(p.y - 4.5) < .47 else 0, **hot)
    q = [p for z in (2.49, 3.74) for p in k.oblong((CX, 4.5, z), .976, .916, .06, n=1)]; k.add(q, [list(range(8))] + [[(i + 1) % 8, i, i + 8, (i + 1) % 8 + 8] for i in range(8)], "dark", back=False)            # soot: nobody sees the bottom
    for x in (-1, 1): [plain((.16, .16, .14), "cast_iron", (CX + x * .62, y, .34)) for y in (4.06, 4.94)]
    ring = lambda x, z, a, b, p: [Vector((x, 4.5 + a * math.copysign(abs(math.cos(t)) ** p, math.cos(t)), z + b * math.copysign(abs(math.sin(t)) ** p, math.sin(t)))) for t in [i * tau / 16 for i in range(16)]]
    k.loft([ring(2.12, 1.15, .40, .31, .40), ring(2.24, 1.11, .40, .32, .45), ring(2.52, .61, .30, .31, .8), ring(2.64, .5, .279, .279, 1)], "zinc", **hot); k.pipe_port("+x", 4, "exhaust", "out", deep=.40, mat="zinc", r=.28, stand=False, plain=True); plain((.12, .44, .33), "cast_iron", (2.72, 4.5, .01)); plain((.24, .60, .025), "cast_iron", (2.72, 4.5, 0))
    with k.moves("damper", (2.35, 4.98, 1.02), Y, motion.setting(0, 60, run=0)):                                                    # a flap at the mouth of the duct. Lever up: all goes up the stack; lever down: to the port
        rod((2.35, 4.80, 1.02), (2.35, 5.03, 1.02), .024, "steel"); rod((2.35, 5.00, .90), (2.35, 5.00, 1.36), .015, "steel"); rod((2.35, 5.00, 1.32), (2.35, 5.00, 1.46), .021, "timber"); rod((2.35, 4.95, .90), (2.35, 5.05, .90), .046, "cast_iron", 8)
    k.hand("damper", (3, 5.3, 1.4), "+x")
    # 8. gearbox and starting motor
    rod((CX, 5.06, CZ), (CX, 5.34, CZ), .20, "trim", 10); plain((.26, .20, .020), "cast_iron", (2.23, 5.56, .345)); rod((2.28, 5.56, .36), (2.28, 5.56, .80), .075, "paint", 10); k.pipe([(2.14, 5.56, .36), (2.14, 5.56, 1.36), (1.95, 5.56, 1.36)], .020, "copper", n=6, bend=0)
    k.casting([(-.70, .34), (.70, .34), (.70, .46), (.56, .48), (.56, 1.62), (.38, 1.96), (-.38, 1.96), (-.56, 1.62), (-.56, .48), (-.70, .46)], (CX, 5.82, 0), (CX, 5.30, 0), "cast_iron", edge=.014)
    plain((1.24, .62, .07), "cast_iron", (CX, 5.56, GZ - .035)); [k.bolt((CX + s * .592, y, GZ + .034), Z, .012) for s in (-1, 1) for y in (5.36, 5.76)]
    case = lambda r, x, a, b: [(x, a), (x, b)] + [(.42 + r * math.cos(math.radians(q)), .97 + r * math.sin(math.radians(q))) for q in range(100, 271, 34)]            # the case of the starting gears: a small wheel on the motor, a large one on the shaft
    k.extrude(case(.15, .86, .70, 1.30), (0, 5.76, 0), (0, 5.46, 0), "cast_iron", up=Z, edge=0); k.extrude(case(.115, .80, .77, 1.22), (0, 5.47, 0), (0, 5.445, 0), "paint", up=Z, edge=0); [k.bolt((x, 5.446, z), -Y, .012) for x, z in ((.37, 1.02), (.37, .92), (.75, 1.16), (.75, .82))]; rod((.42, 5.74, .97), (.42, 6.02, .97), .035, "steel", 8)
    with k.face((.42, 5.98, .97), Y): k.lathe([(0, 0), (.10, 0), (.135, .05), (.135, .44), (.10, .49), (0, .49)], "paint", n=14, cap=False); plain((.12, .07, .16), "paint", (0, .12, .16))
    plain((.18, .40, .54), "paint", (.43, 6.22, .34)); k.pipe([(.42, 6.52, .35), (.42, 6.52, 1.09), (.42, 6.28, 1.09)], .012, "steel", n=5, bend=0)            # with its wire
    # 9. generator, exciter, cooler, terminal box
    with k.moves("coupling", (CX, 6.02, GZ), Y, motion.turn(15)): rod((CX, 5.80, GZ), (CX, 6.20, GZ), .085, "steel", 8); rod((CX, 5.955, GZ), (CX, 6.085, GZ), .20, "trim", 12); [plain((.034, .152, .034), "cast_iron", (CX + math.cos(a) * .192, 6.02, GZ - .017 + math.sin(a) * .192)) for a in (0, tau / 4, tau / 2, tau * .75)]
    with k.face((CX, 0, GZ), Y): k.loft([k.oblong((0, 0, y), w, h, r, n=2) for y, w, h, r in ((6.16, 1.10, 1.0, .40), (6.24, 1.62, 1.50, .32), (8.52, 1.62, 1.50, .32), (8.60, 1.10, 1.0, .40))], "paint")
    turned([(0, 8.55), (.42, 8.55), (.42, 8.84), (.38, 8.88), (0, 8.88)], "paint", 14, z=GZ); rod((CX, 8.86, GZ), (CX, 8.95, GZ), .15, "cast_iron", 10)
    for i in range(12): a = 15 + 30 * i; o, t = out(a), out(a + 90); g = Vector((CX, 8.8815, GZ)); q = [g + o * r + t * w for r, w in ((.20, -.022), (.20, .022), (.34, .030), (.34, -.030))]; k.add(q if (q[1] - q[0]).cross(q[2] - q[0]).y > 0 else q[::-1], [[0, 1, 2, 3]], "dark", back=False)      # slots for its air
    for y in (6.60, 7.10, 7.60, 8.10): [plain((.07, .06, 1.02), "paint", (CX + s * .825, y, .52)) for s in (-1, 1)]
    for s in (-1, 1): plain((.28, 2.27, .185), "cast_iron", (CX + s * .72, 7.38, .345))
    plain((1.18, .03, .12), "cast_iron", (CX, 8.49, .345))
    plain((1.16, 1.90, .72), "paint", (CX, 7.36, 1.88)); plain((1.24, 1.98, .05), "paint", (CX, 7.36, 2.60))
    for s in (-1, 1): plain((.010, 1.66, .50), "dark", (CX + s * .581, 7.36, 2.00)); [plain((.060, 1.64, .014), "zinc", (CX + s * .598, 7.36, 2.055 + i * .12), rot=Matrix.Rotation(s * .6, 3, "Y")) for i in range(4)]
    plain((.90, .010, .50), "dark", (CX, 8.311, 2.00)); [plain((.88, .060, .014), "zinc", (CX, 8.328, 2.055 + i * .12), rot=Matrix.Rotation(-.6, 3, "X")) for i in range(4)]
    plain((.34, .60, .74), "paint", (.45, 7.56, 1.22)); plain((.40, .66, .025), "cast_iron", (.45, 7.56, 1.955)); k.wire_port("power", (.43, 7.56, 1.98), way="out")
    plain((.018, .50, .60), "cast_iron", (.274, 7.56, 1.29)); [plain((.024, .030, .10), "steel", (.262, 7.31, z)) for z in (1.36, 1.72)]; rod((.27, 7.75, 1.59), (.235, 7.75, 1.59), .022, "brass"); rod((.40, 7.42, .35), (.40, 7.42, 1.23), .024, "steel")            # its lid, and the pipe with the wires
    # 10. platform beside the cans: whoever looks after the upper ones stands on it
    [plain((.53, .350, .030), "steel", (2.685, 1.491 + i * .3627, .87)) for i in range(7)]; [plain((.04, 2.54, .055), "paint", (x, 2.58, .82)) for x in (2.45, 2.90)]; plain((.012, 1.84, .10), "paint", (2.935, 2.23, .89)); [plain((.05, .05, .86), "paint", (2.90, y, 0)) for y in (1.36, 2.50, 3.80)]; [plain((.05, .05, .52), "paint", (2.45, y, .35)) for y in (1.36, 3.80)]
    for y in (1.36, 2.20, 3.08): rod((2.91, y, .88), (2.91, y, 1.95), .019, "paint", 5)
    for z in (1.42, 1.95): rod((2.914, 1.34, z), (2.914, 3.10, z), .017, "paint", 5); rod((2.44, 3.824, z), (2.93, 3.824, z), .017, "paint", 5)
    for x in (2.46, 2.91): rod((x, 3.82, .88), (x, 3.82, 1.95), .019, "paint", 5)
    for y in (3.18, 3.62): plain((.022, .05, 1.90), "paint", (2.965, y, 0))
    for z in (.30, .58): rod((2.965, 3.18, z), (2.965, 3.62, z), .014, "steel")
    # 11. collision
    k.collide((0, 0, 0), (3, 9, 1.9)); k.collide((.03, .03, 1.9), (2.97, 1.21, 2.96)); k.collide((.38, 1.21, 1.9), (2.95, 3.86, 2.56)); k.collide((.64, 3.70, 1.9), (2.16, 5.10, 4.0)); k.collide((.78, 5.28, 1.9), (2.03, 8.36, 2.66)); k.collide((.25, 7.22, 1.9), (.80, 7.90, 2.16))
    return k
