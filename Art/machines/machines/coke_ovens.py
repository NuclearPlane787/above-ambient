"""Coke ovens, 6 x 4 x 4 m; flue and lift reach to 4.95 m. Five narrow chambers side by side bake coal without air until only carbon is left; gas burns in the walls between them.
Coal comes in at the back right, the lift tips it into the car on the roof. The car runs on rails to an oven and drops its load through two holes, which iron lids close again. It gets its current from the copper bar beside its rail.
For a day the coal gives off gas: it rises by a bent pipe on each oven into the riveted main along the back, goes down at the left and out. A branch with a valve takes some of it along the back wall to six cocks: that is the fire in the walls. Its smoke leaves by the flue.
Every chamber has an iron door at both ends, held by two cross bars in hooks and pressed on by screws; light shows along their edges. The small door at the top is for the rod that levels the coal. Steel beams between the doors, tied over the roof by rods, keep the brickwork together.
The third oven is being emptied. Its front door hangs on the hoist, its back door on the ram's own jib. The ram, a beam with a rack that a motor drives by a belt and a pinion, stands on rails behind the ovens and pushes the glowing cake out in front.
The cake breaks and slides down the wharf, a floor of iron plates. Water from the pipe overhead quenches it; the valve is at the right, where a person stands, beside the switch, the plate and the dial with the heat of the walls.
At the foot of the wharf five gates with levers hold the coke back; slanting cheeks at its ends lead it past the guards of the belt. An open gate lets it onto the belt, which carries it to the left and over a short chute onto the rollers of the port."""
CELLS, FAMILY = (6, 4, 4), "heat"
import math
from mathutils import Matrix, Vector
from kit import motion

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
OVENS, STAYS, OPEN = [.95 + .85 * i for i in range(5)], [.525 + .85 * i for i in range(6)], 2      # the middle of each oven; the beams between them; the oven that is being emptied
L, R, F, B, TOP = .30, 5.70, 1.08, 2.95, 2.95                                                       # the block: left, right, front, back, its roof
S, T = 1.10, 2.71                                                                                   # sill and top of the doors
TILT = math.atan(.53); LONG = .59 / math.cos(TILT)                                                   # the wharf: its slope and length
def wharf(x, s, h=0.0): return Vector((x, .33 + s * math.cos(TILT) - h * math.sin(TILT), .76 + s * math.sin(TILT) + h * math.cos(TILT)))      # s metres up from its foot, h above it

def lump(k, at, q, hot=-.2, **o):
    """One lump of coke, rough and angular: the same kind in the oven, on the wharf, on the belt and at the port. Black, unless hot says how it glows."""
    r = k.dice("coke", at, q).uniform; k.ember(at, (q * r(.95, 1.35), q * r(.75, 1.0), q * r(.65, .95)), hot, "scale", broken=True, **{"frost": 1, "soot": .2, **o})

def pour(k, name, spot, rise, area, size, grid, hot=None, gap=.58, crust=1.0):
    """Coke as it falls: large and small lumps without any order, in a heap that runs out unevenly. spot(a, b, h): a place, h above the floor; rise(a, b): how high the heap is there, below 0 outside it; area: a from, to, b from, to; hot: how hot the brightest are at a place; crust: how fast they darken where they stand out."""
    r = k.dice(name).uniform; a0, a1, b0, b1 = area; up = (spot(a0, b0, 1) - spot(a0, b0, 0)).normalized(); lie, H, P = [], [], []; n, m = grid; bed = lambda a, b: max(-.02, rise(a, b) - size * .42); lie_on = up.to_track_quat("Z", "Y").to_matrix()
    for i in range(2000):                                                                                # the large ones first, then smaller ones in the gaps
        q = size * (1.5 - .95 * i / 2000) * r(.9, 1.1); a, b = r(a0 + q * .32, a1 - q * .32), r(b0 + q * .25, b1 - q * .25); h = rise(a, b)
        if h < (-.03 if i > 1300 and r(0, 1) < .12 else 0) or any(math.hypot(a - c, b - d) < gap * (q + e) / 2 for c, d, e in lie): continue
        lie.append((a, b, q)); c = spot(a, b, max(0, bed(a, b)) + q * r(.22, .34)); way = lie_on @ Matrix.Rotation(r(0, math.tau), 3, "Z") @ Matrix.Rotation(r(-.6, .6), 3, "X")
        if not hot: lump(k, c, q, turn=way); continue
        e, t = hot(c) * r(.88, 1), r(0, 1); t = crust * (13 if t < .35 else 7 if t < .7 else 3) * .08 / size; lump(k, c, q, lambda p: max(.24, e - t * max(0, (p - c).dot(up) + size * .07)), turn=way)
    for i in range(n + 1):                                                                               # what shows between them; at its rim it dips into the floor
        for j in range(m + 1): a, b = a0 + (a1 - a0) * i / n, b0 + (b1 - b0) * j / m; H.append(max(-.02, bed(a, b) + r(-.18, .12) * size) if 0 < i < n and 0 < j < m else -.02); P.append(spot(a, b, H[-1]))
    F = [[c, c + m + 1, c + m + 2, c + 1] for i in range(n) for j in range(m) for c in [i * (m + 1) + j] if max(H[c], H[c + 1], H[c + m + 1], H[c + m + 2]) > 0]; flip = (P[m + 1] - P[0]).cross(P[1] - P[0]).dot(up) < 0
    k.add(P, [f[::-1] for f in F] if flip else F, "scale", heat=(lambda p: max(.3, min(.66, hot(p) * 1.35 - .33)) * r(.88, 1)) if hot else .2, soot=.6, tone=.2, loose=True, back=False)

def course(k, path, cuts, z0, top, deep=.20, b=.012, **q):
    """Dressed stones along a path of places (x, y), their outside to the right of that way, so that a stone can go round a corner. cuts: where along it their joints are; top(x, y): how high the course reaches there."""
    P = [Vector((*p, 0)) for p in path]; D = [(e - a).normalized() for a, e in zip(P, P[1:])]; N = [Z.cross(d) for d in D]; at = [0]
    for a, e in zip(P, P[1:]): at.append(at[-1] + (e - a).length)
    def spot(s, o): i = max(j for j in range(len(D)) if j == 0 or at[j] <= s); return P[i] + D[i] * (s - at[i]) + N[i] * o
    def turns(s0, s1, o): return [P[i] + (N[i - 1] + N[i]) / (1 + N[i - 1].dot(N[i])) * o for i in range(1, len(D)) if s0 < at[i] < s1]
    for s0, s1 in zip([c + .003 for c in cuts], [c - .003 for c in cuts[1:]]):
        def outline(d): e = .4 * d; return [spot(s0 + d, b + e), spot(s0 + b + e, d), *turns(s0, s1, d), spot(s1 - b - e, d), spot(s1 - d, b + e), spot(s1 - d, deep), *turns(s0, s1, deep)[::-1], spot(s0 + d, deep)]
        k.loft([[Vector((p.x, p.y, (top(p.x, p.y) if up else z0) + dz)) for p in outline(d)] for d, up, dz in ((b, 0, 0), (0, 0, b), (0, 1, -b), (b, 1, 0))], "stone", smooth=False, **q)

