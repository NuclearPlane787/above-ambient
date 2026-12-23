"""Blast furnace, 5 x 8 x 12 m, its bleeder pipe to 12.4 m. It makes liquid iron from ore, coke and limestone, day and night.
Back: three belts bring the charge. Coke slides straight into the skip, ore and limestone go there on two short cross belts. The winch hauls the skip up the bridge by two endless ropes: over the wheels at the head, down between the rails,
round a roller at the foot and back to the drum. At the head the front wheels follow the bent rails, the back wheels climb on along the outer ones: so the skip tips into the hopper.
Top: a bell on a rod shuts the hopper from below, so that no gas gets out. An air cylinder lifts the outer arm of its beam and lets it down; the weight pulls it shut again.
The charge sinks through the stack, widest at the belly, and melts in the bosh, whose bricks are held by bands and kept from melting by copper cooling boxes. Hot air comes in at the right through its valve into the ring round the foot, the bustle pipe,
and from there by eight bent blowpipes, each with a peep hole, through copper nozzles into the hearth. The gas leaves below the platform, falls through the wide downcomer into the dust catcher and goes on clean to its port; the bleeder lets it off if the pressure rises.
Front: iron runs from the tap hole down a runner of sand and over a spout into iron moulds on a chain. They carry it to the left while it sets, tip over the end wheel, and the pigs slide down to the rollers. The gun on its jib shoots clay into the tap hole to shut it.
Left: slag floats on the iron and leaves by a notch higher up. The water that cooled the copper boxes runs into the tank, and its spray turns the slag to grains on the steep chute to its port. Stairs lead to the casting floor, a ladder with two rests along the bridge to the top."""
CELLS, FAMILY = (5, 8, 12), "heat"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); tau = math.tau
C = Vector((2.5, 2.6, 0))                                                                        # the furnace's axis
def way(deg): return Vector((math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0))

def stud(k, at, axis, r, mat="paint", **q): k.lathe([(r, 0), (0, r * .8)], mat, at=at, rot=onto(axis), n=6, cap=False, **q)      # a rivet for many: 6 triangles

def shell(k, at, line, n=44, gap=.18, seams=2, mat="paint", rows=(1, 1), size=.020, **q):
    """A shell of riveted rings round an upright axis. line: (radius, height) of its seams from the bottom up; every second ring lies over its neighbours. rows: rivets along the lowest and the highest seam.
    One skin with a step at each seam. The rings below have corners only in those steps, where little light comes, and would be dull from edge to edge, with frost on every second ring: `open_` takes that shade off again."""
    at = Vector(at); m = len(line) - 1; f = (1 + math.cos(math.pi / n)) / 2; own = q.pop("soot", 0)
    open_ = lambda p: (own(p) if callable(own) else own) - (.9 if any(abs(p.z - at.z - z) < .002 and math.hypot(p.x - at.x, p.y - at.y) < r + .006 for r, z in line) else 0)
    k.lathe([(line[i + e][0] + .012 * (i % 2), line[i + e][1]) for i in range(m) for e in (0, 1)], mat, at=at, n=n, cap=False, tone=.5, soot=open_, **q)
    for i in range(m):
        (r0, z0), (r1, z1) = line[i], line[i + 1]; o = .012 * (i % 2); tilt = Z * (r0 - r1) / (z1 - z0)
        for t, on in ((.045 / (z1 - z0), i % 2 or (i == 0 and rows[0])), (1 - .045 / (z1 - z0), i % 2 or (i == m - 1 and rows[1]))):
            r = r0 + (r1 - r0) * t + o; c = round(tau * r / gap) if on else 0
            for j in range(c): d = way((j + .5) * 360 / c); stud(k, at + d * (r * f - .001) + Z * (z0 + (z1 - z0) * t), d + tilt, size, mat, tone=.5, **q)
        for s in range(seams):
            d = way(360 * (s + .5 * (i % 2)) / seams + 17); c = max(2, round((z1 - z0) / gap) - 1)
            for j in range(c): t = (j + 1) / (c + 1); stud(k, at + d * ((r0 + (r1 - r0) * t + o) * f) + Z * (z0 + (z1 - z0) * t), d + tilt, size, mat, tone=.5, **q)

def nut(k, at, axis, r=.022): k.lathe([(r, 0), (r, r * .9), (0, r * .9)], "steel", at=at, rot=onto(axis), n=6, cap=False, smooth=False)      # 18 triangles; on a face, so without an underside

def ring(k, at, axis, r0, r1, thick, mat, n=16, **q):
    """A flat ring, a flange or collar: r0 inside, r1 outside."""
    h = thick / 2; k.lathe([(r0, -h), (r1, -h), (r1, h), (r0, h)], mat, at=at, rot=onto(axis), n=min(n, 12 if r1 < .16 else 16 if r1 < .45 else 48), closed=True, **q)

def cover(k, at, axis, r=.20):
    """A round cast cover with its bolts and a bar across: a hole to clean or look through."""
    with k.face(at, axis):
        k.lathe([(r, -.03), (r, .028), (r * .82, .042), (0, .042)], "cast_iron", n=18, cap=False, heat=.1); [stud(k, (math.cos(i * tau / 8) * r * .91, math.sin(i * tau / 8) * r * .91, .032), Z, .017, "steel") for i in range(8)]; k.box((r * 1.2, .036, .020), "steel", at=(0, 0, .040), bevel=0)

def pour(lip, way, across, w, h, v, t, hot, M=6):
    """Liquid that runs over a lip and falls freely, drawing together from a flat section to a round one: rings for k.loft, M + 4 places each, and how hot each place is.
    lip: the middle of the stream there; way: where it runs to; w, h: half its width and height, on the lip and below; v: metres a second; t: how many seconds it falls."""
    rings, glow, es = [], [], [2 * j / M - 1 for j in range(M + 1)]
    for u in (.16, .34, .52, .72, .93):
        q = t * u; c = Vector(lip) + way * v * q - Z * 4.905 * q * q; up = (Z * v + way * 9.81 * q).normalized(); a, d, b = w[1] + (w[0] - w[1]) * (1 - u) ** 2, h[0] + (h[1] - h[0]) * u, min(1, u / .4)
        rings.append([c + across * a * ((1 - b) * e - b * math.cos(math.pi * j / M)) + up * d * ((1 - b) * (1 - .8 * abs(e) ** 3) + b * math.sin(math.pi * j / M)) for j, e in enumerate(es)] + [c + across * a * e * (1 - .3 * b) - up * d * (1 - .3 * b * abs(e)) for e in (1, 0, -1)]); glow += [hot - .20 * abs(e) ** 3 - .07 * (j % 2) for j, e in enumerate(es)] + [hot - .17] * 3
    return rings, glow

def broken(r): return Matrix.Rotation(r.uniform(0, tau), 3, "Z") @ Matrix.Rotation(r.uniform(-.6, .6), 3, "X"), [r.uniform(.55, 1.05) for _ in range(24)]

def stone(k, at, size, kind, mat, **q):
    """A broken stone of 12 triangles. kind: how it is turned and where its corners lie, from broken()."""
    m, c = kind; k.add([Vector(at) + m @ Vector((x * .56 * c[3 * j], y * .44 * c[3 * j + 1], z * .36 * c[3 * j + 2])) * size for j, (x, y, z) in enumerate([(x, y, z) for z in (-1, 1) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))])], [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], mat, loose=True, **q)

def grains(k, place, N, M, mat, rough, **q_):
    """A bed of small grains. place(u, v, h): the spot at u, v (0 to 1 each), h above the bed; its rim lies still."""
    r = k.dice("grains", place(0, 0, 0), N, M).uniform; at = [(i, j) for i in range(N + 1) for j in range(M + 1)]
    vs = [place((i + r(-.38, .38)) / N, (j + r(-.38, .38)) / M, r(-1, 1) * rough) if 0 < i < N and 0 < j < M else place(i / N, j / M, 0) for i, j in at]; fs = []
    for i in range(N):
        for j in range(M): c = (M + 1) * i + j; q = [c, c + 1, c + M + 2, c + M + 1]; fs += [[q[0], q[1], q[2]], [q[0], q[2], q[3]]] if r(0, 1) < .5 else [[q[0], q[1], q[3]], [q[1], q[2], q[3]]]
    k.add(vs, fs, mat, smooth=False, loose=True, **q_)

