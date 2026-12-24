"""Test stand for jet engines, 6 x 16 x 8 m, a draft. A new turbofan (fan 1.2 m across, 3 m long, about 50 kN) runs here at full thrust before it is hung on an aircraft.
A trolley brings the engine in from the left on rails; the hoist lifts it onto the thrust frame and, after the test, onto the trolley on the right, which takes it out. A sign with an arrow stands beside each.
Air has one way only: in front between upright splitters that swallow the noise, through the closed engine room, where it calms down, and by the cream bell-mouth and its guard into the fan.
The engine is bolted to a table on four thin upright spring plates: they carry its weight, but give way along the engine. So its whole push goes through the load cell in front into a block anchored in the floor, and the dial at the booth shows it.
Jet fuel comes in at the back on the right into a day tank behind the wall, since the engine burns up to 1 kg a second, and goes by a valve through the wall to the pump under the fan.
The jet blows into the wide mouth of the exhaust tube and drags cold air of the room along, which cools it; the tube goes through the back wall and turns up, a concrete block takes the push of the bend, and the silencer above lets the gas out between five splitters.
Why this size: engine and tube together want some 300 kg of air a second; in a room 5.3 m wide and 4.7 m high that is 10 m/s, about the most that lets an engine breathe evenly. That sets width and height.
Length: 1.8 m splitters, 4.1 m for the air to calm down, 3.4 m engine and bell-mouth, 2.9 m tube for jet and cold air to mix, 3.6 m stack. Real ones are 30 to 50 m long; this is the shortest row in which nothing is left out.
Height 8 m instead of 7: the bend ends at 3.4 m, the gas needs 1.5 m to spread, the splitters are 3 m long; and it has to leave well above the intake (5.7 m), or the engine breathes its own exhaust.
The gates on both sides, five leaves each, stand open, folded back outside, for trolleys and eyes; an engine on a trolley reaches from y 6.5 to 9.65, so they open to 9.8; in a real stand they are shut before the engine starts."""
CELLS, FAMILY = (6, 16, 8), "control"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

