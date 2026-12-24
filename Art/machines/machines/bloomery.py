"""Bloomery, 2 x 2 x 3 m. Makes iron without melting it: crushed ore and charcoal sink through a brick shaft, the blast keeps the charcoal at 1200 C, its gas
takes the oxygen out of the ore, and the iron cakes together over the hearth into a glowing spongy lump, the bloom. The stone in the ore melts and runs off as slag.
Back: rollers bring the charge to a bucket lift; its chute turns to the hopper, which keeps the throat full. Two ties hold the lift to the shaft's bands.
Left, where a person works: a blower on its motor; the riser with the blast valve; a copper ring main, from which three pipes go down to nozzles in the wall, each
with a brass cap to look and poke through; a gauge for the pressure in the main; a switch board on the lift's frame for both motors. The wire ends on top of the lift.
Front: the arch looks at the left port at a slant. Behind it the charcoal slopes down out of the shaft; the bloom is pulled forward onto the iron sill and slides down an apron that turns it onto the rollers.
The slag notch looks at the right port. It is shut with clay but for a hole at its foot: there the slag runs out, freezes in a cast-iron runner and leaves in cakes.
Bands and straps hold the bricks, which grow when they are hot."""
CELLS, FAMILY = (2, 2, 3), "heat"
import math
import bmesh
from mathutils import Matrix, Vector, noise
from kit import motion

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
def way(deg): return Vector((math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0))

def trough(k, a, ea, b, eb, wide, wall, mat="steel", n=4, t=.012, **q):
    """A chute that turns: from a, heading ea, down to b, heading eb. Straight across it is level everywhere. wide: inside, at a and at b. Returns its floor: side -1 to 1, 0 to 1 along it."""
    vs, rims = [], ([], [])
    def foot(s, u):
        p, r = a + ea.cross(Z) * s * wide[0] / 2, b + eb.cross(Z) * s * wide[1] / 2; m = (r - p).length
        p = p * (2 * u ** 3 - 3 * u * u + 1) + r * (3 * u * u - 2 * u ** 3) + ea * m * (u ** 3 - 2 * u * u + u) + eb * m * (u ** 3 - u * u); p.z = a.z + (b.z - a.z) * u; return p
    for i in range(n + 1):
        l, r = foot(-1, i / n), foot(1, i / n); d = (r - l).normalized() * t; h = Z * wall
        vs += [l - d + h, l - d - Z * t, r + d - Z * t, r + d + h, r + h, r, l, l + h]; rims[0].append(l - d / 2 + h); rims[1].append(r + d / 2 + h)
    k.add(vs, [[8 * i + j, 8 * i + (j + 1) % 8, 8 * i + 8 + (j + 1) % 8, 8 * i + 8 + j] for i in range(n) for j in range(8)] + [[8 * i + j for j in c] for i in (0, n) for c in ((0, 1, 6, 7), (1, 2, 5, 6), (2, 3, 4, 5))], mat, smooth=True, **q)
    for e in rims: k.pipe(e, .011, mat, n=6, bend=0, **q)
    return foot

def sponge(k, at, size, turn):
    """Iron as it comes out of the fire: lumps grown together, full of holes, wider where it lies. Bright in its holes, darker on its skin."""
    b = bmesh.new(); bmesh.ops.create_icosphere(b, subdivisions=4, radius=.5); rnd = k.rng.uniform; vs, hot, black = [], [], []; o = Vector((rnd(0, 9), rnd(0, 9), rnd(0, 9)))
    holes = [(d, rnd(.15, .34), rnd(.12, .28)) for i in range(38) for d in [Vector((rnd(-1, 1), rnd(-1, .5), rnd(-.5, 1))).normalized()]]
    for v in b.verts:
        d = v.co.normalized(); r = .5 * (1 + .34 * noise.noise(d * 1.7 + o) + .13 * noise.noise(d * 4.5 + o)); deep = 0.0
        for c, w, q in holes:
            t = d.angle(c) / w
            if t < 1: deep = max(deep, q * (1 - t * t) ** .6)
            elif t < 1.35: r += .012 * (1.35 - t) / .35
        p = d * r * (1 - deep) * (1 + .05 * noise.noise(d * 15 + o)); p.x *= 1 + .30 * max(0, -p.z * 2); p.y *= 1 + .30 * max(0, -p.z * 2); vs.append(at + turn @ Vector((p.x * size.x, p.y * size.y, max(-.42, p.z) * size.z)))
        hot.append(max(.40, min(.90, .53 + 2.1 * deep + .16 * noise.noise(d * 5 - o) - .10 * max(0, d.z) + .16 * max(0, -d.z - .2)))); black.append(min(.85, deep * 5))
    a, c = iter(hot), iter(black); k.add(vs, [[v.index for v in f.verts] for f in b.faces], "scale", smooth=True, heat=lambda p: next(a), soot=lambda p: next(c), frost=.2, tone=0, loose=True); b.free()

