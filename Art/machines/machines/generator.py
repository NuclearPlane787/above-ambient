"""Generator, 2 x 3 x 2 m; its exhaust stack stands .89 above. The first source of electric power: a slow gas engine that makes its own gas from charcoal and turns a dynamo by a belt.
Producer (riveted drum, back left): charcoal slides down the chute into its foot and glows there in too little air, which comes in by the slots; so it gives off a gas that still burns. The engine sucks it over
through the copper pipe. A person lights and rakes the fire through the door, sees by the brass sight hole whether it glows, and shuts the gas off with the valve on top.
Engine: gas from the pipe and air from the slotted brass cup on its elbow are fired in the lying cylinder at every second turn. The piston turns the crank in the open bed; the flywheel carries it through to the next stroke.
The water in the open box round the cylinder boils off and cools it. The exhaust goes through the pot, which deadens the noise, and up the stack.
On its left a shaft turns half as fast as the crank. The cam at its end lifts the rod to the rocker, which lets the gas in, and presses a lever in the box below, which lets the exhaust out. The shaft also spins
the governor: when its two brass balls fly out, the thin rod behind it keeps the gas valve shut for a stroke.
Dynamo (front left): a smooth cast ring; bolts from outside hold four poles in it, and in its open end one sees the copper coils on them, commutator and brushes. Two screws push it along its rails until the belt is tight. A steel pipe takes the wires from the box on its front to the slate board
with switch and voltmeter; the current leaves by the insulator on top of the post. To start: rake the fire, open the gas valve, turn the handle on the end of the crankshaft (a ratchet lets go of it when the engine fires), close the switch."""
CELLS, FAMILY = (2, 3, 2), "power"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

X, Y, Z, tau = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau
def way(deg): return Vector((math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0))

def loft(k, at, rows, mat, n=3, open=(), ring=False, **q):
    """A casting with round corners. rows: (height, half its width, half its depth, radius of the corners) from one end to the other. open: between which rows its front stays open; ring: the last row joins the first."""
    vs, m, c = [], 4 * n + 4, len(rows)
    for z, a, b, r in rows:
        r = min(r, a * .98, b * .98)
        for i, (u, v) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))): vs += [Vector(at) + Vector((u * (a - r), v * (b - r), z)) + way(90 * (i + j / n)) * r for j in range(n + 1)]
    k.add(vs, [[j * m + i, j * m + (i + 1) % m, (j + 1) % c * m + (i + 1) % m, (j + 1) % c * m + i] for j in range(c if ring else c - 1) for i in range(m) if not (j in open and i == 3 * n + 2)] + ([] if ring else [list(range(m))[::-1], [(c - 1) * m + i for i in range(m)]]), mat, smooth=True, **q)

def holed(k, at, axis, outline, r, thick, mat, n=20, **q):
    """A plate with a round hole at `at`. outline: its edge, points (right, up) round the hole."""
    def far(c, s):
        return max(f for (a, b), (d, e) in zip(outline, outline[1:] + outline[:1]) for u, v in ((d - a, e - b),) if abs(c * v - s * u) > 1e-9 for f in ((a * v - b * u) / (c * v - s * u),) if -1e-6 < ((f * c - a) * u + (f * s - b) * v) / (u * u + v * v) < 1 + 1e-6)
    A = [math.atan2(v, u) % tau for u, v in outline]; A = sorted(A + [i * tau / n for i in range(n) if all(abs(i * tau / n - a) > .07 for a in A)]); m = len(A); D = [(math.cos(a), math.sin(a)) for a in A]
    with k.face(at, axis): k.add([(f * c, f * s, z) for c, s in D for g in (far(c, s),) for f, z in ((r, 0), (g, 0), (g, thick), (r, thick))], [[i * 4 + e, (i + 1) % m * 4 + e, (i + 1) % m * 4 + (e + 1) % 4, i * 4 + (e + 1) % 4] for i in range(m) for e in range(4)], mat, **q)

def nuts(k, places, axis, r=.014, **q):
    """Nuts for half the triangles of k.bolt, r as there."""
    r *= k.style.bolt; [k.lathe([(0, 0), (r, 0), (r, r * .75), (0, r)], "steel", at=p, rot=onto(axis), n=6, cap=False, smooth=False, **q) for p in places]

def joint(k, at, axis, r, n=4, **q):
    """Two flanges bolted together on a pipe of radius r; the nuts look along the axis."""
    with k.face(at, axis): k.lathe([(0, -.014), (r * 1.75, -.014), (r * 1.75, .014), (0, .014)], "cast_iron", n=16, cap=False, **q); nuts(k, [way(45 + 360 * i / n) * r * 1.42 + Z * .013 for i in range(n)], Z, .011, **q)

