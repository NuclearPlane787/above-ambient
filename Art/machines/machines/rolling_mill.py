"""Rolling mill, 3 x 8 x 3 m: a two-high reversing plate mill. It rolls a short glowing slab into a long plate, to and fro between two rolls, a little thinner each time.
Two cast housings stand on shoe rails like two windows. In each lie two chocks, the bearings of the rolls: the lower ones on the sill, the upper ones on springs that press them against the big screws above.
On top a small motor turns both screws together, by a shaft with two worms and their wheels: that sets the gap, and the dial on the front beam shows it. The dial behind shows the current the rolls take.
The rolls are driven from the right: a motor that reverses, three gears under a guard, the stand with two double helical pinions that share the turning between both rolls, and two spindles with loose couplings, so that the upper roll can rise.
Before and behind lie roller tables; a shaft along each turns its rollers through a small gear box on every one, with a motor at its outer end. Cream cheeks keep the plate in the middle, plates before the rolls lead it into the gap and off again.
Water from the tray under the rolls goes round: a pump lifts it past a valve to two spray pipes over the upper roll, and it washes the scale down into the tray.
The roller stands on the low platform on the right, behind a mesh: one lever reverses the rolls, one sets the screws; beside them the switch, with the wire on top of its post. A spare roll waits on two balks at the left; behind the stand hang tongs and a hook, to turn the plate and to pull it."""
CELLS, FAMILY = (3, 8, 3), "form"
import math
from mathutils import Matrix, Vector, noise
from mathutils.geometry import delaunay_2d_cdt, tessellate_polygon
from kit import motion
from kit.shared import onto

X, Y, Z, tau = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau
CX, CY, H = 1.5, 4.0, .5                                 # the middle of the way, of the stand, top of the rollers
R, T = .20, .035                                         # radius of the rolls, thickness of the plate
ZL, ZU = H + .001 - R, H + .003 + T + R                  # axes of the rolls
HL, HR, HW = .88, 2.12, .14                              # middles of the housings, half their thickness
GO, PASS = 2.0, 6; TH = math.degrees(GO / R)             # metres the plate runs, times a minute to and fro; the angle the rolls turn meanwhile
LONG, WIDE = 2.8, .56                                    # the plate
SH, ZS = 1.962, .44                                      # the shafts along the tables

def frame(k, outer, holes, x0, x1, mat="paint", f=.045, h=.022, edge=.012, **q):
    """A cast plate across x with openings, and a raised border round every edge. outer, holes: (y from the middle of the stand, z), anticlockwise as seen from the right."""
    b = edge * k.style.edge; vs, fs, webs = [], [], []; line = [(f, x0 + h), (f - .006, x0), (b, x0), (0, x0 + b), (0, x1 - b), (b, x1), (f - .006, x1), (f, x1 - h)]; m = len(line)
    for loop in [outer] + [o[::-1] for o in holes]:
        P = [Vector(p) for p in loop]; n = len(P); E = [(P[(i + 1) % n] - P[i]).normalized() for i in range(n)]; N = [Vector((-E[i - 1].y - E[i].y, E[i - 1].x + E[i].x)) / max(.25, 1 + E[i - 1].dot(E[i])) for i in range(n)]; s = len(vs)
        vs += [(x, CY + (P[i] + N[i] * d).x, (P[i] + N[i] * d).y) for d, x in line for i in range(n)]; fs += [[s + j * n + i, s + j * n + (i + 1) % n, s + (j + 1) * n + (i + 1) % n, s + (j + 1) * n + i] for j in range(m - 1) for i in range(n)]; webs.append((s, s + (m - 1) * n, n))
    for e in (0, 1): ids = [i for w in webs for i in range(w[e], w[e] + w[2])]; fs += [[ids[i] for i in t] for t in tessellate_polygon([[Vector((vs[i][1], vs[i][2], 0)) for i in range(w[e], w[e] + w[2])] for w in webs])]
    k.add(vs, fs, mat, **q)

def along(k, profile, mat, at, n=24, axis=X, **q): k.lathe(profile, mat, at=at, rot=onto(axis), n=n, cap=False, **q)      # a turned part that lies along an axis

def thread(k, x, u, z0, z1, r=.082, pitch=.058, deep=.013, n=12, way=Z, start=None):
    """The thread of a mill screw: broad ridges, close together. From z0 to z1 along `way`; the core comes with it."""
    o = start or Vector((x, CY + u, 0)); rot = onto(way); L = z1 - z0; m = max(2, round((L - pitch) / pitch * n)); vs, fs = [], []
    for i in range(m + 1): t = i * tau / n; z = z0 + pitch * .5 + (L - pitch) * i / m; vs += [o + rot @ Vector((q * math.cos(t), q * math.sin(t), z + e * pitch)) for q, e in ((r - deep, -.34), (r, -.19), (r, .19), (r - deep, .34))]
    k.add(vs, [[4 * i + j, 4 * i + 4 + j, 4 * i + 4 + (j + 1) % 4, 4 * i + (j + 1) % 4] for i in range(m) for j in range(4)] + [[3, 2, 1, 0], [4 * m + j for j in range(4)]], "steel"); k.rod(o + rot @ Vector((0, 0, z0)), o + rot @ Vector((0, 0, z1)), r - deep + .001, "steel", n=n)

def pedestal(k, x, y, wide, deep, top, mat="paint"):
    """A cast foot for a motor, bolted to the floor."""
    k.loft([k.oblong((x, y, z), wide + e, deep + e, .03, 2) for z, e in ((0, .06), (.018, .06), (.026, .044), (.040, .004), (top - .030, -.012), (top - .016, .016), (top, .016))], mat, smooth=False)
    for s in (-1, 1): [k.bolt((x + s * wide * .30, y + t * (deep / 2 + .012), .020), Z, .011) for t in (-1, 1)]