def build(k):
    C = Vector((1.17, .935, 0)); base, top = .34, 2.38; R = lambda z: .67 - .20 * (z - base) / (top - base); rnd = k.rng.uniform
    A, S, sill = way(228), way(292), .595; front = lambda o: C + o * (R(sill) + .05)                     # where the arch and the slag notch look; how high they begin
    soot = lambda p: max(0, .75 - 1.3 * (p - C - A * .66 - Z * 1.2).length) + .35 * max(0, p.z - 1.7)
    # 1. plinth: two courses of big stones and a filling, with a bay for the lift and the rollers before it
    for z, h, rows in ((0, .18, ((0, 0, 2, .37, 5), (0, .37, .36, 1.385, 2), (1.64, .37, 2, 1.63, 3), (.975, 1.63, 2, 2, 2), (.668, 1.385, .85, 1.80, 1), (.85, 1.385, 1.05, 1.80, 1))),
                       (.18, .16, ((.02, .02, .37, 1.375, 3), (1.63, .02, 1.98, 1.98, 4), (.37, .02, 1.63, .37, 3), (.99, 1.64, 1.63, 1.98, 1), (.682, 1.385, .79, 1.79, 1), (.79, 1.385, 1.06, 1.79, 1)))):
        for x0, y0, x1, y1, n in rows:
            cut = [0, *((i + rnd(-.1, .1)) / n for i in range(1, n)), 1]; w, d = x1 - x0, y1 - y0
            for a, b in zip(cut, cut[1:]):
                x, y, w1, d1 = (x0 + w * (a + b) / 2, y0 + d / 2, w * (b - a), d) if w > d else (x0 + w / 2, y0 + d * (a + b) / 2, w, d * (b - a))
                k.box((w1 - .012, d1 - .012, h - .006), "stone", at=(x, y, z), rot=Matrix.Rotation(rnd(-.006, .006), 3, "Z"), bevel=.014)
    k.box((1.34, 1.04, base - .012), "stone", at=(1, .86, 0), bevel=0, tone=.3, soot=.3); k.box((.90, .30, base - .015), "stone", at=(1.22, 1.52, 0), bevel=0, tone=.3, soot=.3)
    for x0, y0, x1, y1 in ((.05, .05, 1.95, 1.34), (.71, 1.33, 1.951, 1.765), (1.03, 1.76, 1.95, 1.95)): k.box((x1 - x0, y1 - y0, base - .028), "mortar", at=((x0 + x1) / 2, (y0 + y1) / 2, 0), bevel=0, tone=.4)
    # 2. shaft: courses of firebrick, bent to the round and cut along the two openings; inside, the wall is upright up to the belly
    ch = (top - base) / 12; holes = ((228, .255, .858), (292, .11, .688)); warm = lambda p: .26 if p.z < 1 else .12              # an opening: where, half its width, where its arc begins
    def brick(a0, a1, t0, t1, z0, z1, c=.015):                                                                       # from a0 to a1 degrees at its foot, t0 to t1 at its top
        m = max(1, round((a1 - a0) / 18)); e = c / R(z0) / math.radians(a1 - a0); f = rnd(-.004, .004); vs, ids = [], []           # only its face stands in or out: the joints are closed at depth c, or the fire would shine through
        for g, end in [(0, 1), *((e + (1 - 2 * e) * i / m, 0) for i in range(m + 1)), (1, 1)]:
            cut = ((.007 - c, z0), (-c, z1), (-1, z1), (-1, z0)) if end else ((.007 - c, z0), (f, z0 + c), (f, z1 - c), (-c, z1), (-1, z1), (-1, z0)); lo, hi = way(a0 + (a1 - a0) * g), way(t0 + (t1 - t0) * g)
            ids.append([len(vs) + j for j in ((0, 0, 1, 1, 2, 3) if end else range(6))]); vs += [C + (lo if z < z0 + ch / 2 else hi) * (R(z) + o if o > -1 else min(.50, R(z) - .09)) + Z * z for o, z in cut]
        k.add(vs, [[p[j], q[j], q[(j + 1) % 6], p[(j + 1) % 6]] for p, q in zip(ids, ids[1:]) for j in range(6)] + [[q[j] for j in (0, 2, 4, 5)] for q in (ids[0], ids[-1])], "firebrick", smooth=True, heat=warm, soot=soot)
    for i in range(12):
        z = base + i * ch; wide = lambda r, dz: math.degrees(math.asin(math.sqrt(max(0, r * r - max(0, dz) ** 2)) / .50)); n = round(math.tau * R(z) / .345); a = (i % 2 - .5) * 180 / n
        cuts = [(at, wide(r, z - zc), wide(r, z + ch - zc)) for at, r, zc in holes if z - zc < r]
        for a, b, s, t in [(p[0] + p[1], q[0] - q[1] + w, p[0] + p[2], q[0] - q[2] + w) for p, q, w in zip(cuts, cuts[1:] + cuts[:1], [0] * (len(cuts) - 1) + [360])] or [(a, a + 360, a, a + 360)]:
            m = max(1, round(math.radians(b - a) * R(z) / .345)); cut = [0, *((j + .5) / m for j in range(m)), 1] if cuts and i % 2 else [j / m for j in range(m + 1)]
            for u, v in zip(cut, cut[1:]): brick(a + (b - a) * u, a + (b - a) * v, a + (b - a) * u if u else s, a + (b - a) * v if v < 1 else t, z - .02 * (not i), z + ch + .001)
    # 3. the fire behind the arch: a vault to the middle of the shaft, and the charcoal that comes down under its inner end and slopes to the sill. What lies open has a dark crust; it glows in the gaps
    at = lambda o, d, s, z: C + o * d + Z.cross(o) * s + Z * z; r, zc = .235, .858; ring = lambda q: [(q, .50)] + [(q * math.cos(i * math.pi / 8), zc + q * math.sin(i * math.pi / 8)) for i in range(9)] + [(-q, .50)]
    k.extrude(ring(r + .03) + ring(r)[::-1], C, C + A * .53, "firebrick", up=Z, edge=0, smooth=True, heat=lambda p: .54 - .26 * (p - C).dot(A), frost=0, tone=.5)
    lie = lambda d, s: sill + .80 * max(0, .60 - d) + 1.6 * max(0, .10 - d) + .3 * max(0, abs(s) - .13) * min(1, max(0, .60 - d) / .15); out = lambda p: p.z - lie((p - C).dot(A), (p - C).dot(Z.cross(A))); far = lambda p: min(1, (p - at(A, .50, 0, .68)).length / .45)      # how far something stands out of the slope, how far it is from the bloom
    k.add([at(A, .61 - .59 * i / 9, (j / 6 - .5) * .48, lie(.61 - .59 * i / 9, (j / 6 - .5) * .48) + rnd(-.008, .008)) for i in range(10) for j in range(7)], [[7 * i + j, 7 * i + j + 1, 7 * i + j + 8, 7 * i + j + 7] for i in range(9) for j in range(6)], "dark", heat=lambda p: .68 - .10 * far(p), frost=0, tone=0, loose=True)
    def coal(d, s, up, q, a, b): k.ember(at(A, d, s, lie(d, s) + up), (q * rnd(.85, 1.15), q * rnd(.75, 1), q * rnd(.6, .85)), lambda p: max(.30, a * (1 - .22 * far(p)) - b * max(0, out(p) + .004)), frost=.1)
    for i in range(10):
        for j in range(7):                                                                                        # below, those that glow all through; on them, those with a crust: some black, some dull red, some bright
            d, s = .60 - .058 * i + rnd(-.014, .014), (j - 3.25 + .5 * (i % 2)) * .066 + rnd(-.012, .012); c = rnd(0, 1)
            if d < .49 or abs(s) > .13: coal(d - .029, s + .033 * (1 if s < 0 else -1), -.012, rnd(.080, .100), rnd(.66, .78), 4); coal(d, s, .016, rnd(.092, .120), rnd(.74, .86), 12 if c < .36 else 8 if c < .75 else 4)
    for i in range(16): d, s = .10 + .33 * (i + rnd(0, 1)) / 16, rnd(-.17, .17); coal(d, s, .046, rnd(.055, .085), rnd(.70, .85), rnd(5, 9))
    for i in range(8): s = (-1) ** i * (.09 + .028 * (i // 2)) + rnd(-.01, .01); coal(rnd(.63, .69), s, .006, rnd(.030, .045), rnd(.45, .7), 6)
    # the bloom: the spongy lump of iron all this is for, drawn forward onto the sill
    turn = Matrix((A.cross(Z), A, Z)).transposed() @ Matrix.Rotation(.22, 3, "Z"); sponge(k, at(A, .560, 0, sill + .074), Vector((.33, .27, .205)), turn)
    # 4. arch and slag notch: wedge stones that stand on the plinth, a stone between their legs. The arch has an iron sill; the notch is shut with clay but for a hole at its foot
    for o, r, leg, stone, n in ((A, .23, .53, .13, 9), (S, .08, .36, .085, 5)):
        f = front(o) + Z * (base - .012); s = Z.cross(o); h = (sill - .035 if o is A else .528) - f.z
        lip = lambda p, f=f, s=s, r=r, zc=f.z + leg: max(.14, .46 - 2.6 * (math.hypot((p - f).dot(s), max(0, p.z - zc)) - r) - 4 * max(0, sill - .02 - p.z))
        k.arch(f, o, r, leg, .20, stone, n, heat=lip, soot=.15)
        with k.face(f, o): k.box((2 * r + .01, h, .17), "stone", at=(0, h / 2, -.19), heat=.2)
    with k.face(front(A), A): k.box((.48, .035, .27), "cast_iron", at=(0, sill - .0175, -.24), bevel=.006, heat=lambda p: max(.2, .60 - 1.6 * ((p - C).dot(A) - .46)))
    q, zh = .088, .570; hole = [(-.036, zh), (-.036, zh + .026), (-.022, zh + .048), (0, zh + .056), (.022, zh + .048), (.036, zh + .026), (.036, zh)]
    k.extrude([(-q, zh - .05), (-.036, zh - .05), *hole, (.036, zh - .05), (q, zh - .05)] + [(q * math.cos(i * math.pi / 8), .688 + q * math.sin(i * math.pi / 8)) for i in range(9)], C + S * .55, C + S * .605, "mortar", up=Z, edge=0, heat=lambda p: max(.2, .66 - 5 * max(0, (p - at(S, .6, 0, zh + .02)).length - .036)), frost=.4, tone=.6)
    k.box((.10, .10, .012), "dark", at=at(S, .550, 0, zh + .025), rot=Matrix((Z.cross(S), Z, S)).transposed(), bevel=0, heat=1, frost=0)
    # 5. the way out: two rows of rollers on the plinth, a steel apron from the sill for the bloom, a cast runner in which the slag freezes and breaks into cakes
    with k.place((2, 0, 0), mirror=True): k.item_port("-y", 1, "bloom", "out", deep=.2, legs=False)       # mirrored, so its arrow is not in the arch's way
    k.item_port("-y", 1, "slag", "out", deep=.2, legs=False, fine=True)
    for x in (.26, .74, 1.26, 1.74): k.box((.13, .12, .062), "cast_iron", at=(x, .105, base - .010), bevel=.008)
    a, b = at(A, .7195, 0, sill - .004), at(S, .570, 0, zh + .004)
    slide = trough(k, a, A, Vector((.55, .172, .514)), -Y, (.35, .36), .085, heat=lambda p: max(.16, .44 - 1.5 * (p - a).length)); run = trough(k, b, S, Vector((1.485, .172, .514)), -Y, (.10, .13), .036, "cast_iron", heat=lambda p: max(.18, .48 - 1.7 * (p - b).length))
    for foot, wide in ((slide, .30), (run, .12)): p = min((foot(0, i / 60) for i in range(61)), key=lambda p: abs(p.y - .224)); k.box((wide, .032, p.z - .008 - base + .014), "cast_iron", at=(p.x, p.y, base - .014), bevel=.006)
    # the slag: a tongue that swells out of the runner, bright where it comes from; its skin wrinkles as it cools, and at the end it breaks into cakes
    N, M = 24, 7; vs, glow = [], []
    for i in range(N + 1):
        for j in range(M):
            v, e = .82 * i / N, 2 * j / (M - 1) - 1; fold = math.sin(math.tau * (v * 11 + .55 * e * e) + 1.2 * math.sin(v * 17)); grow = min(1, v / .22); high = (.050 - .014 * v) * (1 - abs(e) ** 2.6) + .0055 * fold * grow * (1 - e * e); end = min(1, (1 - i / N) * 4) ** .5
            vs.append(run(e * .93, v) + Z * (high * end - .003)); glow.append(max(.34, .92 - .46 * v - .20 * abs(e) ** 3 - (.13 * grow if fold > 0 else 0) + rnd(-.03, .03)))
    each = iter(glow); k.add(vs, [[M * i + j, M * i + j + 1, M * i + M + j + 1, M * i + M + j] for i in range(N) for j in range(M - 1)], "scale", smooth=True, heat=lambda p: next(each), frost=.3, tone=0)
    for u, v, q, h in ((.86, .22, .085, .50), (.93, -.38, .080, .46), (.985, .42, .066, .42)): k.ember(run(v, u) + Z * .017, (q, q * .8, .034), lambda p, h=h: h, "scale", frost=.4)
    # 6. iron: bands round the shaft, four straps under them, each with an arm for the ring main
    zr = 1.42; rr = R(zr) + .078
    for z in (1.30, 1.76, 2.19): k.hoop(z, R(z) + .008, at=(C.x, C.y), a=math.radians(268), heat=.10)
    for deg, z0 in ((22, base), (112, base), (202, 1.27), (292, 1.27)):
        with k.place(C, deg):
            k.bar((R(z0) + .012, 0, z0), (R(top) + .012, 0, top - .01), .085, .022, "paint", up=X, heat=.10); [k.bolt((R(z) + .022, 0, z), X, .015) for z in (.55, 1.02, 1.55, 1.97, 2.31) if z > z0]
            k.box((.085, .036, .030), "cast_iron", at=(R(zr) + .052, 0, zr - .066), bevel=.005)
    # 7. throat: a ring and the hopper of four plates, their seams under riveted straps, ribs to the ring; heaped with charcoal and ore
    k.lathe([(.34, top - .02), (.525, top - .02), (.525, top + .05), (.42, top + .09), (.42, top + .13), (.57, 2.80), (.595, 2.80), (.595, 2.86), (.555, 2.86), (.39, top + .13), (.34, top + .02)], "paint", at=C, n=40, closed=True, heat=lambda p: .25 if p.z < 2.6 else .10)
    cone = lambda z, o=0: Vector((.42 + (z - top - .13) * .5172 + .888 * o, 0, z - .459 * o)); n = Vector((.888, 0, -.459))
    for i in range(4):
        with k.place(C, 22 + 90 * i): k.bar(cone(2.506, .004), cone(2.798, .004), .085, .014, "paint", up=n, heat=.12); [k.rivets(cone(2.535, .0105) + Y * y, cone(2.775, .0105) + Y * y, n, .08) for y in (-.026, .026)]
        with k.place(C, 67 + 90 * i): k.extrude([(.41, 2.462), (.500, 2.432), (.500, 2.446), (.463, 2.572), (.445, 2.572)], (0, .007, 0), (0, -.007, 0), "paint", up=Z, edge=0, heat=.2)
        for e in (37, 52, 67, 82, 97):
            with k.place(C, e + 90 * i): k.rivet(cone(2.775, -.001), n)
    for i in range(8): k.bolt(C + way(45 * i) * .478 + Z * (top + .064), Z, .016)
    high = lambda p: 2.655 + .125 * (1 - min(1, math.hypot(p.x - C.x, p.y - C.y) / .475) ** 1.7)
    k.heap(C + Z * 2.655, .475, .475, .132, "dark", 0, (.07, .12), heat=lambda p: .46 - .7 * math.hypot(p.x - C.x, p.y - C.y) if p.z < high(p) - .010 else .2)      # the gas burns between the lumps
    for i in range(64): p = C + way(137.5 * i) * .425 * math.sqrt((i + .5) / 64); k.lump(p + Z * (high(p) + .012), *((rnd(.06, .10), "ore") if i % 5 in (1, 3) else (rnd(.08, .12), "dark")), heat=.2)
    # 8. air: the ring main, three nozzles, a riser with the blast valve from the blower
    k.lathe([(rr + .039 * math.cos(i * math.tau / 10), zr + .039 * math.sin(i * math.tau / 10)) for i in range(10)], "copper", at=C, n=32, closed=True, heat=.10)
    for deg in (95, 275):
        with k.place(C, deg): k.flange((rr, 0, zr), Y, .039, "cast_iron", bolts=4)
    for deg in (183, 336, 62):
        with k.place(C, deg):
            zt = .90; k.pipe([(rr, 0, zr), (.72, 0, zr), (.72, 0, zt), (R(zt) - .05, 0, zt)], .032, "copper", n=10, bend=.07, heat=lambda p: .24 if p.z < 1 else .10); k.flange((.72, 0, 1.28), Z, .032, "cast_iron", bolts=4)
            k.lathe([(.034, 0), (.085, 0), (.085, .035), (.034, .035)], "cast_iron", at=(R(zt) - .008, 0, zt), rot=X.to_track_quat("Z", "Y").to_matrix(), n=14, closed=True, heat=.26); k.rod((.69, 0, zt), (.770, 0, zt), .017, "copper", n=8); k.rod((.762, 0, zt), (.778, 0, zt), .023, "brass", n=10)
    b = Vector((.245, .965, .60)); shell = [((.150 + .060 * i / 22) * math.cos(math.radians(62 + 298 * i / 22)), (.150 + .060 * i / 22) * math.sin(math.radians(62 + 298 * i / 22))) for i in range(23)] + [(.210, .225), (.098, .225)]
    k.box((.42, .44, .075), "cast_iron", at=(.25, 1.15, base - .012), bevel=.010); k.box((.25, .11, .06), "paint", at=(b.x, 1.03, .395), bevel=.008); k.box((.19, .21, .095), "paint", at=(b.x, 1.25, .395), bevel=.010)
    k.extrude(shell, b + Y * .13, b, "paint", up=Z, edge=0, smooth=True); k.extrude([(x * 1.07, min(z * 1.07, .220)) for x, z in shell], b + Y * .076, b + Y * .056, "paint", up=Z, edge=0)
    with k.face(b, -Y):
        k.lathe([(.080, -.004), (.104, -.004), (.112, .010), (.112, .040), (.102, .052), (.088, .046), (.080, .030)], "trim", n=18, closed=True); k.lathe([(0, .002), (.082, .002)], "dark", n=20, cap=False); [k.bolt(way(60 * i + 20) * .130, Z, .010) for i in range(6)]
        for i in (0, 1):                                                                                          # two bars across keep hands out of the wheel
            o, z = way(35 + 90 * i), .055 + .008 * i; k.bar(o * -.108 + Z * z, o * .108 + Z * z, .015, .008, "steel", up=Z, edge=0); [k.rod(o * e + Z * .044, o * e + Z * (z + .012), .010, "steel", n=6) for e in (-.100, .100)]
        with k.moves("blower_wheel", (0, 0, .02), (0, 0, 1), motion.turn(200)):
            k.lathe([(0, .044), (.012, .042), (.021, .032), (.024, .004), (0, .004)], "trim", n=14, cap=False); k.lathe([(.062, .010), (.073, .010), (.073, .031), (.062, .031)], "trim", n=24, closed=True)
            for i in range(8): o = way(i * 45); k.box((.024, .008, .047), "trim", at=o * .019 + Z * .0205, rot=Matrix((Z, o.cross(Z), o)).transposed() @ Matrix.Rotation(.6, 3, "Z"), bevel=0)
    k.motor((b.x, 1.245, b.z), -Y, r=.082, length=.21, shaft=.05, drop=.115); k.oiler((b.x, 1.165, b.z + .064))
    q = Vector((b.x + .154, 1.03, 0)); j = C + (q - C).normalized() * rr; k.box((.155, .165, .022), "cast_iron", at=q + Z * .813, bevel=.004); [k.bolt(q + Vector((sx * .058, sy * .063, .835)), Z, .010) for sx in (-1, 1) for sy in (-1, 1)]
    k.pipe([q + Z * .83, q + Z * zr, j + Z * zr], .039, "copper", n=12, bend=.08)
    w = Vector((-.6, -.8, 0)); v = k.valve(q + Z * 1.10, Z, .039, up=w, name="blast_valve")
    # 9. the lift: guide plates to its mouth, a chute that turns to the hopper, ties to the bands; wire, switch and conduits
    zl = 3.24
    with k.place((0, -.006, 0)): k.item_port("+y", 1, "ore and charcoal", "in", deep=.16)                 # 6 mm in: the trim of a short port sticks out that far
    k.ports[-1]["at"][1] = 2.0
    with k.on("+y", 1.5):
        for x, e in ((-.395, -.112), (.395, .192)): k.bar((x, .030, .556), (e, .156, .556), .10, .010, "steel", up=(1, 1, 0) if x < 0 else (-1, 1, 0))
    with k.on("+y", 1.54, into=.16):
        k.lift(zl, width=.28, load="ore", drive=-1); k.box((.332, .030, .045), "paint", at=(0, .432, zl - .130), bevel=.004); [k.oiler((s * .186, .222, zl + .048)) for s in (-1, 1)]
        k.box((.12, .12, .05), "paint", at=(0, .222, zl + .195), bevel=.006); k.wire_port("power", (0, .222, zl + .245))
        k.pipe([(-.03, .222, zl + .226), (-.371, .222, zl + .226), (-.371, .222, zl + .09)], .012, "steel", n=6, bend=.05); k.pipe([(.03, .27, zl + .216), (.196, .375, zl + .216), (.196, .375, 1.53), (.196, .30, 1.46), (.196, .30, 1.37)], .012, "steel", n=6, bend=.05)
        k.switch_post((.183, .222, 1.26), X, post=False, wire=False, board=(.20, .28), moves="main_switch", needle="load_needle")
    k.pipe([(.255, 1.54, 1.15), (.255, 1.54, .95), (b.x, 1.25, .95), (b.x, 1.25, .69)], .012, "steel", n=6, bend=.05)
    o = Vector((.71, -.477, 0)).normalized(); trough(k, Vector((.46, 1.412, zl - .055)), -Y, C - o * .47 + Z * 2.84, o, (.27, .22), .12, n=8); k.box((.05, .16, .03), "cast_iron", at=C - o * .575 + Z * 2.852, rot=Matrix((o, Z.cross(o), Z)).transposed(), bevel=.005)
    for z in (1.76, 2.19): k.beam((.630, 1.410, z), C - o * (R(z) + .02) + Z * z, .045, "L", "paint")
    # 10. for people: a nameplate, a gauge on the ring main
    n = way(247) + Z * .098
    with k.face(C + way(247) * R(1.58) + Z * 1.58, n): k.box((.252, .137, .038), "cast_iron", at=(0, 0, -.016), bevel=.006); k.nameplate((0, 0, .021), (0, 0, 1))
    g = C + way(216) * rr; k.rod(g + Z * (zr + .03), g + Z * (zr + .13), .011, "brass", n=8); k.gauge(g + Z * (zr + .18), way(232) + Z * .1, .065, name="blast_pressure")
    k.hand("hearth", front(A) + Z * .75); k.hand("blast valve", v); k.hand("switch", (.18, 1.62, 1.26))
    k.collide((0, 0, 0), (2, 2, 1.9)); k.collide((.56, .33, 1.9), (1.78, 1.54, 2.87)); k.collide((.2, 1.38, 1.9), (.95, 1.86, zl + .23))
    return k
