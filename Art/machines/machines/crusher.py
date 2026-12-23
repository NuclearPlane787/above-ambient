"""Jaw crusher, 2 x 3 x 2 m. Ore falls between two ribbed jaws; one swings on an eccentric shaft with a heavy flywheel on each side. Crushed ore slides out in front."""
CELLS, FAMILY = (2, 3, 2), "break"
import math
from mathutils import Matrix, Vector

def build(k):
    rx = lambda deg: Matrix.Rotation(math.radians(deg), 3, "X"); X = Vector((1, 0, 0)); rnd = k.rng.uniform
    # 1. skid: two long I-beams, three cross timbers, bolted down
    for x in (.42, 1.58):
        for z, w, h in ((.16, .20, .025), (.185, .035, .15), (.335, .20, .025)): k.box((w, 2.84, h), "steel", at=(x, 1.5, z), bevel=.005, soot=.25)
    for y in (.28, 1.45, 2.62):
        k.box((1.92, .22, .16), "timber", at=(1, y, 0), bevel=.014)
        for x in (.36, .48, 1.52, 1.64): k.bolt((x, y, .185), (0, 0, 1), .017)
    # 2. body: two cast cheeks with ribs, a front and a back plate between them
    z0, y0, y1 = .36, .95, 2.15
    for s in (-1, 1):
        x = 1 + s * .44
        k.box((.09, y1 - y0, 1.02), "paint", at=(x, (y0 + y1) / 2, z0), bevel=.018, soot=lambda p: max(0, .75 - p.z) * .9)
        for y in (1.02, 1.36, 1.70, 2.08): k.box((.06, .055, .92), "paint", at=(x + s * .072, y, z0 + .02), bevel=.010, taper=.8, soot=.1)
        for z in (.44, 1.27): k.box((.07, y1 - y0 - .04, .06), "paint", at=(x + s * .070, (y0 + y1) / 2, z), bevel=.010)
        for y in (1.02, 1.36, 1.70, 2.08): k.bolt((x + s * .105, y, 1.30), X * s, .019); k.bolt((x + s * .105, y, .47), X * s, .019)
        k.box((.12, .30, .13), "cast_iron", at=(x, 1.78, 1.38), bevel=.014); k.box((.13, .24, .11), "cast_iron", at=(x, 1.78, 1.511), bevel=.03)
        for y in (1.66, 1.90): k.bolt((x, y, 1.51), (0, 0, 1), .022)
    k.box((.78, .10, .74), "paint", at=(1, y0 + .06, z0 + .28), bevel=.012); k.box((.78, .09, .94), "paint", at=(1, y1 - .055, z0), bevel=.012)
    # 3. jaws: the fixed one leans on the front plate, the swinging one hangs from the shaft
    def ribs(y, lean, z, h):
        k.box((.76, .05, h), "cast_iron", at=(1, y, z), rot=rx(lean), bevel=.006)
        for i in range(8): x = .69 + i * .0886; k.box((.045, .035, h - .02), "steel", at=Vector((x, y, z)) + rx(lean) @ Vector((0, .040 if lean < 0 else -.040, .01)), rot=rx(lean), bevel=.012, heat=.08)
    ribs(y0 + .145, -4, z0 + .30, .80)
    pivot = Vector((1, 1.78, 1.51))
    with k.moves("jaw", pivot, (1, 0, 0), "rocks 2 degrees each way"): ribs(1.70, 17, z0 + .20, .98); k.box((.70, .13, .92), "cast_iron", at=(1, 1.80, z0 + .22), rot=rx(15), bevel=.02)
    # 4. shaft and flywheels: the outline you know it by
    k.rod((.06, pivot.y, pivot.z), (1.94, pivot.y, pivot.z), .055, "steel", n=18)
    for n, x in (("flywheel_left", .20), ("flywheel_right", 1.80)):
        with k.moves(n, (x, pivot.y, pivot.z), (1, 0, 0), "turns, 240 a minute"):
            c = Vector((x, pivot.y, pivot.z)); rot = X.to_track_quat("Z", "Y").to_matrix(); r = .48
            k.lathe([(r - .09, -.065), (r - .012, -.065), (r, -.053), (r, .053), (r - .012, .065), (r - .09, .065), (r - .105, .045), (r - .105, -.045)], "cast_iron", at=c, rot=rot, n=44, closed=True); k.lathe([(0, -.09), (.105, -.09), (.115, -.08), (.115, .08), (.105, .09), (0, .09)], "cast_iron", at=c, rot=rot, n=24, cap=False)
            for i in range(6): a = i * math.tau / 6 + .2; o = Vector((0, math.cos(a), math.sin(a))); k.box((.05, .085, r - .19), "cast_iron", at=c + o * .10, rot=rx(math.degrees(a) - 90), bevel=.014, taper=.72)
            a = 1.3; k.box((.10, .16, .11), "cast_iron", at=c + Vector((0, math.cos(a), math.sin(a))) * .27, rot=rx(math.degrees(a) - 90), bevel=.012)
    # 5. drive: a motor on the back of the skid and a flat belt up to the right-hand flywheel
    my, mz = 2.60, .62; k.box((.62, .42, .04), "steel", at=(1.45, my, .36), bevel=.006)
    k.lathe([(0, -.24), (.13, -.24), (.20, -.20), (.215, -.17), (.215, .17), (.20, .20), (.13, .24), (0, .24)], "paint", at=(1.40, my, mz), rot=X.to_track_quat("Z", "Y").to_matrix(), n=26, cap=False, heat=.20)
    for i in range(18): a = i * math.tau / 18; o = Vector((0, math.cos(a), math.sin(a))); k.box((.32, .010, .030), "paint", at=Vector((1.40, my, mz)) + o * .205, rot=rx(math.degrees(a) - 90), bevel=.003, heat=.22)
    for x in (1.26, 1.54): k.box((.06, .36, .10), "paint", at=(x, my, .395), bevel=.010)
    k.box((.16, .13, .10), "cast_iron", at=(1.40, my, mz + .205), bevel=.012); k.rod((1.62, my, mz), (1.90, my, mz), .028, "steel")
    with k.moves("pulley", (1.80, my, mz), (1, 0, 0), "turns, 960 a minute"): k.lathe([(0, -.075), (.115, -.075), (.12, -.07), (.12, .07), (.115, .075), (0, .075)], "cast_iron", at=(1.80, my, mz), rot=X.to_track_quat("Z", "Y").to_matrix(), n=26, cap=False)
    a, b = Vector((0, pivot.y, pivot.z)), Vector((0, my, mz)); R, r = .492, .128; d = b - a; L = d.length; u = d / L; w = Vector((0, -u.z, u.y)); q = math.asin((R - r) / L); loop = []
    for c0, rad, s, e in ((a, R, math.pi / 2 - q, 3 * math.pi / 2 + q), (b, r, -math.pi / 2 + q, math.pi / 2 - q)): loop += [c0 + (u * math.cos(s + (e - s) * i / 22) + w * math.sin(s + (e - s) * i / 22)) * rad for i in range(23)]
    n = len(loop); vs = []
    for i, p0 in enumerate(loop):
        t = (loop[(i + 1) % n] - loop[i - 1]).normalized(); o = Vector((0, t.z, -t.y)); mid = (a + b) / 2
        if (p0 - mid).dot(o) < 0: o = -o
        vs += [Vector((1.755, p0.y, p0.z)), Vector((1.845, p0.y, p0.z)), Vector((1.845, 0, 0)) + p0 + o * .010, Vector((1.755, 0, 0)) + p0 + o * .010]
    k.add(vs, [[i * 4 + e, ((i + 1) % n) * 4 + e, ((i + 1) % n) * 4 + (e + 1) % 4, i * 4 + (e + 1) % 4] for i in range(n) for e in range(4)], "dark", tone=.9, soot=0)
    # 6. hopper: flared sheet steel with a rolled rim and corner straps, half full of ore
    zb, zt = 1.40, 1.98; B = [(.61, 1.00), (1.39, 1.00), (1.39, 1.52), (.61, 1.52)]; T = [(.42, .62), (1.58, .62), (1.58, 1.56), (.42, 1.56)]
    for i in range(4):
        j = (i + 1) % 4; p = [Vector((*B[i], zb)), Vector((*B[j], zb)), Vector((*T[j], zt)), Vector((*T[i], zt))]; c = sum(p, Vector()) / 4; nrm = (p[1] - p[0]).cross(p[3] - p[0]).normalized() * .008
        k.add([v + e for e in (nrm, -nrm) for v in p], [[0, 1, 2, 3], [7, 6, 5, 4], [0, 4, 5, 1], [1, 5, 6, 2], [2, 6, 7, 3], [3, 7, 4, 0]], "steel", soot=lambda p: .35 * max(0, 1.9 - p.z)); k.rod(p[3], p[2], .022, "steel", n=10); k.rod(p[0] + nrm, p[3] + nrm, .016, "steel", n=8)
        for e in (.25, .5, .75): k.bolt(p[0].lerp(p[1], e) + (p[3] - p[0]).normalized() * .05 + nrm, nrm.normalized(), .013)
    for i in range(70): s = rnd(.07, .17); k.box((s, s * rnd(.6, .9), s * rnd(.5, .9)), "ore", at=(rnd(.62, 1.38), rnd(.86, 1.40), rnd(1.60, 1.76)), rot=Matrix.Rotation(rnd(0, 6), 3, "Z") @ rx(math.degrees(rnd(-.8, .8))), bevel=.022, soot=.30)
    # 7. chute in front, with crushed ore
    k.box((.70, .74, .02), "steel", at=(1, .72, .44), rot=rx(24), bevel=.004)
    for s in (-1, 1): k.box((.02, .74, .15), "steel", at=(1 + s * .35, .72, .44), rot=rx(24), bevel=.004)
    for i in range(110): y = rnd(.42, 1.0); s = rnd(.025, .055); k.box((s, s, s * .8), "ore", at=(rnd(.70, 1.30), y, .44 + (y - .72) * .445 + .025 + rnd(0, .03)), rot=Matrix.Rotation(rnd(0, 6), 3, "Z") @ rx(math.degrees(rnd(-.8, .8))), bevel=.008, soot=.25)
    for s in (-1, 1): k.box((.05, .05, .20), "steel", at=(1 + s * .30, .44, .16), bevel=.005)
    # 8. for people: a guard over the belt side, an oiler on each bearing, a nameplate
    for x in (.56, 1.44): k.rod((x, 1.78, 1.62), (x, 1.78, 1.68), .010, "brass", n=8); k.lathe([(0, 0), (.028, 0), (.034, .010), (.034, .055), (.020, .07), (0, .075)], "brass", at=(x, 1.78, 1.68), n=14, cap=False)
    k.box((.30, .012, .14), "brass", at=(1, y0 + .004, 1.02), bevel=.003); [k.bolt((1 + sx * .13, y0 - .003, 1.09 + sz * .05), (0, -1, 0), .008) for sx in (-1, 1) for sz in (-1, 1)]
    k.port("item", "ore", (1.0, 0.0, 1.9), "-y"); k.port("item", "crushed ore", (1.0, 0.0, .30), "-y"); k.port("power", "motor", (1.0, 3.0, .6), "+y")
    k.collide((.05, .1, 0), (1.95, 2.9, .36)); k.collide((.1, .9, .36), (1.9, 2.3, 1.98)); k.collide((.4, .6, 1.4), (1.6, .95, 1.98)); k.collide((1.1, 2.35, .36), (1.95, 2.85, .95))
    return k