def hot_steel(k, mid, wide, long, thick, bow, r, step, hot, spots, bare):
    """Hot steel, plate or slab: nearly yellow in the middle, darker red towards its rim and its ends, dark along every edge; scale lies on it in patches with soft edges, long in the direction it was rolled.
    mid: middle of its underside; bow: how far its ends stand out in the middle; r: radius of its corners; step: between the places on its top that have a heat of their own; spots: how many small flakes besides; bare: how much of it is free of scale, 0 to .4."""
    x0, y0 = mid[0] - wide / 2, mid[1] - long / 2; c = k.dice("steel", mid).uniform; wave = lambda v, e: e * noise.noise(Vector((v * 9, long * 7, 3.7)))
    end = lambda x: bow * (2 * (x - mid[0]) / wide) ** 2 + r * (1 - math.sqrt(max(0, 1 - max(0, abs(x - mid[0]) - wide / 2 + r) ** 2 / r ** 2)))      # how far the end lies back there
    xs = [r * (1 - math.cos(math.radians(a))) for a in (0, 25, 50, 75)]; xs += [r + (wide - 2 * r) * i / 6 for i in range(1, 6)] + [wide - q for q in xs[::-1]]; n = max(2, round((long - 2 * bow - 2 * r) / (3 * step)))
    front = [Vector((x0 + x, y0 + end(x0 + x) + wave(x + 5, bow * .16), 0)) for x in xs]; back = [Vector((x0 + x, y0 + long - end(x0 + x) + wave(x, bow * .16), 0)) for x in xs]; side = lambda e: [Vector((mid[0] + e * (wide / 2 + wave(i + e, .05 * bow)), front[0].y + (back[0].y - front[0].y) * i / n, 0)) for i in range(1, n)]
    rim = front + side(1) + back[::-1] + side(-1)[::-1]; m = len(rim); t = [(rim[(i + 1) % m] - rim[i - 1]).normalized() for i in range(m)]; ring = lambda d, z: [p + Vector((-a.y, a.x, 0)) * d + Z * (mid[2] + z) for p, a in zip(rim, t)]
    b = min(.012, thick * .22); top = ring(b, thick); inside = lambda x, y, d: abs(x - mid[0]) < wide / 2 - d and y0 + end(x) + d < y < y0 + long - end(x) - d
    laid = []
    for _ in range(spots * 3):
        q, x, y = c(.12, .20) ** 2, x0 + c(.05, .95) * wide, y0 + c(.02, .98) * long
        if len(laid) < spots and inside(x, y, 2.2 * q) and all((x - u) ** 2 + ((y - v) / 1.7) ** 2 > (1.6 * (q + w)) ** 2 for u, v, w in laid): laid.append((x, y, q))
    pts, rows = [], round(long / step)
    for j in range(rows + 1):
        for i in range(round(wide / step) + 1):
            x, y = x0 + (i + .5 * (j % 2) + c(-.2, .2)) * step, y0 + (j + c(-.2, .2)) * step
            if inside(x, y, b + step * .42) and all((x - u) ** 2 + ((y - v) / 1.7) ** 2 > (1.45 * w) ** 2 for u, v, w in laid): pts.append((x, y))
    dark = {len(top) + len(pts) + i: c(.30, .42) for i in range(len(laid))}; pts += [(u, v) for u, v, _ in laid] + [(u + w * math.cos(a), v + 1.7 * w * math.sin(a)) for u, v, w in laid for a in [(i + c(-.2, .2)) * tau / 7 for i in range(7)]]
    P, _, F, was, _, _ = delaunay_2d_cdt([p.to_2d() for p in top] + [Vector(p) for p in pts], [], [list(range(m))], 1, 1e-6); now = {i: j for j, w in enumerate(was) for i in w}; easy = lambda q: (lambda t: t * t * (3 - 2 * t))(min(1, max(0, q)))
    def glow(x, y):
        a, e = wide / 2 - abs(x - mid[0]), min(y - y0 - end(x), y0 + long - end(x) - y); h = .47 + (hot - .47) * easy((a + .012) / (.15 if thick < .06 else .10)) * easy((e + .03) / min(.44, long * .4))
        q = noise.noise(Vector((x * 8, y * 4.2, 1.3))) + .55 * noise.noise(Vector((x * 19, y * 11, 7.7))); return h - (h - .45) * .85 * easy((q - bare) / .42)
    hs = [glow(*p) for p in P]
    for i, w in dark.items():
        if i in now: hs[now[i]] = max(.45, hs[now[i]] - w)
    body, faces = [Vector((*p, mid[2] + thick)) for p in P], [list(f) for f in F]; last = [now[i] for i in range(m)]
    for d, z, h in ((0, thick - b, .43), (0, thick * .5, .62 if thick < .06 else .84), (0, b, .43), (b, 0, .70)):                  # edge, side, lower edge, underside
        s = len(body); body += ring(d, z); hs += [h * (1 + .10 * noise.noise(p * 9)) for p in body[s:]]; faces += [[s + i, s + (i + 1) % m, last[(i + 1) % m], last[i]] for i in range(m)]; last = list(range(s, s + m))
    # cold it has to look like steel too: blue-gray where the scale came off, dark where it lies, a little rust, and its edges worn bright
    def skin(f):
        q = [body[i] for i in f]; u = sum(q, Vector()) / len(q); h = sum(hs[i] for i in f) / len(f); r = noise.noise(Vector((u.x * 5.5, u.y * 3, 9.1)))
        return "rust" if r > .36 else "cast_iron" if h < .70 else "steel"
    kinds = {}
    for i, f in enumerate(faces): kinds.setdefault(skin(f) if i < len(F) else ("steel", "steel", "cast_iron", "scale")[(i - len(F)) // m], []).append(f)
    kinds.setdefault("scale", []).append(last[::-1])
    for mat, fs in kinds.items():
        used = sorted({i for f in fs for i in f}); new = {i: j for j, i in enumerate(used)}; each = iter([hs[i] for i in used])
        k.add([body[i] for i in used], [[new[i] for i in f] for f in fs], mat, heat=lambda p: next(each), frost=.9, soot={"scale": .40, "rust": .30, "cast_iron": .10, "steel": .30}[mat], tone=0, loose=True, smooth=False, back=False)

def table(k, name):
    """The way from a port to the stand, as in front; the one behind is its mirror image."""
    ys = [.50 + .29 * i for i in range(11)]
    for i, y in enumerate(ys):
        along(k, [(0, 0), (.06, 0), (.06, .318), (.06, .636), (0, .636)], "steel", (CX - .318, y, ZS), 14, heat=.18); k.rod((CX - .372, y, ZS), (CX + .372, y, ZS), .022, "steel", n=8, bevel=0)
        for s in (-1, 1):
            if s > 0 and i > 1:                                                          # a pair of bevel gears in a box, one on every driven roller
                k.box((.190, .130, .130), "paint", at=(1.848 + .095, y, .378), bevel=.014); k.box((.115, .090, .012), "cast_iron", at=(SH, y, .506), bevel=0); [k.bolt((SH + e * .040, y, .517), Z, .010) for e in (-1, 1)]
            else: k.box((.018, .082, .082), "cast_iron", at=(CX + s * .357, y, ZS - .041), bevel=.004); along(k, [(0, 0), (.030, 0), (.024, .013), (0, .013)], "cast_iron", (CX + s * .366, y, ZS), 8, X * s)
    for s in (-1, 1):
        x, g = CX + s * .336, CX + s * .308; k.band([(x, .401, .475), (x, 3.485, .475)], .026, .20); k.band([(x, .401, .582), (x, 3.50, .582), (g, 3.64, .582), (g, 3.835, .582)], .050, .018, "trim", edge=.005)
        k.beam((CX + s * .345, .140, .305), (CX + s * .345, 3.50, .305), .14, "I", "paint", wide=.075, soot=.14); k.box((.100, .014, .138), "paint", at=(CX + s * .345, .138, .2355), bevel=0); [k.bolt((CX + s * .345 + e * .038, .132, z), -Y, .010) for e in (-1, 1) for z in (.268, .342)]
        k.box((.014, .112, .064), "paint", at=(CX + s * .353, .400, .497), bevel=.003); [k.bolt((CX + s * .359, .400 + e, .529), X * s, .012) for e in (-.032, .032)]      # a strap over the joint of the cheeks
        for y in (1.00, 2.10, 3.25): k.foot((CX + s * .345, y, 0), .15); k.beam((CX + s * .345, y, .045), (CX + s * .345, y, .240), .09, "I", "paint", up=Y)
    for y in (1.00, 2.10, 3.25): k.beam((CX - .342, y, .150), (CX + .342, y, .150), .070, "I", "paint", wide=.050)
    for a, b in zip(ys, ys[1:]): k.box((.016, .030, .185), "paint", at=(CX - .353, (a + b) / 2, .382), bevel=0)
    # its motor with a gear case, in line with the shaft
    pedestal(k, SH, .66, .17, .22, .312); k.motor((SH, .66, ZS), Y, .088, .28, .02, .130); along(k, [(0, 0), (.050, 0), (.060, .008), (.082, .012), (.082, .026), (.072, .032), (.072, .090), (.040, .096), (0, .096)], "paint", (SH, .800, ZS), 16, Y); [k.bolt((SH + .070 * math.cos(a), .812, ZS + .070 * math.sin(a)), -Y, .009) for a in [(i + .5) * tau / 6 for i in range(6)]]
    with k.moves(name, (SH, 0, ZS), Y, motion.rock(round(math.degrees(GO / .06), 1), PASS)):
        k.rod((SH, .88, ZS), (SH, 3.50, ZS), .020, "steel", n=10)
        for y in (.935, 1.805, 2.675): along(k, [(0, 0), (.034, 0), (.034, .016), (.052, .018), (.052, .046), (.034, .048), (.034, .064), (0, .064)], "cast_iron", (SH, y - .032, ZS), 10, Y); [k.bolt((SH + .042 * math.cos(a), y + .014, ZS + .042 * math.sin(a)), Y, .010) for a in (.3, .3 + tau / 3, .3 + 2 * tau / 3)]
    # the plate before the rolls, on a bar from housing to housing; on it two guides
    k.extrude([(3.505, .472), (3.70, .472), (3.70, .440), (3.815, .440), (3.842, .452), (3.886, .480), (3.878, .4945), (3.505, .4945)], (CX - .400, 0, 0), (CX + .400, 0, 0), "steel", up=Z, edge=.002, heat=.24)
    k.casting([(3.665, .385), (3.785, .385), (3.785, .444), (3.700, .444), (3.700, .476), (3.665, .476)], (1.0185, 0, 0), (1.9815, 0, 0), "cast_iron", up=Z, edge=.006)
    for s in (-1, 1):
        k.box((.05, .13, .11), "cast_iron", at=(CX + s * .457, 3.73, .277), bevel=.008); k.bolt((CX + s * .432, 3.73, .325), -X * s, .014)
        x, g = CX + s * .336, CX + s * .308; k.band([(x, 3.484, .534), (x, 3.50, .534), (g, 3.64, .534), (g, 3.835, .534)], .026, .084, heat=.24)
        for y, u in ((3.585, .336), (3.765, .323)): k.box((.070, .050, .012), "paint", at=(CX + s * (u + .032), y, .4935), bevel=0); k.box((.012, .050, .050), "paint", at=(CX + s * (u + .004), y, .500), bevel=0); k.bolt((CX + s * (u + .042), y, .505), Z, .012)

def build(k):
    at = lambda x, u, z: Vector((x, CY + u, z)); low = lambda p: .42 * max(0, .7 - p.z)
    # 1. ports and tables
    k.item_port("+y", 1, "slab", "in", deep=.40); k.item_port("-y", 1, "plate", "out", deep=.40); table(k, "front_shaft"); [k.rod((CX - e * .265, y, .468), (CX + e * .265, y, .468), .0337, "steel", n=10, bevel=0) for q in (.1467, .2533, .36) for e, y in ((1, q), (-1, 8 - q))]      # sleeves: frost lies on them as on the rest
    with k.place((0, 8, 0), turn=180, mirror=True): table(k, "back_shaft")
    # 2. the stand: shoe rails, housings, their feet
    for s in (-1, 1):
        k.casting([(s * p, z) for p, z in ((.33, 0), (.660, 0), (.660, .030), (.620, .042), (.605, .090), (.33, .090))][::s], at(.60, 0, 0), at(2.40, 0, 0), "cast_iron", up=Z, edge=.010); [k.bolt(at(x, s * .640, .034), Z, .011) for x in (.70, 1.10, 1.90, 2.30)]
        for e in (-1, 1): k.box((.105, .034, .003), "dark", at=at(CX + e * .842, s * .540, .089), bevel=0); k.box((.050, .050, .012), "steel", at=at(CX + e * .840, s * .540, .0905), bevel=0); k.bolt(at(CX + e * .840, s * .540, .101), Z, .017)
    window = [(-.20, .158), (.20, .158)] + [(.20 * math.cos(a), 1.385 + .20 * math.sin(a)) for a in [math.radians(18 * i) for i in range(11)]]
    for x in (HL, HR):
        out = -1 if x < CX else 1; a, b = x - HW, x + HW
        frame(k, [(-.31, .012), (.31, .012), (.31, .10), (.40, .16), (.40, 1.87), (.390, 1.94), (.355, 2.005), (.30, 2.05), (-.30, 2.05), (-.355, 2.005), (-.390, 1.94), (-.40, 1.87), (-.40, .16), (-.31, .10)], [window], a, b, soot=low)
        for s in (-1, 1):
            k.casting([(s * p, z) for p, z in ((.37, .088), (.60, .088), (.60, .17), (.475, .17), (.435, .24), (.415, .40), (.37, .40))][::s], at(x - .125, 0, 0), at(x + .125, 0, 0), "paint", up=Z, soot=low); [(k.box((.062, .062, .012), "steel", at=at(x + e * .065, s * .540, .168), bevel=0), k.bolt(at(x + e * .065, s * .540, .179), Z, .021)) for e in (-1, 1)]
            k.box((2 * HW - .03, .010, .86), "steel", at=at(x, s * .196, .165), bevel=0)                       # wear strips the chocks slide on
        for s in (-1, 1): [k.bolts(at(x + e * .098, s * .399, .56), at(x + e * .098, s * .399, 1.30), 3, Y * s, .015) for e in (-1, 1)]      # they hold the wear strips
        # chocks with brass bushes; springs between them carry the upper one; clamps keep them from wandering out
        c, d = sorted((x + out * .165, x - out * .150))
        k.casting([(-.188, .156), (.188, .156), (.188, .42), (.150, .455), (-.150, .455), (-.188, .42)], at(c, 0, 0), at(d, 0, 0), "cast_iron", up=Z); k.casting([(-.150, .572), (.150, .572), (.188, .605), (.188, .895), (.125, .950), (-.125, .950), (-.188, .895), (-.188, .605)], at(c, 0, 0), at(d, 0, 0), "cast_iron", up=Z)
        for z in (ZL, ZU):
            along(k, [(.098, 0), (.138, 0), (.138, .010), (.130, .016), (.098, .016)], "brass", at(x + out * .164, 0, z), 20, X * out); [k.bolt(at(x + out * .180, .118 * math.cos(q), z + .118 * math.sin(q)), X * out, .010) for q in [(i + .5) * tau / 6 for i in range(6)]]
            for s in (-1, 1): k.box((.028, .110, .085), "steel", at=at(x + out * (HW + .013), s * .228, z - .042), bevel=.004); k.bolt(at(x + out * (HW + .027), s * .250, z), X * out, .017)
        for s in (-1, 1): k.spring(at(x + out * .112, s * .112, .450), at(x + out * .112, s * .112, .578), .032, 3, .010); k.oiler(at(x + out * .152, s * .070, .948))
        # screw: a cup on the chock, the thread, the brass nut in the yoke, the worm wheel on top
        k.lathe([(0, .945), (.112, .945), (.112, .985), (.094, 1.000), (.094, 1.022), (0, 1.022)], "cast_iron", at=at(x, 0, 0), n=16, cap=False); thread(k, x, 0, 1.000, 1.600); k.lathe([(0, 1.555), (.135, 1.555), (.142, 1.562), (.142, 1.600), (0, 1.600)], "brass", at=at(x, 0, 0), n=20, cap=False); [k.bolt(at(x + .116 * math.cos(q), .116 * math.sin(q), 1.556), -Z, .011) for q in [(i + .5) * tau / 4 for i in range(4)]]
        k.lathe([(0, 2.045), (.150, 2.045), (.150, 2.075), (.118, 2.095), (.118, 2.205), (0, 2.205)], "cast_iron", at=at(x, 0, 0), n=18, cap=False); k.gear(at(x, 0, 2.25), Z, .21, .070, 26, hub=.108); thread(k, x, 0, 2.29, 2.89); k.lathe([(0, 2.880), (.064, 2.880), (.064, 2.925), (.050, 2.942), (0, 2.942)], "steel", at=at(x, 0, 0), n=14, cap=False)
        for e in (-1, 1): k.bearing(at(x + e * .125, -.255, 2.25), X, .024, .203, oiler=False)
        thread(k, 0, 0, -.085, .085, .052, .034, .012, 10, X, at(x, -.255, 2.25))
    for i in range(6): k.pipe([at(HL - .070, .378, .50 + .28 * i), at(HL - .070, .490, .50 + .28 * i), at(HL + .070, .490, .50 + .28 * i), at(HL + .070, .378, .50 + .28 * i)], .012, "steel", n=5, bend=.025)      # rungs, to grease what is on top
    # 3. beams between the housings, a plate on them; the screws' motor and shaft; the dial
    for s in (-1, 1):
        a, b = sorted((s * .355, s * .275)); beam = [(.482 * i / 5, 1.725 - .095 * (i / 5) ** 2) for i in range(-5, 6)] + [(.482, 2.030), (-.482, 2.030)]; k.casting(beam, at(CX, b, 0), at(CX, a, 0), flange=.038, web=.45); [k.bolts(at(CX + e * .462, s * .362, 1.70), at(CX + e * .462, s * .362, 1.96), 3, Y * s, .012) for e in (-1, 1)]
    k.box((.962, .70, .014), "steel", at=at(CX, 0, 2.0305), bevel=.003); ys, m = -.255, at(1.54, -.093, 2.25)
    k.rod(at(.70, ys, 2.25), at(2.30, ys, 2.25), .023, "steel", n=12); k.gear(at(1.30, ys, 2.25), X, .117, .036, 26); k.gear(at(1.30, m.y - CY, 2.25), X, .045, .042, 10, "steel"); k.motor(m, -X, .098, .30, .125, drop=.206)
    k.box((.080, .160, .080), "cast_iron", at=at(CX, -.310, 2.210), bevel=.010); k.rod(at(CX, -.366, 2.225), at(CX, -.366, 1.975), .010, "steel", n=8); k.rod(at(CX, -.366, 2.030), at(CX, -.366, 2.055), .019, "brass", n=10, bevel=0); k.box((.030, .050, .016), "cast_iron", at=at(CX, -.352, 2.034), bevel=0)
    k.box((.110, .060, .072), "cast_iron", at=(1.525, 4.320, 2.0375), bevel=.006); k.pipe([(CX, 4.340, 2.074), (CX, 4.388, 2.074), (CX, 4.388, 1.980)], .012, "steel", n=6, bend=.03)      # the dial behind is an electric one
    # 4. the rolls: necks, barrel, the end with four lobes, couplings, spindle, pinion; the lower one carries the large gear
    rA, rB, rC = .25, .30, .10; A, B = at(2.930, 0, ZL), at(2.930, .547, .36); C = at(2.930, .547 + math.sqrt(.16 - .10 ** 2), .46)
    def lobes(r): return [(r * q * math.cos(a + i * tau / 4), r * q * math.sin(a + i * tau / 4)) for i in range(4) for a, q in ((-.36, 1), (.36, 1), (.56, .72), (1.01, .72))]
    def roll(o, d, left, right, n=32):
        """A roll that lies along d, from its left end o on: barrel .89 long. left, right: how long the lobed ends are."""
        along(k, [(0, 0), (.088, 0), (.10, .012), (.10, .330), (.125, .350), (.125, .362), (R - .010, .365), (R, .375), (R, 1.245), (R - .010, 1.255), (.125, 1.258), (.125, 1.270), (.10, 1.290), (.10, 1.590), (.088, 1.602), (0, 1.602)], "steel", o, n, d, heat=.24)
        for a, b in ((-left, .01), (1.59, 1.60 + right)): k.extrude(lobes(.086), o + d * a, o + d * b, "steel", up=Z, edge=0)
    def pinion(o, r, n, turned, way):
        p = math.pi * r / n; ring = lambda x, t: [o + X * x + (Y * math.cos(c + e) + Z * math.sin(c + e)) * (r + q) for i in range(n) for c in [turned + t + i * tau / n] for q, e in ((-p * .62, -tau / n * .32), (p * .55, -tau / n * .14), (p * .55, tau / n * .14), (-p * .62, tau / n * .32))]
        k.loft([ring(-.062, 0), ring(0, way * tau / n * .8), ring(.062, 0)], "steel", smooth=False)
    rp = (ZU - ZL) / 2
    for z, way, name, mates in ((ZL, -1, "lower_roll", ("upper_roll", "idler", "plate")), (ZU, 1, "upper_roll", ("lower_roll", "plate"))):
        with k.moves(name, at(CX, 0, z), X, motion.rock(round(way * TH, 1), PASS), bearing=.145, mates=mates):
            roll(at(.699, 0, z), X, .035, .30, 20 if way < 0 else 32)
            for x in (2.335, 2.495): along(k, [(0, 0), (.108, 0), (.120, .010), (.120, .112), (.108, .122), (0, .122)], "cast_iron", at(x, 0, z), 20); [k.box((.094, .046, .016), "cast_iron", at=at(x + .061, .117 * math.cos(q), z + .117 * math.sin(q)), rot=Matrix((X, Vector((0, -math.sin(q), math.cos(q))), Vector((0, math.cos(q), math.sin(q))))).transposed(), bevel=0) for q in [i * tau / 4 for i in range(4)]]
            k.rod(at(2.60, 0, z), at(2.966 if way < 0 else 2.905, 0, z), .062, "steel", n=16); pinion(at(2.760, 0, z), rp, 18, math.radians(10 if way < 0 else 0), -way)
            if way < 0: k.gear(A, X, rA, .050, 28, hub=.095, turned=math.atan2(B.z - A.z, B.y - A.y))
    # 5. the drive: pinion stand, two more gears, motor
    side = [(-.31, .085), (.31, .085), (.31, .125), (.272, .155), (.255, .30), (.255, .78), (.215, .960), (.115, 1.060), (-.115, 1.060), (-.215, .960), (-.255, .78), (-.255, .30), (-.272, .155), (-.31, .125)]
    for a, b, out in ((2.632, 2.686, -1), (2.834, 2.884, 1)):
        frame(k, side, [], a, b, f=.034, h=.012)
        for z in (ZL, ZU): along(k, [(.060, 0), (.118, 0), (.118, .010), (.105, .014), (.060, .014)] if out < 0 else [(.060, 0), (.108, 0), (.108, .003), (.060, .003)], "cast_iron", at(a + .002 if out < 0 else b - .010, 0, z), 18, X * out)
    for u, z in ((-.20, .515), (.20, .515), (0, 1.022)): k.rod(at(2.68, u, z), at(2.84, u, z), .020, "steel", n=10, bevel=0); [k.bolt(at(q, u, z), X * e, .017) for q, e in ((2.644, -1), (2.872, 1))]
    for x in (2.659, 2.859): k.oiler(at(x, .055, 1.056))
    k.loft([k.oblong((2.500, C.y, z), .780 + e, .535 + e, .03, 2) for z, e in ((0, .0), (.030, .0), (.045, -.018), (.100, -.018))], "paint", smooth=False)
    for x, wide in ((2.645, .090), (2.859, .058)): k.box((wide, .96, .088), "paint", at=(x, 4.140, 0), bevel=.008)      # its bed: two rails with a pit between them for the lower pinion; the gears run outside it
    k.box((.200, .080, .084), "paint", at=(2.745, 3.705, 0), bevel=.006); k.box((.200, .358, .084), "paint", at=(2.745, 4.447, 0), bevel=.006)
    pAB, pBC = math.atan2(B.z - A.z, B.y - A.y), math.atan2(C.z - B.z, C.y - B.y); sB, sC = tau / 33, tau / 11; tB = pAB + math.pi + sB / 2; tC = pBC + math.pi + ((pBC - tB) / sB % 1 + .5) * sC
    with k.moves("idler", B, X, motion.rock(round(TH * rA / rB, 1), PASS), mates=("lower_roll", "motor_gear")): k.gear(B, X, rB, .050, 33, hub=.085, turned=tB); k.rod((2.690, B.y, B.z), (2.966, B.y, B.z), .035, "steel", n=14)
    with k.moves("motor_gear", C, X, motion.rock(round(-TH * rA / rC, 1), PASS), mates=("idler",)): k.gear(C, X, rC, .056, 11, "steel", hub=.060, turned=tC); k.rod((2.690, C.y, C.z), (2.966, C.y, C.z), .042, "steel", n=14)
    for x in (2.736, 2.846): k.bearing((x, B.y, B.z), X, .035, B.z - .082)
    k.box((.11, .24, .24), "paint", at=(2.835, C.y, .088), bevel=.010, taper=(.9, .85)); k.bearing((2.835, C.y, C.z), X, .042, C.z - .326); k.motor((2.415, C.y, C.z), X, .29, .56, .012, C.z - .098)
    for s in (-1, 1): [k.box((.42, .066, .022), "paint", at=(2.415, C.y + s * .287, C.z + z), bevel=.004) for z in (-.024, .002)]; [k.bolt((2.415 + e, C.y + s * .302, C.z + .023), Z, .012) for e in (-.165, -.055, .055, .165)]      # its yoke is split along the middle: the upper half lifts off, so that the armature can be changed where it stands
    pts, turns = [], ((A, rA + .047, math.pi, pAB + math.acos((rA - rB) / (A - B).length)), (B, rB + .047, pAB + math.acos((rA - rB) / (A - B).length), pBC + math.acos((rB - rC) / (B - C).length)), (C, rC + .047, pBC + math.acos((rB - rC) / (B - C).length), 0))      # a guard round their teeth: it stands on the bed at both ends
    for o, r, a0, a1 in turns: n = max(2, round((a0 - a1) * 5)); pts += [(o, r, a0 + (a1 - a0) * i / n) for i in range(n + 1)]
    rows = [(Vector((0, pts[0][0].y - pts[0][1], .003)), Vector((0, 1, 0)))] + [(Vector((0, o.y, o.z)) + Vector((0, math.cos(a), math.sin(a))) * r, Vector((0, -math.cos(a), -math.sin(a)))) for o, r, a in pts] + [(Vector((0, pts[-1][0].y + pts[-1][1], .003)), Vector((0, -1, 0)))]
    k.loft([[p + n * d + X * x for d, x in ((0, 2.893), (0, 2.974), (.010, 2.974), (.010, 2.893))] for p, n in rows], "trim", smooth=False); k.box((.030, .060, .050), "cast_iron", at=at(2.893, 0, ZL + rA + .015), bevel=.003); [(k.box((.080, .060, .012), "trim", at=(2.9335, y, 0), bevel=.003), k.bolt((2.9335, y + e * .010, .011), Z, .013)) for y, e in ((A.y - rA - .070, -1), (C.y + rC + .070, 1))]
    # 6. the plate, halfway through, and the next slab, of the same steel
    with k.moves("plate", at(CX, 0, H), Y, motion.slide(GO, PASS), mates=("lower_roll", "upper_roll")):
        hot_steel(k, (CX, CY + .25 - LONG / 2, H + .002), WIDE, LONG, T, .055, .05, .056, .98, 40, .14)
    hot_steel(k, (CX, 7.36, H + .002), .500, .540, .120, .010, .035, .056, .98, 9, .07)
    # 7. water: the tray with scale under the rolls, a pump, a valve, two spray pipes
    k.box((.84, .56, .012), "steel", at=at(CX, 0, .003), bevel=0); [k.box((.84, .012, .055), "steel", at=at(CX, s * .286, .003), bevel=0) for s in (-1, 1)]; [k.box((.012, .56, .055), "steel", at=at(CX + s * .426, 0, .003), bevel=0) for s in (-1, 1)]
    k.rubble(lambda u, v, h: at(1.09 + .82 * u, -.27 + .54 * v, .015 + h), lambda u, v: .018 + .024 * math.sin(math.pi * v), (9, 6), (.03, .05), 6, "scale", .010, heat=.25)
    k.box((.56, .25, .050), "cast_iron", at=(.745, 3.195, 0), bevel=.008); P = Vector((.88, 3.195, .240)); mouth, eye = k.snail(P, X, .070, .050, 90, .16); k.motor((.62, P.y, P.z), X, .075, .20, .08, .192); k.rod((.785, P.y, P.z), (.872, P.y, P.z), .013, "steel", n=10, bevel=0); along(k, [(0, 0), (.022, 0), (.022, .012), (.036, .014), (.036, .042), (.022, .044), (.022, .056), (0, .056)], "cast_iron", (.762, P.y, P.z), 12); k.box((.09, .11, .10), "cast_iron", at=(P.x - .01, P.y, .045), bevel=.006)
    k.pipe([eye - X * .004, (1.068, P.y, P.z), (1.068, 3.50, P.z), (1.126, 3.755, P.z), (1.126, 3.755, .050)], .024, "copper", n=9, bend=.06); k.rod((1.126, 3.755, .014), (1.126, 3.755, .068), .036, "brass", n=10, bevel=0); k.flange(eye + X * .010, X, .024, "copper", 4)
    k.pipe([mouth - Z * .004, (mouth.x, mouth.y, .54), (.88, 3.552, .66), (.88, 3.552, 1.10), (1.080, 3.552, 1.10), (1.080, 3.72, 1.10), (1.080, 4.28, 1.10), (1.160, 4.28, 1.10)], .022, "copper", n=9, bend=.06); k.flange(mouth + Z * .010, Z, .022, "copper", 4)
    k.valve((.88, 3.552, .92), Z, .024, up=-Y, name="water_valve")
    for y, s in ((3.72, 1), (4.28, -1)):
        a = 1.080 if s > 0 else 1.150; along(k, [(0, 0)] + [(.022, q - a) for q in (a, 1.22, 1.40, 1.58, 1.76, 1.94)] + [(0, 1.94 - a)], "copper", (a, y, 1.10), 10); k.rod((1.930, y, 1.10), (1.950, y, 1.10), .027, "brass", n=10); k.rod((1.128, y, 1.10), (1.162, y, 1.10), .029, "brass", n=10)
        for i in range(6): x = 1.19 + i * .124; d = Vector((0, s * .28, -.22)).normalized(); k.rod(Vector((x, y, 1.10)) + d * .016, Vector((x, y, 1.10)) + d * .058, .011, "brass", n=8)
        for x, e in ((1.018, 1), (1.982, -1)): k.box((.085 if e > 0 else .060, .030, .014), "cast_iron", at=(x + e * (.0425 if e > 0 else .030), y, 1.066), bevel=0); k.box((.012, .070, .070), "cast_iron", at=(x + e * .006, y, 1.040), bevel=0)
    for z in (.76, 1.04): k.box((.075, .070, .020), "cast_iron", at=(.88, 3.572, z), bevel=0)
    # 8. the roller's platform: deck, steps, railing, a mesh towards the plate, two levers, the switch
    lo, hi, D = (2.24, 1.72), (2.965, 2.94), .36; k.deck(lo, hi, D); k.stairs((2.60, 1.475, 0), Y, D, .56, rail=(0, 0)); [(k.foot((x, y, 0), .11), k.beam((x, y, .045), (x, y, D - .095), .055, "O")) for x in (2.30, 2.905) for y in (1.79, 2.87)]
    k.railing([(2.935, 1.76, D), (2.935, 2.905, D), (2.62, 2.905, D)])
    for y in (1.98, 2.905): k.beam((2.272, y, D - .02), (2.272, y, 1.86), .04, "O")
    for z in (.62, 1.84): k.beam((2.272, 1.98, z), (2.272, 2.905, z), .034, "O")
    [k.rod((2.272, 1.98 + .0771 * i, .62), (2.272, 1.98 + .0771 * i, 1.84), .010, "steel", n=6, bevel=0) for i in range(1, 12)]; [k.rod((2.272, 1.98, .62 + .1525 * i), (2.272, 2.905, .62 + .1525 * i), .010, "steel", n=6, bevel=0) for i in range(1, 8)]
    k.casting([(2.50, D - .004), (2.82, D - .004), (2.82, .45), (2.76, .50), (2.56, .50), (2.50, .45)], (2.315, 0, 0), (2.615, 0, 0), "paint", up=Z)
    for i, x in enumerate((2.395, 2.545)):
        k.casting([(2.66 + r * math.cos(a), .43 + r * math.sin(a)) for r, q in ((.36, 1), (.30, -1)) for a in [math.radians(90 - q * 34 + q * 68 * j / 6) for j in range(7)]], (x - .034, 0, 0), (x - .022, 0, 0), "cast_iron", up=Z, edge=.002); [k.bar((x - .028, 2.66 + e * .05, .47), (x - .028, 2.66 + e * .165, .725), .030, .012, "cast_iron", up=X) for e in (-1, 1)]
        with k.moves(("reversing_lever", "screw_lever")[i], (x, 2.66, .43), X, motion.setting(0, (-20, 14)[i], run=(1, 0)[i]), bearing=.14): k.lever((x, 2.66, .43), (x, 2.66, 1.36), .013, "trim"); k.box((.034, .026, .030), "cast_iron", at=(x - .016, 2.66, .795), bevel=.002); k.rod((x - .024, 2.66, .815), (x - .024, 2.66, 1.215), .010, "steel", n=6, bevel=0); k.box((.020, .034, .016), "cast_iron", at=(x - .018, 2.66, 1.205), bevel=.002)
    k.switch_post((2.755, 2.80, D), -Y, "power", high=1.10, moves="main_switch", needle="load_needle", opens=30); k.hand("control desk", (2.47, 2.40, 1.36)); k.hand("switch", (2.755, 2.50, 1.46)); k.hand("water valve", (.88, 3.42, .92))
    # the wires go in steel pipes from the switch to all five motors: in the girders' channels, over the shoe rails, up the right housing
    wire = lambda *p: k.pipe(p, .012, "steel", n=6, bend=.045); f = 1.868
    wire((2.845, 2.745, 1.29), (2.845, 2.745, .215), (1.960, 2.745, .215), (1.960, 2.745, .262), (f, 2.745, .262), (f, .455, .262), (SH, .455, .262), (SH, .455, .540), (SH, .625, .540))
    wire((2.47, 2.745, .215), (2.47, 2.745, .024), (2.47, 4.585, .024), (2.47, 4.585, .800), (2.47, 4.84, .800)); wire((2.34, 4.93, .785), (2.088, 4.93, .785), (2.088, 4.93, .262), (f, 4.93, .262), (f, 7.545, .262), (SH, 7.545, .262), (SH, 7.545, .540), (SH, 7.375, .540))
    wire((2.47, 4.32, .024), (2.47, 4.32, .114), (2.276, 4.32, .114), (2.276, 4.32, 2.088), (1.54, 4.32, 2.088), (1.54, 4.030, 2.088), (1.54, 4.030, 2.352), (1.54, 3.935, 2.352)); wire((1.960, 2.745, .215), (1.900, 2.745, .215), (1.900, 3.092, .215), (1.045, 3.092, .215), (1.045, 3.092, .064), (.490, 3.092, .064), (.490, 3.195, .064), (.490, 3.195, .322), (.595, 3.195, .322))
    for x, y in ((2.845, 2.745), (2.47, 2.868)): k.rod((x, y, D - .004), (x, y, D + .016), .026, "cast_iron", n=10)
    for x, y, z in ((2.276, 4.32, .70), (2.276, 4.32, 1.25), (2.276, 4.32, 1.80)): k.box((.036, .044, .022), "cast_iron", at=(x, y, z), bevel=0)
    k.extrude([(-.080, 0), (.080, 0), (.042, .040), (-.042, .040)], (2.47, 2.90, 0), (2.47, 4.30, 0), "steel", up=Z, edge=.002); [k.bolt((2.47, 3.02 + .39 * i, .0385), Z, .012) for i in range(4)]      # a cover over the wire pipe on the floor, for the feet
    wire((2.47, 2.80, .425), (2.47, 2.868, .425), (2.47, 2.868, .225), (2.47, 2.76, .225)); k.box((.030, .075, .028), "cast_iron", at=(2.47, 4.618, .446), bevel=0); k.box((.072, .030, .028), "cast_iron", at=(2.068, 4.93, .430), bevel=0)
    k.box((.060, .030, .036), "cast_iron", at=(1.885, 2.92, .202), bevel=0); k.box((.030, .040, .032), "cast_iron", at=(.70, 3.092, .048), bevel=0); k.box((.030, .030, .036), "cast_iron", at=(1.155, 3.092, .202), bevel=0)
    for x, y, z in ((2.47, 2.745, .190), (1.960, 2.745, .190), (2.47, 4.32, 0)): k.box((.055, .055, .055), "cast_iron", at=(x, y, z), bevel=.006)
    # 9. the spare roll on two balks
    k.balk((.10, 1.24, .080), (.62, 1.24, .080), .15, .16); k.balk((.10, 2.40, .080), (.62, 2.40, .080), .15, .16); roll(Vector((.36, 1.019, .258)), Y, .07, .07)
    for y in (1.24, 2.40): [k.casting([(s * p, z) for p, z in ((.052, .158), (.150, .158), (.150, .212), (.098, .208))][::s], (.36, y + .05, 0), (.36, y - .05, 0), "timber", up=Z) for s in (-1, 1)]
    # tongs to turn the plate and a hook to pull it, each on two brackets behind the stand
    x = CX - .404; peg = lambda y, z: (k.box((.075, .026, .016), "cast_iron", at=(CX - .400, y, z - .016), bevel=0), k.box((.012, .026, .052), "cast_iron", at=(CX - .434, y, z - .016), bevel=0), k.box((.010, .050, .070), "cast_iron", at=(CX - .3655, y, z - .046), bevel=0))
    for e in (-1, 1): q = x + e * .0095; k.pipe([(q, 4.80, .430 + e * .046), (q, 4.92, .430 + e * .046), (q, 5.45, .430 + e * .016), (q, 5.56, .430), (q, 5.66, .430 - e * .040), (q, 5.76, .430 - e * .040), (q, 5.80, .430 - e * .006)], .0105, "steel", n=7, bend=.05); k.rod((q, 4.775, .430 + e * .046), (q, 4.93, .430 + e * .046), .015, "steel", n=8)
    k.rod((x - .024, 5.56, .430), (x + .024, 5.56, .430), .019, "cast_iron", n=10); peg(5.035, .3805); peg(5.615, .4035); peg(6.195, .419); peg(6.775, .419)
    k.pipe([(x, 6.06, .430), (x, 7.00, .430), (x, 7.09, .455), (x, 7.075, .530), (x, 7.01, .520)], .011, "steel", n=7, bend=.04); k.rod((x, 6.05, .352), (x, 6.05, .508), .018, "timber", n=9)
    # 10. for people
    k.nameplate((HL, CY - .400, 1.42)); k.gauge(at(CX, -.372, 1.875), -Y, .115); k.gauge(at(CX, .372, 1.875), Y, .115)
    k.collide((0, 0, 0), (3, 8, 1.9)); k.collide((.60, 3.36, 1.9), (2.40, 4.42, 2.95))
    return k