def leak(k):
    """The joint round a closed door. Fire finds its way out here and there, bright in one place, a dull red in the next, nowhere the same."""
    r = k.dice("leak", k.frame.translation).uniform; n, m, w, lo, hi = 11, 3, .2025, S + .004, T - .006; P, hs = [], []
    ring = [(-w, lo + (hi - lo) * i / n) for i in range(n)] + [(-w + 2 * w * i / m, hi) for i in range(m)] + [(w, hi - (hi - lo) * i / n) for i in range(n)] + [(w - 2 * w * i / m, lo) for i in range(m)]; c = len(ring)
    for j, (x, z) in enumerate(ring):
        o = Vector((-1 if j in (0, *range(1, n + 1)) else 1 if n + m <= j <= 2 * n + m else 0, 1 if n <= j <= n + m else -1 if j >= 2 * n + m or j == 0 else 0)); e = r(0, 1); h = r(.30, .40) if e < .28 else r(.52, .68) if e < .55 else r(.78, .95); q = r(-.005, .005)
        for f, g in ((.0125, .5), (q, 1), (-.0125, .5)): P.append((x + o.x * f, -.0625, z + o.y * f)); hs.append(h * g)
    each = iter(hs); k.add(P, [[3 * j + e, 3 * j + e + 1, 3 * i + e + 1, 3 * i + e] for j in range(c) for i in [(j + 1) % c] for e in (0, 1)], "dark", heat=lambda p: next(each), frost=0, loose=True, back=False)

def frame(k, shut=True):
    """What stays on the wall round an oven's mouth. Made where x is across, -y towards whoever stands before it, y 0 the face of the wall; so is the leaf."""
    for s in (-1, 1):
        k.box((.085, .10, T - S + .15), "cast_iron", at=(s * .2545, -.022, S - .06), bevel=.007, heat=.32, frost=.7); [k.bolt((s * .274, -.071, z), -Y, .012) for z in (S + .82, T - .10)]
        for z in (1.50, 2.14): k.extrude([(-.176, -.046), (-.07, -.046), (-.07, -.028), (-.160, -.028), (-.160, .016), (-.176, .016)], (s * .2545 - .017, 0, z), (s * .2545 + .017, 0, z), "cast_iron", up=Z, edge=0)      # hooks for the cross bars
    k.box((.426, .10, .085), "cast_iron", at=(0, -.019, T), bevel=.007, heat=.33, frost=.7, soot=.35); k.box((.426, .15, .05), "steel", at=(0, -.045, S - .05), bevel=.005, heat=.30, frost=.5)
    if shut: k.box((.44, .012, T - S + .02), "dark", at=(0, -.054, S - .01), bevel=0, frost=0); leak(k)

def leaf(k, off=False):
    """An oven door: cast plate with ribs, levelling door, two bars with their screws, an eye to lift it by. off: it hangs free, so its brick lining shows."""
    q = dict(heat=.27, frost=.8)          # hot, but behind its brick lining it does not glow
    k.casting([(-.193, S + .017), (.193, S + .017), (.193, T - .017), (-.193, T - .017)], (0, -.064, 0), (0, -.094, 0), "cast_iron", up=Z, edge=.004, flange=.030, web=.5, **q)
    for x in (-.085, .085): k.box((.020, .032, 1.27), "cast_iron", at=(x, -.100, S + .055), bevel=0, **q)
    for z in (S + .05, S + .24, S + .56, S + .80, S + 1.18, S + 1.32): k.box((.336, .024, .022), "cast_iron", at=(0, -.096, z), bevel=0, **q)
    k.box((.23, .034, .180), "cast_iron", at=(0, -.104, T - .245), bevel=.005, **q); k.box((.165, .016, .125), "steel", at=(0, -.126, T - .217), bevel=.004, heat=.28)
    k.rod((-.098, -.128, T - .235), (-.098, -.128, T - .075), .010, "steel", n=8, bevel=0); k.rod((.050, -.132, T - .155), (.050, -.170, T - .155), .009, "steel", n=6, bevel=0)
    for z in (1.50, 2.14):
        k.box((.13, .05, .11), "cast_iron", at=(0, -.108, z - .055), bevel=.006, **q); k.bar((-.310, -.150, z), (.310, -.150, z), .050, .018, "steel", up=-Y)
        k.rod((0, -.12, z), (0, -.198, z), .015, "steel", n=8, bevel=0); k.rod((0, -.158, z), (0, -.174, z), .027, "steel", n=6, bevel=0); k.box((.11, .014, .016), "steel", at=(0, -.189, z - .008), bevel=0)
    [k.box((.018, .018, .115), "steel", at=(x, -.088, T - .055), bevel=0) for x in (-.042, .042)]; k.box((.102, .020, .022), "steel", at=(0, -.088, T + .042), bevel=.004)
    if off:
        for i in range(8): h = (T - S - .06) / 8; e = k.dice("lining of a door", i).uniform(-.05, .05); k.box((.366, .114, h - .004), "firebrick", at=(0, -.012, S + .03 + h * i), bevel=.009, heat=lambda p: .45 + e - .09 * abs(p.z - 1.9), soot=.3)

def disc(k, at, axis, r, mat="cast_iron", bolts=4):
    """A flange with fewer triangles than the kit's: there are many here."""
    with k.face(at, axis): k.lathe([(0, -.013), (r * 1.7, -.013), (r * 1.7, .013), (0, .013)], mat, n=14, cap=False); [k.bolt((r * 1.36 * math.cos(a), r * 1.36 * math.sin(a), .013), Z, .011) for a in [(i + .5) * math.tau / bolts for i in range(bolts)]]

def wall(k, a, b, z0, z1, **q): k.brick_wall((*a, z0), (*b, z0), z1 - z0, .12, .18, .38, **q)

