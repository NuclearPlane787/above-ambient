"""Bloomery, 2 x 2 x 3 m. Charcoal and ore go in at the top, a blower pushes air in low down, and a glowing lump of iron comes out of the arch in front."""
CELLS, FAMILY = (2, 2, 3), "heat"
import math
from mathutils import Matrix, Vector

def build(k):
    C = Vector((1.0, 1.06, 0)); rnd = k.rng.uniform; base = .34; top = 2.42; R = lambda z: .80 - .27 * max(0, (z - base) / (top - base)) ** 1.15
    soot = lambda p: min(.88, max(0, (p.z - 1.45) / 1.0) * .85 + max(0, .72 - math.hypot(p.x - 1, (p.z - 1.0) * .8)) * (1.5 if p.y < .7 and p.z > .7 else 0))
    # 1. plinth: two courses of big stones, a gap in front for the slag
    for c, (z, h) in enumerate(((0, .18), (.18, .16))):
        i0 = .02 * c; w = .36; L = .50 if c else .36                                                   # corner stones lie the other way in the second course
        for side in range(4):
            q = Matrix.Translation((1, 1, 0)) @ Matrix.Rotation(side * math.pi / 2, 4, "Z") @ Matrix.Translation((-1, -1, 0)); a, b = i0 + (L if side % 2 == 0 else w), 2 - i0 - (L if side % 2 == 0 else w)
            corner = (L, w) if side % 2 == 0 else (w, L); runs = [(i0, i0 + corner[0])]; mid = [(a, 1 - .39), (1 + .39, b)] if side == 0 else [(a, (a + b) / 2 + rnd(-.09, .09))]
            if side: mid.append((mid[0][1], b))
            for x0, x1 in runs + mid:
                deep = corner[1] if (x0, x1) == runs[0] else w - .03
                k.box((x1 - x0 - .012, deep - .006, h - .006), "stone", at=q @ Vector(((x0 + x1) / 2, i0 + deep / 2, z)), rot=(q @ Matrix.Rotation(rnd(-.008, .008), 4, "Z")).to_3x3(), bevel=.022)
    k.box((1.36, 1.36, base - .03), "stone", at=(1, 1.02, 0), bevel=.01, tone=.3, soot=.3)
    # 2. shaft: firebrick blocks in courses, an arch left open in front (the -y side)
    rows, z = round(14 / k.style.brick), base; ch = (top - base) / rows; AW, AH = .27, .98                                             # half width and top of the opening
    def opening(a, z):
        x = R(z) * math.cos(a); y = math.sin(a)
        return y < 0 and abs(x) < AW + .05 and z < AH and (z < AH - AW or math.hypot(x, z - (AH - AW)) < AW + .05)
    for i in range(rows):
        zm = z + ch / 2; r = R(zm); n = max(12, round(math.tau * r / (.30 * k.style.brick))); 
        for j in range(n):
            a = (j + (i % 2) * .5) * math.tau / n + .02 * (i % 3)
            half = .5 * (math.tau * r / n) / r
            if any(opening(a + e * half * .8, zz) for e in (-1, 0, 1) for zz in (zm, z + .02)): continue
            out = Vector((math.cos(a), math.sin(a), 0)); side = Vector((-math.sin(a), math.cos(a), 0)); tilt = Matrix.Rotation(-.13, 3, side); rot = tilt @ Matrix((side, out, Vector((0, 0, 1)))).transposed()
            k.box((math.tau * r / n - .010, .13, ch - .008), "firebrick", at=C + out * (r - .055 + rnd(-.006, .006)) + Vector((0, 0, z + .004)), rot=rot, bevel=.011, heat=.28 if zm < .80 else .10, frost=.55, soot=soot)
        z += ch
    # mortar behind the bricks and the hot inside
    N = 40; vs, fs = [], []
    for i in range(29):
        zz = base + (top - base) * i / 28
        for j in range(N): a = j * math.tau / N; vs.append(C + Vector((math.cos(a) * (R(zz) - .035), math.sin(a) * (R(zz) - .035), zz)))
    for i in range(28):
        for j in range(N):
            if not opening((j + .5) * math.tau / N, base + (top - base) * (i + .5) / 28): fs.append([i * N + j, i * N + (j + 1) % N, (i + 1) * N + (j + 1) % N, (i + 1) * N + j])
    k.add(vs, fs, "mortar", heat=.12, frost=.3, tone=.5, smooth=True)
    k.lathe([(.60, base), (.60, 1.0), (.42, 1.35), (0, 1.40)], "dark", at=C, n=30, a0=math.radians(-58), a1=math.radians(238), heat=lambda p: max(.35, .95 - (p.z - base) * .55), frost=0, tone=.5)
    k.lathe([(.60, base + .02), (.45, base + .10), (.22, base + .22), (0, base + .27)], "dark", at=C + Vector((0, -.02, 0)), n=26, cap=False, heat=.92, frost=0, tone=.5)
    for i in range(70): a, r = rnd(0, math.tau), .56 * math.sqrt(rnd(0, 1)); s = rnd(.05, .12); k.box((s, s * .8, s * .7), "dark", at=C + Vector((math.cos(a) * r, math.sin(a) * r - .02, base + .235 * (1 - (r / .60) ** 1.4))), rot=Matrix.Rotation(rnd(0, 6), 3, "Z") @ Matrix.Rotation(rnd(-.6, .6), 3, "X"), bevel=.018, heat=rnd(.70, 1.0), frost=0)
    # 3. the arch: wedge stones, a keystone, and the iron sill with its slag runner
    zc = AH - AW; yo = C.y - R(zc) - .015
    for i in range(9):
        t = math.pi * i / 8; p = Vector((C.x + math.cos(t) * (AW + .075), yo + .055, zc + math.sin(t) * (AW + .075))); key = i == 4
        k.box((.115 if not key else .13, .20 if not key else .25, .15 if not key else .20), "stone", at=p - Matrix.Rotation(math.pi / 2 - t, 3, "Y") @ Vector((0, 0, .075)), rot=Matrix.Rotation(math.pi / 2 - t, 3, "Y"), bevel=.012, heat=.30, frost=.4, soot=.25)
    for s in (-1, 1):
        for i in range(3): h = (zc - .078 - base) / 3; k.box((.15, .20, h - .008), "stone", at=(C.x + s * (AW + .075), yo + .055, base + i * h), bevel=.012, heat=.34, frost=.4, soot=.2)
    k.box((.50, .52, .035), "cast_iron", at=(C.x, yo + .10, base - .01), bevel=.006, heat=.50, frost=.2)
    for s in (-1, 1): k.box((.03, .60, .11), "cast_iron", at=(C.x + s * .165, .30, .19), rot=Matrix.Rotation(-.22, 3, "X"), bevel=.006, heat=.46, frost=.3)
    k.box((.33, .60, .03), "cast_iron", at=(C.x, .30, .185), rot=Matrix.Rotation(-.22, 3, "X"), bevel=.006, heat=.66, frost=.2)
    # 4. iron bands and four upright straps
    for z in (1.16, 1.70, 2.22): k.hoop(z, R(z) + .018, at=(C.x, C.y), a=math.radians(28), heat=.10)
    for i in range(4):
        a = math.radians(45 + 90 * i); o = Vector((math.cos(a), math.sin(a), 0)); s = Vector((-math.sin(a), math.cos(a), 0)); z0, z1 = base, top; lo, hi = C + o * (R(z0) + .030), C + o * (R(z1) + .030); d = Vector((hi.x - lo.x, hi.y - lo.y, z1 - z0)); up = d.normalized(); rot = Matrix((s, up.cross(s).normalized() * -1, up)).transposed()
        k.box((.075 * k.style.band ** .5, .018 * k.style.band, d.length), "cast_iron", at=Vector((lo.x, lo.y, z0)), rot=rot, bevel=.005, heat=.12)
        for z in (.55, .95, 1.40, 1.95): k.bolt(C + o * (R(z) + .024 + .018 * k.style.band) + Vector((0, 0, z)), o, .016)
    # 5. throat: cast ring and a charging hopper, heaped with charcoal
    k.lathe([(.40, top - .02), (.60, top - .02), (.60, top + .05), (.47, top + .09), (.47, top + .13), (.60, 2.80), (.625, 2.80), (.625, 2.86), (.585, 2.86), (.44, top + .13), (.40, top + .02)], "cast_iron", at=C, n=28, closed=True, heat=lambda p: .30 if p.z < 2.6 else .10)
    for i in range(12): a = i * math.tau / 12; k.bolt(C + Vector((math.cos(a) * .545, math.sin(a) * .545, top + .062)), (0, 0, 1), .017)
    k.lathe([(0, 2.80), (.35, 2.76), (.53, 2.70)], "dark", at=C, n=24, cap=False, heat=.45, frost=.5)
    for i in range(60): a, r = rnd(0, math.tau), .50 * math.sqrt(rnd(0, 1)); s = rnd(.06, .13); k.box((s, s * .7, s * .6), "dark", at=C + Vector((math.cos(a) * r, math.sin(a) * r, 2.80 - r * .16 + rnd(-.02, .02))), rot=Matrix.Rotation(rnd(0, 6), 3, "Z") @ Matrix.Rotation(rnd(-.7, .7), 3, "X"), bevel=.016, heat=rnd(.2, .6), frost=.8)
    # 6. air: a blower on the back corner, a copper ring main round the shaft, three nozzles going in
    zr = 1.02; rr = R(zr) + .125; ring = [C + Vector((math.cos(a) * rr, math.sin(a) * rr, zr)) for a in [math.radians(-52 + (284 * i / 40)) for i in range(41)]]
    k.pipe(ring, .055, "copper", n=14, bend=.0, heat=.06)
    for e, t in ((0, ring[0] - ring[1]), (-1, ring[-1] - ring[-2])): k.flange(ring[e], t.normalized(), .055, bolts=6)
    for deg in (-22, 90, 202):
        a = math.radians(deg); o = Vector((math.cos(a), math.sin(a), 0)); p = C + o * rr
        k.pipe([p + Vector((0, 0, zr)), p + Vector((0, 0, .60)), C + o * (R(.60) - .06) + Vector((0, 0, .60))], .042, "copper", n=12, bend=.09, heat=lambda q: .30 if q.z < .72 else .06); k.flange(p + Vector((0, 0, .88)), (0, 0, 1), .042, bolts=5); k.lathe([(.05, 0), (.095, 0), (.095, .05), (.05, .05)], "cast_iron", at=C + o * (R(.62) - .01) + Vector((0, 0, .60)), rot=o.to_track_quat("Z", "Y").to_matrix(), n=16, closed=True, heat=.35)
    bx = Vector((1.70, 1.72, 0)); ax = Vector((.7071, -.7071, 0)); rot = ax.to_track_quat("Z", "Y").to_matrix()
    k.box((.46, .24, .05), "cast_iron", at=bx + Vector((0, 0, base)), rot=Matrix.Rotation(math.radians(45), 3, "Z") @ Matrix.Rotation(math.pi / 2, 3, "Z"), bevel=.006)
    k.lathe([(0, -.085), (.17, -.085), (.20, -.06), (.20, .06), (.17, .085), (.075, .085), (.075, .12), (0, .12)], "cast_iron", at=bx + Vector((0, 0, base + .24)), rot=rot, n=26, cap=False)
    for i in range(8): a = i * math.tau / 8; k.bolt(bx + Vector((0, 0, base + .24)) + rot @ Vector((math.cos(a) * .15, math.sin(a) * .15, .085)), ax, .011)
    k.wheel(bx + Vector((0, 0, base + .24)) + ax * .17, ax, .135)
    a = math.radians(45); p = C + Vector((math.cos(a), math.sin(a), 0)) * rr; k.pipe([bx + Vector((-.02, -.02, base + .36)), bx + Vector((-.02, -.02, zr)), p + Vector((0, 0, zr))], .055, "copper", n=14, bend=.12, flanges=(0,))
    # 7. for people: rungs up the left side, a gauge and a valve on the ring main
    a = math.radians(172); o = Vector((math.cos(a), math.sin(a), 0)); s = Vector((-math.sin(a), math.cos(a), 0))
    for i in range(5): z = 1.28 + i * .27; r = R(z) + .02; k.pipe([C + o * r + s * .17 + Vector((0, 0, z)), C + o * (r + .12) + s * .17 + Vector((0, 0, z)), C + o * (r + .12) - s * .17 + Vector((0, 0, z)), C + o * r - s * .17 + Vector((0, 0, z))], .014, "steel", n=8, bend=.03)
    g = ring[1]; k.rod(g, g + Vector((0, 0, .15)), .013, "brass"); k.gauge(g + Vector((0, -.02, .21)), (0, -1, .12), .070)
    g = ring[-3]; k.lathe([(.055, -.05), (.085, -.05), (.085, .05), (.055, .05)], "cast_iron", at=g, rot=(ring[-2] - ring[-4]).normalized().to_track_quat("Z", "Y").to_matrix(), n=16, closed=True); k.rod(g, g + Vector((0, 0, .15)), .012, "steel"); k.wheel(g + Vector((0, 0, .165)), (0, 0, 1), .085)
    k.port("item", "charge", (1.0, 2.0, 2.9), "+y"); k.port("item", "iron", (1.0, 0.0, .35), "-y"); k.port("item", "slag", (1.0, 0.0, .10), "-y")
    k.collide((0, 0, 0), (2, 2, .34)); k.collide((.2, .26, .34), (1.8, 1.86, 1.5)); k.collide((.38, .44, 1.5), (1.62, 1.68, 2.9))
    return k
