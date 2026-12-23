"""Bloomery, 2 x 2 x 3 m. Makes iron without melting it: crushed ore and charcoal sink through a brick shaft, the blast keeps the charcoal at 1200 C, its gas
takes the oxygen out of the ore, and the iron cakes together over the hearth into a glowing spongy lump, the bloom. The stone in the ore melts and runs off as slag.
Back: rollers bring the charge to a bucket lift; its chute turns to the hopper, which keeps the throat full. Two ties hold the lift to the shaft's bands.
Left, where a person works: a blower on its motor; the riser with the blast valve; a copper ring main, from which three pipes go down to nozzles in the wall, each
with a brass cap to look and poke through; a gauge for the pressure in the main; a switch board on the lift's frame for both motors. The wire ends on top of the lift.
Front: the arch looks at the left port at a slant. The bloom is pulled over the iron sill and slides down a chute that turns it onto the rollers.
The slag notch looks at the right port; the slag freezes in its cast-iron runner and leaves in cakes. Bands and straps hold the bricks, which grow when they are hot."""
CELLS, FAMILY = (2, 2, 3), "heat"
import math
from mathutils import Matrix, Vector
from kit import motion

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
def way(deg): return Vector((math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0))

def trough(k, a, ea, b, eb, wide, wall, mat="steel", n=4, t=.012, **q):
    """A chute that turns: from a, heading ea, down to b, heading eb. Straight across it is level everywhere. wide: inside, at a and at b."""
    vs, rims = [], ([], [])
    def foot(s, u):
        p, r = a + ea.cross(Z) * s * wide[0] / 2, b + eb.cross(Z) * s * wide[1] / 2; m = (r - p).length
        p = p * (2 * u ** 3 - 3 * u * u + 1) + r * (3 * u * u - 2 * u ** 3) + ea * m * (u ** 3 - 2 * u * u + u) + eb * m * (u ** 3 - u * u); p.z = a.z + (b.z - a.z) * u; return p
    for i in range(n + 1):
        l, r = foot(-1, i / n), foot(1, i / n); d = (r - l).normalized() * t; h = Z * wall
        vs += [l - d + h, l - d - Z * t, r + d - Z * t, r + d + h, r + h, r, l, l + h]; rims[0].append(l - d / 2 + h); rims[1].append(r + d / 2 + h)
    k.add(vs, [[8 * i + j, 8 * i + (j + 1) % 8, 8 * i + 8 + (j + 1) % 8, 8 * i + 8 + j] for i in range(n) for j in range(8)] + [[8 * i + j for j in c] for i in (0, n) for c in ((0, 1, 6, 7), (1, 2, 5, 6), (2, 3, 4, 5))], mat, **q)
    for e in rims: k.pipe(e, .010, mat, n=6, bend=0, **q)

def bed(k, at, r, cell, high, mat, **q):
    """The rough top of lumps that fill a round shaft: triangles on a grid pulled into a round, every corner a little off. high(p): how high they lie there."""
    g = round(2 * r / cell); rnd = k.rng.uniform; vs, fs = [], []
    for j in range(g + 1):
        for i in range(g + 1):
            x, y = 2 * i / g - 1, 2 * j / g - 1; e = max(abs(x), abs(y)); f = e / (math.hypot(x, y) or 1) * r; o = cell * .3 * (e < .999); p = at + Vector((x * f + rnd(-o, o), y * f + rnd(-o, o), 0)); vs.append((p.x, p.y, high(p) + rnd(-o, o)))
    for a in (j * (g + 1) + i for j in range(g) for i in range(g)): b, c, d = a + 1, a + g + 2, a + g + 1; fs += [[a, b, c], [a, c, d]] if a % 2 else [[a, b, d], [b, c, d]]
    k.add(vs, fs, mat, loose=True, **q)