def build(k):
    x3 = OVENS[OPEN]; rows = lambda n, a, b: [a + (b - a) * i / (n - 1) for i in range(n)]
    near = lambda p: min(math.hypot(max(0, abs(p.x - x) - .24), max(0, S - p.z, p.z - T)) for x in OVENS); warm = lambda p: max(.12, .28 - .5 * near(p)); soot = lambda p: max(0, .35 - 1.2 * near(p)) if p.z > 2.5 else 0
    # 1. the block: brick piers between the ovens, stone corners, a course of long stones over the doors, a paved roof
    for y, way in ((F, 1), (B, -1)):
        for i, (a, b) in enumerate(zip([L + .13] + [x + .288 for x in OVENS], [x - .288 for x in OVENS] + [R - .13])): wall(k, *(((a, y), (b, y)) if way > 0 else ((b, y), (a, y))), 0 if i in (0, 5) and way > 0 else 1.0, 2.80, heat=warm, soot=soot)
    wall(k, (R - .13, B), (L + .13, B), 0, 1.0, heat=.12); wall(k, (R, F + .13), (R, B - .13), 0, 2.80, heat=.12); wall(k, (L, B - .13), (L, F + .13), 0, 2.80, heat=.12)
    for x, sx in ((L, -1), (R, 1)):
        for y, sy in ((F, -1), (B, 1)):
            for i, (z0, z1) in enumerate(((0, .30), (.30, .70), (.70, 1.10), (1.10, 1.50), (1.50, 1.90), (1.90, 2.30), (2.30, 2.811))): w, d = ((.34, .22), (.22, .34))[i % 2]; k.box((w, d, z1 - z0 - .005), "stone", at=(x - sx * (w / 2 - .014), y - sy * (d / 2 - .014), z0), bevel=.012, heat=.1)      # their joints lie half way between those of the bricks
    for i in range(9):
        w = (R - L + .024) / 9; [k.box((w - .006, .26, .15), "stone", at=(L - .012 + w * (i + .5), y, 2.80), bevel=.012, heat=.14, soot=.15) for y in (F + .118, B - .118)]
    for i in range(3): w = (B - F - .496) / 3; [k.box((.26, w - .006, .15), "stone", at=(x, F + .248 + w * (i + .5), 2.80), bevel=.012, heat=.12) for x in (L + .118, R - .118)]
    for i in range(11):
        for j in range(4): w, d = 4.90 / 11, 1.374 / 4; k.box((w - .008, d - .008, .06), "firebrick", at=(.55 + w * (i + .5), 1.328 + d * (j + .5), 2.884), bevel=.008, heat=.18, soot=.25)
    for y in (F + .040, B - .040): [k.box((.29, .020, 1.79), "mortar", at=(x, y, 1.0), bevel=0, tone=.4) for x in STAYS[1:5]]      # behind the piers: no light gets through their joints
    k.box((4.92, 1.40, .10), "mortar", at=(3, 2.015, 2.81), bevel=0, tone=.4)
    for a, b in ((L + .11, x3 - .27), (x3 + .27, R - .11)): k.box((b - a, B - F - .25, 2.78), "dark", at=((a + b) / 2, (B + F) / 2, .01), bevel=0)      # nobody looks through it
    # 2. the open chamber: glowing brick all round, in it the cake, behind that the ram
    deep = lambda p: .62 + .30 * min(1, max(0, min(p.y - F, B - p.y)) / .35) if abs(p.x - x3) < .235 and S - .01 < p.z < T + .01 else 0; lit = k.dice("lining").uniform
    for s in (-1, 1): k.box((.05, B - F - .02, T - S + .06), "firebrick", at=(x3 + s * .236, (B + F) / 2, S - .02), bevel=0, heat=deep, frost=.7)
    k.box((.46, B - F - .02, .05), "firebrick", at=(x3, (B + F) / 2, T - .004), bevel=0, heat=deep, frost=.7); k.box((.46, B - F - .02, .05), "firebrick", at=(x3, (B + F) / 2, S - .052), bevel=0, heat=deep, frost=.7)
    for x in (x3 - .276, x3 + .276): [k.box((.036, .19, 1.72), "mortar", at=(x, y, S - .05), bevel=0, tone=.4) for y in (F + .127, B - .127)]      # closes the gap between lining and piers
    for i in range(48): e = lit(.80, 1.0); k.box((.018, .168, .196), "firebrick", at=(x3 + (-1) ** i * .204, 2.505 + .173 * (i // 2 % 3), S + .003 + .2 * (i // 6)), bevel=0, heat=lambda p: deep(p) * e, frost=.7)      # its bricks, where one looks in from behind
    k.box((.40, 1.29, 1.42), "scale", at=(x3, 1.715, S + .005), bevel=0, heat=.70); k.box((.40, .30, .16), "scale", at=(x3, 1.75, 2.52), bevel=0, heat=.80)
    pour(k, "cake", lambda a, b, h: Vector((x3 + a, 1.058 - h, S + .006 + b)), lambda a, b: .078 + .024 * math.sin(5 * b + 1) * math.cos(8 * a + 2) + .016 * math.sin(14 * b + 19 * a) + .05 * max(0, 1 - b / .45) if b < 1.44 + .05 * math.sin(16 * a + 1) else -1, (-.212, .212, 0, 1.52), .080, (5, 13), lambda p: .74, .53, .42)
    # 3. the frames and doors, front and back
    for i, x in enumerate(OVENS):
        for y, turn in ((F, 0), (B, 180)):
            with k.place((x, y, 0), turn):
                frame(k, i != OPEN); k.box((.62, .13, .055), "cast_iron", at=(0, -.058, S - .105), bevel=.006, heat=.25) if turn else None
                if i != OPEN: leaf(k)
    # 4. steel beams between the ovens, tied over the roof by rods with nuts
    for i, x in enumerate(STAYS):
        k.beam((x, 1.006, 1.10), (x, 1.006, 3.56), .12, "I", "paint", wide=.10, up=Y); k.box((.15, .15, .030), "cast_iron", at=(x, 1.002, 1.078), bevel=.005); k.beam((x, 3.024, .045), (x, 3.024, 3.05), .12, "I", "paint", wide=.10, up=Y); k.foot((x, 3.036, 0), .16)
        k.rod((x, .915, 2.968), (x, 3.115, 2.968), .014, "steel", n=8, bevel=0)
        for y, e in ((.946, -1), (3.084, 1)): k.box((.085, .012, .085), "cast_iron", at=(x, y + e * .005, 2.925), bevel=.003); k.bolt((x, y + e * .010, 2.968), (0, e, 0), .020)
    for x, e in ((L, -1), (R, 1)):                                                                   # and along it, from end to end
        for y in (1.36, 2.62):
            for z in (.95, 2.55): k.rod((x - e * .02, y, z), (x + e * .022, y, z), .085, "cast_iron", n=14, bevel=.006); k.bolt((x + e * .022, y, z), (e, 0, 0), .024)
    # 5. the wharf: a ledge of dressed stones along the wall that carries the beams too, before it a bench of the same stones with iron plates, straps over their joints; cheeks lead the coke of the outer ovens past the belt's guards
    k.box((3.60, .19, 1.040), "mortar", at=(2.65, 1.0, 0), bevel=0, heat=.12); [k.box((w, .20, z1 - z0 - .006), "stone", at=(.44 + w / 2, 1.0, z0), bevel=.012, heat=.12, soot=.1) for z0, z1, w in ((0, .37, .52), (.37, .71, .66), (.71, 1.051, .52))]
    [k.box((w, .20, z1 - z0 - .006), "stone", at=(4.86 - w / 2, 1.0, z0), bevel=.012, heat=.12, soot=.1) for z0, z1, w in ((0, .37, .52), (.37, .71, .66), (.71, 1.051, .52))]; k.box((4.44, .17, .07), "cast_iron", at=(2.65, 1.008, 1.012), bevel=.008, heat=.25)
    x0, x1, x2, xe = .68, 1.09, 4.585, 4.78; lie = Matrix.Rotation(TILT, 3, "X"); hot = lambda p: max(.12, .30 - .5 * max(0, abs(p.x - x3) - .3)); q = [(.93, 0), (.93, 1.032), (.477, .803), (.477, 0)]      # its ends: at the ledge from x0 to xe, at its foot from x1 to x2
    k.add([(x + d * (.93 - y) / .47, y, z) for x, d in ((x0 + .040, x1 - x0), (xe - .036, x2 - xe)) for y, z in q], [[0, 1, 2, 3], [7, 6, 5, 4]] + [[i, 4 + i, 4 + (i + 1) % 4, (i + 1) % 4] for i in range(4)], "mortar", heat=.12)
    foot = [(x0 + .012, .93), (x1 + .012, .46), (x2 - .012, .46), (xe - .012, .93)]; under = lambda x, y: .797 + max(0, y - .46) * .506
    course(k, foot, (0, .34, 1.02, 1.59, 2.16, 2.73, 3.30, 3.86, 4.35, 4.604), 0, lambda x, y: .394, heat=.12, soot=.2); course(k, foot, (0, .19, .50, 1.30, 1.87, 2.44, 3.01, 3.58, 4.24, 4.604), .40, under, heat=.12, soot=.2)
    with k.place(wharf(0, 0), rot=lie):                                                                  # here x runs along it, y up its slope, z off its plates
        for i in range(10):
            w = (xe - x0) / 10; a, b = x0 + w * i + .002, x0 + w * (i + 1) - .002
            k.extrude([(x1 - .004, .004), (b, .004), (b, LONG - .004), (a, LONG - .004)] if not i else [(a, .004), (min(b, x2), .004), (b, LONG - .004), (a, LONG - .004)], (0, 0, -.016), (0, 0, 0), "steel", up=Y, edge=0, heat=hot, soot=.12)
        for x in STAYS[1:5]: k.box((.055, LONG - .03, .012), "cast_iron", at=(x, LONG / 2, -.001), bevel=0); [k.bolt((x, s, .011), Z, .012) for s in (.14, .34, .54)]
        for a, b in ((x1, x0), (x2, xe)): e = Vector((b - a, LONG, 0)).normalized(); p, q = Vector((a, 0, 0)) + e * .012, Vector((b, LONG, 0)) - e * .02; k.bar(p + Z * .045, q + Z * .045, .13, .014, "paint", up=e.cross(Z)); g = e.cross(Z) * (.026 if a == x1 else -.026); k.bar(p + g + Z * .003, q + g + Z * .003, .045, .010, "paint", up=Z, edge=0); [k.bolt(p.lerp(q, t) + g + Z * .007, Z, .012) for t in (.12, .5, .88)]
    # 6. coke on it: a glowing heap that breaks out of the open oven, black where it has been quenched
    def tongue(a, b):
        v = min(1, max(0, (LONG + .12 - b) / .70)); side = a - x3 - .03 * math.sin(7 * b); w = (.19 + .22 * v ** .8) * (1 + .13 * math.sin(13 * b + (1.2 if side > 0 else 2.6)) + .06 * math.sin(31 * b)); return (.18 - .08 * v) * (1 - abs(side / w) ** 2.2)
    def mound(x, s, rx, rs, high, way):
        def rise(a, b): u, v = (a - x) / rx, (b - s) / rs; t = math.atan2(v, u); return high * (1 - (math.hypot(u, v) / (1 + .17 * math.sin(2 * t + way) + .12 * math.sin(3 * t + 2 * way) + .07 * math.sin(5 * t))) ** 1.5)
        return rise
    pour(k, "glowing", lambda a, b, h: wharf(a, b, h) if b < LONG else Vector((a, .92 + b - LONG, 1.085 + h)), tongue, (x3 - .45, x3 + .47, .085, LONG + .11), .082, (9, 8), lambda p: .76 - .50 * max(0, .92 - p.y) - .30 * max(0, abs(p.x - x3) - .18), .56, .8)
    big = mound(3.47, .27, .33, .34, .16, .6); pour(k, "quenched", wharf, lambda a, b: big(a, b) * min(1, .25 + 5 * (b - .085)), (3.10, 3.90, .085, LONG - .02), .082, (8, 6)); pour(k, "rest", wharf, mound(4.20, .17, .21, .17, .085, 2.2), (3.965, 4.52, .085, .46), .074, (6, 4))
    # 7. gates at its foot, each with a lever; one is open
    for i in range(5):
        a, b = max(x1 + .04, STAYS[i] + .03), min(x2 - .045, STAYS[i + 1] - .03); up = .040; c = wharf(0, up, .016); lean = 76 if i == 3 else 26; grip = b - (.06 if i == 0 else .10)
        with k.place((0, c.y, c.z), rot=Matrix.Rotation(math.radians(lean), 3, "X")):
            k.box((b - a - .06, .012, .088), "cast_iron", at=((a + b) / 2, 0, .004), bevel=.003); k.rod((a, 0, 0), (b, 0, 0), .012, "steel", n=8, bevel=0); k.lever((grip, 0, 0), (grip, 0, .275), .011)
        for x in (a + .012, b - .012): k.box((.030, .046, .040), "cast_iron", at=wharf(x, up, -.0045), rot=lie, bevel=0)
    over = k.dice("open gate").uniform
    for i in range(9): x = 3.25 + .066 * i + over(-.02, .02); q = over(.055, .09); lump(k, (x, over(.275, .345), .800 + q * .22), q)
    # 8. the belt at its foot, on drums; the left one is driven from a motor behind the port
    yb, zb, r = .20, .641, .070; tail = 4.77; a, b = Vector((.96, yb, zb)), Vector((tail, yb, zb)); n = 54.6
    k.belt_drive(a, r, b, r, -Y, .24, turns=n)
    for y, h in ((.046, .135), (.352, .10)): k.bar((.885, y, .634 + h / 2), (tail + .10, y, .634 + h / 2), h, .012, "paint", up=Y)
    k.bar((.885, .046, .777), (tail + .10, .046, .777), .034, .016, "trim", up=Z); k.bar((.885, .057, .640), (tail + .10, .057, .640), .030, .010, "paint", up=Z); k.bar((.885, .341, .640), (tail + .10, .341, .640), .030, .010, "paint", up=Z)
    for x in (1.30, 2.13, 2.98, 3.83, 4.52):
        for y in (.058, .350): k.beam((x, y, .045), (x, y, .650), .046, "L", "paint", up=X if y > .2 else -X, edge=0); k.foot((x, y, 0), .105)
        k.box((.010, .30, .036), "paint", at=(x + .012, .204, .16), bevel=0)
    for i in range(8): x = 1.42 + .41 * i; k.rod((x, .050, zb + r - .024), (x, .348, zb + r - .024), .024, "steel", n=10, bevel=0)
    for x in (1.95, 3.40): k.rod((x, .050, zb - r - .032), (x, .348, zb - r - .032), .022, "steel", n=10, bevel=0); [k.box((.034, .012, .10), "paint", at=(x, y, .545), bevel=0) for y in (.046, .352)]
    with k.moves("belt_head", a, -Y, motion.turn(n)):
        with k.face(a, -Y): k.lathe([(0, -.118), (r - .001, -.118), (r - .001, .118), (0, .118)], "cast_iron", n=20, cap=False)
        k.rod((.96, .012, zb), (.96, .445, zb), .016, "steel", n=10, bevel=0); k.pulley((.96, .412, zb), -Y, .10, .048)
    with k.moves("belt_tail", b, -Y, motion.turn(n)):
        with k.face(b, -Y): k.lathe([(0, -.118), (r - .001, -.118), (r - .001, .118), (0, .118)], "cast_iron", n=20, cap=False)
        k.rod((tail, .012, zb), (tail, .386, zb), .016, "steel", n=10, bevel=0)
    for x in (.96, tail):
        for y, e in ((.034, -1), (.364, 1)): k.box((.12, .024, .085), "cast_iron", at=(x, y, zb - .042), bevel=.005); [k.bolt((x + s * .045, y + e * .012, zb), (0, e, 0), .011) for s in (-1, 1)]
    for y in (.024, .374): k.rod((tail + .05, y, zb), (tail + .16, y, zb), .008, "steel", n=6, bevel=0); k.bolt((tail + .135, y, zb), X, .013)      # screws that keep the belt tight
    with k.moves("motor_wheel", (.36, .412, .235), -Y, motion.turn(2 * n)): k.pulley((.36, .412, .235), -Y, .05, .048); k.rod((.36, .44, .235), (.36, .385, .235), .017, "steel", n=10, bevel=0)
    k.motor((.36, .64, .235), -Y, .11, .28, .075, .145); k.box((.30, .30, .09), "cast_iron", at=(.36, .665, 0), bevel=.012); k.belt_drive((.96, .412, zb), .10, (.36, .412, .235), .05, -Y, .040, turns=n)
    # coke along both sides of the belt comes again every .25 m, that on its middle every .20 m: so far the guards at both ends hide it while it starts anew. Both run at the same speed, and together they look the same only after a whole metre. No lump stands out
    for name, p, times, lanes, high in (("coke_on_belt", .25, 15, ((.122, 0), (.278, .5)), 0), ("coke_between", .20, 19, ((.200, .25),), .012)):
        luck = k.dice(name).uniform; lumps = [(p * (i + e + .5) / 3 + luck(-.011, .011), y + luck(-.013, .013), luck(.062, .080), Matrix.Rotation(luck(0, math.tau), 3, "Z") @ Matrix.Rotation(luck(-.35, .35), 3, "X")) for y, e in lanes for i in range(3)]
        with k.moves(name, (4.6, yb, .76), -X, motion.loop(p, round(24 / p)), mates=("coke_on_belt", "coke_between")):
            for i in range(times):
                with k.place((1.10 + p * i, 0, 0)): [lump(k, (x, y, zb + r + .011 + q * .24 + high), q, tone=.5, turn=m) for x, y, q, m in lumps if 1.10 + p * i + x < 4.83]      # the last ones stay inside the guard at the tail
    for xs, name in (([(1.078, .912), (.985, .925), (.90, .900), (.850, .830)], "head"), ([(tail + .13, .765), (tail + .13, .885), (tail + .07, .915), (tail - .15, .915)], "tail")):      # sheet guards over both ends
        k.extrude([(-x, z) for x, z in xs] + [(-x + (-.010 if x < .95 else .010 if x > 4.8 else 0), z - .010) for x, z in xs[::-1]], (0, .034, 0), (0, .364, 0), "paint", up=Z, edge=0)
        for y in (.047, .351): P = [(x, z - .004) for x, z in xs] + ([(.850, .765), (1.078, .765)] if name == "head" else [(tail - .15, .765)]); k.extrude([(-x, z) for x, z in P], (0, y - .005, 0), (0, y + .005, 0), "paint", up=Z, edge=0); k.bolts((P[0][0] - .04, y, .84), (P[0][0] - .16, y, .84), 2, (0, -1 if y < .2 else 1, 0), .010) if name == "head" else None
    k.chute((.880, yb, .668), (.795, yb, .603), .26, .06); [(k.extrude([(-.900, .640), (-.800, .612), (-.800, .668), (-.900, .738)][::-1], (0, y - .006, 0), (0, y + .006, 0), "paint", up=Z, edge=0), k.rod((.826, y - e * .006, .645), (.826, y + e * .030, .645), .012, "steel", n=8, bevel=0), k.bolt((.826, y - e * .005, .645), (0, -e, 0), .012)) for y, e in ((.046, 1), (.352, -1))]; k.item_port("-y", 0, "coke", "out", deep=.34, arrow=-1, fine=True); k.box((.62, .012, .13), "paint", at=(.5, .345, .47), bevel=.003)
    dice = k.dice("port").uniform
    for x, y in ((.862, .13), (.858, .22), (.865, .29), (.825, .175), (.83, .26), (.77, .11), (.76, .20), (.765, .285), (.69, .14), (.68, .245), (.60, .18), (.61, .29), (.60, .08), (.51, .23), (.50, .12), (.41, .17), (.42, .285), (.32, .22), (.30, .09), (.71, .055)): q = dice(.058, .092); lump(k, (x, y, (.603 + (x - .795) * .765 if x > .80 else .493) + q * .27), q)
    # 9. overhead: brackets, the rail of the door hoist with the door on it, the quench pipe with its nozzles
    for i, x in enumerate(STAYS): k.beam((x, .950, 3.262), (x, .555, 3.262), .08, "T", "paint", up=-Z); k.bar((x, .952, 3.52), (x, .60, 3.30), .034, .012, "steel", up=X); k.box((.10, .014, .17), "paint", at=(x, .940, 3.20), bevel=.003); [k.bolt((x + s * .032, .933, z), -Y, .011) for s in (-1, 1) for z in (3.225, 3.345)]
    ry, xd, yd = .725, 3.20, .80; xh = xd + .037; k.beam((.40, ry, 3.161), (4.90, ry, 3.161), .12, "I", "paint", wide=.09); [k.box((.02, .11, .15), "cast_iron", at=(x, ry, 3.085), bevel=.004) for x in (.405, 4.895)]
    for e in (-1, 1): k.box((.22, .012, .20), "cast_iron", at=(xh, ry + e * .062, 2.945), bevel=.003); [k.rod((xh + s * .065, ry + e * .012, 3.124), (xh + s * .065, ry + e * .078, 3.124), .021, "steel", n=12, bevel=0) for s in (-1, 1)]
    k.rod((xh - .13, ry, 2.985), (xh + .32, ry, 2.985), .055, "paint", n=14); k.rod((xh + .24, ry - .105, 2.985), (xh + .24, ry - .03, 2.985), .020, "steel", n=10, bevel=0); k.chain([(xh, ry - .003, 2.94), (xh, ry - .003, T + .14)], .075, .009, "cast_iron")
    with k.place((xd, yd, .09), 25): leaf(k, off=True)                                                   # it hangs free, so it turns a little and shows its brick lining
    c, xw = ry - .084, xh + .24; k.lathe([(0, -.022), (.084, -.022), (.084, -.014), (.066, -.005), (.066, .005), (.084, .014), (.084, .022), (0, .022)], "trim", at=(xw, c, 2.985), rot=Matrix.Rotation(math.pi / 2, 3, "X"), n=18, cap=False, smooth=False)
    k.rope([(xw + .073 * math.cos(t), c, 2.985 + .073 * math.sin(t)) for t in rows(7, 0, math.pi)] + [(xw - .068, c, 2.2)] + [(xw - .062 * math.cos(t), c, 1.56 - .075 * math.sin(t)) for t in rows(9, 0, math.pi)] + [(xw + .068, c, 2.2), (xw + .073, c, 2.985)], .007, "cast_iron")      # an endless wire rope: a person pulls it, the hoist winds the chain
    k.pipe([(.60, .60, 3.10), (4.98, .60, 3.10), (4.98, 1.03, 3.10), (4.98, 1.03, .02)], .026, "copper", n=10, bend=.10); k.box((.17, .15, .055), "concrete", at=(4.98, 1.015, 0), bevel=.010); k.flange((4.98, 1.03, .066), Z, .030, "cast_iron"); k.flange((.605, .60, 3.10), X, .026, "cast_iron")
    for x in STAYS: k.box((.030, .012, .12), "steel", at=(x, .60, 3.115), bevel=0)
    for i in range(14): x = .85 + .29 * i; k.lathe([(0, 0), (.010, 0), (.010, -.040), (.026, -.066), (0, -.060)], "brass", at=(x, .60, 3.082), n=8, cap=False)
    k.valve((4.98, 1.03, 1.22), Z, .030, -Y, name="water_valve"); [k.box((.09, .07, .030), "cast_iron", at=(4.98, 1.052, z), bevel=.004) for z in (.62, 1.95, 2.65)]; k.hand("water valve", (4.98, .85, 1.22))
    # 10. where a person stands: plate, dial, switch
    k.plate((5.26, F + .008, 1.52), -Y, .30, .50, .026, "paint"); k.nameplate((5.26, F - .017, 1.385)); k.gauge((5.26, F - .036, 1.62), -Y, .078, name="oven_heat"); k.pipe([(5.26, F - .030, 1.68), (5.26, F - .030, 1.88), (5.26, F + .02, 1.88)], .008, "copper", n=8, bend=.05); k.rod((5.26, F - .012, 1.88), (5.26, F + .01, 1.88), .020, "brass", n=10)
    k.switch_post((5.56, F - .010, 1.50), post=False, moves="main_switch", needle="load_needle", opens=30); k.hand("switch", (5.56, .85, 1.40)); k.hand("coke gates", (3.7, .10, 1.0))
    # 11. the roof: holes with lids, rails on chairs, the bar with the current for the car
    for x in OVENS:
        for y in (1.63, 2.13): k.lathe([(.095, 2.94), (.150, 2.94), (.150, 2.962), (.135, 2.978), (.095, 2.978)], "cast_iron", at=(x, y, 0), n=14, closed=True, heat=.3); k.lathe([(0, 2.95), (.092, 2.95), (.092, 2.986), (.070, 2.996), (0, 3.0)], "cast_iron", at=(x, y, 0), n=14, cap=False, heat=.33, frost=.6); k.box((.09, .014, .026), "steel", at=(x, y, 2.994), bevel=0)
    for y in (1.46, 2.30): k.beam((.72, y, 3.022), (5.52, y, 3.022), .074, "I", "steel", wide=.045); [k.box((.16, .10, .037), "cast_iron", at=(x + .16, y, 2.949), bevel=.004) for x in STAYS]; [k.box((.05, .09, .15), "paint", at=(x, y, 2.949), bevel=.008) for x in (.728, 5.545)]
    k.bar((2.30, 1.27, 3.012), (5.50, 1.27, 3.012), .030, .018, "copper", up=Z); [k.lathe([(0, 2.949), (.030, 2.949), (.034, 2.965), (.020, 2.975), (.030, 2.988), (.018, 3.004), (0, 3.004)], "porcelain", at=(x, 1.27, 0), n=10, cap=False) for x in rows(5, 2.36, 5.44)]; k.box((3.30, .020, .085), "timber", at=(3.90, 1.222, 2.948), bevel=.004)
    # 12. the car: two hoppers under one bin, their slides, a step for the driver with his controller, a motor on the axle
    xc = 5.10
    with k.moves("charging_car", (xc, 1.88, 3.10), -X, motion.slide(xc - x3, 1)), k.place((xc, 0, 0)):
        for y in (1.395, 2.365): k.beam((-.80, y, 3.235), (.44, y, 3.235), .10, "U", "paint", wide=.05, up=Z if y > 2 else -Z)
        for x in (-.79, .42): k.box((.05, .93, .085), "paint", at=(x, 1.88, 3.192), bevel=.005)
        for a, b in ((1.386, 2.165), (2.245, 2.374)): k.box((.05, b - a, .066), "paint", at=(-.42, (a + b) / 2, 3.202), bevel=0)
        for x in (-.27, .27):
            k.rod((x, 1.345, 3.163), (x, 2.415, 3.163), .018, "steel", n=10, bevel=0)
            for y, e in ((1.46, 1), (2.30, -1)):
                with k.face((x, y, 3.163), (0, e, 0)): k.lathe([(0, -.030), (.040, -.030), (.050, -.018), (.100, -.022), (.100, .024), (.113, .028), (.113, .038), (0, .038)], "cast_iron", n=18, cap=False)
            for y, e in ((1.360, -1), (2.400, 1)): k.box((.11, .036, .095), "cast_iron", at=(x, y, 3.115), bevel=.008); [k.bolt((x + s * .038, y + e * .018, 3.195), (0, e, 0), .011) for s in (-1, 1)]
        for y in (1.63, 2.13):
            ring = lambda w, d, z, y=y: [Vector((u * w / 2, y + v * d / 2, z)) for u, v in ((1, 1), (-1, 1), (-1, -1), (1, -1))]; lo, hi = ring(.20, .20, 3.285), ring(.65, .49, 3.60); k.loft([lo, hi], "steel", smooth=False); [k.rod(p, q, .013, "steel", n=6, bevel=0) for p, q in zip(lo, hi)]; k.box((.215, .215, .205), "steel", at=(0, y, 3.090), bevel=.004); k.box((.225, .225, .014), "cast_iron", at=(0, y, 3.076), bevel=0)
            k.box((.30, .245, .012), "cast_iron", at=(-.045, y, 3.215), bevel=0); k.rod((-.19, y, 3.221), (-.50, y, 3.221 + .06), .009, "steel", n=6, bevel=0); k.lathe([(0, 0), (.020, .006), (.024, .024), (.014, .044), (0, .046)], "timber", at=(-.50, y, 3.262), n=10, cap=False)
        for x in (-.334, .334): k.box((.012, 1.012, .255), "paint", at=(x, 1.88, 3.592), bevel=.003); [k.box((.012, .036, .25), "paint", at=(x + math.copysign(.011, x), y, 3.592), bevel=0) for y in (1.40, 1.88, 2.36)]; k.rivets((x + math.copysign(.005, x), 1.45, 3.622), (x + math.copysign(.005, x), 2.31, 3.622), (x, 0, 0), .172, .010)
        for y in (1.378, 2.382): k.box((.656, .012, .255), "paint", at=(0, y, 3.592), bevel=.003); k.rivets((-.27, y + math.copysign(.005, y - 1.8), 3.622), (.27, y + math.copysign(.005, y - 1.8), 3.622), (0, y - 1.8, 0), .18, .010)
        k.pipe([(-.336, 1.376, 3.852), (.336, 1.376, 3.852), (.336, 2.384, 3.852), (-.336, 2.384, 3.852), (-.336, 1.374, 3.852)], .015, "paint", n=8, bend=.01)
        for x in (-.30, .30): [k.beam((x, y, 3.27), (x, y, 3.60), .040, "L", "paint", up=Y if y < 1.5 else -Y, edge=0) for y in (1.392, 2.368)]
        k.rubble(lambda u, v, h: (-.322 + .644 * u, 1.388 + .984 * v, 3.62 + h), lambda u, v: .07 + .15 * max(0, 1 - 1.25 * math.hypot((u - .5) * .55, v - .76)), (6, 9), (.04, .085), 9, "dark", .02)
        k.box((.37, .93, .020), "steel", at=(-.625, 1.88, 3.277), bevel=.003); k.railing([(-.47, 1.40, 3.285), (-.795, 1.40, 3.285), (-.795, 2.36, 3.285)], height=.70)
        k.lathe([(0, 3.29), (.075, 3.29), (.075, 3.31), (.062, 3.33), (.062, 3.86), (.070, 3.87), (.070, 3.90), (0, 3.905)], "cast_iron", at=(-.69, 1.52, 0), n=16, cap=False); k.bar((-.71, 1.52, 3.915), (-.60, 1.52, 3.915), .022, .012, "brass", up=Z); k.rod((-.61, 1.52, 3.915), (-.61, 1.52, 3.965), .011, "timber", n=8)
        k.motor((-.60, 2.02, 3.392), Y, .075, .20, .055, .100); c0, c1 = Vector((-.60, 3.392)), Vector((-.27, 3.163)); d = math.atan2(c1.y - c0.y, c1.x - c0.x)
        hull = [(c1.x + .085 * math.cos(d + t), c1.y + .085 * math.sin(d + t)) for t in rows(8, -1.5, 1.5)] + [(c0.x + .058 * math.cos(d + t), c0.y + .058 * math.sin(d + t)) for t in rows(8, 1.64, 4.64)]
        k.casting([(-x, z) for x, z in hull[::-1]], (0, 2.175, 0), (0, 2.235, 0), "paint", up=Z, edge=.006); [k.bolt((x, 2.235, z), Y, .010) for x, z in (hull[2], hull[5], hull[9], hull[13])]
        k.box((.03, .10, .030), "steel", at=(-.10, 1.320, 3.19), bevel=0); k.box((.03, .022, .165), "steel", at=(-.10, 1.27, 3.045), bevel=0); k.box((.09, .034, .022), "copper", at=(-.10, 1.27, 3.0235), bevel=.003)
    # 13. the gas: a bent pipe from every oven into the main, down at the left end and out; a branch goes to the fires in the walls
    for x in OVENS:
        k.pipe([(x, 2.56, 2.94), (x, 2.56, 3.70), (x, 2.86, 3.70), (x, 2.86, 3.42)], .062, "cast_iron", n=12, bend=.15, heat=lambda p: max(.1, .27 - .2 * (p.z - 2.95))); disc(k, (x, 2.56, 2.962), Z, .064); k.lathe([(0, 3.40), (.098, 3.40), (.098, 3.474), (.064, 3.492), (0, 3.492)], "cast_iron", at=(x, 2.86, 0), n=14, cap=False)
        disc(k, (x, 2.56, 3.36), Z, .064); k.rod((x - .085, 2.56, 3.20), (x + .085, 2.56, 3.20), .013, "steel", n=8, bevel=0); k.bar((x + .080, 2.56, 3.20), (x + .080, 2.485, 3.31), .020, .008, "steel", up=X); k.lathe([(0, 0), (.055, 0), (.055, .018), (0, .028)], "cast_iron", at=(x, 2.60, 3.735), n=12, cap=False)
    k.drum((2.68, 2.86, 3.26), X, .20, 3.68, "paint", .05, 5, .155, heat=.15)
    for x in STAYS[1:5]: k.extrude([(2.69, 2.949), (2.958, 2.949), (2.958, 3.062)] + [(2.86 + .204 * math.cos(math.radians(a)), 3.26 + .204 * math.sin(math.radians(a))) for a in rows(6, -55, -128)], (x + .10, 0, 0), (x + .17, 0, 0), "cast_iron", up=Z)
    k.pipe([(.84, 2.86, 3.26), (.46, 2.86, 3.26), (.46, 3.50, 3.26), (.46, 3.50, .10)], .12, "paint", n=18, bend=.17); k.lathe([(0, -.03), (.150, -.03), (.150, .03), (0, .03)], "paint", at=(.80, 2.86, 3.26), rot=X.to_track_quat("Z", "Y").to_matrix(), n=20, cap=False)
    for z in (.10, 1.75): k.flange((.46, 3.50, z), Z, .12, "paint", 8)
    k.box((.36, .36, .088), "concrete", at=(.46, 3.50, 0), bevel=.012); k.pipe_port("-x", 0, "gas", "out", deep=.37)
    for z in (1.45, 2.45): k.box((.05, .44, .05), "paint", at=(.46, 3.165, z), bevel=.005); k.lathe([(.119, z), (.134, z), (.134, z + .05), (.119, z + .05)], "paint", at=(.46, 3.50, 0), n=20, closed=True)
    k.pipe([(.46, 3.40, .80), (.46, 3.13, .80), (4.90, 3.13, .80)], .034, "paint", n=10, bend=.07); k.flange((4.895, 3.13, .80), X, .034, "paint"); k.valve((.46, 3.285, .80), Y, .034, name="gas_valve"); k.hand("gas valve", (.46, 3.6, 1.0), "+y")
    for x in STAYS: k.rod((x + .10, 3.13, .80), (x + .10, 2.94, .80), .020, "paint", n=8, bevel=0); k.box((.050, .050, .055), "brass", at=(x + .10, 3.045, .773), bevel=.004); k.bar((x + .10, 3.045, .835), (x + .10, 3.125, .850), .016, .008, "brass", up=Z); k.rod((x + .10, 2.965, .80), (x + .10, 2.945, .80), .040, "cast_iron", n=12); k.box((.03, .075, .012), "steel", at=(x, 3.118, .755), bevel=0)
    k.box((.36, .35, .075), "stone", at=(.645, 2.531, 2.945), bevel=.012, heat=.12); k.flue((.645, 2.531, 3.012), .12, 1.778, heat=.26)      # clear of the car; the first tie rod goes through its stone foot
    # 14. the ram behind the open oven: carriage on rails, beam with a rack, pinion, wheel and belt, the jib with the back door
    for y in (3.30, 3.86): k.beam((.78, y, .035), (4.95, y, .035), .07, "I", "steel", wide=.045); [k.box((.045, .09, .13), "paint", at=(x, y, 0), bevel=.006) for x in (.79, 4.94)]
    for y in (3.245, 3.915): k.beam((x3 - .44, y, .20), (x3 + .44, y, .20), .12, "U", "paint", wide=.05, up=Z if y > 3.5 else -Z)
    for x in (x3 - .27, x3 + .27):
        k.rod((x, 3.235, .152), (x, 3.925, .152), .018, "steel", n=10, bevel=0)
        for y, e in ((3.30, 1), (3.86, -1)):
            with k.face((x, y, .152), (0, e, 0)): k.lathe([(0, -.022), (.080, -.022), (.080, .024), (.092, .028), (.092, .036), (0, .036)], "cast_iron", n=20, cap=False)
    for x in (x3 - .41, x3 + .41): k.box((.06, .63, .09), "paint", at=(x, 3.58, .165), bevel=.005)
    k.box((.90, .72, .016), "steel", at=(x3, 3.58, .258), bevel=.003)
    for x in (x3 - .21, x3 + .21):
        for y in (3.34, 3.82): k.beam((x, y, .27), (x, y, 1.47), .065, "L", "paint", up=Y if y < 3.5 else -Y); k.box((.10, .10, .014), "paint", at=(x, y, .272), bevel=0)
        k.beam((x, 3.28, 1.455), (x, 3.88, 1.455), .09, "U", "paint", up=Z if x < x3 else -Z); k.bar((x + math.copysign(.034, x - x3), 3.34, .40), (x + math.copysign(.034, x - x3), 3.82, 1.36), .036, .010, "paint", up=X)
        k.casting([(3.42, 1.4965), (3.74, 1.4965), (3.67, 1.94), (3.62, 1.975), (3.54, 1.975), (3.49, 1.94)], (x - .022, 0, 0), (x + .022, 0, 0), "cast_iron", up=Z, edge=.006)
        for y in (3.36, 3.80): k.box((.05, .09, .10), "cast_iron", at=(x, y, 1.4975), bevel=.006)
    for y in (3.36, 3.80): k.rod((x3 - .185, y, 1.540), (x3 + .185, y, 1.540), .042, "steel", n=14); k.rod((x3 - .25, y, 1.540), (x3 + .25, y, 1.540), .018, "steel", n=8, bevel=0)
    k.beam((x3, 2.42, 1.684), (x3, 3.97, 1.684), .20, "O", "steel", wide=.12, heat=lambda p: max(0, .5 - .5 * (p.y - 2.45))); k.box((.36, .06, 1.10), "cast_iron", at=(x3, 2.405, 1.16), bevel=.008, heat=.62, frost=.2)
    k.box((.17, .018, .27), "cast_iron", at=(x3, 3.974, 1.549), bevel=.006); [k.bolt((x3 + a * .062, 3.982, 1.684 + b * .115), Y, .011) for a in (-1, 1) for b in (-1, 1)]
    q = math.pi * .09 / 10; teeth = [(3.95, 1.782)] + [(y, z) for i in range(25) for y, z in ((3.95 - 2 * q * i, 1.788), (3.95 - 2 * q * (i + .16), 1.816), (3.95 - 2 * q * (i + .5), 1.816), (3.95 - 2 * q * (i + .66), 1.788))] + [(3.95 - 2 * q * 25, 1.782)]; k.extrude(teeth[::-1], (x3 - .032, 0, 0), (x3 + .032, 0, 0), "steel", up=Z, edge=0)
    k.gear((x3, 3.58, 1.893), X, .09, .055, 10, "cast_iron", turned=.134); k.rod((x3 - .26, 3.58, 1.893), (x3 + .40, 3.58, 1.893), .022, "steel", n=12); k.pulley((x3 + .345, 3.58, 1.893), X, .20, .06)
    k.motor((x3 + .11, 3.58, .43), X, .11, .27, .09, .155); k.pulley((x3 + .345, 3.58, .43), X, .06, .06); k.rod((x3 + .24, 3.58, .43), (x3 + .385, 3.58, .43), .019, "steel", n=10); k.belt_drive((x3 + .345, 3.58, 1.893), .20, (x3 + .345, 3.58, .43), .06, X, .05, turns=0)
    for x in (x3 - .38, x3 + .38): k.beam((x, 3.36, .27), (x, 3.36, 2.96), .07, "O", "paint", up=Y); k.box((.12, .10, .016), "paint", at=(x, 3.36, .272), bevel=0)
    k.beam((x3 - 1.05, 3.36, 3.0), (x3 + .43, 3.36, 3.0), .085, "I", "paint"); k.bar((x3 - .38, 3.36, 2.60), (x3 - .70, 3.36, 2.965), .045, .016, "paint", up=Y); xb = x3 - .76; k.box((.05, .07, .05), "cast_iron", at=(xb - .037, 3.36, 2.912), bevel=.004); k.chain([(xb - .037, 3.36, 2.925), (xb - .037, 3.36, T + .11)], .05, .0055, "cast_iron")
    with k.place((xb, 3.28, .055), 205): leaf(k, off=True)
    # 15. coal comes in: rollers, the lift, its spout ends over the car
    k.item_port("+y", 0, "coal", "in", deep=.55, legs=2, fine=True)
    with k.on("+y", .5, into=.55):
        k.lift(4.72, load=lambda at, size: k.lump(at, size, "dark"), spout=(.40, 1.30, 3.965), drive=-1, port=0); p0, p1 = Vector((0, .428, 4.665)), Vector((.40, 1.30, 3.965)); e1 = Vector((.6, .872, 0)).normalized()
        k.beam((.035, 1.025, 4.196), (.305, .930, 4.196), .036, "L", "paint")
        for x, y, e in ((-.176, 1.016, .060), (.176, .938, .282)): k.bar((x, .405, 4.00), (e, y, 4.186), .034, .010, "paint", up=X)      # a stay under the spout, above the railing: it stands free when the car is away
        def slide(u, v, h):
            """The floor of the spout, as k.trough bends it: u across, v down it."""
            v = .06 + .90 * v; q = (u - .5) * .235; a, b = p0 + Y.cross(Z) * q, p1 + e1.cross(Z) * q; m = (b - a).length; c = a * (2 * v ** 3 - 3 * v * v + 1) + b * (3 * v * v - 2 * v ** 3) + Y * m * (v ** 3 - 2 * v * v + v) + e1 * m * (v ** 3 - v * v); c.z = p0.z + (p1.z - p0.z) * v; return c + Vector((0, .53, .85)) * (h + .0035)
        k.rubble(slide, lambda u, v: .022 * (1 - (2 * u - 1) ** 2) + .012, (4, 13), (.035, .06), 8, "dark", .014)      # its own: what the kit puts there lies in the plane of the floor and flickers
    for x, y in ((5.62, 3.86), (5.42, 3.80), (5.30, 3.90), (5.55, 3.70), (5.36, 3.66), (5.68, 3.63), (5.48, 3.58)): q = dice(.06, .09); k.lump((x, y, .492 + q * .27), q, "dark")
    # 16. a person climbs the ladder at the left; railings
    k.ladder((L, 1.64, 0), -X, 2.90, .40, .17); [k.pipe([(.13, y, 2.75), (.13, y, 3.90), (.44, y, 3.90), (.44, y, 2.945)], .017, "paint", n=8, bend=.12) for y in (1.44, 1.84)]
    k.railing([(.44, 1.45, 2.948), (.44, 1.14, 2.948), (5.60, 1.14, 2.948), (5.60, 2.88, 2.948), (4.72, 2.88, 2.948)]); k.railing([(.44, 1.83, 2.948), (.44, 2.62, 2.948)])
    # 17. steel pipes with the wires, from the switch to every motor
    w = R + .030; wire = lambda P: k.pipe(P, .012, "steel", n=6, bend=.05)
    wire([(5.66, F - .035, 1.44), (w, F - .035, 1.44), (w, F - .035, 2.66), (w, 2.985, 2.66), (w, 2.985, 4.86), (5.881, 2.985, 4.86), (5.881, 3.228, 4.86), (5.881, 3.228, 4.79)]); wire([(w, 1.27, 2.66), (w, 1.27, 3.012), (5.49, 1.27, 3.012)])
    wire([(5.47, F - .035, 1.35), (5.47, F - .035, .28), (5.07, F - .035, .28), (5.07, .985, .28), (4.885, .985, .28), (4.885, .882, .28), (4.788, .882, .28), (4.590, .438, .28), (1.062, .438, .28), (.872, .655, .28), (.872, .655, .40), (.36, .655, .40), (.36, .655, .36)])
    wire([(w, 2.985, 2.72), (5.05, 2.985, 2.72), (5.05, 3.105, 2.72), (5.05, 3.105, 2.86), (3.95, 3.105, 2.86)]); k.box((.10, .07, .13), "paint", at=(3.925, 3.115, 2.80), bevel=.006)
    c0, c1 = Vector((3.925, 3.155, 2.81)), Vector((x3 + .44, 3.36, 2.28)); k.rope([c0.lerp(c1, t) - Z * 1.0 * t * (1 - t) for t in rows(12, 0, 1)], .011, "dark"); k.box((.07, .09, .13), "paint", at=(x3 + .445, 3.36, 2.23), bevel=.006)
    wire([(x3 + .452, 3.36, 2.24), (x3 + .452, 3.36, .72), (x3 + .452, 3.42, .64), (x3 + .11, 3.58, .64), (x3 + .11, 3.58, .55)])
    # 18. what a player bumps into
    k.collide((0, 0, 0), (4.93, 1.0, 1.9)); k.collide((0, 1.0, 0), (6, 4, 1.9)); k.collide((L, .55, 1.9), (R, 3.12, 2.95)); k.collide((.40, .55, 2.95), (5.66, 3.10, 3.98)); k.collide((5.24, 2.98, 1.9), (6, 3.47, 4.95)); k.collide((.44, 2.33, 3.98), (.85, 2.73, 4.95)); k.collide((.30, 3.0, 1.9), (.64, 3.70, 3.42)); k.collide((2.15, 3.12, 1.9), (3.72, 3.95, 3.06))
