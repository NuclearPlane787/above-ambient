"""Auger drill, 3 x 4 x 6 m; its crown stands .89 above. It bores into the ore body with one long screw and brings up broken ore without a stop.
The screw is a tube with a helix of plate welded round it; the teeth on its lowest turn are down in the hole, out of sight, and not built. It turns clockwise, seen from above, so it cuts itself down and lifts the broken rock.
Rock would only go round with the screw. So a casing stands round its foot, open between sixteen upright bars: they hold the rock back, and it climbs, turn by turn, where one can watch it.
In the collar on top of the bars the rock meets a star wheel. Its four broad blades lie in the helix like the teeth of a worm wheel: the screw itself turns it, and it sweeps every turn clean. Beside it the collar is open, so that one sees the two mesh; below, the rock leaves by the mouth, under a lamp, and slides down the chute to the port. A cover on the other side opens to free a jammed stone.
Above the collar the screw runs clean and bright up to its drive: two motors stand on a table and turn one large gear with their pinions; the table hangs on a sledge that grips two rails on the mast.
The sledge hangs in the loop of a rope. From the winch at the back it runs up over both crown wheels, down round the block on the drive and up again to its fixed end on the crown: there a cell feels the pull, and a copper pipe shows it on the gauge at the back.
The winch lets the drive sink as the hole gets deeper; its band brake holds it, by the lever at the back. Two braces keep the mast upright, a ladder leads to a platform at the crown wheels. The skid is decked all round with chequered plate.
In front on the right is the switch; the wire goes on in pipes to the winch and up the mast, and from there in a loose loop of cable to the drive, which moves up and down."""
CELLS, FAMILY = (3, 4, 6), "break"
import itertools, math
from mathutils import Matrix, Vector
from kit import motion

