"""Crystal puller, 3 x 3 x 5 m, a draft. A Czochralski furnace: out of a pot of molten silicon at 1,420 C it pulls one single crystal, 11 cm thick and 1.5 m long.
Lumps of pure silicon come in on the left and fall into a white quartz pot. When the furnace stands open, the hoist on its swinging arm sets the full pot into it.
The furnace is pumped empty (dust pot and pump at the back on the left) and flushed with argon, which enters at the top of the tube and leaves below with the dust. Copper bars from the console feed the graphite heater.
A seed on a wire dips into the melt. Head, wire and crystal turn one way; the pot turns the other way and rises as the melt sinks, by the drive under the furnace. The winch in the head lifts 2 mm a minute: 13 hours for 1.5 m, with melting and cooling a day.
A person looks down through the slanting window on the melt and the bright edge of the crystal; the telescope beside it measures how thick the crystal is, the pyrometer on the pot how hot the heater is; the console sets heat and speeds and draws the curve. The walls of furnace and gate are double and full of water:
a pipe brings it to the pot of the furnace, from there it climbs by one hose into the lid, by a second into the gate, and a third leads it to the pipe that takes it away.
At the end the crystal hangs in the slim tube and the gate below it is shut. The ram lifts sleeve and tube, the arms swing the tube to the right over the cradle, its door now before the platform: there one lowers the crystal, cuts it off the wire and hangs up a new seed.
The trough stands upright to take the crystal, its ram lays it down, and it leaves in front. With the bolts of the lid undone the arms take gate and lid along: so the furnace is opened, cleaned and filled.
Why this size: 30 kg of lumps need a pot 38 cm wide; heater, felt and water jacket make a furnace of 1.2 m of it. Height: .6 m for the drive, which lifts the pot by .2 so that the melt always stands at 1.2 m, before the window at 1.3 m: so a person on the floor looks down on it; .5 m pot, .8 m lid; .2 m gate; 2.1 m tube, for the crystal with seed and weight
has to hang above the shut gate; .75 m head: 5 m, and only a shorter crystal would make it lower. Width and depth: the tube has to swing clear of the furnace, so the arms are 1.4 m long, with the column behind; pot, furnace and cradle stand side by side: 3 x 3 m.
Real ones for such crystals are 5 to 6 m tall. Furnace and column stand on one heavy casting, because the slightest shaking spoils the crystal."""
CELLS, FAMILY = (3, 3, 5), "heat"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