def cock(k, at, out):
    """A brass drain cock on a wall at `at`; out: away from the wall."""
    at, out = Vector(at), Vector(out); p = at + out * .025; k.rod(at - out * .03, at + out * .045, .012, "brass", n=10, bevel=0); k.rod(p - Z * .06, p + Z * .025, .015, "brass", n=10, bevel=0); k.box((.012, .060, .012), "brass", at=p + Z * .027, rot=Matrix((out, Z.cross(out), Z)).transposed(), bevel=0)

def build(k):
    ex, sx, N, r, L = 1.30, .945, 72, .155, .60                                                   # middle of the engine, middle of its side shaft, turns a minute, crank, connecting rod
    C, Q, E, D = Vector((ex, 1.06, .80)), Vector((.50, 2.39, 0)), Vector((1.38, 2.71, 0)), Vector((.41, .405, .575))           # crankshaft, producer, exhaust pot, dynamo
    # 1. ports: charcoal in at the back left, the slate board with the wire in front on the right
    k.item_port("+y", 1, "charcoal", "in", deep=.23); k.switch_post((1.83, .25, 0), -Y, "power", way="out", moves="main_switch", needle="voltage", opens=30)
    # 2. foundation: an L of dressed stones under dynamo and engine; the wheel runs free beside it
    for y0, y1, cuts in ((.02, .41, (.02, .46, .88, 1.32, 1.73)), (.41, .80, (.02, .26, .70, 1.10, 1.73)), (.80, 1.18, (.88, 1.30, 1.73)), (1.18, 1.56, (.88, 1.10, 1.73)), (1.56, 1.93, (.88, 1.32, 1.73)), (1.93, 2.32, (.88, 1.08, 1.73))):
        for a, b in zip(cuts, cuts[1:]): k.box((b - a - .012, y1 - y0 - .012, .20), "stone", at=((a + b) / 2, (y0 + y1) / 2, 0), bevel=.014)
    k.box((1.626, .70, .183), "mortar", at=(.875, .412, 0), bevel=0, tone=.4); k.box((.766, 1.53, .181), "mortar", at=(1.305, 1.513, 0), bevel=0, tone=.4)
    # 3. bed: a moulded base, held at both ends by foundation bolts in round lugs, with a cock for the oil that drips from the crank; on it two cheeks that carry the crankshaft, a low sill in front, a wall with the cylinder's mouth behind
    loft(k, (ex, 1.31, 0), [(z, a, a + .505, a - .254) for a, z in ((.325, .197), (.325, .238), (.300, .252), (.272, .290), (.266, .350), (.284, .378), (.284, .410))], "paint")
    ends = [(ex + s * .19, y, 0) for s in (-1, 1) for y in (.488, 2.132)]; [k.lathe([(0, .197), (.047, .197), (.047, .252), (.039, .260), (0, .260)], "paint", at=p, n=14, cap=False) for p in ends]; nuts(k, [Vector(p) + Z * .259 for p in ends], Z, .021)
    cock(k, (ex, .518, .325), -Y)
    cheek = [(.54, .402), (1.52, .402), (1.52, 1.02), (1.42, 1.02), (1.29, .80), (.86, .80), (.78, .70), (.66, .635), (.54, .61)]
    for x in (ex - .23, ex + .23):
        k.casting(cheek, (x - .05, 0, 0), (x + .05, 0, 0), "paint", up=Z, flange=.032, web=.45)
        k.rod((x - .066, C.y, C.z), (x + .066, C.y, C.z), .088, "paint", n=18); k.rod((x - .073, C.y, C.z), (x + .073, C.y, C.z), .056, "brass", n=14, bevel=0); k.box((.106, .27, .040), "paint", at=(x, C.y, .795), bevel=.008)
        k.box((.114, .278, .006), "steel", at=(x, C.y, .7905), bevel=0); k.bolts((x, C.y - .113, .836), (x, C.y + .113, .836), 2, Z, .017); k.oiler((x, C.y, C.z + .084))
    k.casting([(-.187, 0), (.187, 0), (.187, .165), (-.187, .165)], (ex, .592, .405), (ex, .545, .405), "paint", up=Z, flange=.028, web=.45); k.rod((ex - .185, .567, .572), (ex + .185, .567, .572), .021, "paint", n=12, bevel=0); holed(k, (ex, 1.517, .80), -Y, [(-.186, -.40), (.186, -.40), (.186, .212), (-.186, .212)], .124, .057, "paint")
    with k.face((ex, 1.460, .80), -Y): nuts(k, [way(90 * i + 45) * .165 for i in range(4)], Z, .016)
    # 4. cylinder: steel liner, water box cast round it, open on top, on a saddle; head with its nuts
    jacket = [(z, math.sqrt(.0625 - (z - .80) ** 2), .255, .05) for z in (.562, .59, .635, .70, .80)] + [(1.02, .2592, .255, .05)]; edge = [(a - .05, z - .80) for z, a, _, _ in jacket]
    with k.face((ex, 1.448, .80), Y): k.lathe([(.107, 0), (.128, 0), (.128, .36), (.107, .36)], "steel", n=28, closed=True)
    loft(k, (ex, 1.815, 0), jacket + [(1.026, .273, .269, .06), (1.050, .273, .269, .06), (1.056, .261, .255, .05), (1.33, .272, .255, .05), (1.345, .298, .290, .07), (1.372, .298, .290, .07), (1.372, .262, .250, .045), (1.28, .258, .248, .045)], "paint", open=range(5), heat=.2)
    holed(k, (ex, 1.578, .80), -Y, edge + [(-x, z) for x, z in edge[::-1]], .126, .018, "paint", heat=.2); k.lathe([(.126, 0), (.196, 0), (.196, .052), (.126, .052)], "paint", at=(ex, 1.512, .80), rot=onto(Y), n=20, closed=True)
    loft(k, (ex, 1.815, 0), [(1.368, .301, .293, .073), (1.397, .301, .293, .073), (1.403, .295, .287, .067), (1.403, .264, .252, .047), (1.368, .264, .252, .047)], "steel", ring=True, n=3, heat=.2); k.oiler((ex, 1.489, 1.010))
    loft(k, (ex, 1.815, 0), [(1.290, .2585, .2485, .046), (1.302, .2585, .2485, .046)], "water", heat=.2); loft(k, (ex, 1.815, 0), [(.40, .215, .225, .05), (.425, .20, .21, .05), (.475, .157, .178, .05), (.625, .160, .185, .05)], "paint"); k.nameplate((ex, 1.561, 1.21), wide=.26)
    with k.face((ex, 2.066, .80), Y): k.lathe([(0, 0), (.190, 0), (.196, .006), (.196, .056), (.188, .064), (0, .064)], "cast_iron", n=24, cap=False, heat=.25); nuts(k, [way(a + b) * .166 + Z * .063 for a in (0, 180) for b in (-40, 0, 40)], Z, .017)
    cock(k, (1.055, 1.93, .70), -X)
    # 5. crankshaft with flywheel and pulley; rod; piston
    pin, wrist = C + Y * r, C + Y * (r + L); web = [(r + .050 * math.cos(a), .050 * math.sin(a)) for a in [math.radians(d) for d in (-80, -40, 0, 40, 80)]] + [(.03, .062)] + [(.20 * math.cos(a), .20 * math.sin(a)) for a in [math.radians(116 + 8 * i) for i in range(17)]] + [(.03, -.062)]
    with k.moves("wheel", C, X, motion.turn(N), bearing=.10):
        k.rod((.655, C.y, C.z), (1.21, C.y, C.z), .040, "steel", n=16, bevel=0); k.rod((1.39, C.y, C.z), (1.962, C.y, C.z), .040, "steel", n=16, bevel=0); k.bolt((1.960, C.y, C.z), X, .022); k.rod(pin - X * .09, pin + X * .09, .036, "steel", n=16, bevel=0)
        for s in (-1, 1): [k.casting(web, C + X * (s * .080 - .024), C + X * (s * .080 + .024), "steel", up=Z, edge=.006), k.rod(C + X * s * .100, C + X * s * .118, .060, "steel", n=16)]      # a boss round the shaft: without it the two run into each other like a trumpet
        k.flywheel((1.86, C.y, C.z), X, .66, .14); k.pulley((.76, C.y, C.z), X, .30, .11)
    with k.moves("rod", pin, X, motion.crank_rod(r, L, N, Y), mates=("wheel", "piston")):
        k.casting([(-.068, -.042), (-.042, -.072), (.045, -.072), (.092, -.042), (.092, .042), (.045, .072), (-.042, .072), (-.068, .042)], pin - X * .046, pin + X * .046, "steel", up=Z, edge=.006); k.rod(pin - X * .0515, pin + X * .0515, .050, "brass", n=14, bevel=0)
        k.lathe([(0, 0), (.036, 0), (.026, .49), (0, .49)], "steel", at=pin + Y * .085, rot=onto(Y), n=12, cap=False); k.rod(wrist - X * .036, wrist + X * .036, .036, "steel", n=12, bevel=0)
        nuts(k, [pin + Vector((0, -.066, s * .046)) for s in (-1, 1)], -Y, .013); k.lathe([(0, 0), (.008, 0), (.008, .022), (.024, .030), (.024, .062), (.010, .076), (0, .078)], "brass", at=pin + Z * .070, n=10, cap=False)
    with k.moves("piston", wrist, Y, motion.crank_slide(r, L, N), bearing=.125, mates=("rod",)):
        k.lathe([(.086, -.12), (.100, -.12), (.104, -.114), (.104, .10), (.086, .10)], "steel", at=wrist, rot=onto(Y), n=16, closed=True); k.lathe([(0, .088), (.090, .088)], "dark", at=wrist, rot=onto(Y), n=12, cap=False)
    k.belt_drive((.76, C.y, C.z), .302, (.76, D.y, D.z), .092, X, .085, turns=N)
    # 6. starting handle: a ratchet lets go of it as soon as the engine runs, so it hangs still
    with k.moves("starting_handle", C, X, motion.setting(0, 360, run=0), bearing=.06):
        k.rod((.598, C.y, C.z), (.672, C.y, C.z), .036, "cast_iron", n=14); k.box((.022, .046, .245), "steel", at=(.611, C.y, .553), bevel=0, taper=(1, 1.25)); k.rod((.616, C.y, .577), (.590, C.y, .577), .011, "steel", n=8, bevel=0); k.lathe([(0, 0), (.017, .004), (.020, .05), (.016, .104), (0, .110)], "timber", at=(.600, C.y, .577), rot=onto(-X), n=12, cap=False)
    # 7. side shaft: its two gears in a case with bolted covers and a brass plug for the oil, a cam behind, a bearing on the head; governor on its own column
    with k.face((sx, C.y, C.z), -X): k.lathe([(0, .060), (.058, .060), (.086, .044), (.088, .028), (.114, .028), (.114, -.002), (.090, -.004), (.090, -.058), (0, -.058)], "cast_iron", n=20, cap=False); nuts(k, [way(60 * i + 30) * .101 + Z * .027 for i in range(6)], Z, .010)
    with k.face((sx, C.y, .66), -Y): k.lathe([(0, .102), (.028, .102), (.030, .086), (.085, .086), (.085, .066), (.074, .062), (.074, -.074), (0, -.074)], "cast_iron", n=18, cap=False); nuts(k, [way(90 * i + 45) * .062 + Z * .085 for i in range(4)], Z, .011)
    k.lathe([(0, 0), (.019, 0), (.019, .022), (.012, .030), (0, .030)], "brass", at=(.974, C.y, C.z + .086), n=10, cap=False); k.box((.070, .11, .10), "cast_iron", at=(1.020, C.y, .60), bevel=0)
    with k.moves("side_shaft", (sx, 1.41, .66), Y, motion.turn(N / 2), bearing=.10):
        k.rod((sx, C.y, .66), (sx, 2.27, .66), .017, "steel", n=10, bevel=0); k.rod((sx, 2.197, .646), (sx, 2.233, .646), .048, "steel", n=20, bevel=0); k.bolt((sx, 2.268, .66), Y, .014)
    k.box((.25, .045, .050), "cast_iron", at=(1.06, 2.10, .635), bevel=.008); k.rod((sx, 2.068, .66), (sx, 2.132, .66), .036, "cast_iron", n=12); k.oiler((sx, 2.10, .692))
    g = Vector((sx, 1.41, 0)); k.box((.12, .055, .050), "paint", at=(1.00, g.y, .635), bevel=.008); k.lathe([(0, -.058), (.040, -.058), (.056, -.035), (.056, .035), (.036, .058), (.024, .075), (.020, .24), (.028, .30), (.028, .33), (0, .33)], "paint", at=g + Z * .66, n=14, cap=False)
    with k.moves("governor", g + Z, Z, motion.turn(2 * N), bearing=.05):
        k.rod(g + Z * .98, g + Z * 1.30, .010, "steel", n=8, bevel=0); k.lathe([(0, 0), (.024, 0), (.026, .012), (.020, .030), (.009, .036), (.014, .046), (0, .056)], "brass", at=g + Z * 1.262, n=12, cap=False); k.lathe([(0, 0), (.030, 0), (.030, .010), (.022, .014), (.022, .026), (.030, .030), (.030, .040), (0, .040)], "brass", at=g + Z * 1.035, n=12, cap=False)
        for s in (-1, 1):
            o = way(-31) * s; b = g + o * .100 + Z * 1.165; k.lathe([(.036 * math.sin(i * math.pi / 6), -.036 * math.cos(i * math.pi / 6)) for i in range(7)], "brass", at=b, n=10, cap=False); k.rod(g + o * .018 + Z * 1.276, b, .0065, "steel", n=6, bevel=0); k.rod(g + o * .020 + Z * 1.055, b - o * .012 + Z * .012, .0055, "steel", n=6, bevel=0)
    # 8. valve chest behind the head: gas valve with spring and rocker above; the lever of the exhaust valve lies in the box under the cam
    loft(k, (ex, 2.215, 0), [(.575, .092, .078, .03), (.60, .105, .092, .035), (1.005, .105, .092, .035), (1.015, .120, .102, .035), (1.045, .120, .102, .035)], "cast_iron", heat=.26); nuts(k, [(ex + u * .098, 2.215 + v * .080, 1.044) for u in (-1, 1) for v in (-1, 1)], Z, .012)
    with k.face((ex, 2.305, .873), Y): loft(k, (0, 0, 0), [(0, .080, .102, .026), (.012, .080, .102, .026), (.017, .074, .096, .020)], "cast_iron", heat=.26); nuts(k, [(u * .058, v * .080, .016) for u in (-1, 1) for v in (-1, 1)], Z, .012)
    k.lathe([(0, 0), (.066, 0), (.066, .095), (.080, .100), (.080, .120), (.030, .128), (.022, .160), (0, .160)], "cast_iron", at=(ex, 2.215, 1.042), n=14, cap=False, heat=.2); k.spring((ex, 2.215, 1.172), (ex, 2.215, 1.284), .029, 3, .0065, loose=True)
    P, top, low = Vector((1.145, 2.215, 1.352)), Vector((ex, 2.215, 1.338)), Vector((sx, 2.215, 1.350))
    with k.moves("inlet_valve", (ex, 2.215, 1.2), -Z, motion.slide(.0217, N / 2)): k.rod((ex, 2.215, 1.19), (ex, 2.215, 1.322), .009, "steel", n=8, bevel=0); k.lathe([(0, 0), (.030, 0), (.036, .005), (.036, .012), (.016, .018), (0, .018)], "steel", at=(ex, 2.215, 1.283), n=14, cap=False)
    with k.moves("rocker", P, Y, motion.rock(8.05, N / 2), bearing=.04, mates=("push_rod", "inlet_valve")):
        k.rod(P - Y * .037, P + Y * .037, .025, "steel", n=12, bevel=0); k.bar(P, low, .032, .020, "steel", up=Y); k.bar(P, top, .032, .020, "steel", up=Y); [k.rod(p - Y * .016, p + Y * .016, .016, "steel", n=10, bevel=0) for p in (top, low - Z * .002)]
    for y in (2.170, 2.260): k.bar((1.205, y, 1.03), (P.x, y, P.z + .018), .040, .012, "cast_iron", up=Y)
    k.rod((P.x, 2.155, P.z), (P.x, 2.275, P.z), .011, "steel", n=8, bevel=0)
    with k.moves("push_rod", (sx, 2.215, 1.0), Z, motion.slide(.028, N / 2), bearing=.05, mates=("side_shaft",)): k.rod((sx, 2.215, .72), (sx, 2.215, 1.334), .009, "steel", n=8, bevel=0); k.box((.020, .036, .050), "steel", at=(sx, 2.215, .716), bevel=.004); k.rod((sx, 2.202, .713), (sx, 2.228, .713), .019, "steel", n=12, bevel=0)
    k.box((.26, .030, .030), "cast_iron", at=(1.075, 2.215, .935), bevel=.005); k.rod((sx, 2.215, .922), (sx, 2.215, .978), .022, "cast_iron", n=12, bevel=0)
    k.casting([(.900, .530), (1.10, .487), (1.36, .487), (1.36, .592), (1.20, .592), (1.10, .584), (.900, .584)], (0, 2.254, 0), (0, 2.176, 0), "cast_iron", up=Z, edge=.008)
    # the governor's rod: a lever in the groove of its sleeve, a trip at the push rod
    k.bar((sx + .024, g.y, 1.055), (.990, 1.47, 1.055), .022, .010, "steel", up=Z); k.rod((.990, 1.455, 1.055), (.990, 2.215, 1.055), .006, "steel", n=6, bevel=0); k.bar((.990, 2.215, .955), (.990, 2.215, 1.075), .022, .010, "steel", up=X); k.bar((.990, 2.215, 1.055), (.950, 2.215, 1.055), .020, .010, "steel", up=Z)
    # 9. gas: from the drum through its valve, over the engine and down into the valve cage; on the cage's other side a copper elbow carries the slotted cup where the air comes in
    k.lathe([(.078, -.03), (.078, .006), (.048, .014), (.046, .027), (.0625, .029), (.0625, .0425), (0, .0425)], "cast_iron", at=Q + Z * 1.254, n=16, cap=False, heat=.25); v = k.valve(Q + Z * 1.386, Z, .036, up=(-.79, -.61, 0), length=.18, name="gas_valve", heat=.2)
    k.lathe([(0, 0), (.0625, 0), (.0625, .013), (.044, .018), (.040, .030), (0, .030)], "cast_iron", at=Q + Z * 1.4755, n=16, cap=False, heat=.2); nuts(k, [Q + way(90 * i + 38) * .047 + Z * z for i in range(4) for z in (1.307, 1.488)], Z, .010)
    k.pipe([Q + Z * 1.480, Q + Z * 1.64, (ex, Q.y, 1.64), (ex, Q.y, 1.095), (ex, 2.255, 1.095)], .036, "copper", n=10, bend=.10, heat=lambda p: max(.05, .22 - .2 * (p.x - Q.x))); joint(k, (ex, 2.334, 1.095), Y, .036)
    k.lathe([(0, -.040), (.043, -.040), (.043, .040), (0, .040)], "brass", at=(.93, Q.y, 1.64), rot=onto(X), n=12, cap=False); k.lathe([(0, -.022), (.057, -.022), (.057, .022), (0, .022)], "brass", at=(.93, Q.y, 1.64), rot=onto(X), n=6, cap=False, smooth=False)
    air = Vector((1.485, 2.215, 1.170)); joint(k, (1.380, 2.215, 1.096), X, .027, 2); k.pipe([(1.35, 2.215, 1.096), (air.x, 2.215, 1.096), air + Z * .012], .025, "copper", n=10, bend=.05); k.lathe([(0, 0), (.032, 0), (.048, .014), (.048, .068), (.038, .080), (0, .086)], "brass", at=air, n=12, cap=False)
    [k.box((.012, .008, .040), "dark", at=air + way(60 * i) * .0455 + Z * .020, rot=Matrix.Rotation(math.radians(60 * i + 90), 3, "Z"), bevel=0) for i in range(6)]
    # 10. exhaust: a short hot pipe into the pot, the stack on top of it, a stay to the water box
    k.rod((1.32, 2.29, .66), (1.32, 2.49, .66), .046, "cast_iron", n=14, bevel=0, heat=.34); joint(k, (1.32, 2.320, .66), Y, .046, heat=.33); joint(k, (1.32, 2.486, .66), Y, .046, heat=.32); k.lathe([(0, 0), (.051, 0), (.051, .036), (.072, .070), (.072, .125), (0, .125)], "cast_iron", at=(1.32, 2.49, .66), rot=onto(Y), n=16, cap=False, heat=.31)
    k.lathe([(0, 0), (.212, 0), (.212, .022), (.167, .026), (.165, .355), (.198, .360), (.198, .402), (.165, .407), (.165, .650), (.150, .725), (.105, .788), (0, .800)], "cast_iron", at=E, n=22, cap=False, heat=.28); nuts(k, [E + way(60 * i + 15) * .183 + Z * .400 for i in range(6)], Z, .014); nuts(k, [E + way(90 * i + 45) * .191 + Z * .022 for i in range(4)], Z, .015)
    k.flue(E + Z * .796, .066, 2.02, rings=2, heat=.30)
    k.lathe([(.064, 0), (.080, 0), (.080, .032), (.064, .032)], "paint", at=E + Z * 1.354, n=16, closed=True); k.bar((1.405, 2.085, 1.370), (1.392, 2.645, 1.370), .030, .012, "paint", up=Z)
    # 11. producer: cast foot with a ring of air slots, riveted drum, door for ash and lighting, sight hole
    k.lathe([(0, 0), (.302, 0), (.302, .024), (.264, .028), (.262, .110), (0, .110)], "cast_iron", at=Q, n=26, cap=False, soot=.3); k.lathe([(.185, .162), (.262, .162), (.262, .220), (.246, .242), (.185, .242)], "cast_iron", at=Q, n=26, closed=True, heat=.25, soot=.3); k.lathe([(.175, .104), (.175, .170)], "dark", at=Q, n=22, cap=False, heat=1.0, frost=0)
    nuts(k, [Q + way(90 * i + 38) * .283 + Z * .024 for i in range(4)], Z, .015)
    for i in range(10):
        o = way(36 * i + 18); k.box((.060, .060, .058), "cast_iron", at=Q + o * .230 + Z * .107, rot=Matrix((Z.cross(o), o, Z)).transposed(), bevel=0, heat=.28, frost=.4)
    k.drum(Q + Z * .705, Z, .235, .93, "paint", ends=.09, rings=2, gap=.20, heat=lambda p: .26 if p.z < .7 else .18, soot=lambda p: max(0, .7 - 1.6 * (p - Q - way(218) * .24 - Z * .72).length))
    o = way(218)
    with k.face(Q + o * .185 + Z * .45, o): k.box((.285, .305, .080), "cast_iron", bevel=.008, heat=.25)
    k.door(Q + o * .262 + Z * .45, o, .18, .20, heat=.83, hinge=1); o = way(236)
    with k.face(Q + o * .232 + Z * .95, o): k.lathe([(.036, 0), (.060, 0), (.060, .030), (.049, .040), (.036, .036)], "brass", n=16, closed=True); k.lathe([(0, .018), (.0365, .018)], "dark", n=16, cap=False, heat=.66, frost=0)      # only a dull red: up here is gas, the fire lies below
    # 12. the charcoal's way in: from the rollers down a steel chute, between cheeks bolted to the port's and to a cast mouth with a hanging flap
    slope = lambda y: .328 + (y - 2.610) * .8434; slab = lambda p, out, mat: k.add(p + [q + out for q in p], [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], mat)
    k.bar((.5 - .345, 2.7725, .425), (.5 + .345, 2.7725, .425), .040, .012, "paint", up=Y); slab([Vector((.5 + s * x, y, slope(y))) for s, x, y in ((-1, .333, 2.780), (1, .333, 2.780), (1, .140, 2.632), (-1, .140, 2.632))], Z * -.010, "steel")
    for s in (-1, 1):
        a, b = Vector((.5 + s * .336, 2.778, 0)), Vector((.5 + s * .171, 2.650, 0)); o = Z.cross(b - a).normalized() * s; slab([a + Z * .400, b + Z * .300, b + Z * .546, a + Z * .570], o * .012, "paint"); slab([a + Z * .460, b + Z * .340, b + Z * .540, a + Z * .564], o * -.005, "steel")
        k.rod(a + o * .005 + Z * .570, b + o * .005 + Z * .546, .011, "paint", n=8, bevel=0); nuts(k, [a.lerp(b, t) + o * .012 + Z * z for t, z in ((.17, .435), (.17, .530), (.80, .425))], o, .011)
    for x, z, w, h in ((0, .268, .35, .045), (0, .505, .35, .045), (-.155, .30, .040, .22), (.155, .30, .040, .22)): k.box((w, .140, h), "cast_iron", at=(.5 + x, 2.595, z), bevel=0 if h > w else .008, heat=.2)
    k.box((.29, .020, .215), "dark", at=(.5, 2.617, .30), bevel=0, frost=.2); k.bar((.5, 2.655, .505), (.5, 2.632, .415), .262, .008, "steel", up=Y)
    k.rubble(lambda u, v, h: (.5 + (u - .5) * (.256 + .372 * v), 2.632 + .136 * v, slope(2.632 + .136 * v) + h), lambda u, v: (.025 + .03 * math.sin(math.pi * u)) * min(1, 3.2 - 3 * v), (5, 3), (.045, .08), 8, "dark", rough=.012, soot=0)
    # 13. dynamo: smooth cast yoke with four poles bolted to it, on a cradle that slides on rails; open end with field coils, commutator and brushes, closed end towards the belt
    k.extrude([(-.229, .246), (.235, .246), (.235, .280), (.175, .305)] + [(.234 * math.cos(math.radians(a)), D.z + .234 * math.sin(math.radians(a))) for a in (-50, -70, -90, -110, -130)] + [(-.175, .305), (-.229, .280)], (.26, D.y, 0), (.56, D.y, 0), "paint", up=Z, edge=.004)
    for x in (.31, .51):
        k.box((.060, .562, .050), "cast_iron", at=(x, .459, .198), bevel=0); nuts(k, [(x, D.y + s * .205, .285) for s in (-1, 1)], Z, .015); k.box((.050, .024, .070), "cast_iron", at=(x, .722, .240), bevel=0); k.rod((x, .635, .270), (x, .765, .270), .010, "steel", n=8, bevel=0); nuts(k, [(x, .640, .270), (x, .758, .270)], Y, .016)
    with k.face(D, X):
        k.lathe([(.212, -.20), (.272, -.20), (.279, -.193), (.279, -.152), (.262, -.140), (.262, -.05), (.262, .05), (.262, .140), (.279, .152), (.279, .193), (.272, .20), (.212, .20)], "paint", n=36, closed=True, heat=.18)
        for a in (45, 135, 225, 315): o = way(a); k.box((.082, .216, .034), "paint", at=o * .243, rot=Matrix((Z.cross(o), Z, o)).transposed(), bevel=.008, heat=.18); [k.bolt(o * .276 + Z * z, o, .018) for z in (-.062, .062)]      # flats where the bolts of the poles sit
        k.lathe([(.246, .194), (.268, .194), (.268, .212), (.246, .212)], "steel", n=32, closed=True); k.lathe([(0, .200), (.250, .200), (.248, .224), (.206, .226), (.196, .238), (.050, .246), (.050, .288), (0, .288)], "paint", n=26, cap=False, heat=.18)
        nuts(k, [way(60 * i + 30) * .228 + Z * .224 for i in range(6)], Z, .011); [k.box((.016, .014, .140), "paint", at=way(60 * i) * .056 + Z * .243, rot=Matrix((Z.cross(way(60 * i)), Z * -1, way(60 * i))).transposed(), bevel=0, heat=.18) for i in range(6)]
    p = D + Z * .260; k.lathe([(0, 0), (.026, 0), (.026, .010), (.014, .016), (0, .016)], "steel", at=p, n=10, cap=False); k.lathe([(.017, -.007), (.031, -.007), (.031, .007), (.017, .007)], "steel", at=p + Z * .040, rot=onto(X), n=12, closed=True)      # an eye to lift it by
    with k.face(D - X * .20, -X):                                                                 # the open end: z runs out of the machine
        k.lathe([(.205, -.004), (.268, -.004), (.268, .012), (.262, .018), (.205, .018)], "steel", n=32, closed=True); k.lathe([(0, -.094), (.2125, -.094)], "dark", n=24, cap=False)
        for a in (90, 210, 330): o = way(a); p, q = o * .240 + Z * .014, o * .040 + Z * .115; u = Z.cross(o).cross(q - p).normalized(); k.bar(p, q, .052, .020, "paint", up=u); k.bolt(p + (q - p) * .11 + u * .009, u, .014)
        k.lathe([(0, .085), (.042, .085), (.048, .091), (.048, .150), (.040, .158), (0, .158)], "paint", n=16, cap=False); k.lathe([(.030, .156), (.030, .164), (.022, .170), (0, .170)], "brass", n=14, cap=False); k.oiler((0, .045, .137), Y)
        k.lathe([(.122, .046), (.138, .046), (.138, .061), (.122, .061)], "brass", n=22, closed=True)
        for a in (45, 135, 225, 315):                                                             # a pole with its shoe, three layers of thick copper wound round it
            o = way(a); t = Z.cross(o); rot = Matrix((t, Z, o)).transposed(); k.box((.090, .064, .078), "cast_iron", at=o * .138 - Z * .064, rot=rot, bevel=0, heat=.18); k.box((.112, .058, .014), "cast_iron", at=o * .136 - Z * .064, rot=rot, bevel=0, heat=.18)
            for q in (.160, .178, .196): k.pipe([t * -.064 + o * q - Z * .094, t * -.064 + o * q - Z * .012, t * .064 + o * q - Z * .012, t * .064 + o * q - Z * .094], .0094, "copper", n=6, bend=.024, heat=.25)
        for a in (45, 135, 225, 315): o = way(a); rot = Matrix((Z.cross(o), Z * -1, o)).transposed(); k.box((.030, .046, .060), "brass", at=o * .100 + Z * .030, rot=rot, bevel=0); k.box((.022, .036, .014), "dark", at=o * .090 + Z * .030, rot=rot, bevel=0)
    with k.moves("dynamo", D, X, motion.turn(round(N * .302 / .092, 1))):
        k.rod((.07, D.y, D.z), (.825, D.y, D.z), .022, "steel", n=12, bevel=0); k.lathe([(0, -.050), (.088, -.050), (.092, 0), (.088, .050), (.074, .050), (.070, .028), (.034, .028), (.030, .058), (0, .058)], "trim", at=(.76, D.y, D.z), rot=onto(X), n=18, cap=False)
        with k.face(D - X * .20, -X):
            k.lathe([(0, .060), (.088, .060), (.093, .055), (.093, -.008), (0, -.008)], "copper", n=20, cap=False, heat=.25); k.lathe([(0, -.046), (.131, -.046), (.131, -.088), (0, -.088)], "cast_iron", n=20, cap=False, heat=.25)
            for i in range(20): o, w = way(18 * i), way(18 * i + 16); k.extrude([(-.010, -.006), (.010, -.006), (0, .007)], o * .090 - Z * .002, w * .126 - Z * .040, "copper", up=Z, edge=0, heat=.25)
    # its terminals behind a lid in front; the pipe with the wires along the foundation and up the post to the board
    k.box((.15, .118, .125), "paint", at=(D.x, .1465, .430), bevel=.008); k.box((.125, .012, .098), "cast_iron", at=(D.x, .085, .4435), bevel=.003); nuts(k, [(D.x + s * .047, .079, .4925) for s in (-1, 1)], -Y, .010)
    k.pipe([(D.x, .163, .445), (D.x, .163, .2125), (1.83, .163, .2125), (1.83, .183, .32), (1.83, .183, 1.235)], .012, "steel", n=8, bend=.06); [k.box((.022, .050, .030), "cast_iron", at=(x, .163, .197), bevel=0) for x in (.95, 1.50)]; [k.box((.046, .056, .022), "cast_iron", at=(1.83, .194, z), bevel=0) for z in (.62, 1.0)]
    # 14. what a person works, and where one walks
    k.hand("switch", (1.83, .02, 1.36)); k.hand("starting handle", (.50, C.y, .58), "-x"); k.hand("gas valve", v, "-x"); k.hand("fire door", Q + way(218) * .40 + Z * .47, "-x")
    k.collide((0, 0, 0), (2, 3, 1.9)); k.collide((1.21, 2.52, 1.9), (1.55, 2.90, 2.9))
    return k