def build(k):
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); S = Vector((1.5, 1.5, 0)); cs = lambda deg: Vector((math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0))
    pitch, R, rpm, F0 = .42, .325, 24, .167; helix = lambda deg: F0 + pitch * deg / 360                      # middle of the flight's plate in direction deg
    def slab(f, g, nu, nv, mat, **q):                                                                       # a bent sheet: f its good side, g its back, both functions of (u, v)
        n = (nu + 1) * (nv + 1); P = [e(i / nu, j / nv) for e in (f, g) for i in range(nu + 1) for j in range(nv + 1)]; flip = (P[nv + 1] - P[0]).cross(P[1] - P[0]).dot(P[0] - P[n]) < 0; way = (lambda c: c[::-1]) if flip else (lambda c: c)
        rim = [i * (nv + 1) for i in range(nu + 1)] + [nu * (nv + 1) + j for j in range(1, nv + 1)] + [i * (nv + 1) + nv for i in range(nu - 1, -1, -1)] + list(range(nv - 1, 0, -1)); m = len(rim)
        k.add(P, [way([c, c + nv + 1, c + nv + 2, c + 1]) for i in range(nu) for j in range(nv) for c in [i * (nv + 1) + j]] + [way([n + c + 1, n + c + nv + 2, n + c + nv + 1, n + c]) for i in range(nu) for j in range(nv) for c in [i * (nv + 1) + j]] + [way([rim[i], n + rim[i], n + rim[(i + 1) % m], rim[(i + 1) % m]]) for i in range(m)], mat, smooth=True, **q)
    # 1. skid: rolled beams on timber mats; the front mat is the step up to the walkway on the left
    for x, y in ((.046, .30), (.040, .97), (.045, 2.05), (.047, 2.95), (.041, 3.72)): k.balk((x, y, .081), (2.96, y, .081), .24, .162)      # lengths at which the kit's cracks stay within the timber's ends
    for x in (.16, .98, 2.02, 2.84): k.beam((x, .08, .261), (x, 3.92, .261), .20, "I", wide=.16, soot=.2)
    for y, bays in ((.47, (0, 2)), (1.62, (0, 2)), (2.45, (0, 2)), (3.273, (2,)), (3.87, (0, 1, 2))):
        for i in bays: k.beam(((.165, .985, 2.025)[i], y, .262), ((.975, 2.015, 2.835)[i], y, .262), .155, "I", wide=.10)
    def tread(x0, x1, y0, y1):                                                                              # chequered plate: lozenges rolled into it so that nobody slips, a screw in each corner
        k.box((x1 - x0, y1 - y0, .024), "steel", at=((x0 + x1) / 2, (y0 + y1) / 2, .3595), bevel=.004, tone=.4); m, n = round((x1 - x0 - .05) / .088), round((y1 - y0 - .05) / .080); P = []
        for i in range(m):
            for j in range(n): c = Vector((x0 + .025 + (i + .5) * (x1 - x0 - .05) / m, y0 + .025 + (j + .5) * (y1 - y0 - .05) / n, .383)); d = Vector((1, 1 if (i + j) % 2 else -1, 0)).normalized(); s = Z.cross(d); P += [c - d * .028, c - s * .0095, c + d * .028, c + s * .0095, c + Z * .0045]
        k.add(P, [[5 * i + j, 5 * i + (j + 1) % 4, 5 * i + 4] for i in range(m * n) for j in range(4)], "steel", tone=.7, back=False); [k.lathe([(.015, .383), (.011, .3875), (0, .3885)], "cast_iron", at=(x, y, 0), n=8, cap=False, back=False) for x in (x0 + .026, x1 - .026) for y in (y0 + .026, y1 - .026)]
    for i in range(9): tread(.222, .925, .43 + i * .386, .81 + i * .386)
    for a, b, x in ((.12, .50, 2.915), (.506, .90, 2.915), (.906, 1.30, 2.915), (1.306, 1.70, 2.915), (1.706, 2.10, 2.915), (2.106, 2.50, 2.915), (2.506, 2.89, 2.915), (2.896, 3.25, 2.915), (3.256, 3.60, 2.915), (3.606, 3.90, 2.755)): tread(2.116, x, a, b)
    for a, b in ((.165, .585), (.591, 1.011), (2.155, 2.445), (2.451, 2.745), (2.895, 3.205)): tread(1.0, 2.0, a, b)
    for x, y, w in ((.57, .47, .068), (.57, 1.62, .068), (.57, 2.45, .068), (.57, 3.86, .068), (2.43, .477, .082), (2.43, 1.62, .068), (2.43, 2.45, .068), (2.43, 3.273, .082), (2.43, 3.86, .068)): k.box((.65, w, .0225), "paint", at=(x, y, .3385), bevel=.003)      # the plates lie on the long beams and, by these flat bars, on the cross beams
    # 2. casing round the foot of the screw: closed below, then sixteen bars, closer than the large stones are wide, so that one sees the rock climb; the small ones lie behind those; a plate ties it to the skid
    corner = math.degrees(math.atan2(.48, .555)); A = sorted([i * 11.25 for i in range(32)] + [corner, 180 - corner, 180 + corner, 360 - corner]); reach = lambda d: min(.555 / max(1e-6, abs(d.x)), .48 / max(1e-6, abs(d.y))); n = len(A)
    k.add([S + d * r + Z * z for a in A for d in [cs(a)] for r, z in ((.360, .3605), (reach(d), .3605), (reach(d), .3865), (.360, .3865))], [[4 * i + j, 4 * i + (j + 1) % 4, 4 * ((i + 1) % n) + (j + 1) % 4, 4 * ((i + 1) % n) + j][::-1] for i in range(n) for j in range(4)], "paint", soot=.2)
    for sx in (-1, 1): k.bolts((1.5 + sx * .515, 1.08, .3865), (1.5 + sx * .515, 1.92, .3865), 4, Z, .016)
    ring = lambda r0, r1, z0, z1, a0=0, a1=360, mat="paint", n=40, **q: k.lathe([(r0, z0), (r1, z0), (r1, z1), (r0, z1)], mat, at=S, n=max(3, round(n * (a1 - a0) / 360)), a0=math.radians(a0), a1=math.radians(a1), closed=True, **q)
    ring(.350, .364, .0, .545, soot=.2); ring(.363, .43, .386, .406); ring(.349, .392, .54, .575); ring(.363, .40, .008, .06, mat="cast_iron")
    for a in range(0, 360, 45): k.bolt(S + cs(a + 10) * .400 + Z * .406, Z, .013)
    bars = [227.25 + 22.5 * i for i in range(16)]
    for a in bars: k.bar(S + cs(a) * .363 + Z * .57, S + cs(a) * .363 + Z * 1.392, .032, .018, "paint", up=cs(a))
    ring(.3715, .387, .962, 1.008); [k.rivet(S + cs(a) * .386 + Z * .985, cs(a), .010) for a in bars[-6:] + bars[:5]]
    # 3. collar on the bars: a wall with a mouth on the right in front, a slot for the star wheel, a band over both; two arms tie it to the mast
    k.lathe([(.350, 1.388), (.425, 1.388), (.425, 1.412), (.350, 1.412)], "paint", at=S, n=26, a0=math.radians(26), a1=math.radians(256), closed=True); k.lathe([(.350, 1.388), (.376, 1.388), (.376, 1.412), (.350, 1.412)], "paint", at=S, n=15, a0=math.radians(-104), a1=math.radians(26), closed=True)
    ring(.350, .364, 1.410, 2.054, 20, 261); ring(.350, .364, 1.805, 2.054, -46, 20); ring(.350, .425, 2.052, 2.078, -46, 261); ring(.363, .376, 1.800, 1.835, -46, 20)      # between -80 and -46 degrees it stays open: there one sees the wheel's blade in the helix that turns it
    for a in (35, 75, 110, 150, 190, 230): k.bolt(S + cs(a) * .397 + Z * 1.412, Z, .013)
    for a in (-34, -6, 24, 62, 118, 160, 200, 245): k.bolt(S + cs(a) * .397 + Z * 2.078, Z, .013)
    for a, z, h in ((22, 1.405, .46), (259, 1.405, .65), (-45, 1.798, .258)): k.box((.030, .022, h), "paint", at=S + cs(a) * .372 + Z * z, rot=Matrix.Rotation(math.radians(a - 90), 3, "Z"), bevel=.004)
    for z in (1.445, 2.020): [k.rivet(S + cs(a) * .3635 + Z * z, cs(a), .010) for a in range(108, 256, 12)]
    ring(.362, .377, 1.565, 1.885, 158, 200); [k.bolt(S + cs(a) * .376 + Z * z, cs(a), .012) for a in (162, 196) for z in (1.595, 1.725, 1.855)]; k.pipe([S + cs(172) * .374 + Z * 1.725, S + cs(172) * .425 + Z * 1.725, S + cs(186) * .425 + Z * 1.725, S + cs(186) * .374 + Z * 1.725], .010, "steel", n=8, bend=.02)      # the cover through which one frees a jammed stone
    k.beam((1.16, 2.05, 2.03), (1.84, 2.05, 2.03), .08, "L"); [k.box((.06, .21, .022), "paint", at=(1.5 + s * .20, 1.955, 2.062), bevel=.004) for s in (-1, 1)]; [k.bolt((1.5 + s * .20, 2.03, 2.084), Z, .013) for s in (-1, 1)]
    # 4. star wheel: four blades in the helix, on a shaft in two bearings; its bracket stands out from the collar and carries the nameplate
    W = Vector((1.485, 1.033, 1.80)); lift = 90 * ((helix(-90) + 3.5 * pitch - W.z) / pitch)
    with k.moves("star", W, X, motion.turn(rpm / 4), bearing=.10, mates=("screw",)):
        arm = lambda a, r, w: (r * math.cos(a) - w * math.sin(a), r * math.sin(a) + w * math.cos(a)); turn = [math.radians(lift + 90 * i) for i in range(4)]
        k.casting([arm(a, r, w) for a in turn for r, w in ((.085, -.045), (.30, -.115), (.345, -.095), (.345, .095), (.30, .115), (.085, .045))], W - X * .012, W + X * .012, "steel", up=Z, edge=.005)
        k.lathe([(0, -.036), (.050, -.036), (.054, -.026), (.090, -.022), (.094, -.016), (.094, .016), (.090, .022), (.054, .026), (.050, .036), (0, .036)], "trim", at=W, rot=Matrix((Y, Z, X)).transposed(), n=24, cap=False); k.rod((1.128, W.y, W.z), (1.535, W.y, W.z), .028, "steel"); k.lathe([(.020, -.016), (.050, -.016), (.054, -.012), (.054, .012), (.050, .016), (.020, .016)], "cast_iron", at=(1.153, W.y, W.z), rot=Matrix((Y, Z, X)).transposed(), n=18, closed=True); k.bolt((1.153, W.y, W.z + .052), Z, .010); [k.bolt(W + X * s * h + Y * y + Z * z, X * s, .012) for s in (-1, 1) for a in turn for r, h in ((.071, .021), (.125, .011)) for y, z in [arm(a, r, 0)]]
    for x in (1.395, 1.205): k.bearing((x, W.y, W.z), X, .028, .10)
    k.casting([(1.12, .925), (1.452, .925), (1.4505, 1.1475), (1.3495, 1.1774), (1.248, 1.248), (1.177, 1.3495), (1.12, 1.36)], (0, 0, 1.672), (0, 0, 1.701), "paint", up=Y, edge=.006)
    for x, y in ((1.142, 1.40), (1.43, 1.15)): k.casting([(.940, 1.545), (y, 1.43), (y, 1.68), (.940, 1.68)], (x - .010, 0, 0), (x + .010, 0, 0), "paint", up=Z, edge=.004)
    k.box((.332, .018, .155), "paint", at=(1.286, .940, 1.530), bevel=.005); k.nameplate((1.286, .9315, 1.612), wide=.25)
    # 5. chute: its upper edge follows the casing, then it turns to the port and ends on its rollers
    k.item_port("-y", 1, "ore", "out", deep=.46, fine=True)
    def way(u, v, h=0.0): a = S + cs(103 * u - 83) * .353; b = Vector((1.205 + .59 * u, .405, 0)); e = Vector((.75 * u, .34 * u - 1, 0)).normalized(); m = (b - a).length; q = a * (2 * v ** 3 - 3 * v * v + 1) + b * (3 * v * v - 2 * v ** 3) + e * m * (v ** 3 - 2 * v * v + v) - Y * m * (v ** 3 - v * v); q.z = 1.412 - .899 * v + h; return q
    def out(u, v): d = way(u, min(1, v + .01)) - way(u, max(0, v - .01)); s = Vector((d.y, -d.x, 0)).normalized(); return -s       # level, to the right as things slide
    tall = (lambda v: .15, lambda v: .15 + .24 * (1 - v) ** 4); slab(lambda u, v: way(u, v), lambda u, v: way(u, v, -.014), 7, 14, "steel")
    for s, u in ((-1, 0), (1, 1)):
        slab(lambda q, v: way(u, v, -.014 + q * (tall[u](v) + .014)), lambda q, v: way(u, v, -.014 + q * (tall[u](v) + .014)) + out(u, v) * s * .012, 1, 14, "steel"); k.pipe([way(u, i / 14, tall[u](i / 14)) + out(u, i / 14) * s * .006 for i in range(15)], .012, "steel", n=6, bend=0)
    # broken rock, in the chute, on the rollers and on the screw: stones of all sizes, the large ones first and the small ones in the gaps, on a bed of fines. A stone is a box out of square with corners knocked off, a small one a splinter; some are darker, a few small ones ochre, black or barren gray
    def stone(at, s, r, fit):
        if s > .042:
            N = [(Vector([e if i == j else r(-.36, .36) for i in range(3)]).normalized(), r(.72, 1)) for j in range(3) for e in (-1, 1)] + [(Vector([math.copysign(r(.5, 1), r(-1, 1)) for _ in range(3)]).normalized(), r(.80, 1.12)) for _ in range(4 if s > .11 else 3 if s > .07 else 1)]; P, on, F = [], [[] for _ in N], []
            for t in itertools.combinations(range(len(N)), 3):
                m = Matrix([N[i][0] for i in t])
                if abs(m.determinant()) < .01: continue
                p = m.inverted() @ Vector([N[i][1] for i in t])
                if all(n.dot(p) < d + 1e-6 for n, d in N): [on[i].append(len(P)) for i in t]; P.append(p)
            for (n, _), o in zip(N, on):
                if len(o) > 2: c = sum((P[i] for i in o), Vector()) / len(o); u = (P[o[0]] - c).normalized(); w = n.cross(u); F.append(sorted(o, key=lambda i: math.atan2((P[i] - c).dot(w), (P[i] - c).dot(u))))
        else: P = [Vector([e * r(.7, 1.15) if i == j else r(-.3, .3) for i in range(3)]) for j in range(3) for e in (-1, 1)]; F = [[a, b, c] if (a + b + c) % 2 else [c, b, a] for a in (0, 1) for b in (2, 3) for c in (4, 5)]
        m = Matrix.Rotation(r(0, math.tau), 3, "Z") @ Matrix.Rotation(r(-.6, .6), 3, "X") @ Matrix.Rotation(r(-.5, .5), 3, "Y") @ Matrix.Diagonal((s / 2, s / 2 * r(.62, .95), s / 2 * r(.45, .80))); x = r(0, 1)
        return fit([at + m @ p for p in P]), F, "ore" if x < .87 or s > .085 else "sand" if x < .93 else "scale" if x < .97 else "stone", dict(soot=r(.0, .4) if x < .66 else r(.75, .95), tone=r(0, 1), loose=True, back=False)
    def pack(sizes, place, r):
        got = []
        for lo, hi, n in sizes:
            for _ in range(n * 12):
                s = r(lo, hi); c = place(s)
                if n and c and all((c[0] - g[0]).length > .36 * (s + t) for g, t in got): got.append((c, s)); n -= 1
        return got
    r = k.dice("rock in the chute").uniform; up = lambda u, v: (lambda d: (Z - d * d.z).normalized())((way(u, v + .01) - way(u, v - .01)).normalized()); cheeks = [[way(u, i / 40) for i in range(41)] for u in (0, 1)]      # up from the floor, but never sideways through a cheek
    end = lambda u: .90 + .05 * math.sin(7 * u + 1) + .03 * math.sin(17 * u); rise = lambda u, v: (.028 + .075 * (1 - v) ** 2 + .02 * math.sin(math.pi * u)) * min(1, max(0, (end(u) - v) / .14)) ** .7      # the bed thins out before the rollers, here sooner, there later
    us = [.012] + [.03 + .94 * i / 9 for i in range(10)] + [.988]; n = 22; k.add([way(u, v) + up(u, v) * (.001 if u in (us[0], us[-1]) or not j else max(.002, rise(u, v) + r(-.012, .002))) for u in us for j in range(n + 1) for v in [.002 if not j else .010 + (end(u) - .010) * (j - 1) / (n - 1)]], [[c, c + 1, c + n + 2, c + n + 1] for i in range(len(us) - 1) for j in range(n) for c in [i * (n + 1) + j]], "ore", soot=.72, tone=.1, loose=True, back=False)
    def place(s): u, v = r(0, 1), r(.02, .985); p = way(u, v); return (p, u, v) if v < (.76 if s > .115 else 1) and r(0, 1) < 1.1 - 5 * max(0, v - .82) and all(min((p - e).xy.length for e in q) > .60 * s + .004 for q in cheeks) else None
    def floor(V, u, v):
        """Lifts each corner of a stone that would reach through the sheet, which bends and turns: in four steps to the place of the sheet right under it."""
        out = []
        for p in V:
            s, t = u, v
            for _ in range(4): d, a, b = p - way(s, t), (way(s + .01, t) - way(s - .01, t)) * 50, (way(s, t + .01) - way(s, t - .01)) * 50; aa, ab, bb, da, db = a.dot(a), a.dot(b), b.dot(b), d.dot(a), d.dot(b); q = aa * bb - ab * ab; s += (da * bb - db * ab) / q; t += (db * aa - da * ab) / q
            n = up(s, t); out.append(p + n * max(0, .003 - (p - way(s, t)).dot(n)))
        return out
    for (p, u, v), s in pack(((.125, .17, 7), (.07, .11, 44), (.036, .06, 140), (.018, .03, 150)), place, r): V, F, m, q = stone(p + up(u, v) * (rise(u, v) + s * .16 - .008), s, r, lambda V: floor(V, u, v)); k.add(V, F, m, **q)
    for x, y, s in ((1.63, .355, .135), (1.37, .385, .085), (1.50, .285, .10), (1.31, .245, .055), (1.72, .235, .05), (1.44, .375, .045), (1.58, .175, .075), (1.40, .185, .035), (1.68, .13, .03), (1.55, .40, .035)): V, F, m, q = stone(Vector((x, y, .55)), s, r, lambda V: [p + Z * (.491 - min(p.z for p in V)) for p in V]); k.add(V, F, m, **q)
    a, b = (way(u, .42, -.034) for u in (0, 1)); b = b + (b - a).normalized() * .055; k.bar(a, b, .012, .045, up=Z); k.beam((b.x, b.y, .388), (b.x, b.y, b.z + .03), .05, "L"); k.box((.085, .085, .018), "cast_iron", at=(b.x, b.y, .384), bevel=.004); k.bolt((b.x + .026, b.y + .026, .402), Z, .011)
    # 6. screw with its spindle and the large gear; the rock on it is a part of its own that climbs one turn while the screw goes round once
    with k.moves("screw", S, -Z, motion.turn(rpm), bearing=.15):
        sec = [(.086, .010), (.20, .010), (R - .007, .010), (R, .004), (R, -.004), (R - .007, -.010), (.20, -.010), (.086, -.010)]; z0, z1 = .012, 4.20; m = round((z1 - z0) / pitch * 28)
        k.add([S + cs((z - F0) / pitch * 360) * r + Z * (z + h) for i in range(m + 1) for z in [z0 + (z1 - z0) * i / m] for r, h in sec], [[8 * i + j, 8 * i + j + 1, 8 * i + j + 9, 8 * i + j + 8] for i in range(m) for j in range(7)] + [list(range(8))[::-1], list(range(8 * m, 8 * m + 8))], "steel", smooth=True)
        k.lathe([(0, .004), (.09, .004), (.09, 2.60), (.106, 2.605), (.106, 2.80), (.09, 2.805), (.09, 4.30), (.17, 4.305), (.17, 4.335), (0, 4.335)], "cast_iron", at=S, n=20, cap=False); [k.rod(S + Z * z - q * .125, S + Z * z + q * .125, .016, "steel", n=8) for z, q in ((2.655, X), (2.75, Y))]
        k.lathe([(0, 4.339), (.17, 4.339), (.17, 4.369), (.085, 4.375), (.07, 4.40), (.07, 5.0), (0, 5.0)], "steel", at=S, n=20, cap=False); [k.bolt(S + cs(a) * .135 + Z * z, e, .015) for a in range(0, 360, 45) for z, e in ((4.369, Z), (4.305, -Z))]
        k.gear(S + Z * 4.78, Z, .36, .09, 40)
    r = k.dice("rock on the screw").uniform; load = lambda a, q: (.145 - .090 * max(0, (q - .12) / .224) ** 1.3) * (1 + .20 * math.sin(math.radians(2 * a + 60)) + .14 * math.sin(math.radians(3 * a + 100)))      # high at the tube, lower at the rim
    def place(s): a, q = r(0, 360), math.sqrt(r(.0135, .112)); return (cs(a) * q, a, q) if q + .42 * s < .345 else None
    def seat(V, a):
        out = []
        for p in V: o = (p - S).xy; q = min(1, .346 / o.length); b = a + (math.degrees(math.atan2(o.y, o.x)) - a + 180) % 360 - 180; out.append(Vector((S.x + o.x * q, S.y + o.y * q, max(p.z, helix(b) + .011))))      # inside the bars, and not through the flight
        return out
    with k.moves("rock", S, Z, motion.loop(pitch, rpm)):
        T = [(-126 + 1244 * i / 68, q) for i in range(69) for q in (.088, .20, .285, .345)]; k.add([S + cs(a) * q + Z * (helix(a) + .008 + (load(a, q) * .52 if q < .3 and -126 < a < 1118 else 0)) for a, q in T], [[c, c + 1, c + 5, c + 4] for i in range(68) for j in range(3) for c in [4 * i + j]], "ore", soot=.72, tone=.1, loose=True, back=False)
        low = [((0, (j + r(-.3, .3)) * 18, .345 - .44 * s), s, .42) for j in range(20) for s in [r(.07, .115)]] + [(c, s, .42) for c, s in pack(((.12, .15, 3), (.08, .11, 12), (.05, .07, 12)), place, r)]                 # stones that lie on the flight and lean against the bars
        for (_, a, q), s, lie in low + [((0, (j + r(-.3, .3)) * 24, .345 - .44 * s), s, .66) for j in range(15) for s in [r(.05, .10)]] + [(c, s, .52 + min(.28, s * 2.4)) for c, s in pack(((.12, .15, 3), (.075, .105, 11), (.043, .062, 24), (.02, .03, 16)), place, r)]:          # and those on top of them
            V, F, _, o = stone(S + cs(a) * q + Z * (helix(a) + .010 + min(load(a, q) * lie + s * .22 - .014, (.345 - q) * 1.15 + .02 * (lie > .6))), s, r, lambda V: seat(V, a))
            for i in range(6):
                if .465 < helix(a) + pitch * i < (1.83 if 255 < a < 318 else 1.87) and max(v.z for v in V) + pitch * i < 2.05: k.add([v + Z * pitch * (i - 1) for v in V], F, "ore", **o)      # the same stones on every turn: so nobody sees where the loop begins.
    # 7. mast: a lattice of angle irons on two sole beams, two rails before its front legs, braces to the back corners of the skid
    for y in (2.075, 2.825): k.beam((.955, y, .43), (2.045, y, .43), .145, "I", wide=.11); [k.box((.15, .13, .020), "cast_iron", at=(1.5 + s * .375, y, .498), bevel=.004) for s in (-1, 1)]
    k.lattice((1.5, 2.45, .51), (1.5, 2.45, 6.36), .75, bays=7, leg=.07); level = lambda i: .51 + 5.85 * i / 7
    for s in (-1, 1):
        x = 1.5 + s * .375; k.beam((x, 1.991, .52), (x, 1.991, 5.66), .10, "I", "steel", wide=.075, up=Y); k.box((.09, .11, .03), "cast_iron", at=(x, 1.99, 5.655), bevel=.005); [k.box((.115, .026, .05), "cast_iron", at=(x, 2.049, level(i) + .032), bevel=.004) for i in range(1, 6)]
        b, t = Vector((1.5 + s * 1.34, 3.74, .385)), Vector((1.5 + s * .39, 2.86, 3.86)); k.beam(b, t, .085, "O"); k.box((.15, .22, .034), "cast_iron", at=(b.x, b.y, .3605), bevel=.006); [k.bolt((b.x, b.y + e * .085, .394), Z, .014) for e in (-1, 1)]; k.box((.094, .083, .22), "paint", at=(t.x - s * .005, t.y - .005, t.z - .10), bevel=.005)
        q = b.lerp(t, .53); k.beam(q, (1.5 + s * .362, 2.817, q.z), .045, "L")
    k.beam((1.16, 2.055, 5.55), (1.84, 2.055, 5.55), .075, "L")
    # 8. drive: a sledge on the rails, two tables on it with the gear between them, two motors with their pinions
    k.casting([(-.40, 4.22), (.40, 4.22), (.42, 4.52), (.56, 4.66), (.56, 5.42), (.49, 5.50), (-.49, 5.50), (-.56, 5.42), (-.56, 4.66), (-.42, 4.52)], (1.5, 1.896, 0), (1.5, 1.868, 0), "paint", up=Z, flange=.045, web=.45)
    for s in (-1, 1):
        for z in (4.27, 5.27):
            x = 1.5 + s * .375; k.box((.16, .050, .18), "cast_iron", at=(x, 1.9145, z), bevel=.006)
            for e in (-1, 1): k.box((.026, .075, .18), "cast_iron", at=(x + e * .056, 1.957, z), bevel=0); k.box((.034, .016, .178), "cast_iron", at=(x + e * .034, 1.966, z + .001), bevel=0)
        k.casting([(1.45, 4.605), (1.875, 4.24), (1.875, 4.605)], (1.5 + s * .385 - .013, 0, 0), (1.5 + s * .385 + .013, 0, 0), "paint", up=Z, edge=.005)
    for s in (-1, 1): k.bar((1.5 + s * .165, 1.910, 4.26), (1.5 + s * .165, 1.910, 5.46), .050, .014, "paint", up=X)      # ribs and nuts on the sledge's back
    k.bar((.985, 1.910, 4.80), (2.015, 1.910, 4.80), .050, .014, "paint", up=Z); [k.bolt((1.5 + x, 1.888, z), Y, .015) for x in (-.29, -.08, .08, .29) for z in (4.64, 4.95)]
    table = [(-.56, .378), (-.56, .06)] + [(math.cos(math.radians(a)) * .475, math.sin(math.radians(a)) * .475) for a in range(192, 349, 13)] + [(.56, .06), (.56, .378)]
    for z in (4.60, 4.92): k.casting(table, S + Z * z, S + Z * (z + .04), "paint", up=Y, flange=.078, web=.5)
    for a in (-128, -52, -178, -2): k.rod(S + cs(a) * .424 + Z * 4.625, S + cs(a) * .424 + Z * 4.935, .020, "paint"); k.bolt(S + cs(a) * .424 + Z * 4.96, Z, .017); k.bolt(S + cs(a) * .424 + Z * 4.60, -Z, .017)
    k.lathe([(.074, 4.47), (.115, 4.47), (.130, 4.49), (.130, 4.565), (.195, 4.580), (.195, 4.606), (.074, 4.606)], "cast_iron", at=S, n=24, closed=True); k.lathe([(0, 4.95), (.185, 4.95), (.185, 4.978), (.135, 4.990), (.128, 5.035), (.10, 5.055), (0, 5.055)], "cast_iron", at=S, n=24, cap=False)
    [k.bolt(S + cs(a) * .160 + Z * 4.977, Z, .013) for a in range(30, 390, 60)]; [k.bolt(S + cs(a) * .165 + Z * 4.581, -Z, .013) for a in range(0, 360, 60)]
    for s, name in ((-1, "pinion_l"), (1, "pinion_r")):
        M = Vector((1.5 + s * .412, 1.68, 0)); b = math.degrees(math.atan2(.18, s * .412))
        with k.place(M + Z * 5.19, 180): k.motor((0, 0, 0), -Z, .15, .40, .27, .19, heat=.2)
        k.lathe([(.027, 4.955), (.075, 4.955), (.075, 4.965), (.055, 4.988), (.027, 4.995)], "cast_iron", at=M, n=16, closed=True); k.rod(M + Z * 4.62, M + Z * 4.728, .05, "cast_iron", n=14)
        with k.moves(name, M + Z * 4.78, Z, motion.turn(rpm * 4), mates=("screw",)): k.gear(M + Z * 4.78, Z, .09, .10, 10, turned=math.radians((5 * b + 162) % 36))
    # 9. rope: the block on the drive, two wheels on the crown, the fixed end with its cell; the winch at the back
    for s in (-1, 1): k.bar((1.5 + s * .215, 1.56, 4.95), (1.5 + s * .215, 1.56, 5.36), .085, .020, "paint", up=X); k.box((.055, .12, .022), "paint", at=(1.5 + s * .215, 1.56, 4.957), bevel=.004); k.box((.016, .10, .27), "paint", at=(1.5 + s * .060, 1.56, 5.37), bevel=.004); k.bolt((1.5 + s * .084, 1.56, 5.545), X * s, .024)
    k.box((.47, .10, .075), "paint", at=(1.5, 1.56, 5.335), bevel=.010); k.rod((1.41, 1.56, 5.545), (1.59, 1.56, 5.545), .020, "steel")
    with k.moves("block", (1.5, 1.56, 5.545), -X, motion.turn(1.1)): k.sheave((1.5, 1.56, 5.545), X, .11, .014)      # the winch pays out 1.5 turns a minute: all wheels go with the rope
    for y in (2.11, 2.79): k.beam((1.08, y, 6.40), (1.92, y, 6.40), .095, "I")
    for s in (-1, 1): k.beam((1.5 + s * .13, 1.32, 6.50), (1.5 + s * .13, 3.24, 6.50), .115, "I"); k.beam((1.5 + s * .29, 2.06, 5.57), (1.5 + s * .13, 1.42, 6.455), .055, "L")
    for y in (1.335, 3.225): k.box((.33, .022, .12), "paint", at=(1.5, y, 6.44), bevel=.004)
    for name, y in (("crown_front", 1.87), ("crown_back", 2.95)):
        with k.moves(name, (1.5, y, 6.667), X, motion.turn(1.2)): k.sheave((1.5, y, 6.667), X, .20, .014); k.rod((1.32, y, 6.667), (1.68, y, 6.667), .03, "steel")
        for s in (-1, 1): k.bearing((1.5 + s * .13, y, 6.667), X, .03, .112, oiler=False)
    round_ = lambda y, z, r, a0, a1, n: [(1.5, y + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), z + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]
    k.rope([(1.5, 3.145, .84)] + round_(2.95, 6.667, .20, 0, 90, 5) + round_(1.87, 6.667, .20, 90, 180, 5) + round_(1.56, 5.545, .11, 0, -180, 8) + [(1.5, 1.45, 6.36)], .014)
    k.box((.19, .08, .055), "paint", at=(1.5, 1.45, 6.452), bevel=.006); k.lathe([(0, 6.375), (.050, 6.375), (.062, 6.39), (.062, 6.435), (.050, 6.456), (0, 6.456)], "cast_iron", at=(1.5, 1.45, 0), n=18, cap=False); k.lathe([(0, 6.27), (.020, 6.27), (.034, 6.38), (0, 6.38)], "steel", at=(1.5, 1.45, 0), n=10, cap=False)
    k.winch((1.52, 3.30, .842), -X, .14, .5, .014, name="winch", per_minute=1.5)
    # 10. brake: a band round the drum's cheek, its ends on a rocker with the lever; the gauge that shows the rope's pull hangs on the right brace
    D = Vector((1.752, 3.30, .842)); k.lathe([(.2205, -.015), (.2305, -.015), (.2305, .015), (.2205, .015)], "steel", at=D, rot=Matrix((Y, Z, X)).transposed(), n=30, a0=math.radians(-28), a1=math.radians(262), closed=True)
    H = Vector((1.795, 3.545, .60)); e0, e1 = (D + Y * .226 * math.cos(math.radians(a)) + Z * .226 * math.sin(math.radians(a)) for a in (-28, 262))
    k.box((.07, .11, .17), "cast_iron", at=(1.90, H.y, .44), bevel=.008, taper=.8); k.rod((1.735, H.y, H.z), (1.945, H.y, H.z), .018, "steel")
    with k.moves("brake", H, X, motion.setting(0, -12, run=1), bearing=.09): k.lever(H, (H.x, 3.80, 1.30), .014); k.link((D.x, H.y, H.z), .032, (D.x, H.y - .010, H.z + .085), .016, X, .022); k.link((D.x, H.y, H.z), .032, (D.x, H.y - .085, H.z - .035), .016, X, .022); k.rod((D.x - .012, H.y, H.z), (H.x + .022, H.y, H.z), .036, "cast_iron")
    k.bar(e0, (D.x, H.y - .012, H.z + .085), .028, .008, "steel", up=X, loose=True); k.bar(e1, (D.x, H.y - .085, H.z - .035), .028, .008, "steel", up=X, loose=True); k.hand("brake", (H.x, 3.95, 1.25), "+y")
    G = Vector((2.55, 3.47, 1.46)); k.box((.24, .016, .24), "paint", at=(G.x, 3.535, G.z - .12), bevel=.004); k.box((.05, .09, .05), "paint", at=(G.x, 3.49, G.z - .02), bevel=.004); k.gauge((G.x, 3.590, G.z), Y, .09, name="rope_pull")
    # 11. ladder and platform on the left
    k.ladder((1.09, 2.36, .362), -X, 6.16); [k.bar((1.098, 2.10, .732 + 1.39 * i), (1.098, 2.80, .732 + 1.39 * i), .045, .012, up=X) for i in range(5)]
    k.deck((.42, 2.66), (1.095, 3.42), 5.53); k.railing([(1.07, 2.98, 5.525), (1.07, 3.395, 5.525), (.445, 3.395, 5.525), (.445, 2.69, 5.525)]); k.beam((.44, 2.70, 5.405), (1.12, 2.70, 5.405), .06, "L")
    for y, e in ((2.71, 2.80), (3.38, 2.86)): k.beam((.46, y, 5.43), (1.10, e, 4.75), .05, "L")
    [k.box((.022, .030, .096), "paint", at=(x, y, 5.432), bevel=0) for x in (.440, 1.075) for y in (2.702, 3.378)]      # the kit's deck leaves its corners open by a hair
    k.box((.012, .17, .19), "paint", at=(1.086, 2.83, 4.67), bevel=.003); [k.rivet((1.080, 2.83 + y, 4.765 + z), -X, .010) for y in (-.06, .06) for z in (-.07, .07)]
    # 12. electricity: the switch in front on the right, pipes along the skid to the winch and up the mast, a loop of cable to the sledge, and from its box to both motors
    k.switch_post((2.60, .38, .3835), -Y, "power", high=1.10, moves="main_switch", needle="load_needle"); k.hand("switch", (2.60, .05, 1.48))
    k.pipe([(2.705, .322, 1.30), (2.705, .322, .398), (2.705, .530, .398), (2.082, .530, .398), (2.082, .82, .374), (2.082, 1.90, .374)], .013, "steel", n=8, bend=.05); k.box((.075, .10, .085), "cast_iron", at=(2.075, 1.93, .360), bevel=.006)
    k.pipe([(2.082, 1.96, .375), (2.082, 3.73, .375), (2.082, 3.73, .475), (1.735, 3.73, .475), (1.735, 3.74, .80), (1.55, 3.74, .80)], .013, "steel", n=8, bend=.05); k.pipe([(2.075, 1.93, .44), (2.075, 1.93, .62), (1.930, 2.075, .62), (1.930, 2.075, 3.28)], .013, "steel", n=8, bend=.05)
    for z in (1.0, 1.75, 2.9): k.box((.052, .072, .028), "cast_iron", at=(1.919, 2.079, z), bevel=.003)      # the kit's right-hand angle irons have their heel inside: clips reach round to them
    for y in (.95, 2.45, 3.10): k.box((.050, .034, .022), "cast_iron", at=(2.076, y, .368), bevel=.003)
    k.box((.034, .050, .022), "cast_iron", at=(2.35, .530, .389), bevel=.003)
    k.box((.10, .10, .17), "cast_iron", at=(1.955, 2.06, 3.26), bevel=.008); k.pipe([(1.975, 2.02, 3.27), (1.975, 2.0, 2.98), (2.10, 1.91, 2.90), (2.115, 1.85, 3.25), (2.115, 1.85, 4.80)], .017, "dark", n=8, bend=.12); k.box((.12, .08, .16), "cast_iron", at=(2.10, 1.862, 4.78), bevel=.006)
    k.pipe([(2.115, 1.845, 4.93), (2.115, 1.845, 5.46), (1.088, 1.845, 5.46), (1.088, 1.518, 5.46), (1.088, 1.518, 5.24)], .012, "steel", n=8, bend=.06); k.pipe([(1.912, 1.845, 5.46), (1.912, 1.518, 5.46), (1.912, 1.518, 5.24)], .012, "steel", n=8, bend=.06)
    k.pipe([(1.50, 1.405, 6.408), (1.50, 1.370, 6.408), (1.70, 1.370, 6.408), (1.70, 1.370, 6.50), (1.70, 2.80, 6.50), (1.945, 2.80, 6.50), (1.945, 2.80, 3.90), (2.006, 2.892, 3.74), (2.0165, 2.971, 3.60), (2.612, 3.520, 1.43), (2.612, 3.540, 1.43)], .009, "copper", n=6, bend=.05); [k.box((.082, .030, .024), "cast_iron", at=(1.671, y, 6.488), bevel=.003) for y in (1.60, 2.42)]; [k.box((.068, .036, .022), "cast_iron", at=(1.926, 2.798, z), bevel=.003) for z in (4.40, 5.20, 6.00)]; [k.box((.05, .05, .024), "cast_iron", at=(2.0 + .612 * u - .014, 2.956 + .564 * u - .014, 3.66 - 2.23 * u), bevel=.003) for u in (.22, .60)]
    L, d = Vector((2.36, 1.52, 2.52)), Vector((-.57, -.40, -.92)).normalized(); k.box((.086, .076, .09), "cast_iron", at=(1.936, 2.077, 2.36), bevel=.006); k.pipe([(1.955, 2.075, 2.41), (2.16, 2.075, 2.62), (2.40, 1.99, 2.74), (2.43, 1.68, 2.74), L - d * .10, L - d * .02], .013, "steel", n=8, bend=.12)      # the lamp over the mouth, clear of the way the drive takes down the mast
    with k.face(L, d): k.lathe([(0, -.03), (.030, -.03), (.036, .0), (.120, .085), (.120, .095), (.112, .095), (.030, .012), (0, .012)], "paint", n=22, cap=False); k.rod((0, 0, .010), (0, 0, .045), .032, "porcelain", n=14); k.lamp((0, 0, .044), (0, 0, 1), .046)
    # 13. collision: one box to walk along, above it the mast with the screw, the drive, the braces, ladder and platform, the crown
    k.collide((0, 0, 0), (3, 4, 1.9)); k.collide((1.05, .68, 1.9), (1.95, 2.90, 7.0)); k.collide((.92, 1.02, 4.2), (2.18, 2.0, 5.7)); k.collide((.60, 2.80, 1.9), (2.40, 3.45, 3.9)); k.collide((.42, 2.12, 1.9), (1.10, 2.62, 6.45)); k.collide((.42, 2.60, 5.40), (1.10, 3.43, 6.60)); k.collide((1.30, 1.30, 6.30), (1.70, 3.26, 6.90))
    return k