def build(k):
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); rad = math.radians; A, C = Vector((1.5, 1.09, 0)), Vector((1.5, 2.5, 0))      # the furnace's axis; the column: 1.41 from it, as from the pot of silicon at (.5, 1.5) and the cradle at (2.5, 1.5)
    def bx(lo, hi, mat, bevel=0, **o): k.box([b - a for a, b in zip(lo, hi)], mat, at=((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]), bevel=bevel, **o)
    def cyl(a, b, r, mat, n=10, **o): k.rod(a, b, r, mat, n=n, bevel=0, **o)
    def turned(line, mat, n=26, at=A, **o): k.lathe(line, mat, at=at, n=n, cap=False, back=False, **o)                                     # a sheet nobody sees from behind
    def ring(r0, r1, z0, z1, mat, n=20, at=A, **o): k.lathe([(r0, z0), (r1, z0), (r1, z1), (r0, z1)], mat, at=at, n=n, closed=True, **o)
    def on(deg, r, z=0.0): return A + Vector((r * math.cos(rad(deg)), r * math.sin(rad(deg)), z))
    def line(points, r, mat, n=6, c=.06, **o):                                                                                             # a pipe whose corners are cut once, for few triangles
        P = [Vector(p) for p in points]; k.pipe([P[0]] + [q for a, b, d in zip(P, P[1:], P[2:]) for q in (b + (a - b).normalized() * min(c, (a - b).length * .45), b + (d - b).normalized() * min(c, (d - b).length * .45))] + [P[-1]], r, mat, n=n, bend=0, **o)
    def dial(at, axis, r=.055, turn=-.6):
        with k.face(at, axis): k.lathe([(r, 0), (r, .030), (r * .80, .026)], "brass", n=9, cap=False, back=False); k.lathe([(r * .80, .026), (0, .026)], "porcelain", n=9, cap=False, back=False); k.box((.008, r * .8, .004), "dark", at=(-math.sin(turn) * r * .22, math.cos(turn) * r * .22, .025), rot=Matrix.Rotation(turn, 3, "Z"), bevel=0)
    def wheel(at, axis, r=.10, back=.07):
        with k.face(at, axis): k.lathe([(r * .84, -.012), (r, -.012), (r, .012), (r * .84, .012)], "trim", n=12, closed=True); [k.box((r * 1.76, .020, h), "trim", at=(0, 0, -h / 2), rot=Matrix.Rotation(a, 3, "Z"), bevel=0) for a, h in ((.3, .015), (.3 + math.pi / 2, .010))]; k.rod((0, 0, -back), (0, 0, .018), .016, "steel", n=6, bevel=0)
    # 1. ports; their legs are plain posts, to save triangles
    k.item_port("-x", 1, "silicon", "in", deep=.24, legs=False); k.item_port("-y", 2, "crystal", "out", deep=.36, legs=False)
    for side, along, q in (("-x", 1.5, .37), ("-y", 2.5, .35)):
        with k.on(side, along): [k.box((.05, .05, .40), "paint", at=(e * q, .12, 0), bevel=0) for e in (-1, 1)]
    for cell, name, way in ((1, "cooling water", "in"), (0, "cooling water", "out"), (2, "argon", "in")):
        k.pipe_port("+y", cell, name, way, deep=.20, stand=False, plain=True)
        with k.on("+y", cell + .5): k.box((.07, .06, .40), "paint", at=(0, .14, 0), bevel=0)
    # 2. bed under furnace and column, four cast legs, and between them the drive of the pot: shaft, crosshead on two guides, wheel and motor
    k.loft([k.oblong((1.5, 1.58, z), w, d, .14, 1) for z, w, d in ((0, 1.32, 2.40), (.16, 1.32, 2.40), (.20, 1.26, 2.34))], "paint", smooth=False)
    for a in (-1, 1):
        for b in (-1, 1): k.loft([k.oblong((1.5 + a * r, 1.09 + b * r, z), w, w, .035, 1) for z, r, w in ((.19, .45, .25), (.58, .43, .18))], "paint", smooth=False)
    turned([(.40, .56), (.71, .56), (.72, .640), (.60, .640)], "paint", n=16); turned([(.0, .565), (.41, .565)], "cast_iron", n=12)
    cyl(A + Z * .19, A + Z * .57, .045, "steel", n=8); bx((.99, 1.02, .43), (2.01, 1.16, .50), "cast_iron"); [cyl(A + Vector((e * .46, 0, .19)), A + Vector((e * .46, 0, .57)), .024, "steel", n=6) for e in (-1, 1)]
    with k.moves("pot_drive", A + Z * .32, (0, 0, -1), motion.turn(8), bearing=.06): ring(.325, .38, .295, .345, "trim", n=12); [k.box((.66, .045, h), "trim", at=A + Z * (.32 - h / 2), rot=Matrix.Rotation(a, 3, "Z"), bevel=0) for a, h in ((.2, .030), (.2 + math.pi / 2, .022))]
    cyl((1.64, .675, .32), (1.82, .675, .32), .055, "paint", n=9); bx((1.67, .635, .19), (1.79, .715, .28), "cast_iron"); cyl((1.34, .675, .32), (1.65, .675, .32), .014, "steel", n=6); bx((1.335, .65, .19), (1.37, .70, .345), "cast_iron")
    k.lathe([(0, 0)] + [(.031 if j % 2 else .019, .016 * j) for j in range(7)] + [(0, .096)], "steel", at=(1.452, .675, .32), rot=onto(X), n=5, cap=False)                      # the worm that turns the wheel
    # 3. furnace: double-walled pot, over it a bell with one flat place for the window, clamps that reach over both rings
    turned([(.598, .64), (.685, .64), (.685, .70), (.598, .70)], "steel", n=16, heat=.15); turned([(.60, .69), (.60, 1.05)], "paint", n=18, heat=.2); turned([(.598, 1.04), (.685, 1.04), (.685, 1.11), (.60, 1.11)], "steel", n=18, heat=.2); turned([(.60, 1.11), (.67, 1.11), (.67, 1.17), (.56, 1.17)], "steel", n=18, heat=.2)
    G = -108; u, T = Vector((math.cos(rad(G)), math.sin(rad(G)), 0)), Vector((-math.sin(rad(G)), math.cos(rad(G)), 0)); F = A + u * .60 * math.cos(rad(15)) + Z * 1.3025; w = u * math.cos(rad(25)) + Z * math.sin(rad(25))      # G: which way the window looks; F: its middle on the wall, w: its axis
    B, bell, E = [rad(G + 15 + 330 * i / 17) for i in range(18)], [(.60, 1.155), (.60, 1.45), (.545, 1.61), (.42, 1.765), (.215, 1.86), (.215, 1.92)], [(math.cos(i * math.pi / 8), math.sin(i * math.pi / 8)) for i in range(16)]
    skin = [[i * 6 + q, (i + 1) % 18 * 6 + q, (i + 1) % 18 * 6 + q + 1, i * 6 + q + 1] for i in range(18) for q in range(5) if (i, q) != (17, 0)] + [f for i, c, d in ((0, 1, 103), (4, 103, 102), (8, 102, 0), (12, 0, 1)) for f in [[c, d, 108 + i + 4 - 16 * (i == 12)]] + [[c, 108 + (i + e + 1) % 16, 108 + i + e] for e in range(4)]]      # the last ones: from the four corners of the flat place to the edge of its hole
    k.add([A + Vector((r * math.cos(b), r * math.sin(b), z)) for b in B for r, z in bell] + [F + T * (.124 * c) + Z * (.137 * s) for c, s in E], skin, "paint", heat=.2, smooth=True, back=False)
    for i in range(6):
        with k.place(A, turn=60 * i + G + 30): k.extrude([(.635, 1.018), (.727, 1.018), (.727, 1.196), (.635, 1.196), (.635, 1.168), (.683, 1.168), (.683, 1.042), (.635, 1.042)], (0, .019, 0), (0, -.019, 0), "cast_iron", up=Z, edge=0)
    up = Z * math.cos(rad(25)) - u * math.sin(rad(25)); k.loft([[F + w * out + T * (r * c) + up * (r * s) for c, s in E] for r, out in ((.136, .066), (.175, .066), (.175, .096), (.112, .096))] + [[F - u * .006 + T * (r * c) + Z * (r * 1.103 * s) for c, s in E] for r in (.112, .136)], "cast_iron", closed=True)
    with k.face(F, w): [k.bolt((math.cos(a) * .144, math.sin(a) * .144, .095), Z, .0105) for a in [rad(30 + 60 * i) for i in range(6)]]
    # what one sees through it: felt all round, the pot full to the brim, the melt and its bright edge, and the young crystal that stands in it: body, shoulder, neck, seed and wire
    inside = lambda line, mat, hot, n=12, **o: k.lathe(line, mat, at=A, n=n, cap=False, back=False, frost=0, heat=hot, **o)
    def round_(p): r = math.hypot(p.x - A.x, p.y - A.y); return .36 + .16 * max(0, ((p.x - A.x) * u.x + (p.y - A.y) * u.y) / max(r, 1e-6)) + .12 * max(0, 1 - (p.z - 1.193) / .05)      # darker towards its edges, so that it looks round
    inside([(0, 1.80), (.30, 1.72), (.55, 1.45), (.55, 1.18)], "dark", lambda p: .39 - max(0, p.z - 1.18) * .9, n=7, a0=rad(G + 55), a1=rad(G + 305)); inside([(.57, 1.184), (.186, 1.1965)], "dark", .38, n=12)
    inside([(.189, 1.197), (.171, 1.197), (.171, 1.190)], "porcelain", .56); inside([(.172, 1.193), (.070, 1.193)], "dark", .72); inside([(.077, 1.1945), (.053, 1.200)], "dark", 1.0)
    with k.moves("crystal", A + Z * 1.193, Z, motion.level(.10), bearing=.06):                                                        # it grows out of the melt: how far, the game says; wire and seed above it
        inside([(.055, 1.193), (.0555, 1.250), (.049, 1.274), (.028, 1.300), (.0085, 1.322), (.0075, 1.345)], "glass", round_, n=10); inside([(0, 1.336), (.014, 1.338), (.016, 1.366), (.0065, 1.374), (.0065, 1.64)], "steel", lambda p: .44 - max(0, p.z - 1.37) * .5, n=5)
    s = lambda r: on(G + 6, r, 1.175 + .36 * r); cyl(s(.80), s(.97), .028, "brass", n=10); cyl(s(.96), s(1.04), .017, "cast_iron", n=6); k.bar(F + w * .08 + T * .160, s(.87), .035, .014, "cast_iron", edge=0)      # the telescope: it aims through the upper part of the window at the foot of the crystal, so that a person can look in below it
    cyl(on(-138, .595, .88), on(-138, .625, .88), .052, "steel", n=9); cyl(on(-138, .62, .88), on(-138, .70, .88), .030, "cast_iron", n=7); cyl(on(-138, .69, .88), on(-138, .83, .88), .023, "brass", n=7)          # the pyrometer, its wire in a pipe to the console
    line([on(-138, .82, .88), on(-138, .92, .88), on(-138, .92, .46), (.55, .39, .46)], .012, "steel", n=5, c=.05)
    # 4. gate valve with its cylinder; the slim tube: in front a tall window; behind on the right the door, which looks to the platform when the tube has swung over the cradle; two rings, by which the arms hold it
    k.box((.86, .46, .135), "cast_iron", at=(1.34, 1.09, 1.915), bevel=.014, heat=.1); cyl((.60, 1.09, 1.98), (.92, 1.09, 1.98), .05, "steel", n=8); cyl((.57, 1.09, 1.98), (.61, 1.09, 1.98), .062, "cast_iron", n=8)
    turned([(.17, 2.045), (.24, 2.045), (.24, 2.10), (.17, 2.10)], "steel", n=14); d = -112; R0, R1 = .166, .178; part = lambda r0, r1, z0, z1, a, b, n, mat: k.lathe([(r0, z0), (r1, z0), (r1, z1), (r0, z1)], mat, at=A, n=n, a0=rad(d + a), a1=rad(d + b), closed=True, tone=.5)
    ring(R0, R1, 2.09, 2.42, "steel", n=16, tone=.5); ring(R0, R1, 3.36, 4.10, "steel", n=16, tone=.5); part(R0, R1, 2.42, 3.36, 16, 344, 16, "steel")
    for a, b in ((13.5, 34), (-34, -13.5)): part(.176, .194, 2.34, 3.44, a, b, 1, "paint")
    for z0, z1 in ((2.34, 2.44), (3.34, 3.44)): part(.176, .194, z0, z1, -13.5, 13.5, 2, "paint")
    for z in (2.72, 3.03):
        with k.place(on(d, .186, z), turn=d + 90): k.box((.10, .014, .03), "steel", bevel=0)
    k.lathe([(.176, 2.36), (.196, 2.36), (.196, 3.42), (.176, 3.42)], "paint", at=A, n=5, a0=rad(-14), a1=rad(74), closed=True)
    for z in (2.46, 3.24): p = on(-17, .190, z); cyl(p, p + Z * .09, .017, "steel", n=5)
    for z in (2.48, 2.88, 3.26):
        with k.place(on(76, .192, z), turn=76 + 90): k.box((.085, .040, .040), "cast_iron", bevel=0)
    for z0, z1 in ((2.16, 2.26), (3.60, 3.70)): turned([(.177, z0), (.222, z0), (.222, z1), (.177, z1)], "paint", n=14)
    turned([(.177, 4.08), (.235, 4.08), (.235, 4.17), (0, 4.17)], "steel", n=14)
    # 5. the head: it turns on the tube, and the wire with it; the winch's motor stands out on one side, a weight balances it; current comes over slip rings
    with k.moves("pulling_head", A + Z * 4.4, Z, motion.turn(6), bearing=.13):
        k.lathe([(.20, 4.173), (.20, 4.227), (0, 4.227)], "trim", at=A, n=14, cap=False, back=False); k.lathe([(.11, 4.22), (.11, 4.31), (.25, 4.33), (.25, 4.61), (.22, 4.65), (0, 4.65)], "paint", at=A, n=14, cap=False, back=False)
        cyl(A + Vector((.23, 0, 4.48)), A + Vector((.44, 0, 4.48)), .065, "cast_iron", n=9); bx(A + Vector((-.40, -.07, 4.38)), A + Vector((-.23, .07, 4.57)), "cast_iron")
        cyl(A + Z * 4.64, A + Z * 4.83, .042, "slate", n=6); [cyl(A + Z * z, A + Z * (z + .028), .066, "copper", n=7) for z in (4.685, 4.755)]
        cyl(A + Z * 1.52, A + Z * 4.21, .006, "steel", n=5)
    k.box((.19, .10, .05), "cast_iron", at=(1.75, 1.09, 4.11), bevel=0); cyl((1.765, 1.09, 3.86), (1.765, 1.09, 4.12), .052, "paint", n=8); cyl((1.765, 1.09, 4.13), (1.765, 1.09, 4.222), .055, "trim", n=9)
    bx((1.48, 1.565, 3.66), (1.52, 1.595, 4.87), "paint"); bx((1.48, 1.07, 4.825), (1.52, 1.58, 4.868), "paint"); bx((1.47, 1.155, 4.67), (1.53, 1.19, 4.83), "dark")
    # 6. column, sleeve with two arms, the ring that carries it and the ram that lifts the ring
    cyl(C + Z * .19, C + Z * 4.01, .12, "steel", n=13); turned([(.25, .19), (.23, .245), (.118, .30)], "paint", n=12, at=C); cyl(C + Z * 4.0, C + Z * 4.05, .145, "trim", n=14)
    turned([(.118, 2.12), (.18, 2.12), (.18, 3.82), (.118, 3.82)], "paint", n=13, at=C); bx((1.33, 2.33, 2.04), (1.86, 2.67, 2.122), "cast_iron"); cyl((1.77, 2.5, .19), (1.77, 2.5, 1.15), .052, "paint", n=8); cyl((1.77, 2.5, 1.14), (1.77, 2.5, 2.05), .027, "steel", n=6)
    for z, h in ((2.21, .085), (3.65, .150)): k.loft([[Vector((1.5 + a * x, y, z + b * q)) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for y, x, q in ((2.36, .070, h), (1.29, .050, .046))], "paint", smooth=False)
    # 7. silicon: lumps fall from the rollers into the white pot on its stand; three claws hold it, on the chain of the hoist that runs on the swinging arm
    P = Vector((.52, 1.5, 0)); cyl(P, P + Z * .12, .16, "cast_iron", n=10); turned([(.10, .118), (.172, .165), (.19, .23), (.19, .42), (.176, .42), (.170, .33)], "porcelain", n=12, at=P); turned([(.175, .335), (0, .335)], "slate", n=10, at=P)
    k.loft([[Vector((x, 1.5 + a * h, z + b)) for a, b in ((-1, -.005), (1, -.005), (1, .005), (-1, .005))] for x, h, z in ((.232, .27, .464), (.362, .13, .424))], "steel", smooth=False)
    for i in range(6): k.lump(P + Vector((math.cos(i * 1.256) * .108 * (i < 5), math.sin(i * 1.256) * .108 * (i < 5), .362 if i < 5 else .378)), .14, "glass")
    line([(1.22, 2.38, 1.10), (1.22, 2.38, 2.36), (.37, 1.31, 2.36)], .034, "paint", n=6, c=.10); [k.bar((1.42, 2.466, z), (1.22, 2.38, z), .085, .06, "cast_iron", up=Z, edge=0) for z in (1.20, 1.93)]
    bx((.46, 1.44, 2.19), (.58, 1.56, 2.41), "cast_iron"); cyl(P + Z * .74, P + Z * 2.20, .009, "steel", n=5); cyl(P + Z * .67, P + Z * .77, .040, "trim", n=7); [k.bar(P + Vector((0, 0, .70)), P + Vector((math.cos(rad(q)) * .192, math.sin(rad(q)) * .192, .385)), .032, .012, "steel", up=(math.cos(rad(q)), math.sin(rad(q)), .4), edge=0) for q in (-20, 100, 220)]
    # 8. vacuum: pipe with a valve, dust pot, pump and its motor, the way out for what it draws off
    bx((.08, 2.06, 0), (.88, 2.54, .11), "cast_iron"); bx((.52, 2.18, .10), (.80, 2.42, .28), "paint"); cyl((.47, 2.30, .37), (.85, 2.30, .37), .17, "paint", n=12); bx((.16, 2.22, .10), (.36, 2.38, .30), "paint"); cyl((.10, 2.30, .37), (.39, 2.30, .37), .115, "paint", n=9); cyl((.38, 2.30, .37), (.48, 2.30, .37), .05, "steel", n=8)
    q = Vector((.66, 2.30, .80)); cyl((q.x, q.y, .50), (q.x, q.y, 1.0), .105, "paint", n=10); p = on(124.8, .585, .80); u = (q - p).normalized(); cyl(p, q, .058, "steel", n=8); cyl((q.x, q.y, .985), (q.x, q.y, 1.015), .128, "cast_iron", n=10); cyl((.83, 2.30, .37), (.865, 2.30, .37), .19, "cast_iron", n=10)
    for s, L, r, m in ((.01, .04, .10, "steel"), (.37, .13, .088, "cast_iron")): cyl(p + u * s, p + u * (s + L), r, m, n=9)
    m = p + u * .435; cyl(m, m + Z * .20, .022, "steel", n=6); k.box((.20, .026, .026), "trim", at=m + Z * .185, bevel=0); line([(.66, 2.42, .42), (.66, 2.66, .42), (.66, 2.66, 2.42), (.66, 2.86, 2.42)], .035, "paint", n=6, c=.07)
    # 9. console on its foot: three dials; below them the regulator of the heating current, contacts in a ring on slate, with three knobs for the speeds of head, pot and winch; the recorder, which draws heat and thickness on paper; door with slots, slots in both sides; the wire comes in on its post, two copper bars go from it to the heater
    bx((.02, .10, 0), (.58, .52, .06), "cast_iron"); k.extrude([(.12, 0), (.50, 0), (.50, 1.42), (.36, 1.42), (.12, 1.14)], (.04, 0, 0), (.56, 0, 0), "paint", up=Z, edge=.006); [dial((x, .24, 1.28), (0, -.759, .651), turn=q) for x, q in ((.16, -.5), (.30, .4), (.44, -.9))]; k.nameplate((.30, .12, .68)); cyl((.42, .43, 1.41), (.42, .43, 1.47), .024, "signal", n=8)
    bx((.085, .114, .105), (.515, .13, .595), "dark"); bx((.094, .104, .114), (.506, .125, .586), "paint"); bx((.455, .078, .36), (.475, .108, .46), "steel"); [bx((.17, .099, z), (.42, .107, z + .02), "dark") for z in (.18, .23, .28)]; [bx((x, .20, z), (x + .008, .42, z + .02), "dark") for x in (.036, .556) for z in (.90, .96)]
    with k.face((.163, .12, .95), -Y): k.lathe([(.095, 0), (.095, .018), (0, .018)], "slate", n=14, cap=False, back=False); [k.box((.014, .014, .008), "brass", at=(math.cos(q) * .074, math.sin(q) * .074, .017), bevel=0) for q in [rad(-30 + 60 * i) for i in range(5)]]; k.box((.018, .088, .010), "brass", at=(-.018, .026, .024), rot=Matrix.Rotation(rad(35), 3, "Z"), bevel=0); k.lathe([(.021, .018), (.019, .050), (0, .052)], "dark", n=8, cap=False, back=False)
    for x in (.095, .163, .231): cyl((x, .125, .805), (x, .090, .805), .019, "trim", n=6)
    bx((.29, .055, .79), (.525, .125, 1.10), "cast_iron"); bx((.308, .049, .845), (.507, .06, 1.082), "porcelain")
    curve = [(.315, .93), (.35, .955), (.375, .94), (.41, .985), (.45, .975), (.50, 1.0)]; k.add([(x, .0465, z + e) for e in (-.0035, .0035) for x, z in curve], [[i, i + 1, 7 + i, 6 + i] for i in range(5)], "dark", back=False)
    bx((.09, .40, 1.40), (.15, .46, 2.06), "paint"); bx((.065, .375, 2.05), (.175, .485, 2.07), "cast_iron"); k.wire_port("power", (.12, .43, 2.07)); k.hand("controls", (.30, .05, .99))
    for x, y, e in ((.48, .985, 1.075), (.53, .885, 1.115)): k.band([(x, .49, .32), (x, y, .32), (e, y, .32)], .014, .055, "copper", edge=0); bx((e - .014, y - .03, .294), (e, y + .03, .57), "copper")
    # 10. crystal: the trough on its pivot, the ram that lays it down, the frame; the crystal, half on the rollers of the port
    for x in (2.29, 2.71): bx((x - .025, .44, .24), (x + .025, 1.74, .31), "paint"); [bx((x - .03, y - .03, 0), (x + .03, y + .03, .25), "paint") for y in (.52, 1.60)]; bx((x - .032, 1.55, .30), (x + .032, 1.65, .49), "cast_iron")
    bx((2.30, .80, .25), (2.70, .87, .30), "paint"); cyl((2.25, 1.60, .45), (2.75, 1.60, .45), .018, "steel", n=8); k.extrude([(-.09, -.025), (.09, -.025), (.09, .055), (.076, .055), (.076, 0), (-.076, 0), (-.076, .055), (-.09, .055)], (2.5, .41, .50), (2.5, 1.68, .50), "steel", up=Z, edge=0); cyl((2.5, .835, .29), (2.5, 1.06, .392), .030, "cast_iron", n=8); cyl((2.5, 1.05, .387), (2.5, 1.25, .478), .014, "steel", n=6)
    k.lathe([(0, 0), (.040, .15), (.055, .27), (.055, 1.35), (.048, 1.40), (.016, 1.45), (.006, 1.48), (.006, 1.56), (0, 1.56)], "glass", at=(2.5, 1.64, .5555), rot=onto(-Y), n=11, cap=False, loose=True); k.hand("trough", (2.5, .30, .60))
    # 11. platform beside the place the tube swings to, its ladder; under it the water: one pipe brings it, one takes it away, hoses between them and the double walls
    bx((2.16, 2.06, 1.36), (2.95, 2.95, 1.40), "steel"); [bx((2.15, y, 1.27), (2.945, y + .04, 1.365), "paint") for y in (2.05, 2.92)]
    for x in (2.18, 2.93): [bx((x - .023, y - .023, 0), (x + .023, y + .023, 2.45), "paint") for y in (2.09, 2.93)]
    for z in (1.92, 2.41): [bx(lo, hi, "paint") for lo, hi in (((2.19, 2.075, z), (2.92, 2.105, z + .03)), ((2.19, 2.915, z), (2.92, 2.945, z + .03)), ((2.165, 2.10, z), (2.195, 2.92, z + .03)))]
    [bx((2.94, y - .02, 0), (2.97, y + .02, 2.45), "paint") for y in (2.32, 2.70)]; [bx((2.945, 2.33, z), (2.965, 2.69, z + .024), "steel") for z in (.28, .56, .84, 1.12)]
    line([(1.5, 2.87, .50), (1.95, 2.87, .50), (1.95, 1.86, .50), (1.95, 1.86, .84), on(60, .59, .84)], .046, "paint", n=6, c=.07); cyl(on(60, .595, .84), on(60, .628, .84), .085, "steel", n=10); line([(2.5, 2.87, .50), (2.07, 2.87, .50), (2.07, 1.97, .50), (2.07, 1.97, 1.13)], .046, "paint", n=6, c=.07); bx((1.88, 2.28, .19), (2.12, 2.32, .47), "cast_iron"); k.bar((2.07, 1.97, .98), (2.18, 2.09, .98), .05, .03, "cast_iron", up=Z, edge=0)
    def hose(a, da, b, db, n=6, r=.019): a, da, b, db = (Vector(v) for v in (a, da, b, db)); k.pipe([a * (1 - t) ** 3 + (a + da) * 3 * t * (1 - t) ** 2 + (b + db) * 3 * t * t * (1 - t) + b * t ** 3 for t in [i / n for i in range(n + 1)]], r, "steel", n=5, bend=0); [cyl(p - d.normalized() * .012, p + d.normalized() * .035, .028, "cast_iron", n=5) for p, d in ((a, da), (b, db)) if p.z < 3]
    e = on(-48, 1) - A; hose(on(-48, .60, .97), e * .24, on(-48, .60, 1.27), e * .24); hose(on(-48, .50, 1.655), e * .18 + Z * .14, (1.77, .94, 1.985), (.26, 0, -.04)); hose((1.77, 1.22, 1.985), (.36, 0, .05), (2.07, 1.97, 1.14), (0, 0, .62))
    # 12. argon: regulator with its dial, a thin copper pipe up the column and from there a hose, long enough for the tube to swing
    line([(.5, 2.87, .60), (.5, 2.87, 1.56), (1.32, 2.68, 1.56), (1.32, 2.68, 3.985), (1.30, 2.46, 3.985)], .016, "copper", n=5, c=.10); cyl((.5, 2.87, 1.20), (.5, 2.87, 1.36), .045, "brass", n=8); dial((.5, 2.905, 1.28), Y, .05); [k.bar((1.43, 2.57, z), (1.32, 2.68, z), .03, .02, "cast_iron", up=Z, edge=0) for z in (1.80, 3.985)]; hose((1.30, 2.46, 3.985), (0, -.25, -.45), on(118, .178, 3.985), (-.05, .28, -.50), r=.016)
    # 13. collision
    for lo, hi in (((0, 0, 0), (3, 3, 1.9)), ((1.0, .60, 1.9), (1.95, 1.60, 4.95)), ((1.28, 1.60, 2.05), (1.90, 2.72, 4.06)), ((2.10, 2.0, 1.9), (3, 3, 2.5)), ((.30, 1.25, 1.9), (1.28, 2.45, 2.45)), ((.04, .34, 1.9), (.20, .52, 2.25))): k.collide(lo, hi)
    return k