def build(k):
    C = Vector((1.17, .935, 0)); base, top = .34, 2.38; R = lambda z: .67 - .20 * (z - base) / (top - base); rnd = k.rng.uniform
    A, S, sill = way(228), way(292), .57; front = lambda o: C + o * (R(sill) + .05)                     # where the arch and the slag notch look; how high they begin
    soot = lambda p: max(0, .75 - 1.3 * (p - C - A * .66 - Z * 1.2).length) + .35 * max(0, p.z - 1.7)
    # 1. plinth: two courses of big stones and a filling, with a bay for the lift and the rollers before it
    for z, h, rows in ((0, .18, ((0, 0, 2, .37, 5), (0, .37, .36, 1.385, 2), (1.64, .37, 2, 1.63, 3), (.975, 1.63, 2, 2, 2), (.668, 1.385, 1.05, 1.80, 1))),
                       (.18, .16, ((.02, .02, .37, 1.375, 3), (1.63, .02, 1.98, 1.98, 4), (.37, .02, 1.63, .37, 3), (.99, 1.64, 1.63, 1.98, 1), (.682, 1.385, 1.06, 1.79, 1)))):
        for x0, y0, x1, y1, n in rows:
            cut = [0, *((i + rnd(-.1, .1)) / n for i in range(1, n)), 1]; w, d = x1 - x0, y1 - y0
            for a, b in zip(cut, cut[1:]):
                x, y, w1, d1 = (x0 + w * (a + b) / 2, y0 + d / 2, w * (b - a), d) if w > d else (x0 + w / 2, y0 + d * (a + b) / 2, w, d * (b - a))
                k.box((w1 - .012, d1 - .012, h - .006), "stone", at=(x, y, z), rot=Matrix.Rotation(rnd(-.006, .006), 3, "Z"), bevel=.022)
    k.box((1.34, 1.04, base - .012), "stone", at=(1, .86, 0), bevel=0, tone=.3, soot=.3); k.box((.90, .30, base - .015), "stone", at=(1.22, 1.52, 0), bevel=0, tone=.3, soot=.3)
    for x0, y0, x1, y1 in ((.035, .035, 1.965, 1.35), (.71, 1.34, 1.966, 1.765), (1.03, 1.76, 1.965, 1.965)): k.box((x1 - x0, y1 - y0, base - .028), "mortar", at=((x0 + x1) / 2, (y0 + y1) / 2, 0), bevel=0, tone=.4)
    # 2. shaft: courses of firebrick, bent to the round and cut along the two openings; inside, the wall is upright up to the belly
    ch = (top - base) / 12; holes = ((228, .255, .858), (292, .11, .688)); warm = lambda p: .26 if p.z < 1 else .12              # an opening: where, half its width, where its arc begins
    def brick(a0, a1, t0, t1, z0, z1, c=.015):                                                                       # from a0 to a1 degrees at its foot, t0 to t1 at its top
        m = max(1, round((a1 - a0) / 18)); e = c / R(z0) / math.radians(a1 - a0); f = rnd(-.004, .004); vs, ids = [], []           # only its face stands in or out: the joints are closed at depth c, or the fire would shine through
        for g, end in [(0, 1), *((e + (1 - 2 * e) * i / m, 0) for i in range(m + 1)), (1, 1)]:
            cut = ((-c, z0), (-c, z1), (-1, z1), (-1, z0)) if end else ((-c, z0), (f, z0 + c), (f, z1 - c), (-c, z1), (-1, z1), (-1, z0)); lo, hi = way(a0 + (a1 - a0) * g), way(t0 + (t1 - t0) * g)
            ids.append([len(vs) + j for j in ((0, 0, 1, 1, 2, 3) if end else range(6))]); vs += [C + (lo if z < z0 + ch / 2 else hi) * (R(z) + o if o > -1 else min(.50, R(z) - .09)) + Z * z for o, z in cut]
        k.add(vs, [[p[j], q[j], q[(j + 1) % 6], p[(j + 1) % 6]] for p, q in zip(ids, ids[1:]) for j in range(6)] + [[q[j] for j in (0, 2, 4, 5)] for q in (ids[0], ids[-1])], "firebrick", smooth=True, heat=warm, soot=soot)
    for i in range(12):
        z = base + i * ch; wide = lambda r, dz: math.degrees(math.asin(math.sqrt(max(0, r * r - max(0, dz) ** 2)) / .50)); n = round(math.tau * R(z) / .345); a = (i % 2 - .5) * 180 / n
        cuts = [(at, wide(r, z - zc), wide(r, z + ch - zc)) for at, r, zc in holes if z - zc < r]
        for a, b, s, t in [(p[0] + p[1], q[0] - q[1] + w, p[0] + p[2], q[0] - q[2] + w) for p, q, w in zip(cuts, cuts[1:] + cuts[:1], [0] * (len(cuts) - 1) + [360])] or [(a, a + 360, a, a + 360)]:
            m = max(1, round(math.radians(b - a) * R(z) / .345)); cut = [0, *((j + .5) / m for j in range(m)), 1] if cuts and i % 2 else [j / m for j in range(m + 1)]
            for u, v in zip(cut, cut[1:]): brick(a + (b - a) * u, a + (b - a) * v, a + (b - a) * u if u else s, a + (b - a) * v if v < 1 else t, z - .02 * (not i), z + ch + .001)
    # inside: a vault leads from each opening to the hearth. The shaft is full of burning charcoal, which slopes down to both sills; the bloom lies at its foot, behind the arch
    for o, r, zc, deep in ((A, .235, .858, .53), (S, .085, .688, .17)):
        ring = lambda q: [(q, .50)] + [(q * math.cos(i * math.pi / 8), zc + q * math.sin(i * math.pi / 8)) for i in range(9)] + [(-q, .50)]
        k.extrude(ring(r + .03) + ring(r)[::-1], C + o * (.53 - deep), C + o * .53, "firebrick", up=Z, edge=0, smooth=True, heat=.60, frost=0, tone=.5)
    slope = lambda p: min(1.3, *(.545 + max(0, e - (p - C).dot(o)) * m + max(0, abs((p - C).dot(Z.cross(o))) - w) * 1.6 for o, w, e, m in ((A, .20, .50, 1.15), (S, .07, .55, 2.6))))
    bed(k, C, .55, .085, slope, "dark", heat=lambda p: rnd(.42, .62), frost=0, tone=.5)
    for i in range(38): p = C + A * rnd(.02, .43) + Z.cross(A) * rnd(-.24, .24); k.lump(p + Z * (slope(p) + .005), rnd(.08, .13), "dark", heat=rnd(.32, .80), frost=0, loose=True)
    for i in range(10): k.lump(C + S * rnd(.42, .49) + Z.cross(S) * (i % 5 - 2) * .041 + Z * (.61 + .085 * (i // 5) + rnd(0, .03)), .125, "dark", heat=rnd(.40, .85), frost=0, loose=True)
    for i in range(8): k.lump(C + A * rnd(.32, .45) + Z.cross(A) * rnd(-.09, .09) + Z * (sill + rnd(.10, .17)), rnd(.14, .21), "scale", heat=rnd(.92, 1), frost=.1)
    # 3. arch and slag notch: wedge stones that stand on the plinth, a stone between their legs, an iron sill on it
    for o, r, leg, stone, n in ((A, .23, .53, .13, 9), (S, .08, .36, .085, 5)):
        f = front(o) + Z * (base - .012); s = Z.cross(o); h = sill - .035 - f.z
        lip = lambda p, f=f, s=s, r=r, zc=f.z + leg: max(.14, .46 - 2.6 * (math.hypot((p - f).dot(s), max(0, p.z - zc)) - r))
        k.arch(f, o, r, leg, .20, stone, n, heat=lip, soot=.15)
        with k.face(f, o): k.box((2 * r + .01, h, .17), "stone", at=(0, h / 2, -.19), heat=.2); k.box((2 * r + .02, .035, .27), "cast_iron", at=(0, h + .0175, -.24), bevel=.006, heat=lambda p, o=o: max(.2, .62 - 2.2 * ((p - C).dot(o) - .46)))
    # 4. the way out: two rows of rollers on the plinth, a steel chute for the bloom, a cast runner with cakes of slag
    with k.place((2, 0, 0), mirror=True): k.item_port("-y", 1, "bloom", "out", deep=.2, legs=False)       # mirrored, so its arrow is not in the arch's way
    k.item_port("-y", 1, "slag", "out", deep=.2, legs=False)
    for x in (.26, .74, 1.26, 1.74): k.box((.13, .12, .062), "cast_iron", at=(x, .105, base - .010), bevel=.008)
    a, b = front(A) - A * .03 + Z * (sill + .013), front(S) - S * .03 + Z * (sill + .013); c, d = Vector((.55, .172, .514)), Vector((1.485, .172, .514))
    trough(k, a, A, c, -Y, (.35, .36), .085, heat=lambda p: max(.16, .62 - 1.5 * (p - a).length)); trough(k, b, S, d, -Y, (.11, .13), .06, "cast_iron", heat=lambda p: max(.2, .70 - 1.6 * (p - b).length))
    for x, wide, h in ((c.x, .30, .189), (d.x, .12, .202)): k.box((wide, .032, h), "cast_iron", at=(x, .224, base - .014), bevel=.006)
    for i in range(5): u = (i + .3) / 5; k.lump(b.lerp(d, u) + Vector((rnd(-.02, .02), 0, .022)), .085, "scale", heat=.92 - .5 * u, frost=.4)
    # 5. iron: bands round the shaft, four straps under them, each with an arm for the ring main
    zr = 1.42; rr = R(zr) + .078
    for z in (1.30, 1.76, 2.19): k.hoop(z, R(z) + .008, at=(C.x, C.y), a=math.radians(268), heat=.10)
    for deg, z0 in ((22, base), (112, base), (202, 1.27), (292, 1.27)):
        with k.place(C, deg):
            k.bar((R(z0) + .012, 0, z0), (R(top) + .012, 0, top - .01), .085, .022, "paint", up=X, heat=.10); [k.bolt((R(z) + .022, 0, z), X, .015) for z in (.55, 1.02, 1.55, 1.97, 2.31) if z > z0]
            k.box((.085, .036, .030), "cast_iron", at=(R(zr) + .052, 0, zr - .066), bevel=.005)
    # 6. throat: a ring and the hopper, heaped with charcoal and ore
    k.lathe([(.34, top - .02), (.525, top - .02), (.525, top + .05), (.42, top + .09), (.42, top + .13), (.57, 2.80), (.595, 2.80), (.595, 2.86), (.555, 2.86), (.39, top + .13), (.34, top + .02)], "paint", at=C, n=28, closed=True, heat=lambda p: .25 if p.z < 2.6 else .10)
    for i in range(8): k.bolt(C + way(45 * i) * .478 + Z * (top + .064), Z, .016)
    charge = lambda p: 2.65 + .13 * (1 - ((p - C).length / .475) ** 2); bed(k, C, .475, .095, charge, "dark", heat=lambda p: rnd(.1, .5) if (p - C - Z * p.z).length < .25 else .2)      # the gas burns between the lumps
    for i in range(70): p = C + way(137.5 * i) * .425 * math.sqrt((i + .5) / 70); k.lump(p + Z * (charge(p) - .006), *((rnd(.06, .10), "ore") if i % 5 in (1, 3) else (rnd(.09, .13), "dark")), heat=.2, loose=True)
    # 7. air: the ring main, three nozzles, a riser with the blast valve from the blower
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
        for i in (0, 1): k.rod(way(35 + 90 * i) * -.098 + Z * .047, way(35 + 90 * i) * .098 + Z * .047, .006, "steel", n=6)
        with k.moves("blower_wheel", (0, 0, .02), (0, 0, 1), motion.turn(200)):
            k.lathe([(0, .040), (.020, .034), (.026, .020), (.026, .006), (0, .006)], "trim", n=14, cap=False)
            for i in range(7): o = way(i * 360 / 7); k.box((.028, .008, .052), "trim", at=o * .022 + Z * .022, rot=Matrix((Z, o.cross(Z), o)).transposed() @ Matrix.Rotation(.6, 3, "Z"), bevel=0)
    k.motor((b.x, 1.245, b.z), -Y, r=.082, length=.21, shaft=.05, drop=.115); k.oiler((b.x, 1.165, b.z + .064))
    q = Vector((b.x + .154, 1.03, 0)); j = C + (q - C).normalized() * rr; k.box((.155, .165, .022), "cast_iron", at=q + Z * .813, bevel=.004); [k.bolt(q + Vector((sx * .058, sy * .063, .835)), Z, .010) for sx in (-1, 1) for sy in (-1, 1)]
    k.pipe([q + Z * .83, q + Z * zr, j + Z * zr], .039, "copper", n=12, bend=.08)
    w = Vector((-.6, -.8, 0)); v = k.valve(q + Z * 1.10, Z, .039, up=w, name="blast_valve")
    # 8. the lift: guide plates to its mouth, a chute that turns to the hopper, ties to the bands; wire, switch and conduits
    zl = 3.24
    with k.place((0, -.006, 0)): k.item_port("+y", 1, "ore and charcoal", "in", deep=.16)                 # 6 mm in: the trim of a short port sticks out that far
    k.ports[-1]["at"][1] = 2.0
    with k.on("+y", 1.5):
        for x, e in ((-.395, -.118), (.395, .198)): k.bar((x, .030, .556), (e, .172, .556), .10, .010, "steel", up=(1, 1, 0) if x < 0 else (-1, 1, 0))
    with k.on("+y", 1.54, into=.16):
        k.lift(zl, width=.28, load="ore", drive=-1); k.box((.332, .030, .045), "paint", at=(0, .432, zl - .103), bevel=.004); [k.oiler((s * .186, .222, zl + .048)) for s in (-1, 1)]
        k.box((.12, .12, .05), "paint", at=(0, .222, zl + .195), bevel=.006); k.wire_port("power", (0, .222, zl + .245))
        k.pipe([(-.03, .222, zl + .226), (-.371, .222, zl + .226), (-.371, .222, zl + .09)], .012, "steel", n=6, bend=.05); k.pipe([(.03, .27, zl + .216), (.196, .30, zl + .216), (.196, .30, 1.37)], .012, "steel", n=6, bend=.05)
        k.switch_post((.183, .222, 1.26), X, post=False, wire=False, board=(.20, .28))
    k.pipe([(.255, 1.54, 1.15), (.255, 1.54, .95), (b.x, 1.25, .95), (b.x, 1.25, .69)], .012, "steel", n=6, bend=.05)
    o = Vector((.71, -.477, 0)).normalized(); trough(k, Vector((.46, 1.412, zl - .055)), -Y, C - o * .47 + Z * 2.84, o, (.27, .22), .12, n=5); k.box((.05, .16, .03), "cast_iron", at=C - o * .575 + Z * 2.852, rot=Matrix((o, Z.cross(o), Z)).transposed(), bevel=.005)
    for z in (1.76, 2.19): k.beam((.630, 1.410, z), C - o * (R(z) + .02) + Z * z, .045, "L", "paint")
    # 9. for people: a nameplate, a gauge on the ring main
    n = way(247) + Z * .098
    with k.face(C + way(247) * R(1.58) + Z * 1.58, n): k.box((.27, .16, .050), "cast_iron", at=(0, 0, -.028), bevel=.008); k.nameplate((0, 0, .021), (0, 0, 1))
    g = C + way(216) * rr; k.rod(g + Z * (zr + .03), g + Z * (zr + .13), .011, "brass", n=8); k.gauge(g + Z * (zr + .18), way(232) + Z * .1, .065)
    k.hand("hearth", front(A) + Z * .75); k.hand("blast valve", v); k.hand("switch", (.18, 1.62, 1.26))
    k.collide((0, 0, 0), (2, 2, 1.9)); k.collide((.56, .33, 1.9), (1.78, 1.54, 2.87)); k.collide((.2, 1.38, 1.9), (.95, 1.86, 3))
    return k