def build(k):
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); ax, az, yc, E = 2.2, 2.0, 7.5, 1.0; rad = math.radians      # the engine's axis; the middle of the cross way; how far back the engine and its stand are set
    def bx(lo, hi, mat, bevel=0, **o): k.box([b - a for a, b in zip(lo, hi)], mat, at=((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]), bevel=bevel, **o)
    def turned(line, mat, n=24, at=(ax, az), **o): k.lathe(line, mat, at=(at[0], 0, at[1]), rot=onto(Y), n=n, **o)        # line: (radius, y)
    def on(deg, r, y): return Vector((ax + r * math.cos(rad(deg)), y, az + r * math.sin(rad(deg))))
    def line(points, r, mat, n=6, c=.07, **o):                     # a pipe whose corners are cut only once, for few triangles
        P = [Vector(p) for p in points]; k.pipe([P[0]] + [q for a, b, d in zip(P, P[1:], P[2:]) for q in (b + (a - b).normalized() * min(c, (a - b).length * .45), b + (d - b).normalized() * min(c, (d - b).length * .45))] + [P[-1]], r, mat, n=n, bend=0, **o)
    def rail(points, h=1.05):                                      # a railing of few triangles
        P = [Vector(p) for p in points]
        for a, b in zip(P, P[1:]):
            n = max(1, round((b - a).length / 1.1)); [k.box((.035, .035, h), "paint", at=a.lerp(b, i / n), bevel=0) for i in range(n + (b == P[-1]))]
            for z in (h, h * .52): k.bar(a + Z * z, b + Z * z, .04, .04, "paint", up=Z, edge=0)
    # 1. floor: three slabs with joints
    for y0, y1 in ((0, 4.26), (4.28, 9.10), (9.12, 16)): bx((0, y0, 0), (6, y1, .10), "concrete")
    # 2. intake: a concrete frame, four upright splitters with round noses, a lid in the roof over each, through which a crane changes it; bars that hold them and keep birds out
    for a, b in ((.16, .28), (4.16, 4.36)): bx((a, .24, .08), (b, 2.02, 5.42), "concrete")
    bx((.20, .176, .08), (4.20, 2.0, .40), "concrete"); bx((.012, .17, 5.38), (4.40, 2.08, 5.72), "concrete")
    for i in range(4):
        w = .21; c = .28 + .44 * (i + 1) + .42 * (i + .5); bx((c - .27, .46, 5.70), (c + .27, 1.80, 5.79), "concrete"); k.extrude([(w * math.cos(rad(a)), .44 + .24 * math.sin(rad(a))) for a in range(180, 361, 30)] + [(w, 1.52), (.05, 1.96), (-.05, 1.96), (-w, 1.52)], (c, 0, .38), (c, 0, 5.40), "paint", edge=0, smooth=True)
    for i in range(5): bx((.20, .185, .95 + i * .93), (4.20, .225, .99 + i * .93), "steel")
    # 3. the engine room, all concrete: beams along its edges (the left one runs on round the intake), walls, the back wall with a round hole for the tube and a pillar on each side of it, a wall over the booth and one over the intake's end, a roof with ribs on top
    for lo, hi in (((.034, .215, 4.42), (.285, 10.57, 4.90)), ((5.64, 3.425, 4.42), (5.96, 10.57, 4.90)), ((.16, 9.80, .08), (.38, 10.55, 4.86)), ((5.62, 9.80, .08), (5.84, 10.55, 4.86)), ((5.62, 3.70, .08), (5.84, 4.87, 4.86)), ((4.16, 2.0, 2.78), (4.36, 3.54, 4.88)), ((4.158, 3.50, 2.78), (5.836, 3.74, 4.88)), ((4.14, 3.505, .08), (4.36, 3.76, 2.80)), ((.22, 1.965, 4.40), (4.30, 2.07, 5.42)), ((4.155, .215, 4.42), (4.44, 3.51, 4.90)), ((4.43, 3.42, 4.42), (5.66, 3.53, 4.90)), ((.80, 10.50, .08), (1.02, 10.64, 4.86)), ((3.42, 10.50, .08), (3.64, 10.64, 4.86))): bx(lo, hi, "concrete")
    hole = lambda f, t: [(ax + 1.10 * math.cos(rad(a)), az + 1.10 * math.sin(rad(a))) for a in [f + (t - f) * i / 8 for i in range(9)]]
    for line_ in ([(.36, .08), (ax, .08)] + hole(270, 90) + [(ax, 4.86), (.36, 4.86)], [(ax, .08), (5.64, .08), (5.64, 4.86), (ax, 4.86)] + hole(90, -90)): k.extrude(line_, (0, 10.52, 0), (0, 10.28, 0), "concrete", up=Z, edge=0); k.add([(max(.38, min(5.62, x)), 10.2765, max(.10, min(4.84, z))) for x, z in line_], [list(range(len(line_)))], "lime", tone=.5, back=False)
    k.add([(x, y, 4.836) for x, y in ((.285, 2.07), (.285, 10.28), (5.64, 10.28), (5.64, 3.74), (4.16, 3.74), (4.16, 2.07))], [list(range(6))], "lime", tone=.5, back=False)      # inside it is whitewashed, so that one sees the engine
    k.extrude([(.008, 2.05), (4.47, 2.05), (4.47, 3.39), (5.992, 3.39), (5.992, 10.68), (.008, 10.68)], (0, 0, 4.84), (0, 0, 5.02), "concrete", up=Y, edge=0)
    for y in (3.9, 5.7, yc, 9.3): bx((.06, y - .10, 5.0), (5.94, y + .10, 5.15), "concrete")
    # the gates: five leaves a side, two folded back at the front end of the opening and three at the rear end; s: outwards; h: at which end they hang on the wall; n: how many
    def gate(xo, s, y0, y1, h, n):
        def lay(a, b, ya, yb, za, zb, mat="paint"): p, q = sorted((xo + s * a, xo + s * b)); bx((p, ya, za), (q, yb, zb), mat)
        for i in range(n): e = .02 if i < n - 1 else 0; lay(.002 + i * .039, .038 + i * .039, y0 + e, y1 - e, .165 + e / 4, 4.365 - e / 4)
        t, m = n * .039 - .001, 2.2
        for ya, yb in ((y0, y0 + .10), (y1 - .10, y1)): lay(t - .002, t + .028, ya, yb, .17, 4.36)
        for z in (.17, m, 4.26): lay(t - .002, t + .026, y0 + .09, y1 - .09, z, z + .10)
        for a, b in ((.24, m + .03), (m + .07, 4.29)): k.bar((xo + s * (t + .010), y0 + .08, a), (xo + s * (t + .010), y1 - .08, b), .08, .024, "paint", up=X, edge=0)
        for z in (.62, 3.72):
            for y, a in ((y1, 0), (y0, .039)) if h > 0 else ((y0, 0),): lay(a - .012, a + .055, y - .035, y + .035, z, z + .20, "cast_iron")
    gate(.16, -1, .30, 1.99, 1, 2); gate(.16, -1, 9.83, 11.28, -1, 3); gate(5.84, 1, 3.80, 4.84, 1, 2); gate(5.84, 1, 9.83, 10.77, -1, 3)
    for x in (.135, 5.865): bx((x - .03, 2.0 if x < 1 else 4.86, 4.37), (x + .03, 9.82, 4.43), "steel")
    k.beam((.20, yc, 4.264), (5.80, yc, 4.264), .32, "I", "paint", wide=.20, up=Z, edge=0); [bx((x - .02, yc - .09, 4.12), (x + .02, yc + .09, 4.24), "cast_iron") for x in (.26, 5.74)]
    # 4. hoist: it runs on the lower flange, from the trolley on the left over the stand to the one on the right
    def hoist(x):
        for s in (-1, 1): bx((x - .30, yc + s * .13 - .012, 3.86), (x + .30, yc + s * .13 + .012, 4.27), "paint"); [k.rod((x + e * .19, yc + s * .035, 4.198), (x + e * .19, yc + s * .125, 4.198), .064, "trim", n=10, bevel=0) for e in (-1, 1)]
        bx((x - .32, yc - .15, 3.84), (x + .32, yc + .15, 3.90), "paint"); k.rod((x - .20, yc, 3.72), (x + .20, yc, 3.72), .135, "steel", n=10, bevel=0); [k.rod((x + a, yc, 3.72), (x + b, yc, 3.72), r, m, n=10, bevel=0) for a, b, r, m in ((-.27, -.19, .18, "cast_iron"), (.19, .30, .18, "cast_iron"), (.29, .60, .12, "paint"))]
        for e in (-.09, .09): k.rope([(x + e, yc - .13, 3.72), (x + e, yc - .02, 3.28)], .010)
        bx((x - .13, yc - .07, 3.13), (x + .13, yc + .07, 3.31), "cast_iron"); k.rod((x, yc, 3.02), (x, yc, 3.15), .025, "steel", n=6, bevel=0)
        k.beam((x, yc - .95, 2.99), (x, yc + .95, 2.99), .12, "I", "paint", wide=.10, up=Z, edge=0)
        for e in (-.88, .88): k.rope([(x, yc + e, 2.96), (x, yc + e, 2.76)], .012); k.rod((x - .05, yc + e, 2.75), (x + .05, yc + e, 2.75), .022, "steel", n=6, bevel=0)
    with k.moves("hoist", (.80, yc, 4.20), X, motion.shifting(0, 4.4, run=0)): hoist(.80)
    bx((.21, 9.745, 1.14), (.35, 9.805, 1.46), "cast_iron"); bx((.27, 9.78, 1.44), (.29, 9.803, 4.45), "steel"); k.hand("hoist", (.28, 9.74, 1.30), "-y")
    # 5. rails, a trolley on each side with saddles for the engine, a sign with an arrow on both slopes, to be read from every side; the trolley's deck is .5 above the floor, as a belt
    def trolley(side, cx, way, name):
        out = -1 if side == "-x" else 1; x0, x1 = (0, 1.47) if out < 0 else (4.53, 6)
        for y in (yc - .96, yc + .96):
            bx((x0, y - .03, .095), (x1, y + .03, .15), "steel"); s = x1 - .05 if out < 0 else x0 - .01; bx((s, y - .08, .095), (s + .06, y + .08, .40), "cast_iron")
            for e in (-1, 1): k.rod((cx + e * .40, y - .04, .275), (cx + e * .40, y + .04, .275), .13, "steel", n=10, bevel=0)
        for e in (-1, 1): k.rod((cx + e * .40, yc - 1.02, .275), (cx + e * .40, yc + 1.02, .275), .035, "cast_iron", n=6, bevel=0); bx((cx + e * .40 - .07, yc - .88, .23), (cx + e * .40 + .07, yc - .74, .38), "cast_iron"); bx((cx + e * .40 - .07, yc + .74, .23), (cx + e * .40 + .07, yc + .88, .38), "cast_iron"); bx((cx + e * .40 - .06, yc - .90, .36), (cx + e * .40 + .06, yc + .90, .50), "paint")
        for y in (yc - .82, yc, yc + .83): bx((cx - .52, y - .06, .37), (cx + .52, y + .06, .497), "paint")
        for y, w, r in ((yc - .82, .52, .62), (yc + .83, .36, .42)): k.extrude([(-w, 0), (w, 0), (w, .30)] + [(r * math.cos(rad(a)), .82 + r * math.sin(rad(a))) for a in (-38, -64, -90, -116, -142)] + [(-w, .30)], (cx, y - .05, .49), (cx, y + .05, .49), "timber", up=Z, edge=0)
        with k.on(side, 16 - yc if out < 0 else yc): k.port("item", name, (0, 0, .5), "-y", way=way)
        x0, x1, sy, sz = (.378, .94, yc + 2.50, 2.53) if out < 0 else (4.91, 5.57, yc - 1.28, 1.15); k.extrude([(-.20, 0), (.20, 0), (0, .346)], (x0, sy, sz), (x1, sy, sz), "slate", up=Z, edge=0)      # on the left it hangs on the wall, behind the tail of an engine on the trolley; on the right it stands before its front, on a post
        if out > 0: bx(((x0 + x1) / 2 - .03, sy - .03, .09), ((x0 + x1) / 2 + .03, sy + .03, sz + .01), "cast_iron")
        for s in (-1, 1):
            with k.face(((x0 + x1) / 2, sy + s * .101, sz + .174), (0, s * .866, .5)), k.place((0, 0, 0), s * 90): k.arrow((0, 0, 0), "in", .36)
    trolley("-x", .74, "in", "engine"); trolley("+x", 5.26, "out", "tested engine")
    # 6. thrust frame: bed, four spring plates, table, load cell against its block
    with k.place((0, E, 0)):
        bx((1.52, 5.55, .08), (2.88, 8.05, .36), "concrete")
        for x in (ax - .42, ax + .42):
            for y in (5.80, 7.80): bx((x - .16, y - .007, .40), (x + .16, y + .007, .80), "steel"); bx((x - .19, y - .06, .35), (x + .19, y + .06, .44), "cast_iron"); bx((x - .19, y - .06, .74), (x + .19, y + .06, .815), "cast_iron")
            k.beam((x, 5.52, .90), (x, 8.08, .90), .18, "I", "paint", wide=.16, up=Z, edge=0)
        for y in (5.44, 6.62, 8.06): bx((ax - .56, y, .80), (ax + .56, y + .09, .975), "paint")
        k.box((.70, .62, .98), "concrete", at=(ax, 4.80, .08), bevel=.02, taper=(.85, .6)); bx((ax - .16, 4.96, .74), (ax + .16, 5.03, 1.02), "cast_iron"); k.rod((ax, 5.02, .88), (ax, 5.45, .88), .045, "steel", n=8, bevel=0); k.rod((ax, 5.13, .88), (ax, 5.31, .88), .115, "brass", n=12, bevel=.02)
        # 7. the engine: bell-mouth and guard belong to the stand; fan case, fan, core, pump with fuel pipe, pipes, nozzle with its cone
        turned([(.565, 5.52), (.59, 5.37), (.66, 5.26), (.76, 5.20), (.85, 5.20), (.875, 5.245), (.76, 5.26), (.67, 5.35), (.63, 5.52)], "trim", 24, closed=True)
        for r, n in ((.27, 12), (.56, 16)): turned([(r - .011, 5.180), (r + .011, 5.180), (r, 5.202)], "steel", n, closed=True)
        for i in range(4): a = on(i * 45, .845, 5.190 + i * .0035); b = on(i * 45 + 180, .845, 5.190 + i * .0035); k.bar(a, b, .014, .014, "steel", up=Y, edge=0)
        turned([(.578, 5.50), (.665, 5.50), (.665, 5.57), (.615, 5.575), (.615, 6.06), (.655, 6.09), (.615, 6.12), (.56, 6.46), (.545, 6.46)], "steel", 20, closed=True); turned([(0, 5.897), (.575, 6.0), (.575, 6.07), (0, 6.07)], "dark", 24, cap=False)      # the fan runs in a bearing in the tip of this cone
        with k.moves("fan", (ax, 5.78, az), Y, motion.turn(200)):
            turned([(0, 5.38), (.09, 5.43), (.15, 5.54), (.18, 5.68), (.18, 5.90), (0, 5.90)], "trim", 14); k.loft([[Vector((ax, 0, az)) + X * (q * 1.05 * math.cos(a + e)) + Z * (q * 1.05 * math.sin(a + e)) + Y * (y + j) for e, j in ((-w, -.012), (w, -.012), (w, .03), (-w, .03))] for q, y, a, w in ((.03, 5.396, 0, .5), (.09, 5.43, .7, .35), (.15, 5.54, 1.5, .18), (.18, 5.67, 2.2, .06))], "dark")
            for i in range(18):
                a = i * math.tau / 18; o = X * math.cos(a) + Z * math.sin(a); s = Y.cross(o); rings = []
                for r, c, g in ((.165, .17, rad(25)), (.543, .20, rad(58))): d = Y * math.cos(g) + s * math.sin(g); q = s * math.cos(g) - Y * math.sin(g); m = Vector((ax, 5.78, az)) + o * r; rings.append([m + d * c / 2, m + q * .009, m - d * c / 2, m - q * .009])
                k.loft(rings, "steel")
        for i in range(8): p = on(i * 45 + 22, .40, 6.26); k.bar(p, on(i * 45 + 22, .550, 6.26), .22, .02, "steel", up=(on(i * 45 + 112, 1, 0) - Vector((ax, 0, az))), edge=0)
        turned([(0, 6.05), (.42, 6.05), (.43, 6.35), (.36, 6.66), (.34, 6.96), (.385, 6.99), (.34, 7.02), (.35, 7.29), (.495, 7.30), (.495, 7.355), (.42, 7.365), (.42, 7.74), (.46, 7.77), (.425, 7.81), (.38, 7.81), (0, 7.81)], "cast_iron", 16, cap=False, heat=lambda p: .72 if p.y - E > 7.8 and math.hypot(p.x - ax, p.z - az) < .40 else .15)
        turned([(.395, 7.80), (.415, 7.80), (.33, 8.44), (.312, 8.44)], "steel", 18, closed=True, frost=.1, heat=lambda p: .24 if math.hypot(p.x - ax, p.z - az) > .405 - .1328 * (p.y - E - 7.8) else .75); turned([(0, 7.80), (.17, 7.86), (.15, 8.2), (.03, 8.62), (0, 8.63)], "cast_iron", 10, cap=False, heat=lambda p: .66 if p.y - E < 8 else .48 if p.y - E < 8.4 else .32, frost=.1)
        k.pipe([on(a, .418, 7.16) for a in range(-90, 271, 30)], .026, "copper", n=5, bend=0)
        for i, (a, b, r, m) in enumerate(((155, 172, .024, "copper"), (195, 180, .032, "steel"), (110, 122, .020, "copper"), (30, 14, .028, "copper"))): k.pipe([on(a, .36, 6.40), on(a, .49, 6.48), on(a, .47, 6.80), on(b, .455, 6.98), on(b, .455, 7.32)], r, m, n=5, bend=0)
        bx((ax - .30, 5.62, 1.17), (ax + .30, 5.96, 1.40), "cast_iron"); [k.rod((ax + x, 5.94, 1.28), (ax + x, 5.94 + L, 1.28), r, m, n=9, bevel=0) for x, L, r, m in ((-.19, .40, .085, "steel"), (.02, .26, .07, "cast_iron"), (.20, .34, .08, "steel"))]
        for s in (-1, 1):                                              # its mounts: two legs to a pin at the fan case, one to the turbine case
            for y in (5.62, 6.30, 7.55): bx((ax + s * .42 - .076, y - .09, .985), (ax + s * .42 + .076, y + .09, 1.012), "cast_iron")
            for y in (5.62, 6.30): k.beam((ax + s * .46, y, .995), (ax + s * .72, 5.90 + (y - 5.90) * .12, 2.0), .075, "O", "paint", up=Y, edge=0)
            bx((ax + s * .72 - .045, 5.80, 1.93), (ax + s * .72 + .045, 6.02, 2.08), "cast_iron"); k.rod((ax + s * .57, 5.91, 2.0), (ax + s * .80, 5.91, 2.0), .05, "steel", n=8, bevel=0); k.beam((ax + s * .46, 7.55, 1.0), (ax + s * .49, 7.55, 2.05), .075, "O", "paint", up=Y, edge=0); k.rod((ax + s * .39, 7.55, 1.98), (ax + s * .56, 7.55, 1.98), .042, "steel", n=8, bevel=0)
    # 8. exhaust: the tube with its wide mouth, held by the back wall and a saddle, the bend, the block that takes its push
    m0, yb, R, T = 10.0, 12.85, 1.35, 1.04; inner = lambda y: 1.27 - .19 * (y - m0) / .22 if y < m0 + .22 else 1.08 - .11 * min(1, (y - m0 - .22) / .33); hot = lambda p: .20 if math.hypot(p.x - ax, p.z - az) > inner(p.y) + .012 else .12 if p.y < m0 + .1 else .20 if p.y < m0 + .4 else .28      # no flame reaches its wall: it is hot, but doesn't glow
    turned([(1.27, m0), (1.33, m0 + .02), (1.33, m0 + .08), (1.16, m0 + .25), (T, m0 + .55), (T, yb + .02), (.97, yb + .02), (.97, m0 + .55), (1.08, m0 + .22)], "zinc", 24, closed=True, heat=hot, frost=.3); turned([(0, yb - .05), (.972, yb - .05), (.972, yb), (0, yb)], "dark", 24, cap=False, heat=.18)
    for y in (11.65, yb): turned([(T - .015, y - .06), (T + .085, y), (T - .015, y + .06)], "paint", 24, closed=True)
    for y in (12.1,): k.extrude([(-.85, .08), (.85, .08), (.85, 1.32)] + [(1.01 * math.cos(rad(a)), 2.0 + 1.01 * math.sin(rad(a))) for a in (-40, -65, -90, -115, -140)] + [(-.85, 1.32)], (ax, y - .15, 0), (ax, y + .15, 0), "concrete", up=Z, edge=0)
    ring = lambda c, u, r: [Vector(c) + (X * math.cos(q) + u * math.sin(q)) * r for q in [i * math.tau / 24 for i in range(24)]]; bend = [ring((ax, yb + R * math.sin(t), az + R - R * math.cos(t)), Vector((0, -math.sin(t), math.cos(t))), T) for t in [rad(22.5 * i) for i in range(5)]]
    k.loft(bend, "zinc", heat=.2, frost=.3); ys, zt = yb + R, az + R; k.lathe([(T - .015, zt - .10), (T + .12, zt - .03), (T + .12, zt + .02), (T - .015, zt + .02)], "paint", at=(ax, ys, 0), n=24, closed=True)
    k.extrude([(yb + .45, .08), (yb + 2.5, .08), (yb + 2.5, 1.9), (yb + 2.3, 2.33), (yb + 1.95, 2.33), (yb + 1.55, 1.745), (yb + 1.05, 1.335), (yb + .55, 1.10), (yb + .45, 1.08)], (ax - .62, 0, 0), (ax + .62, 0, 0), "concrete", up=Z, edge=0)
    # 9. silencer: a tall square case on four posts, the bend comes in through its floor; five splitters whose round tops stand above its rim; a door to their lower ends with platform and ladder
    H = 1.95; x0, x1, y0, y1 = ax - H, ax + H, ys - H, ys + 1.65; bx((x0 + .02, y0 + .02, 3.37), (x1 - .02, y1 - .02, 3.45), "paint")
    for lo, hi in (((x0, y0), (x0 + .10, y1)), ((x1 - .10, y0), (x1, y1)), ((x0 + .09, y0 + .003), (x1 - .09, y0 + .10)), ((x0 + .09, y1 - .10), (x1 - .09, y1 - .003))): bx((*lo, 3.42), (*hi, 7.66), "paint")
    for z, h, e in ((3.34, .24, .09), (4.72, .10, .05), (6.12, .10, .05), (7.56, .14, .07)):
        for lo, hi in (((x0 - e, y0 - e), (x0 + .02, y1 + e)), ((x1 - .02, y0 - e), (x1 + e, y1 + e)), ((x0 + .01, y0 - e + .004), (x1 - .01, y0 + .02)), ((x0 + .01, y1 - .02), (x1 - .01, y1 + e - .004))): bx((*lo, z), (*hi, z + h), "paint")
    for q in (.98, 1.95, 2.92): [bx((x0 + q - .03, y, 3.50), (x0 + q + .03, y + .055, 7.62), "paint") for y in (y0 - .035, y1 - .02)]; bx((x0 - .035, y0 + q * .923 - .03, 3.50), (x0 + .02, y0 + q * .923 + .03, 7.62), "paint")
    for q, a, b in ((.98, 3.50, 7.62), (2.92, 3.50, 7.62), (1.95, 3.50, 4.45), (1.95, 6.16, 7.62)): bx((x1 - .02, y0 + q * .923 - .03, a), (x1 + .035, y0 + q * .923 + .03, b), "paint")
    for i in range(5): c = x0 + .10 + .35 * (i + 1) + .32 * (i + .5); k.extrude([(-.16, 5.0), (.16, 5.0)] + [(.16 * math.cos(rad(a)), 7.84 + .16 * math.sin(rad(a))) for a in range(0, 181, 45)], (c, y1 - .09, 0), (c, y0 + .09, 0), "steel", up=Z, edge=0, heat=.12, smooth=True)
    bx((x0 + .08, y0 + .08, 5.05), (x1 - .08, y1 - .08, 5.10), "dark"); [bx((x - .19, y - .19, .08), (x + .19, y + .19, 3.36), "concrete") for x in (x0 + .19, x1 - .19) for y in (y0 + .19, y1 - .19)]
    for a, b in ((.5, 3.1), (3.1, .5)): e = .02 if a < b else -.02; k.bar((x0 + .19 + e, y0 + .3, a), (x0 + .19 + e, y1 - .3, b), .10, .02, "paint", up=X, edge=0); k.bar((x0 + .3, y1 - .19 + e, a), (x1 - .3, y1 - .19 + e, b), .10, .02, "paint", up=Y, edge=0)
    p0, p1, d = ys - .85, ys + .85, 5.30; bx((x1 + .05, p0, 4.62), (d, p1, 4.66), "steel"); [bx((x1 + .03, y - .03, 4.50), (d - .01, y + .03, 4.625), "paint") for y in (p0 + .04, ys, p1 - .04)]; [k.bar((x1 + .02, y, 3.85), (d - .12, y, 4.56), .06, .06, "paint", up=Y, edge=0) for y in (p0 + .04, p1 - .04)]
    rail([(x1 + .10, p0 + .03, 4.65), (d - .03, p0 + .03, 4.65), (d - .03, p1 - .03, 4.65)]); bx((x1 - .01, ys - .42, 4.86), (x1 + .06, ys + .42, 5.95), "cast_iron"); [bx((x1 + .05, ys + .28, z), (x1 + .10, ys + .36, z + .16), "steel") for z in (5.0, 5.55)]
    lx = 4.75; [bx((lx + e * .20 - .012, p1 + .02, .09), (lx + e * .20 + .012, p1 + .075, 5.66), "paint") for e in (-1, 1)]; [bx((lx - .19, p1 + .035, .38 + i * .285), (lx + .19, p1 + .06, .405 + i * .285), "steel") for i in range(15)]; [bx((lx + e * .20 - .03, p1 - .12, 4.52), (lx + e * .20 + .03, p1 + .08, 4.63), "paint") for e in (-1, 1)]; k.bar((lx + .22, p1 + .082, 2.36), (lx - .22, p1 + .082, 2.36), .06, .02, "paint", up=Z, edge=0); k.bar((lx - .20, p1 + .07, 2.36), (x1 - .04, y1 - .33, 2.36), .06, .02, "paint", up=Z, edge=0)      # its rungs end at the floor, one steps through between the rails; brackets to the platform and to a post
    # 10. booth beside the intake: it closes a corner of the engine room; thick panes towards the engine and the right trolley, a doorway in front, beside it the dial that shows the thrust, lamps and the throttle; the wire comes in on its roof
    bl, br, bf, bb = 4.363, 5.94, .30, 3.72
    def wall(o, u, L, win, thick=.12):                             # a wall from o along u, L long, with a pane in a heavy frame: win = (from, to, lower, upper edge)
        n = Vector((-u.y, u.x, 0)); a, b, z0, z1 = win; P = lambda s, t, z: Vector(o) + u * s + n * t + Z * z
        def part(s0, s1, h0, h1, t0, t1, mat): p, q = P(s0, t0, h0), P(s1, t1, h1); bx([min(c, d) for c, d in zip(p, q)], [max(c, d) for c, d in zip(p, q)], mat)
        part(0, a, .08, 2.70, 0, thick, "paint"); part(b, L, .08, 2.70, 0, thick, "paint"); part(a - .01, b + .01, .08, z0, .002, thick - .002, "paint"); part(a - .01, b + .01, z1, 2.70, .002, thick - .002, "paint"); part(a, b, z0, z1, .03, thick - .03, "glass")
        for s0, s1, h0, h1 in ((a - .06, b + .06, z0 - .06, z0 + .02), (a - .06, b + .06, z1 - .02, z1 + .06), (a - .06, a + .02, z0 + .02, z1 - .02), (b - .02, b + .06, z0 + .02, z1 - .02)): part(s0, s1, h0, h1, -.03, thick + .02, "cast_iron")
    wall((br, bf + .13, 0), Y, bb - bf - .134, (.55, 2.65, 1.10, 2.10)); wall((br - .004, bb, 0), -X, br - bl - .008, (.30, 1.12, 1.10, 2.10)); wall((bl, bb - .125, 0), -Y, bb - bf - .26, (.25, 1.48, 1.10, 2.10))
    bx((bl, bf, .08), (bl + .10, bf + .135, 2.70), "paint"); bx((5.34, bf, .08), (br, bf + .135, 2.70), "paint"); bx((bl + .09, bf + .003, 2.10), (5.35, bf + .132, 2.70), "paint"); bx((bl - .02, bf - .10, 2.68), (br + .05, bb + .06, 2.84), "paint")
    for lo, hi in (((bl + .074, 2.08), (5.366, 2.14)), ((bl + .08, .09), (bl + .13, 2.10)), ((5.31, .09), (5.36, 2.10))): bx((lo[0], bf - .02, lo[1]), (hi[0], bf + .15, hi[1]), "cast_iron")
    bx((bl + .16, 2.72, .08), (5.72, 3.40, .86), "paint"); k.box((1.0, .07, .42), "slate", at=(5.18, 3.22, .85), rot=Matrix.Rotation(rad(-18), 3, "X"), bevel=0)
    px = 5.65; k.gauge((px, bf - .040, 1.62), -Y, .118, name="thrust"); k.nameplate((px, bf, 2.04), wide=.30); bx((px - .22, bf - .03, 1.02), (px + .22, bf + .01, 1.38), "slate")
    for i, m in enumerate(("lamp", "signal")): k.lathe([(0, 0), (.036, 0), (.036, .014), (.028, .03), (0, .038)], m, at=(px + .13, bf - .03, 1.29 - i * .14), rot=onto(-Y), n=10, cap=False)
    bx((px - .13, bf - .06, 1.08), (px - .07, bf - .02, 1.32), "cast_iron")
    with k.moves("throttle", (px - .10, bf - .055, 1.20), X, motion.setting(0, -70, run=1)): k.rod((px - .10, bf - .055, 1.20), (px - .10, bf - .20, 1.125), .011, "steel", n=6, bevel=0); k.rod((px - .10, bf - .17, 1.14), (px - .10, bf - .235, 1.107), .021, "timber", n=9, bevel=0)
    k.hand("throttle", (px, .02, 1.20)); k.wire_port("power", (5.62, 3.05, 2.838)); bx((5.285, 3.468, 2.82), (5.317, 3.505, 4.44), "steel")
    for lo, hi in (((ax + .24, 5.785, .785), (ax + .515, 5.815, .815)), ((ax + .485, 5.783, .09), (ax + .517, 5.817, .80)), ((ax + .485, 3.285, .095), (ax + .515, 5.80, .127)), ((ax + .50, 3.283, .095), (bl + .02, 3.317, .125))): bx(lo, hi, "steel")      # the load cell's wire, in a tube, to the booth
    # 11. fuel: port, day tank on saddles, valve, pipe to the pump under the fan
    k.pipe_port("+x", 14, "fuel", "in", deep=.30, stand=False, plain=True); bx((5.76, 14.46, .09), (5.84, 14.54, .39), "cast_iron"); tx, tz, ty, fx, fy = 5.20, 1.12, 1.15, 4.37, 10.99
    turned([(0, 10.10 + ty), (.32, 10.14 + ty), (.50, 10.26 + ty), (.55, 10.42 + ty), (.55, 12.60 + ty), (.50, 12.76 + ty), (.32, 12.88 + ty), (0, 12.92 + ty)], "zinc", 16, (tx, tz), cap=False); [bx((tx - .42, y - .08, .08), (tx + .42, y + .08, .75), "concrete") for y in (10.62 + ty, 12.40 + ty)]
    line([(5.72, 14.5, .5), (tx, 14.5, .5), (tx, 14.5, tz), (tx, 12.88 + ty, tz)], .06, "paint", 8, .10); k.lathe([(0, 0), (.12, 0), (.12, .05), (.05, .06), (.05, .12), (0, .12)], "cast_iron", at=(tx, 11.5 + ty, tz + .54), n=10, cap=False)
    line([(tx, 11.32, .92), (tx, 9.90, .92), (fx, 9.90, .92), (fx, 9.90, .5), (fx, 8.05, .5), (3.10, 8.05, .5), (3.10, 8.05, 1.28), (2.42, 7.60, 1.28), (2.40, 7.26, 1.28)], .035, "copper", 6, .10); turned([(0, fy - .18), (.08, fy - .18), (.05, fy - .12), (.085, fy - .04), (.085, fy + .04), (.05, fy + .12), (.08, fy + .18), (0, fy + .18)], "cast_iron", 10, (tx, .92), cap=False)
    k.rod((tx, fy, .97), (tx, fy, 1.32), .018, "steel", n=6, bevel=0); k.lathe([(.115, 0), (.135, -.018), (.150, 0), (.135, .018)], "trim", at=(tx, fy, 1.32), n=12, closed=True); [k.box((.26, .025, .018 + a * .0001), "trim", at=(tx, fy, 1.311 - a * .00005), rot=Matrix.Rotation(rad(a), 3, "Z"), bevel=0) for a in (0, 90)]
    for y in (8.4, 9.6): bx((fx - .025, y - .025, .09), (fx + .025, y + .025, .48), "cast_iron")
    # 12. collision
    for lo, hi in (((0, 0, 0), (6, 16, 1.9)), ((0, .15, 1.9), (4.42, 2.1, 5.8)), ((4.36, .2, 1.9), (6, 3.8, 2.85)), ((4.1, 2.0, 2.8), (4.4, 3.8, 4.9)), ((4.1, 3.5, 2.8), (6, 3.8, 4.9)), ((0, 2.0, 4.36), (6, 10.6, 5.15)), ((5.6, 3.7, 1.9), (6, 4.9, 4.4)), ((0, 9.8, 1.9), (.4, 11.3, 4.4)), ((5.6, 9.8, 1.9), (6, 10.8, 4.4)),
                   ((.3, 10.25, 1.9), (5.7, 10.56, 4.4)), ((.2, 7.3, 2.7), (5.8, 7.7, 4.4)), ((1.3, 6.1, 1.9), (3.1, 9.65, 2.9)), ((.9, 10.0, 1.9), (3.5, 12.4, 3.33)), ((.16, 12.15, 1.9), (4.25, 15.95, 8)), ((4.25, 13.3, 1.9), (5.32, 15.2, 5.7))): k.collide(lo, hi)
    return k