def build(k):
    # ---- 1. foundation of concrete, and the casting floor round its front half: walls of stone, a floor of bricks
    k.lathe([(0, 0), (1.78, 0), (1.78, .20), (1.72, .26), (1.72, .90), (1.765, .93), (1.765, .975), (0, .975)], "concrete", at=C, n=44, cap=False, soot=.1); k.lathe([(0, .97), (1.12, .97), (1.12, 1.09), (1.08, 1.13), (0, 1.13)], "concrete", at=C, n=40, cap=False, heat=.15, soot=.2)
    for a, b in (((.30, .80), (3.88, .80)), ((3.88, 1.0), (3.88, 1.52)), ((3.88, 1.52), (4.70, 1.52)), ((4.70, 1.72), (4.70, 2.49)), ((4.70, 2.69), (4.10, 2.69)), ((.30, 1.775), (.30, 1.0)), ((1.12, 1.975), (.30, 1.975))): k.brick_wall((*a, 0), (*b, 0), .955, .20, .30, .62, "stone", soot=.12)
    for x, y, s in ((.30, .80, -1), (.30, 1.775, -1), (3.88, .80, 1), (4.70, 1.52, 1), (4.70, 2.49, 1)): [k.box((.05, .186, .310), "stone", at=(x - s * .018, y + .10, .002 + .3183 * i), bevel=.010 if x < 1 else 0, soot=.12) for i in range(3)]
    for x0, y0, x1, y1 in ((.42, .92, 3.78, 1.90), (3.0, 1.62, 4.60, 2.60)): k.box((x1 - x0, y1 - y0, .10), "mortar", at=((x0 + x1) / 2, (y0 + y1) / 2, .86 - .006 * (x0 > 1)), bevel=0, tone=.4)
    for j in range(8):
        y0 = .79 + .239 * j; x0, x1 = ((.29, 3.89), (.29, 4.71), (2.52, 4.71))[(j > 2) + (j > 4)]; m = round((x1 - x0) / .36); cut = [0, *((i + .5) / m for i in range(m)), 1] if j % 2 else [i / m for i in range(m + 1)]
        for u, v in zip(cut, cut[1:]):
            a, b = x0 + (x1 - x0) * u, x0 + (x1 - x0) * v; p = Vector(((a + b) / 2, y0 + .1195, .95))
            if (p - C - Z * .95).length > .98: k.box((b - a - .010, .229, .05 + .003 * k.dice("tile", p).uniform(-1, 1)), "firebrick", at=p, bevel=.007 if j < 3 else 0, soot=max(.1, .55 - .5 * abs(p.x - 2.5)), frost=.8)
    # ---- 2. eight cast columns carry the ring beam, and that the stack
    for i in range(8):
        with k.place(C, 22.5 + 45 * i):
            k.box((.30, .30, .07), "cast_iron", at=(1.45, 0, .965), bevel=.010); [nut(k, (1.45 + e * .11, e * .11, 1.035), Z) for e in (-1, 1)]
            k.lathe([(0, 1.03), (.135, 1.03), (.135, 1.08), (.100, 1.15), (.082, 3.88), (.108, 3.91), (.082, 3.97), (.145, 4.11), (.145, 4.18), (0, 4.18)], "paint", at=(1.45, 0, 0), n=12, cap=False, heat=.05)
            k.box((.36, .06, .06), "cast_iron", at=(1.66, 0, 3.055), bevel=.008); k.casting([(1.50, 2.80), (1.56, 2.80), (1.82, 3.06), (1.50, 3.06)], (0, .02, 0), (0, -.02, 0), "cast_iron", up=Z, edge=.004)                  # its arm for the bustle pipe
    k.lathe([(1.22, 4.17), (1.68, 4.17), (1.68, 4.205), (1.60, 4.215), (1.60, 4.425), (1.68, 4.435), (1.68, 4.47), (1.22, 4.47)], "paint", at=C, n=48, closed=True, heat=.10)
    for i in range(16):
        with k.place(C, 22.5 * i): k.box((.075, .022, .222), "paint", at=(1.632, 0, 4.21), bevel=0)
    # ---- 3. hearth in its riveted jacket, the belt that holds the nozzles, the bosh of firebrick between bands, with rows of cooling boxes
    warm = lambda p: .27 - .04 * max(0, p.z - 2)
    shell(k, C, [(.95, 1.12), (.95, 1.84)], 40, .16, 3, rows=(0, 1), heat=warm, soot=lambda p: .35 * max(0, 1 - (p - Vector((2.5, 1.65, 1.2))).length)); k.lathe([(.90, 1.82), (1.005, 1.82), (1.005, 1.87), (.975, 1.88), (.975, 2.34), (1.005, 2.35), (1.005, 2.41), (.90, 2.41)], "cast_iron", at=C, n=40, closed=True, heat=.27)
    B = lambda z: .955 + .355 * (z - 2.40) / 1.78
    k.brick_round(C, [(B(2.40), 2.40), (B(4.18), 4.18)], .08, .255, .50, heat=.22, soot=.15)
    for i in range(8):
        z = 2.40 + 1.78 * (i + .5) / 8
        if i % 2 == 0: k.lathe([(B(z - .05) - .02, z - .05), (B(z - .05) + .022, z - .05), (B(z + .05) + .022, z + .05), (B(z + .05) - .02, z + .05)], "cast_iron", at=C, n=32, closed=True, heat=.18); [k.box((.050, .060, .086), "cast_iron", at=C + way(a) * (B(z) + .034) + way(a + 90) * e * .038 + Z * (z - .043), rot=Matrix.Rotation(math.radians(a), 3, "Z"), bevel=0) for a in (45, 165, 285) for e in (-1, 1)]
        else:
            for j in range(16): a = 22.5 * j + 11.25; k.box((.11, .15, .065), "copper", at=C + way(a) * (B(z) + .005) + Z * (z - .032), rot=Matrix.Rotation(math.radians(a), 3, "Z"), bevel=0, heat=.15)
    q = [C + way(a) * 1.095 + Z * 2.734 for a in [146.25 - 22.5 * i for i in range(16)]]; k.pipe(q, .017, "copper", n=6, bend=0, heat=.15); k.pipe([q[-1], Vector((1.30, 2.92, 2.734)), Vector((1.30, 2.92, .97))], .017, "copper", n=6, bend=.05); k.box((.09, .09, .03), "cast_iron", at=(1.30, 2.92, .97), bevel=0)                                             # cooling water comes up out of the foundation, goes from box to box round the bosh and on into the tank for the slag
    q = [q[0], Vector((1.44, 3.272, 2.734)), Vector((.42, 3.272, 2.734)), Vector((.42, 3.272, 2.075))]; k.pipe(q, .017, "copper", n=8, bend=.05, heat=.1); k.rod(q[0].lerp(q[1], .15), q[0].lerp(q[1], .45), .030, "brass", n=10); k.box((.05, .075, .03), "cast_iron", at=(1.16, 3.245, 2.719), bevel=0)
    # ---- 4. the bustle pipe in its zinc jacket, eight blowpipes: a leg that leans in, an elbow with a peep hole, two rods that press it tight into its copper nozzle: the fire shows only in the peep holes
    zb, rb = 3.30, 1.80
    k.lathe([(rb + .19 * math.cos(i * tau / 12), zb + .19 * math.sin(i * tau / 12)) for i in range(12)], "zinc", at=C, n=44, closed=True, heat=.18)
    for i in range(8):
        a = 22.5 + 45 * i; c = C + way(a) * rb + Z * zb; ring(k, c, way(a + 90), .16, .245, .07, "paint")
    for i in range(8):
        with k.place(C, 45 * i):
            k.pipe([(1.80, 0, 3.16), (1.80, 0, 2.88), (1.60, 0, 2.12), (1.05, 0, 2.10)], .078, "cast_iron", n=10, bend=.11, heat=.22); ring(k, (1.80, 0, 2.968), Z, .05, .135, .064, "cast_iron"); ring(k, (1.80, 0, 3.105), Z, .05, .15, .05, "zinc", 14)
            k.lathe([(0, -.115), (.092, -.074), (.117, 0), (.092, .074), (0, .115)], "cast_iron", at=(1.605, 0, 2.125), n=12, cap=False, heat=.24); k.rod((1.66, 0, 2.128), (1.80, 0, 2.134), .036, "cast_iron", n=10, heat=.2); ring(k, (1.803, 0, 2.134), X, .020, .052, .026, "brass", 14)
            k.lathe([(.022, 0), (0, 0)], "dark", at=(1.8135, 0, 2.134), rot=onto(X), n=10, cap=False, heat=.9, frost=0, back=False)
            k.lathe([(.070, .02), (.070, .13), (.108, .13), (.086, .02)], "copper", at=(.97, 0, 2.10), rot=onto(X), n=12, closed=True, heat=.28, frost=.6); k.lathe([(.08, -.02), (.19, -.02), (.19, .012), (.165, .045), (.090, .045), (.08, .02)], "cast_iron", at=(.975, 0, 2.10), rot=onto(X), n=14, closed=True, heat=.28)
            k.box((.045, .36, .045), "cast_iron", at=(1.57, 0, 2.225), bevel=0)
            for s in (-1, 1): k.rod((.96, s * .155, 2.247), (1.625, s * .155, 2.247), .012, "steel", n=6, bevel=0); nut(k, (1.592, s * .155, 2.247), X, .024)
    # ---- 5. the stack: six riveted rings, wide at the belly, narrow at the throat
    R = lambda z: 1.55 - .60 * (z - 4.47) / 5.13; hot = lambda p: .16 - .02 * (p.z - 4.5)
    k.lathe([(1.50, 4.46), (1.635, 4.46), (1.635, 4.49), (1.575, 4.50), (1.575, 4.58), (1.50, 4.58)], "paint", at=C, n=48, closed=True, heat=.12)
    shell(k, C, [(R(4.47 + 5.13 * i / 6), 4.47 + 5.13 * i / 6) for i in range(7)], 48, .235, 3, size=.022, heat=hot)
    for i, z in enumerate((4.90, 6.61, 8.32)):
        k.lathe([(R(z - .055) - .006, z - .055), (R(z - .055) + .020, z - .055), (R(z + .055) + .020, z + .055), (R(z + .055) - .006, z + .055)], "cast_iron", at=C, n=44, cap=False, heat=.12)
        for a in (232 + 40 * (i % 2), 52 + 40 * (i % 2)): [k.box((.055, .026, .10), "cast_iron", at=C + way(a) * (R(z) + .040) + way(a + 90) * e * .034 + Z * (z - .05), rot=Matrix.Rotation(math.radians(a), 3, "Z"), bevel=0) for e in (-1, 1)]; k.rod(C + way(a) * (R(z) + .046) - way(a + 90) * .075 + Z * z, C + way(a) * (R(z) + .046) + way(a + 90) * .075 + Z * z, .013, "steel", n=6, bevel=0)
    for a, z in ((252, 5.75), (228, 7.46)): cover(k, C + way(a) * (R(z) + .012) + Z * z, way(a) + Z * .117)
    k.lathe([(.90, 9.57), (1.035, 9.57), (1.035, 9.60), (.972, 9.61), (.972, 9.88), (.62, 10.06), (.62, 10.195), (.59, 10.195), (.59, 10.03), (.88, 9.85)], "paint", at=C, n=44, closed=True, heat=.10)
    # ---- 6. top: platform on brackets, with a balcony in front; hopper with its charge, bell, beam, weight and air cylinder
    corner = lambda a, r=1.70, z=9.80: C + way(a) * r + Z * z
    for c in (0, 45, 135, 180, 225, 315):
        for r0, r1 in ((1.066, 1.406), (1.41, 1.70)): p = [corner(c + e * 22.36, r) for e, r in ((-1, r0), (-1, r1), (1, r1), (1, r0))]; k.extrude([(v.x, v.y) for v in p], (0, 0, 9.772), (0, 0, 9.80), "steel", up=Y, edge=0)
        a, b = corner(c - 22.5, 1.675, 9.725), corner(c + 22.5, 1.675, 9.725); k.beam(a, b, .10, "U", "paint", wide=.045)
    for a in (22.5, 67.5, 112.5, 157.5, 202.5, 337.5): k.beam(corner(a, .96, 9.735), corner(a, 1.67, 9.735), .07, "L", "paint", edge=0); k.beam(corner(a, R(8.95) - .01, 8.95), corner(a, 1.58, 9.71), .06, "L", "paint", edge=0); k.box((.10, .10, .16), "paint", at=corner(a, R(8.95), 8.87), rot=Matrix.Rotation(math.radians(a), 3, "Z"), bevel=0)
    k.deck((1.90, .45), (3.10, 1.70), 9.816)
    for s in (-1, 1): k.beam((2.5 + s * .42, .62, 9.71), (2.5 + s * .34, 1.60, 8.75), .08, "L", "paint", edge=0); k.beam((2.5 + s * .42, .50, 9.70), (2.5 + s * .42, 1.72, 9.70), .08, "U", "paint", edge=0); k.box((.12, .10, .18), "paint", at=(2.5 + s * .34, 1.60, 8.66), bevel=0)
    k.railing([corner(135, 1.56), corner(157.5, 1.66), corner(202.5, 1.66), Vector((1.93, 1.08, 9.80)), Vector((1.93, .48, 9.81)), Vector((3.07, .48, 9.81)), Vector((3.07, 1.08, 9.80)), corner(337.5, 1.66), corner(22.5, 1.66), corner(67.5, 1.66)])
    k.lathe([(.50, 10.16), (.575, 10.16), (.575, 10.23), (.715, 10.84), (.735, 10.85), (.735, 10.91), (.69, 10.91), (.69, 10.85), (.50, 10.25)], "steel", at=C, n=36, closed=True); [stud(k, C + way(20 * i + 10) * .733 + Z * 10.88, way(20 * i + 10), .017, "steel") for i in range(18)]; ring(k, C + Z * 10.205, Z, .57, .66, .036, "cast_iron", 32)
    for i in range(12): k.bar(corner(30 * i + 15, .592, 10.265), corner(30 * i + 15, .714, 10.805), .058, .014, "paint", up=way(30 * i + 105), edge=0)                  # ribs hold its sheet against the falling ore
    spot = lambda u, v, h: C + way(360 * u) * ((.36 - 1.04 * h) * (1 - v) + (.515 + .28 * h) * v) + Z * (10.29 + h)
    for e in (0, .5): k.rubble(lambda u, v, h, e=e: spot(e + u / 2, v, h), lambda u, v, e=e: .16 + .05 * v + .07 * max(0, math.cos(tau * (e + u / 2 - .25))), (7, 3), (.07, .11), 2, "ore")
    for i in range(6): u = i * .618 % 1; v = .3 + .55 * (i * .37 % 1); k.lump(spot(u, v, .17 + .05 * v + .07 * max(0, math.cos(tau * (u - .25)))), .10, ("dark", "dark", "limestone")[i % 3])
    P = Vector((2.5, 1.40, 11.95)); arm = 1.20; tip = math.degrees(math.asin(.15 / arm))
    with k.moves("bell", C + Z * 11.9, -Z, motion.slide(.15, 2), mates=("bell_beam",)):
        k.lathe([(0, 10.68), (.05, 10.67), (.085, 10.565), (.490, 10.165), (.565, 10.085), (.545, 10.05), (0, 10.05)], "cast_iron", at=C, n=32, cap=False); k.rod(C + Z * 10.60, C + Z * 11.84, .024, "steel", n=10); [k.box((.016, .08, .22), "steel", at=C + X * e * .052 + Z * 11.80, bevel=0) for e in (-1, 1)]; k.box((.108, .074, .05), "steel", at=C + Z * 11.79, bevel=0); k.rod(C + Z * 11.95 - X * .075, C + Z * 11.95 + X * .075, .020, "steel", n=10)
    with k.moves("bell_beam", P, -X, motion.rock(round(tip, 3), 2), bearing=.10, mates=("bell", "bell_piston")):
        k.casting([(.60, 11.90), (1.10, 11.86), (1.40, 11.82), (1.70, 11.86), (2.60, 11.90), (2.66, 11.95), (2.60, 12.00), (1.70, 12.06), (1.40, 12.09), (1.10, 12.06), (.60, 12.00)], (2.465, 0, 0), (2.535, 0, 0), "trim", up=Z, flange=.028); k.rod(P - X * .36, P + X * .36, .032, "steel")
        k.rod((2.5 - .16, .68, 11.95), (2.5 + .16, .68, 11.95), .16, "cast_iron", n=20); [k.rod((2.5 + s * .10, .68, 11.95), (2.5 + s * .19, .68, 11.95), .045, "steel", n=10) for s in (-1, 1)]
    for s in (-1, 1):
        x = 2.5 + s * .27
        for y in (1.10, 1.64): k.beam((x, y, 9.85), (x, 1.40 + (y - 1.37) * .12, 11.86), .06, "L", "paint", up=X * s, edge=0); k.box((.12, .12, .04), "cast_iron", at=(x, y, 9.813), bevel=0)
        k.bar((x, 1.17, 10.55), (x, 1.59, 10.55), .05, .012, "paint", up=X); k.box((.10, .16, .12), "cast_iron", at=(x, 1.40, 11.83), bevel=.014); k.box((.08, .10, .06), "cast_iron", at=(x, 1.40, 11.94), bevel=.014)
    k.bar((2.23, 1.40, 11.58), (2.77, 1.40, 11.58), .16, .012, "paint", up=Z); k.bar((2.23, 1.11, 9.95), (2.77, 1.13, 10.9), .04, .010, "paint", up=Y); k.bar((2.77, 1.10, 9.95), (2.23, 1.12, 10.9), .04, .010, "paint", up=Y)
    y = .92; k.lathe([(0, 9.81), (.13, 9.81), (.13, 9.84), (.075, 9.87), (.075, 10.22), (.115, 10.24), (.115, 10.28), (.085, 10.285), (.085, 10.80), (.115, 10.805), (.115, 10.845), (.04, 10.85), (.04, 10.90), (0, 10.90)], "cast_iron", at=(2.5, y, 0), n=18, cap=False)
    lift = (1.40 - y) * math.sin(math.radians(tip))
    with k.moves("bell_piston", (2.5, y, 11), Z, motion.slide(round(lift, 4), 2), bearing=.06, mates=("bell_beam",)): k.rod((2.5, y, 10.6), (2.5, y, 11.82), .017, "steel", n=10); k.box((.10, .05, .05), "steel", at=(2.5, y, 11.79), bevel=0); [k.box((.012, .058, .20), "steel", at=(2.5 + e * .047, y, 11.80), bevel=0) for e in (-1, 1)]; k.rod((2.44, y, 11.95), (2.56, y, 11.95), .016, "steel", n=8)
    a = 332; q = [Vector((2.61, y, 10.33)), Vector((2.80, y, 10.33)), Vector((2.80, y, 9.66)), corner(a, 1.10, 9.50)] + [corner(a, R(z) + .045, z) for z in (9.30, 7.0, 4.62)] + [corner(a, 1.72, 4.52), corner(a, 1.72, 4.10), corner(a, 1.72, 3.46)]
    k.pipe(q, .018, "paint", n=6, bend=.07); [k.box((.05, .06, .03), "cast_iron", at=corner(a, R(z) + .035, z), rot=Matrix.Rotation(math.radians(a), 3, "Z"), bevel=0) for z in (9.2, 8.3, 7.4, 6.5, 5.6, 4.8)]
    # ---- 7. gas: offtake below the platform, downcomer, bleeder with a lid the rope on the platform opens, dust catcher on legs, clean gas to its port
    G = Vector((4.15, 5.20, 0)); fall = [Vector(p) for p in ((3.40, 2.63, 9.02), (4.52, 2.69, 9.02), (4.52, 2.78, 7.45), (4.15, 5.20, 5.02), (4.15, 5.20, 4.42))]; mild = lambda p: .14
    k.pipe(fall, .28, "zinc", n=22, bend=.42, heat=.14); ring(k, (3.56, 2.64, 9.02), X, .26, .38, .05, "paint", 26); [nut(k, Vector((3.585, 2.64, 9.02)) + Y * math.cos(b) * .335 + Z * math.sin(b) * .335, X) for b in [i * tau / 10 for i in range(10)]]
    for i, u in ((0, .42), (1, .55), (2, .16), (2, .50), (2, .84), (3, .30)):
        d = (fall[i + 1] - fall[i]).normalized(); c = fall[i].lerp(fall[i + 1], u); ring(k, c, d, .27, .315 if i != 1 else .34, .06 if i != 1 else .10, "paint", 24)
    k.beam((3.62, 2.72, 7.80), (4.27, 2.74, 7.80), .08, "L", "paint", edge=0); k.beam((3.70, 2.72, 7.20), (4.27, 2.74, 7.72), .06, "L", "paint", edge=0)
    V = Vector((4.28, 2.68, 0)); k.lathe([(.19, 9.17), (.19, 9.21), (.12, 9.25), (.12, 12.24), (.145, 12.24), (.145, 12.26), (0, 12.26)], "zinc", at=V, n=18, cap=False, heat=.12); [ring(k, V + Z * z, Z, .11, .138, .05, "paint", 18) for z in (9.95, 11.75)]; k.lathe([(0, 12.255), (.15, 12.255), (.155, 12.29), (.06, 12.325), (.06, 12.35), (0, 12.35)], "cast_iron", at=V, n=20, cap=False)
    k.box((.70, .035, .03), "steel", at=V + Vector((-.24, 0, 12.335)), bevel=0); [k.box((.05, .014, .20), "cast_iron", at=V + Vector((-.155, e * .026, 12.18)), bevel=0) for e in (-1, 1)]; k.rod(V + Vector((-.155, -.045, 12.35)), V + Vector((-.155, .045, 12.35)), .011, "steel", n=8); k.rope([V + Vector((-.56, 0, 12.34)), V + Vector((-.56, 0, 11.30))], .008, "rope"); k.rod(V + Vector((-.56, -.06, 11.29)), V + Vector((-.56, .06, 11.29)), .014, "timber", n=8)
    ring(k, V + Z * 11.0, Z, .11, .155, .05, "paint", 18); [k.rod(V + Vector((-.09, e * .09, 11.0)), corner(e * 22.5, 1.64, 9.80), .012, "steel", n=6, bevel=0) for e in (-1, 1)]
    shell(k, G, [(.17, 1.42), (.70, 2.30), (.70, 3.16), (.70, 4.02), (.31, 4.46)], 32, .20, 2, heat=.10); ring(k, G + Z * 4.47, Z, .27, .40, .05, "paint", 26); k.lathe([(.69, 2.25), (.82, 2.25), (.82, 2.28), (.735, 2.29), (.735, 2.37), (.69, 2.37)], "paint", at=G, n=36, closed=True)
    cover(k, G + way(38) * .70 + Z * 2.80, way(38), .21)
    legs = [G + way(45 + 90 * i) * .775 for i in range(4)]
    for i, p in enumerate(legs):
        k.foot(p, .22); k.beam(p + Z * .05, p + Z * 2.26, .12, "I", "paint", up=way(45 + 90 * i)); q = legs[(i + 1) % 4]
        for a, b in (((p, .30), (q, 1.90)), ((q, .30), (p, 1.90))) if i in (0, 1) else (): k.rod(a[0] + Z * a[1], b[0] + Z * b[1], .013, "steel", n=6, bevel=0)
        k.beam(p + Z * 1.93, q + Z * 1.93, .07, "L", "paint", edge=0)
    ring(k, G + Z * 1.41, Z, .05, .24, .045, "cast_iron", 18); k.lathe([(0, 1.02), (.13, 1.02), (.13, 1.40), (0, 1.40)], "cast_iron", at=G, n=16, cap=False); k.box((.42, .30, .07), "cast_iron", at=G + Vector((.06, 0, 1.20)), bevel=.012)
    k.beam(legs[3] + Z * 1.19, legs[0] + Z * 1.19, .07, "L", "paint", edge=0); k.box((.090, .10, .10), "cast_iron", at=G + Vector((.548, 0, 1.185)), bevel=0)                  # no braces on this side: the tub has to come out here. The rail carries the spindle of the valve
    k.rod(G + Vector((.20, 0, 1.235)), G + Vector((.70, 0, 1.235)), .014, "steel", n=8, bevel=0); k.wheel(G + Vector((.665, 0, 1.235)), X, .13); k.hand("dust valve", G + Vector((.72, 0, 1.24)), "+x")
    k.loft([[G + Vector((x * w, y * w, z)) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for w, z in ((.20, .15), (.31, .56), (.295, .56), (.20, .20))], "steel", smooth=False); k.pipe([G + Vector((x * .305, y * .305, .565)) for x, y in ((-1, 0), (-1, -1), (1, -1), (1, 1), (-1, 1), (-1, 0))], .014, "steel", n=6, bend=.02); [k.box((.07, .60, .15), "timber", at=G + Vector((e * .15, 0, 0)), bevel=0) for e in (-1, 1)]; grains(k, lambda u, v, h: G + Vector(((2 * u - 1) * .245, (2 * v - 1) * .245, .34 + .14 * (1 - max(abs(2 * u - 1), abs(2 * v - 1))) + h)), 6, 6, "scale", .012)
    k.pipe([(4.15, 5.84, 3.70), (4.15, 6.50, 3.70), (4.15, 6.50, .5), (4.74, 6.50, .5)], .125, "zinc", n=16, bend=.24); [ring(k, c, d, .10, .19, .045, "paint", 18) for c, d in (((4.15, 5.925, 3.70), Y), ((4.15, 6.50, 2.55), Z), ((4.15, 6.50, 1.10), Z), ((4.55, 6.50, .5), X))]
    k.box((.16, .16, .388), "cast_iron", at=(4.40, 6.50, 0), bevel=.012, taper=.7); k.foot((4.40, 6.50, 0), .24); k.beam((4.15, 6.40, 2.16), (4.15, 5.74, 2.16), .06, "L", "paint", edge=0); k.pipe_port("+x", 6, "gas", "out", deep=.30)
    # ---- 8. air: hot from its port through a valve up into the bustle pipe
    k.pipe_port("+x", 3, "air", "in", deep=.30); k.pipe([(4.74, 3.5, .5), (4.50, 3.5, .5), (4.50, 3.5, .84)], .125, "zinc", n=16, bend=.20, heat=.15); k.lathe([(.10, .80), (.13, .80), (.165, .96), (.165, 1.0), (.10, 1.0)], "zinc", at=(4.50, 3.5, 0), n=18, closed=True); k.box((.17, .17, .42), "cast_iron", at=(4.50, 3.5, 0), bevel=.012, taper=.7); k.foot((4.50, 3.5, 0), .26)
    wheel = k.valve((4.50, 3.5, 1.26), Z, .105, up=-Y, name="blast_valve"); k.hand("blast valve", wheel, "+x"); d = way(23.7); k.pipe([Vector((4.50, 3.5, 1.50)), Vector((4.50, 3.5, zb)), C + d * 1.86 + Z * zb], .17, "zinc", n=18, bend=.24, heat=.18); [ring(k, (4.50, 3.5, z), Z, .15, .225, .034, "paint", 18) for z in (1.545, 2.40, 2.437)]; ring(k, C + d * 2.0 + Z * zb, d, .15, .222, .055, "paint")
    # ---- 9. skip bridge: a lattice at 75 degrees, two rails on it that bend over the hopper, two outer ones that go straight on; S(along, out, across) is a place on it
    al = math.atan2(10.9, 2.90); s_, n_ = Vector((0, -math.cos(al), math.sin(al))), Vector((0, math.sin(al), math.cos(al))); S = lambda u, v, x=0: Vector((2.5 + x, 6.80, 0)) + s_ * u + n_ * v
    UB, rho, far = 11.38, .45, 10.69; hub = S(UB, -rho); arc = lambda t, r, x=0: hub + (n_ * math.cos(math.radians(t)) + s_ * math.sin(math.radians(t))) * r + X * x
    k.lattice(S(.32, -.31), S(11.08, -.24), (.65, .50), top=(.65, .36), leg=.075, brace=.038, up=n_)
    for sx in (-1, 1):
        x = .325 * sx; k.box((.26, .66, .18), "concrete", at=(2.5 + x, 6.40, 0), bevel=.02); k.box((.13, .14, .31), "cast_iron", at=(2.5 + x, 6.63, 0), bevel=.008); k.box((.13, .14, .20), "cast_iron", at=(2.5 + x, 6.19, 0), bevel=.008)
        k.beam(S(.02, -.03, x), S(UB, -.03, x), .06, "I", "steel", wide=.05, up=n_, edge=0); k.loft([[arc(t, r, x + e * .025) for r, e in ((rho - .055, -1), (rho - .055, 1), (rho, 1), (rho, -1))] for t in range(0, 106, 15)], "steel", smooth=False)
        k.loft([[S(UB - .5, r - rho, x + e * .013) for r, e in ((rho - .16, -1), (rho - .16, 1), (rho - .05, 1), (rho - .05, -1))]] + [[arc(t, r, x + e * .013) for r, e in ((rho - .16, -1), (rho - .16, 1), (rho - .05, 1), (rho - .05, -1))] for t in range(0, 106, 15)], "paint", smooth=False)
        k.beam(arc(98, rho - .12, x), S(10.95, -.41, x), .05, "L", "paint", edge=0); k.box((.06, .06, .08), "cast_iron", at=arc(102, rho - .01, x), bevel=0)
        o = .425 * sx; k.beam(S(UB - .95, -.03, o), S(UB + .52, -.03, o), .06, "I", "steel", wide=.05, up=n_, edge=0); [k.bar(S(u, -.050, .30 * sx), S(u, -.050, .455 * sx), .07, .016, "paint", up=n_) for u in (UB - .88, UB - .46, UB - .06)]; k.beam(S(UB + .44, -.06, o), S(UB - .60, -.40, .37 * sx), .05, "L", "paint", edge=0)
        k.beam((2.5 + x, 3.74, 9.655), (2.5 + x, 3.46, 9.655), .07, "L", "paint", edge=0)
    # the ropes: from the drum over the wheels at the head, down between the rails, round the roller at the foot and back; the drum turns both ways
    D, F, H = Vector((2.5, 5.55, .55)), S(.157, -.045), S(UB + .03, .055 - .27); rd, rf, rh = .182, .10, .27; turned = lambda r: round(math.degrees(far / r), 1)
    def touch(a, ra, b, rb, side):                                                                    # where a rope leaves two wheels it lies on, on the side `side` of both: the direction from both middles
        e = b - a; L = e.length; e = e / L; f = side - e * side.dot(e); q = (ra - rb) / L; return e * q + f.normalized() * math.sqrt(1 - q * q)
    m1, m2 = touch(D, rd, H, rh, -Y), touch(F, rf, D, rd, -Z); ang = lambda v: math.degrees(math.atan2(v.z, v.y)); turnto = lambda a, b, n: [Vector((0, math.cos(math.radians(a + (b - a) * i / n)), math.sin(math.radians(a + (b - a) * i / n)))) for i in range(n + 1)]
    line = [D + m1 * rd] + [H + v * rh for v in turnto(ang(m1) % 360, ang(n_), 10)] + [F + v * rf for v in turnto(ang(n_), ang(m2), 7)] + [D + m2 * rd]
    for sx in (-1, 1): k.rope([p + X * .10 * sx for p in line], .014)
    with k.moves("head_wheels", H, X, motion.rock(turned(rh), 1), bearing=.10):
        for sx in (-1, 1): k.sheave(H + X * .10 * sx, X, rh, .014)
        k.rod(H - X * .38, H + X * .38, .030, "steel")
    for sx in (-1, 1): k.beam(S(10.98, -.215, .30 * sx), S(UB + .10, -.215, .30 * sx), .07, "L", "paint", up=X * sx, edge=0); k.rod(H + X * .275 * sx, H + X * .355 * sx, .062, "cast_iron", n=14)
    with k.moves("foot_roller", F, X, motion.rock(turned(rf), 1), bearing=.05): k.lathe([(0, -.17), (.098, -.17), (.098, -.155), (.084, -.15), (.084, .15), (.098, .155), (.098, .17), (0, .17)], "cast_iron", at=F, rot=onto(X), n=18, cap=False); k.rod(F - X * .235, F + X * .235, .020, "steel", n=10)
    for sx in (-1, 1): k.box((.045, .11, F.z + .05), "cast_iron", at=(2.5 + .205 * sx, F.y, 0), bevel=.008)
    # the skip: a car on four wheels, open to the back, where the charge comes in. The back wheels are wide: they reach the outer rails too
    A, B0, B1, T1, T0 = (Vector((0, p.y, p.z)) for p in (S(.05, .22), Vector((0, 7.36, .0843)), Vector((0, 7.385, .20)), S(.86, .42), S(.86, .22)))
    with k.moves("skip", S(.42, 0), s_, motion.slide(far, 1), bearing=.10):
        for u, wide in ((.17, .455), (.67, .355)):
            for sx in (-1, 1): k.rod(S(u, .095, .295 * sx), S(u, .095, wide * sx), .0925, "cast_iron", n=16, bevel=0); k.rod(S(u, .095, .266 * sx), S(u, .095, .2955 * sx), .112, "cast_iron", n=16, bevel=0); k.rod(S(u, .095, wide * sx), S(u, .095, (wide + .012) * sx), .068, "trim", n=14, bevel=0)
            k.rod(S(u, .095, -wide - .02), S(u, .095, wide + .02), .018, "steel", n=8, bevel=0)
            for sx in (-1, 1):
                with k.face(S(u, .095, .215 * sx), n_, s_): k.box((.06, .11, .15), "cast_iron", at=(0, 0, -.028), bevel=0)
        M = X * 2.5; k.bar(M + A, M + T0, .72, .014, "steel", up=n_, edge=0, soot=.55); k.bar(M + A - Y * .006, M + B0 + Y * .006, .72, .014, "steel", up=Z, edge=0); k.bar(M + B0, M + B1, .72, .014, "steel", up=Y, edge=0)
        for sx in (-1, 1):
            a, b = sorted((2.5 + .352 * sx, 2.5 + .367 * sx)); k.extrude([(p.y, p.z) for p in (A, B0, B1, T1, T0)], (a, 0, 0), (b, 0, 0), "paint", up=Z, edge=0); w = X * (2.5 + .374 * sx)
            for p, q in ((A.lerp(T0, .10), B1.lerp(T1, .06)), (A.lerp(T0, .62), B1.lerp(T1, .62))): k.bar(w + p, w + q, .05, .012, "paint", up=X, edge=0); [k.bolt(w + p.lerp(q, e) + X * .006 * sx, X * sx, .012) for e in (.15, .5, .85)]
        for sx in (-1, 1): w = X * (2.5 + .360 * sx); k.bar(w + B1, w + T1 + (T1 - B1) * .012, .050, .016, "steel", up=(T1 - B1).cross(X), edge=0); k.bar(w + T1, w + T0, .050, .016, "steel", up=s_, edge=0)
        k.bar(X * 2.118 + B1, X * 2.882 + B1, .044, .016, "steel", up=Z, edge=0); k.bar(S(.832, .2315, -.350), S(.832, .2315, .350), .055, .012, "paint", up=n_, edge=0)
        for x in (-.23, 0, .23): k.bar(S(.30, .2315, x), S(.803, .2315, x), .080, .012, "steel", up=n_, edge=0); [stud(k, S(u, .2370, x), n_, .016, "steel", back=False) for u in (.47, .62, .77)]
        for sx in (-1, 1):
            with k.face(S(.42, .028, .10 * sx), n_, s_): k.box((.07, .20, .19), "cast_iron", bevel=.008); [k.bolt((.036, y, .03), X, .012) for y in (-.06, .06)]
        k.rubble(lambda u, v, h: Vector((2.5 + (2 * u - 1) * .345, 7.35 - v * (7.35 - 7.008 + h * .266), .10 + h)), lambda u, v: .05 + .34 * v - .05 * (2 * u - 1) ** 2, (6, 6), (.08, .13), 3, "ore", rough=.02)
    # ---- 10. a trestle under the bridge; the winch: drum, gears and brake, its motor in an open shed; the ladder with two rests
    for sx in (-1, 1): k.foot((2.5 + .62 * sx, 5.02, 0), .20); k.beam((2.5 + .62 * sx, 5.02, .05), (2.5 + .37 * sx, 5.05, 4.50), .10, "I", "paint", edge=0); k.beam((2.5 + .53 * sx, 5.03, 1.75), (2.5 - .385 * sx, 5.05 + .012 * sx, 4.35), .05, "L", "paint", edge=0)
    k.beam((2.02, 5.05, 4.53), (2.98, 5.05, 4.53), .10, "I", "paint", edge=0); k.beam((1.96, 5.03, 1.75), (3.04, 5.03, 1.75), .07, "L", "paint", edge=0)
    k.box((2.42, .80, .14), "concrete", at=(1.84, 5.72, 0), bevel=.02); Q = D + Y * .34 - X * .53; tn = turned(rd - .008)
    for x in (2.10, 2.90): k.box((.12, .30, .28), "paint", at=(x, D.y, .135), bevel=.012, taper=(1, .75)); k.bearing((x, D.y, D.z), X, .036, .14)
    with k.moves("hoist_drum", D, X, motion.rock(tn, 1), bearing=.13, mates=("hoist_pinion",)): k.lathe([(0, -.215)] + [q for i in range(7) for q in ((.160, -.215 + .0614 * i), (.183, -.1843 + .0614 * i))] + [(.160, .215), (0, .215)], "steel", at=D, rot=onto(X), n=18, cap=False); [k.lathe([(0, -.016), (.245, -.016), (.245, .016), (0, .016)], "cast_iron", at=D + X * e * .23, rot=onto(X), n=22, cap=False) for e in (-1, 1)]; k.rod((1.88, D.y, D.z), (2.98, D.y, D.z), .035, "steel"); k.gear((Q.x, D.y, D.z), X, .27, .07, 31)
    with k.moves("hoist_pinion", Q, X, motion.rock(round(-tn * 31 / 8, 1), 1), bearing=.085, mates=("hoist_drum",)): k.gear(Q, X, .07, .08, 8); k.rod((1.26, Q.y, Q.z), (2.10, Q.y, Q.z), .030, "steel"); k.lathe([(0, -.018), (.115, -.018), (.120, -.035), (.15, -.035), (.15, .035), (.120, .035), (.115, .018), (0, .018)], "trim", at=(1.55, Q.y, Q.z), rot=onto(X), n=22, cap=False); k.lathe([(0, -.05), (.05, -.05), (.05, .05), (0, .05)], "trim", at=(1.55, Q.y, Q.z), rot=onto(X), n=12, cap=False)
    for x in (1.76,): k.box((.10, .26, .29), "paint", at=(x, Q.y, .135), bevel=.012, taper=(1, .75)); k.bearing((x, Q.y, Q.z), X, .030, .13)
    k.box((.42, .34, .16), "paint", at=(1.00, Q.y, .135), bevel=.012); k.motor((1.02, Q.y, Q.z), X, .17, .44, .09, .26); k.box((.05, .06, .22), "cast_iron", at=(1.55, Q.y + .178, .44), bevel=.008, loose=True); k.box((.05, .10, .10), "cast_iron", at=(1.55, Q.y + .22, .135), bevel=.008); k.lever((1.55, Q.y + .20, .20), (1.55, Q.y + .34, 1.12), .013)      # the brake: a shoe on a hand lever
    k.roof((.20, 6.56, 2.42), (.20, 5.08, 2.42), (1.30, 0, .36)); post = lambda x: 2.42 + (x - .20) * .36 / 1.30 - .138
    for x in (.32, 1.42):
        for y in (5.18, 6.46): k.foot((x, y, 0), .16); k.beam((x, y, .045), (x, y, post(x)), .07, "O", "paint", edge=0)
        k.beam((x, 5.18, post(x) - .16), (x, 6.46, post(x) - .16), .06, "L", "paint", edge=0)
    for x in (1.56, 1.93): k.bar(S(.03, -.03, x - 2.5), S(10.95, -.03, x - 2.5), .06, .014, "paint", up=X, edge=0); k.box((.10, .14, .03), "cast_iron", at=(x, 6.77, 0), bevel=0)
    [k.rod(S(.30 + .29 * i, -.03, -.94), S(.30 + .29 * i, -.03, -.57), .013, "steel", n=5, bevel=0) for i in range(37)]; [k.bar(S(.5 + 1.42 * i, -.055, -.575), S(.5 + 1.42 * i, -.055, -.31), .04, .010, "paint", up=n_, edge=0) for i in range(8)]
    for z in (3.62, 6.80):
        y = S(z / s_.z, 0).y; a, b = y - .52, y + .06; k.box((.63, b - a, .024), "steel", at=(1.215, (a + b) / 2, z - .024), bevel=0); [k.beam((.90, q, z - .050), (2.20, q, z - .050), .055, "L", "paint", edge=0) for q in (a + .05, b - .09)]; [k.bar((.90, q, z - .022), (1.53, q, z - .022), .07, .012, "paint", up=Y, edge=0) for q in (a, b)]; k.railing([(1.50, a + .03, z), (.93, a + .03, z), (.93, b - .03, z), (1.50, b - .03, z)])
    # ---- 11. where the charge comes in: three ports; coke slides into the skip, ore and limestone go there on cross belts
    k.item_port("+y", 4, "ore", "in", deep=.36, fine=True); k.item_port("+y", 2, "coke", "in", deep=.30, fine=True); k.item_port("+y", 0, "limestone", "in", deep=.36, fine=True)
    k.chute((2.5, 7.70, .480), (2.5, 7.425, .262), .66, .07); [k.beam((2.5 + e * .30, 7.52, 0), (2.5 + e * .30, 7.52, .325), .045, "L", "paint", edge=0) for e in (-1, 1)]; [k.box((.10, .10, .022), "cast_iron", at=(2.5 + e * .30, 7.52, 0), bevel=0) for e in (-1, 1)]; k.rubble(lambda u, v, h: Vector((2.5 + (2 * u - 1) * .29, 7.70 - .27 * v, .482 - .214 * v + h)), lambda u, v: .02, (7, 4), (.05, .08), 3, "dark", rough=.012)
    for s, load, tag in ((1, "ore", "ore"), (-1, "limestone", "limestone")):
        with k.place((0, 0, 0) if s > 0 else (5, 0, 0), mirror=s < 0):
            k.belt_drive((.22, 7.40, .37), .055, (2.055, 7.40, .37), .055, Y * s, .30, turns=52 * s); [k.rod((x, 7.235, .37), (x, 7.565, .37), r, "steel", n=12, bevel=0) for x in (.22, 2.055) for r in (.0545,)]; k.rod((.22, 7.10, .37), (.22, 7.60, .37), .018, "steel", n=8); k.rod((2.055, 7.20, .37), (2.055, 7.60, .37), .018, "steel", n=8)
            for y in (7.222, 7.578): k.beam((.10, y, .37), (2.10, y, .37), .12, "U", "paint", wide=.05, up=Z if y < 7.4 else -Z, edge=0); [(k.beam((x, y, .02), (x, y, .32), .045, "L", "paint", edge=0), k.box((.10, .10, .022), "cast_iron", at=(x, y, 0), bevel=0)) for x in (.34, 1.88)]
            k.box((1.98, .012, .16), "paint", at=(1.10, 7.215, .40), bevel=0); k.box((1.20, .012, .16), "paint", at=(1.49, 7.585, .40), bevel=0); k.add([(.18, 7.665, .488), (.82, 7.665, .488), (.82, 7.545, .446), (.18, 7.545, .446)], [[3, 2, 1, 0]], "steel"); k.box((.012, .34, .16), "paint", at=(.115, 7.40, .40), bevel=0)
            k.box((.30, .27, .03), "cast_iron", at=(.22, 6.985, 0), bevel=0); k.box((.21, .19, .175), "paint", at=(.22, 6.985, .027), bevel=.010, taper=(.80, .85)); k.lathe([(0, -.026), (.050, -.026), (.050, .026), (0, .026)], "trim", at=(.22, 7.148, .37), rot=onto(Y), n=14, cap=False); k.motor((.22, 6.99, .37), Y * s, .085, .20, .04, .17) if s > 0 else None
            grains(k, lambda u, v, h: Vector((.20 + 1.86 * u, 7.40 + (2 * v - 1) * .140, .433 + .034 * (1 - (2 * v - 1) ** 2) + h)), 15, 4, load, .013, soot=.6)      # what lies fine between the stones looks the same everywhere: it need not move
            for name, P, m, big in ((f"{tag}_on_belt", .33, 8, (.070, .140)), (f"{tag}_on_belt_2", .19, 3, (.055, .080))):                         # each bed repeats itself, or it would jump when its loop begins again; two with different steps never look the same twice. The large stones lie in the one with the long step, or its edge would look like a saw
                r = k.dice("load", name); bed_ = [((i + r.uniform(.1, .9)) * P / m, ((i * .618 + r.uniform(0, .2)) % 1 - .5) * .205, r.uniform(*big), r.random(), broken(r)) for i in range(m)]
                with k.moves(name, (.3, 7.40, .47), X, motion.loop(P, round(tau * .055 * 52 / P, 1))): [stone(k, (.22 + P * i + x, 7.40 + y, .448 + .030 * (1 - abs(y) / .11) + .14 * size), size, kind, load, tone=t, soot=.15) for i in range(9) for x, y, size, t, kind in bed_ if .22 + P * i + x < 2.18 - P]
    k.motor((4.78, 6.99, .37), Y, .085, .20, .04, .17)
    # ---- 12. front: tap hole, runner of sand, spout; moulds on an endless chain, the pigs they leave, the rollers to the port
    T = Vector((2.5, 1.652, 1.235)); floor = lambda y: 1.155 - .10 * (1.62 - y) / .8; rough = lambda *q: k.dice("iron", *q).uniform(-1, 1)
    with k.face(T, -Y):
        k.lathe([(.115, -.03), (.225, -.03), (.225, .035), (.200, .055), (.140, .055), (.115, .03)], "cast_iron", n=20, closed=True, heat=.28, soot=.5); [k.bolt((math.cos(a) * .19, math.sin(a) * .19, .05), Z, .016) for a in [.5 + i * tau / 6 for i in range(6)]]
        k.lathe([(.040, -.03), (.040, .030), (.070, .046), (.118, .030), (.118, -.03)], "mortar", n=18, closed=True, heat=lambda p: max(.3, .62 - 3.8 * ((p - T).length - .04)), frost=.6); k.lathe([(.042, .004), (0, .004)], "dark", n=14, cap=False, heat=1.0, frost=0, back=False)
    bed = lambda y: [(-.25, .98), (-.215, floor(y) + .085), (-.135, floor(y) + .105), (-.080, floor(y)), (.080, floor(y)), (.135, floor(y) + .105), (.215, floor(y) + .085), (.25, .98)]
    k.loft([[Vector((2.5 + x * w, y, z)) for x, z in bed(y)] for y, w in ((1.60, .96), (1.44, 1.04), (1.26, 1), (1.06, 1.05), (.90, 1), (.805, .94))], "sand", heat=lambda p: .42 - 2.2 * max(0, abs(p.x - 2.5) - .09), soot=.15)
    foot = k.trough((2.5, .88, floor(.88) - .012), -Y, (2.5, .575, 1.022), -Y, (.20, .13), .075, "cast_iron", n=3, heat=lambda p: .50 if abs(p.z - 1.0505 + .0285 * (.88 - p.y) / .305) < .004 else .30)
    # the iron: a sheet on the sand; in the spout a body that lies on its floor and against its sides, runs over the lip and draws together while it falls into the mould
    N, M, vs, glow = 17, 6, [], []; es = [2 * j / M - 1 for j in range(M + 1)]; wave = lambda i, e: .004 * math.sin(i * 1.7 + 2 * e); skin = lambda i, j: max(.46, .95 - .26 * abs(es[j]) ** 3 - (.20 if rough(i // 2, j) > .52 and i > 3 else 0) + .03 * rough(i, j)); quads = lambda N: [[(M + 1) * i + j, (M + 1) * i + j + 1, (M + 1) * i + M + j + 2, (M + 1) * i + M + j + 1] for i in range(N) for j in range(M)]
    for i in range(N + 1): y = 1.625 - .755 * i / N; vs += [(2.5 + .100 * e, y, floor(y) + .040 - .014 * abs(e) ** 3 + wave(i, e) + (.028 if i == 0 else 0)) for e in es]; glow += [skin(i, j) for j in range(M + 1)]
    each = iter(glow); k.add(vs, quads(N), "scale", smooth=True, heat=lambda p: next(each), frost=.6, tone=0, loose=True)
    rings, glow = [], []
    for i in range(6):
        u = .033 + .967 * i / 5; q = foot(1, u); w = abs(q.x - 2.5) + .003; z = floor(.87) + .040 - (floor(.87) + .040 - 1.056) * i / 5
        rings.append([Vector((2.5 + w * e, q.y, z - .014 * abs(e) ** 3 + wave(N + i, e) * (i < 5))) for e in es] + [Vector((2.5 + w * e, q.y, q.z - .002)) for e in (1, 0, -1)]); glow += [skin(N + i, j) for j in range(M + 1)] + [.9] * 3
    falls, hot = pour((2.5, .575, 1.0385), -Y, X, (.068, .023), (.0175, .0205), .55, .196, .97); rings += falls; glow += hot                  # down to the floor of a mould: when an empty one comes, its end must not hang in the air
    glow3 = iter(glow); k.loft(rings, "scale", heat=lambda p: next(glow3), frost=.6, tone=0, loose=True)
    p_, ap = .16, .1931; E0, E1 = Vector((1.38, .50, .66)), Vector((3.46, .50, .66))
    def mould(at, o, hot=0):                                                                          # a cast-iron mould between two links of the chain, o: the way it opens; hot: the pig in it
        with k.place(at, rot=Matrix((Y.cross(o), Y, o)).transposed()):
            q = lambda w, l, z: [(-w, -l, z), (w, -l, z), (w, l, z), (-w, l, z)]; k.add(q(.055, .148, 0) + q(.0745, .17, .085) + q(.064, .158, .085) + q(.040, .130, .022), [[3, 2, 1, 0], [12, 13, 14, 15]] + [[4 * r + j, 4 * r + (j + 1) % 4, 4 * r + 4 + (j + 1) % 4, 4 * r + 4 + j] for r in range(3) for j in range(4)], "cast_iron", heat=.29 if hot > .6 else .2, soot=.15); [k.box((.158, .012, .036), "steel", at=(0, s * .156, -.018), bevel=0) for s in (-1, 1)]
            if hot:
                g = [(x, y) for y in (-.152, -.125, -.05, .05, .125, .152) for x in (-.0595, -.03, .03, .0595)]; hs = iter([hot - (.10 if abs(x) > .05 or abs(y) > .15 else 0) + .04 * rough(at.x, x, y) for x, y in g]); k.add([(x, y, .068 + .006 * (abs(x) < .05 and abs(y) < .13)) for x, y in g], [[4 * r + j, 4 * r + j + 1, 4 * r + j + 5, 4 * r + j + 4] for r in range(5) for j in range(3)], "scale", heat=lambda p: next(hs), frost=.2, tone=0, back=False, loose=True)
    four = ("moulds_go", "moulds_return", "moulds_tip", "moulds_rise"); out = lambda a: Vector((math.cos(math.radians(a)), 0, math.sin(math.radians(a))))
    with k.moves("moulds_go", E0 + Z * ap, -X, motion.loop(p_, 15), mates=four): [mould(E0 + Vector((p_ * i, 0, ap)), Z, .92 - .058 * (7 - i) if i < 8 else 0) for i in range(1, 14)]
    with k.moves("moulds_return", E0 - Z * ap, X, motion.loop(p_, 15), mates=four): [mould(E0 + Vector((p_ * i, 0, -ap)), -Z) for i in range(13)]
    for tag, e, angles in (("moulds_tip", E0, (90, 135, 180, 225)), ("moulds_rise", E1, (270, 315, 0, 45))):
        with k.moves(tag, e, -Y, motion.loop(0, 15, 45), mates=four):
            [mould(e + out(a) * ap, out(a), .55 if tag == "moulds_tip" and a < 180 else 0) for a in angles]; [k.extrude([(.2075 * math.cos(math.radians(22.5 + 45 * i)), .2075 * math.sin(math.radians(22.5 + 45 * i))) for i in range(8)], e + Y * (s * .10 + .022), e + Y * (s * .10 - .022), "cast_iron", up=Z, edge=0) for s in (-1, 1)]; k.rod(e - Y * .31, e + Y * .27, .030, "steel", n=10)
        for s in (-1, 1): y = .50 + s * .235; k.box((.15, .07, .576), "paint", at=(e.x, y, .02), bevel=.010, taper=(.75, 1)); k.box((.20, .10, .025), "cast_iron", at=(e.x, y, 0), bevel=0); k.box((.11, .065, .14), "cast_iron", at=(e.x, y, .59), bevel=.014); k.oiler((e.x, y, .728)) if s < 0 else None
    for s in (-1, 1):
        y = .50 + s * .178; k.beam((1.46, y, .773), (3.38, y, .773), .12, "U", "paint", wide=.056, up=Z * s, edge=0); k.bar((1.62, .50 + s * .178, .443), (3.22, .50 + s * .178, .443), .044, .008, "steel", up=Z, edge=0)
        for x in (1.80, 2.42, 3.04): k.beam((x, .50 + s * .215, .02), (x, .50 + s * .215, .80), .05, "L", "paint", up=X, edge=0); k.box((.12, .10, .025), "cast_iron", at=(x, .50 + s * .215, 0), bevel=0)
    k.box((.30, .012, .17), "paint", at=(2.73, .288, .69), bevel=0); k.nameplate((2.73, .282, .775), -Y, .25)
    with k.face((1.38, .235, .66), -Y): k.lathe([(0, 0), (.135, 0), (.135, .085), (.115, .10), (.05, .105), (.05, .12), (0, .12)], "paint", n=20, cap=False); [k.bolt((math.cos(a) * .115, math.sin(a) * .115, .095), Z, .012) for a in [i * tau / 6 for i in range(6)]]
    k.motor((1.71, .165, .66), -X, .075, .22, .09, .11); k.box((.26, .16, .02), "paint", at=(1.745, .165, .530), bevel=0); k.box((.07, .07, .53), "paint", at=(1.80, .165, 0), bevel=0); k.box((.14, .14, .025), "cast_iron", at=(1.80, .165, 0), bevel=0)
    k.item_port("-y", 0, "iron", "out", deep=.36); k.rollers((.50, .735, .50), (.50, .365, .50), .62, .095, .032); k.box((.022, .40, .16), "paint", at=(.148, .55, .46), bevel=0)
    k.chute((1.080, .50, .650), (.80, .50, .519), .37, .07, heat=.25); [(k.beam((.96, .50 + e * .15, 0), (.96, .50 + e * .15, .582), .045, "L", "paint", edge=0), k.box((.10, .10, .022), "cast_iron", at=(.96, .50 + e * .15, 0), bevel=0)) for e in (-1, 1)]
    def pig(at, tilt, hot): r = [(-.058, 0), (.058, 0), (.056, .014), (.036, .062), (-.036, .062), (-.056, .014)]; m = Matrix.Rotation(tilt, 3, "Y"); k.loft([[Vector(at) + m @ Vector((x * w, y, z * h + .003)) for x, z in r] for y, w, h in ((-.152, .80, .8), (-.136, 1, 1), (0, 1.02, 1.03), (.136, 1, 1), (.152, .80, .8))], "scale", smooth=False, heat=lambda p: hot - .06 * (p.z > at[2] + .04) + .05 * rough(*p), frost=.3, loose=True)
    pig((.935, .50, .582), -.437, .56); pig((.58, .55, .50), 0, .54); pig((.40, .47, .50), 0, .50); pig((.50, .185, .50), 0, .48)
    # ---- 13. left: the notch for the slag, its runner, the steep wet chute, the tank for the spray
    W = Vector((2.5 - .955, 2.6, 1.625))
    with k.face(W, -X): k.lathe([(.06, -.03), (.145, -.03), (.145, .03), (.120, .05), (.075, .05), (.06, .03)], "copper", n=18, closed=True, heat=.30); k.lathe([(.062, .008), (0, .008)], "dark", n=14, cap=False, heat=.95, frost=0, back=False)
    run = k.trough((1.52, 2.6, 1.555), -X, (.98, 2.5, 1.43), -X, (.17, .19), .075, "cast_iron", n=6, heat=.28); k.box((.07, .15, .487), "cast_iron", at=(1.14, 2.53, .97), bevel=.008); k.box((.07, .15, .555), "cast_iron", at=(1.42, 2.59, .97), bevel=.008)
    N, M, rings, glow = 11, 6, [], []; es = [2 * j / M - 1 for j in range(M + 1)]
    for i in range(N + 1): rings.append([run(-e * 1.02, i / N) + Z * (.036 - .014 * abs(e) ** 3 + .004 * math.sin(i * 2.1 + e) * (i < N)) for e in es] + [run(-e * 1.02, i / N) - Z * .002 for e in (1, 0, -1)]); glow += [max(.45, .94 - .006 * i - .22 * abs(e) ** 3 - (.18 if rough(i // 2, j, 7) > .5 and i > 2 else 0)) for j, e in enumerate(es)] + [.85] * 3
    falls, hot = pour((.98, 2.5, 1.447), -X, -Y, (.097, .050), (.018, .020), .50, .236, .93); glow2 = iter(glow + hot); k.loft(rings + falls, "scale", heat=lambda p: next(glow2), frost=.6, tone=0, loose=True); land = Vector((.88, 2.5, 1.225)); warm_ = lambda p: min(.88, max(.1, .84 - 1.75 * max(0, (p - land).length - .03) + .13 * rough(*p)))
    a, b = Vector((1.03, 2.5, 1.375)), Vector((.365, 2.5, .515)); k.chute(a, b, .38, .15, .54); d = (b - a).normalized(); up = d.cross(Y) if d.cross(Y).z > 0 else -d.cross(Y); [(k.beam((.56, 2.5 + e * .215, 0), (.56, 2.5 + e * .215, .76), .045, "L", "paint", edge=0), k.box((.10, .10, .022), "cast_iron", at=(.56, 2.5 + e * .215, 0), bevel=0)) for e in (-1, 1)]; k.box((.05, .47, .03), "paint", at=(.56, 2.5, .725), bevel=0)
    k.rubble(lambda u, v, h: a.lerp(b, .07 + .92 * u) + Y * (2 * v - 1) * (.184 + .075 * u) + up * (h + .002), lambda u, v: .032 + .012 * u, (12, 4), (.03, .05), 4, "scale", rough=.010, heat=warm_, soot=.05)
    t0 = Vector((.42, 3.28, 0)); k.lathe([(0, 1.56), (.26, 1.56), (.26, 2.10), (.285, 2.10), (.285, 2.13), (.24, 2.13), (.24, 1.62), (0, 1.62)], "zinc", at=t0, n=24, cap=False); k.lathe([(.242, 2.03), (0, 2.03)], "water", at=t0, n=20, cap=False, back=False); [ring(k, t0 + Z * z, Z, .25, .275, .04, "paint", 24) for z in (1.66, 1.88)]
    for i in range(3): p = t0 + way(90 + 120 * i) * .22; k.beam(p, p + Z * 1.58, .05, "L", "paint", edge=0); k.box((.11, .11, .025), "cast_iron", at=p, bevel=0); q = t0 + way(210 + 120 * i) * .22; k.bar(p + Z * .6, q + Z * .6, .035, .010, "paint", edge=0)
    k.pipe([(.50, 3.06, 1.60), (.50, 2.80, 1.60), (.90, 2.80, 1.60), (.90, 2.32, 1.60)], .018, "copper", n=8, bend=.05); [k.rod((.90, 2.36 + .07 * i, 1.60), (.885, 2.36 + .07 * i, 1.555), .010, "copper", n=6, bevel=0) for i in range(5)]; k.lathe([(0, -.05), (.026, -.05), (.026, .05), (0, .05)], "brass", at=(.50, 2.93, 1.60), rot=onto(Y), n=10, cap=False); k.rod((.50, 2.93, 1.61), (.50, 2.93, 1.665), .009, "brass", n=8, bevel=0); k.rod((.44, 2.93, 1.665), (.56, 2.93, 1.665), .009, "brass", n=8, bevel=0); k.hand("spray cock", (.50, 2.93, 1.67), "-x"); k.rod((.90, 2.35, 1.60), (.90, 2.35, 1.40), .008, "steel", n=5, bevel=0); k.item_port("-x", 5, "slag", "out", deep=.36, fine=True)
    # ---- 14. for people: stairs and railings, the clay gun on its jib, bars, a gauge for the blast, the switch and its pipes
    k.stairs((4.30, .255, .003), Y, .997, .68); z = 1.0
    k.railing([(2.06, .85, z), (.35, .85, z), (.35, 1.92, z), (.92, 1.92, z)]); k.railing([(2.94, .85, z), (3.83, .85, z), (3.83, 1.46, z)]); k.railing([(4.655, 1.56, z), (4.655, 2.64, z), (4.41, 2.64, z)])
    J = C + way(292.5) * 1.45 - Y * .21; [k.box((.11, .20, .06), "cast_iron", at=(J.x, J.y + .06, zz), bevel=.008) for zz in (1.98, 2.86)]; k.rod(J + Z * 1.95, J + Z * 2.98, .026, "steel", n=10); tip_ = J + Vector((.68, -.02, 2.80)); k.beam(J + Z * 2.80 + X * .01, tip_, .07, "I", "paint", edge=0); k.beam(J + Z * 2.14 + X * .02, J + Vector((.38, -.015, 2.77)), .05, "L", "paint", edge=0)
    g = J + Vector((.27, -.02, 0)); k.box((.09, .10, .05), "cast_iron", at=g + Z * 2.725, bevel=0); k.rod(g + Z * 1.80, g + Z * 2.74, .016, "steel", n=8)
    with k.face(g + Z * 1.70 + X * .0, -X): k.lathe([(0, -.36), (.085, -.36), (.085, -.335), (.105, -.335), (.105, -.31), (.080, -.30), (.080, -.02), (.105, -.01), (.105, .04), (.070, .05), (.070, .27), (.035, .38), (.035, .43), (0, .43)], "cast_iron", n=16, cap=False); ring(k, (0, 0, .26), Z, .06, .082, .03, "brass", 16)
    k.box((.09, .16, .20), "cast_iron", at=g + Vector((.02, 0, 1.62)), bevel=.012); k.loft([[g + Vector((x * w - .14, y * w, z)) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for w, z in ((.035, 1.75), (.085, 1.86), (.077, 1.86), (.030, 1.77))], "steel", smooth=False); k.lump(g + Vector((-.14, 0, 1.845)), .13, "mortar"); k.rod(g + Vector((.335, -.10, 1.70)), g + Vector((.335, .10, 1.70)), .012, "steel", n=6); [k.rod(g + Vector((.325, e * .10, 1.70)), g + Vector((.455, e * .10, 1.72)), .016, "timber", n=8) for e in (-1, 1)]
    K = C + way(247.5) * 1.45; k.box((.20, .03, .20), "cast_iron", at=(K.x, K.y - .125, 2.46), bevel=.008); k.box((.06, .08, .08), "cast_iron", at=(K.x, K.y - .08, 2.52), bevel=0); k.gauge((K.x, K.y - .155, 2.56), -Y, .085, name="blast_pressure"); k.pipe([(K.x + .06, K.y - .13, 2.64), (K.x + .06, K.y - .13, 2.95), (K.x + .02, K.y - .22, 3.16)], .010, "copper", n=6, bend=.05)
    k.box((.05, .34, .05), "cast_iron", at=(K.x - .11, K.y - .02, 2.20), bevel=0); [k.rod((K.x - .42 + .10 * i, 1.04 + .03 * i, 1.0), (K.x - .15, K.y - .10 + .06 * i, 2.36), .012, "steel", n=6, bevel=0) for i in range(3)]
    k.switch_post((4.83, .29, 0), -Y, "power", moves="main_switch", needle="load_needle"); k.hand("switch", (4.83, .05, 1.42)); k.hand("tap hole", (2.9, 1.2, 1.9)); wire = lambda *q: k.pipe(q, .013, "steel", n=6, bend=.06)
    wire((4.93, .345, 1.25), (4.93, .345, .03), (4.93, 6.99, .03), (4.80, 6.99, .03), (4.80, 6.99, .25)); wire((4.93, 4.42, .03), (1.72, 4.42, .03), (1.72, 5.24, .03), (.70, 5.24, .03), (.70, 5.89, .03), (.88, 5.89, .20)); wire((.70, 5.60, .03), (.10, 5.60, .03), (.10, 6.99, .03), (.16, 6.99, .25)); wire((4.93, .45, .03), (4.93, .76, .03), (1.95, .76, .03), (1.95, .165, .03), (1.80, .165, .10))
    # ---- 15. what stops a walking person, and what stands above
    for a, b in (((0, 0, 0), (5, 8, 1.9)), ((.45, .60, 1.9), (4.70, 4.60, 3.55)), ((.85, .95, 3.55), (4.15, 4.25, 6.6)), ((1.25, 1.35, 6.6), (3.75, 3.85, 9.6)), ((.85, .42, 9.6), (4.15, 4.2, 10.95)), ((2.0, .5, 10.95), (3.05, 4.3, 12.15)), ((3.75, 2.35, 5.6), (4.85, 3.3, 9.4)), ((4.05, 2.4, 9.4), (4.5, 2.95, 12.55)), ((3.4, 3.3, 4.6), (4.75, 5.6, 7.2)),
                 ((3.35, 4.4, 1.9), (4.95, 6.7, 4.6)), ((.1, 5.0, 1.9), (1.6, 6.65, 2.85)), ((.85, 5.1, 1.9), (3.0, 7.0, 4.75)), ((.85, 4.4, 4.75), (3.0, 6.2, 7.9)), ((1.5, 3.8, 7.9), (3.0, 5.2, 10.9)), ((.12, 2.95, 1.9), (.75, 3.6, 2.15))): k.collide(a, b)
    return k
