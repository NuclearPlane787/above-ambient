"""Flat belts on rollers: a set of pieces on the 1 m grid. Everything in them runs from the back (+y) to the front (-y).
How it works: an endless belt of canvas and rubber lies on steel rollers between two side rails. Its upper half carries, its lower half comes back underneath. Cream guides on both sides keep things on it;
they go on in one line into the cream cheeks of every machine's port. Rails, guides and the ribs of the belt meet from piece to piece without a gap.
  belt_1, belt_4      straight, 1 m and 4 m
  belt_left, _right   a quarter turn on rollers that stand like the spokes of a wheel
  belt_slope          climbs one cell in four metres. Run backwards it goes down
  belt_splitter       one in, up to three out: a turntable with rollers takes each thing round to the way out whose turn it is
  belt_merger         up to three in, one out: two slides bring things from the sides, a flap on each holds them back while the belt is taken
  belt_end            the belt goes round its drum, which a motor turns from below; things stop at a timber buffer, to be picked up by hand
The belt itself is a part of its own. Its second UV counts metres from where things come in, always up to a multiple of .25 m, the distance of its ribs, and holds its speed: 1 metre a second."""
FAMILY = "move"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.parts import PORT_HEIGHT as H

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
WIDE, RAIL, THICK, BACK = .295, .336, .012, .135           # half the belt; the middle of the guides, in line with the cheeks of the ports; how thick it is; how far below the other half comes back

def sweep(k, path, outline, mat, run=None, **q):
    """Pulls an outline (points: across, up) along a path of (place, across, up). run: metres along the belt at each place."""
    vs, uv, n = [], [], len(outline)
    for i, (p, a, u) in enumerate(path):
        for x, z in outline: vs.append(p + a * x + u * z); uv.append((run[i], 1.0) if run else None)
    fs = [[i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j] for i in range(len(path) - 1) for j in range(n)] + [list(range(n)), [(len(path) - 1) * n + j for j in range(n)][::-1]]; k.add(vs, fs, mat, along=uv if run else None, **q)

def straight(y0, y1, z=H, x=.5): return [(Vector((x, y0, z)), X, Z), (Vector((x, y1, z)), X, Z)]
def curve(n=9): return [(Vector((1 - .5 * math.cos(t), 1 - .5 * math.sin(t), H)), Vector((-math.cos(t), -math.sin(t), 0)) * -1, Z) for t in [i * math.pi / 2 / (n - 1) for i in range(n)]]      # from the back to the right-hand side as you look at the front
def climb():
    P = [(4.0, .5), (3.72, .5), (3.55, .524), (.45, 1.476), (.28, 1.5), (0, 1.5)]; out = []
    for i, (y, z) in enumerate(P): d = Vector((0, P[min(i + 1, 5)][0] - P[max(i - 1, 0)][0], P[min(i + 1, 5)][1] - P[max(i - 1, 0)][1])).normalized(); d = Vector((0, -1, 0)) if i in (0, 5) else d; out.append((Vector((.5, y, z)), X, Vector((0, d.z, -d.y))))
    return out

def belt(k, path, total):
    """Both halves of the belt. total: what the UV counts up to at the far end."""
    at = [0.0]
    for (p, _, _), (q, _, _) in zip(path, path[1:]): at.append(at[-1] + (q - p).length)
    with k.moves("belt", (.5, .5, H), (0, 0, 1), motion.run()):
        for down, way in ((0, 1), (BACK, -1)): sweep(k, [(p - Z * down, a, u) for p, a, u in path], [(-WIDE, -THICK), (WIDE, -THICK), (WIDE, 0), (-WIDE, 0)], "belt", run=[way * s * total / at[-1] for s in at], tone=.5)

def rails(k, path, sides=(-1, 1), guide=True):
    """Side rails and the cream guides above them."""
    U = [(-.013, -.124), (.024, -.124), (.024, -.116), (-.005, -.116), (-.005, -.012), (.024, -.012), (.024, -.004), (-.013, -.004)]; G = [(-.025, .073), (.025, .073), (.025, .086), (.019, .091), (-.019, .091), (-.025, .086)]
    for s in sides:
        flip = lambda o: [(s * (RAIL + x), z) for x, z in (o if s > 0 else o[::-1])]; sweep(k, path, flip(U), "paint")
        if guide: sweep(k, path, flip(G), "trim", tone=.5)

def stay(k, p, a, u, sides=(-1, 1)):
    """What holds the guide on the rail."""
    d = a.cross(u)
    for s in sides: m = Matrix((d, a, u)).transposed(); k.box((.036, .012, .086), "paint", at=p + a * s * (RAIL + .004) + u * -.010, rot=m, bevel=0); k.bolt(p + a * s * (RAIL + .010) + u * .030, a * s, .010)

def roller(k, p, a, r=.028, half=RAIL - .006, low=THICK, mat="steel", n=10):
    c = p - Z * (low + r); k.lathe([(0, 0), (r, 0), (r, 2 * half), (0, 2 * half)], mat, at=c - a * half, rot=a.to_track_quat("Z", "Y").to_matrix(), n=n, cap=False)

def spoke(k, middle, out):
    """A roller of the corner: thin on the inside, thick on the outside, level on top."""
    a, b = middle + out * .166, middle + out * .832; r0, r1 = .012, .030; a = a - Z * (THICK + r0); b = b - Z * (THICK + r1); d = b - a; k.lathe([(0, 0), (r0, 0), (r1, d.length), (0, d.length)], "steel", at=a, rot=d.to_track_quat("Z", "Y").to_matrix(), n=10, cap=False)

def comes_back(k, p, a):
    """The roller under the lower half, on two hangers."""
    roller(k, p, a, .024, RAIL - .004, BACK + THICK); [k.box((.030, .010, .11), "paint", at=p + a * s * (RAIL - .004) - Z * (BACK + THICK + .024 + .02), rot=Matrix((a.cross(Z) * -1, a, Z)).transposed(), bevel=0) for s in (-1, 1)]

def legs(k, p, a, sides=(-1, 1), tie=True):
    """A pair of legs under the rails at p."""
    d = a.cross(Z)
    for s in sides: q = p + a * s * (RAIL + .006); k.beam((q.x, q.y, .010), (q.x, q.y, p.z - .02), .046, "L", up=d if s > 0 else -d, edge=.002); k.box((.12, .12, .014), "cast_iron", at=(q.x + a.x * s * .012, q.y + a.y * s * .012, 0), rot=Matrix((a, Z.cross(a), Z)).transposed(), bevel=0); k.bolt((q.x + a.x * s * .045 + d.x * .035, q.y + a.y * s * .045 + d.y * .035, .014), Z, .011)
    if tie: [k.box((2 * RAIL + .054, .010, .040), "paint", at=(p.x, p.y, z), rot=Matrix((a, Z.cross(a), Z)).transposed(), bevel=0) for z in ([.14] if p.z < .8 else [.14, .62])]

def ends(k, *ways):
    """Ports: (name, way, place, facing)."""
    for name, way, at, facing in ways: k.port("item", name, at, facing, way=way)

def run(k, length):
    path = straight(length, 0); belt(k, path, length); rails(k, path)
    for i in range(round(length * 3)): roller(k, Vector((.5, length - (i + .5) / 3, H)), X)
    for i in range(round(length)): y = i + .5; stay(k, Vector((.5, y - .25, H)), X, Z); stay(k, Vector((.5, y + .25, H)), X, Z); comes_back(k, Vector((.5, y + (.0 if length < 2 else .22), H)), X)
    for y in ([.5] if length < 2 else [.5, 2.0, 3.5]): legs(k, Vector((.5, y, H)), X)
    for y in ([] if length < 2 else [1.25, 2.75]): [k.box((.012, .20, .076), "paint", at=(.5 + s * (RAIL + .002), y, .408), bevel=0) for s in (-1, 1)]; [k.bolt((.5 + s * (RAIL + .008), y + e * .06, .446), (s, 0, 0), .011) for s in (-1, 1) for e in (-1, 1)]      # where two rails are joined
    ends(k, ("in", "in", (.5, length, H), "+y"), ("out", "out", (.5, 0, H), "-y")); k.collide((.13, 0, 0), (.87, length, .52))

def corner(k):
    """To the right as you look at its front; the other hand is its mirror."""
    path = curve(); belt(k, path, .75); rails(k, path)
    for t in (.09, .30, .50, .70, .91): a = t * math.pi / 2; spoke(k, Vector((1, 1, H)), Vector((-math.cos(a), -math.sin(a), 0)))
    for t in (.25, .75): a = t * math.pi / 2; o = Vector((-math.cos(a), -math.sin(a), 0)); stay(k, Vector((1, 1, H)) + o * .5, -o, Z)
    for t in (.12, .88): a = t * math.pi / 2; o = Vector((-math.cos(a), -math.sin(a), 0)); legs(k, Vector((1, 1, H)) + o * .5, -o, sides=(-1,), tie=False)
    a = math.pi / 4; o = Vector((-math.cos(a), -math.sin(a), 0)); legs(k, Vector((1, 1, H)) + o * .5, -o); comes_back(k, Vector((1, 1, H)) + o * .5, -o)
    ends(k, ("in", "in", (.5, 1, H), "+y"), ("out", "out", (1, .5, H), "+x")); k.collide((.13, .13, 0), (1, 1, .52))

def other_hand(k):
    with k.place((1, 0, 0), mirror=True): corner(k)

def slope(k):
    path = climb(); belt(k, path, 4.25); rails(k, path); (y0, z0), (y1, z1) = (3.55, .524), (.45, 1.476); on = lambda y: Vector((.5, y, H if y > 3.72 else 1.5 if y < .28 else z0 + (y0 - y) / (y0 - y1) * (z1 - z0))); d = Vector((0, y1 - y0, z1 - z0)).normalized(); u = Vector((0, d.z, -d.y))
    for i in range(12): y = 3.85 - i * .335; p = on(y); level = y > 3.72 or y < .28; roller(k, p, X, low=THICK if level else THICK / u.z + .001)
    for y in (3.86, 3.3, 2.6, 1.9, 1.2, .5, .14): level = y > 3.72 or y < .28; stay(k, on(y), X, Z if level else u)
    for y in (3.05, 2.1, 1.0): comes_back(k, on(y), X)
    for y in (3.72, 2.35, 1.2, .16): legs(k, on(y), X)
    for s in (-1, 1): k.bar((.5 + s * (RAIL + .036), 2.35, .20), (.5 + s * (RAIL + .036), 1.2, on(1.2).z - .20), .034, .010, up=X, edge=0); k.bar((.5 + s * (RAIL + .036), 1.2, .20), (.5 + s * (RAIL + .036), .16, 1.24), .034, .010, up=X, edge=0)      # the tall legs are braced
    ends(k, ("in", "in", (.5, 4, H), "+y"), ("out", "out", (.5, 0, H + 1), "-y")); [k.collide((.13, 3 - i, 0), (.87, 4 - i, z)) for i, z in enumerate((.70, .95, 1.25, 1.52))]

def table(k, open_sides):
    """The frame of splitter and merger: a square bed on four legs, open to the belts on the sides named. Corner plates carry the cream guides round."""
    for q in range(4):
        with k.place((.5, .5, 0), turn=q * 90):
            k.beam((-.488, -.478, H - .0745), (.488, -.478, H - .0745), .115, "U", wide=.036, edge=0); c = Vector((-.438, -.438, 0)); k.box((.052, .052, H - .11), "paint", at=c, bevel=.006); k.box((.11, .11, .014), "cast_iron", at=c, bevel=0)
            k.box((.155, .155, .012), "paint", at=(-.4125, -.4125, H - .008), bevel=0); k.box((.03, .17, .087), "paint", at=(-.351, -.405, H + .002), bevel=0); k.box((.17, .03, .087), "paint", at=(-.405, -.351, H + .002), bevel=0); k.box((.050, .165, .018), "trim", at=(-.336, -.4075, H + .0735), bevel=.004, tone=.5); k.box((.115, .050, .018), "trim", at=(-.4175, -.336, H + .0740), bevel=.004, tone=.5)
            if ("-y", "+x", "+y", "-x")[q] in open_sides: [roller(k, Vector((0, y, H)), X, .026, .338, 0, n=8) for y in (-.455, -.385)]

def splitter(k):
    table(k, ("-y", "+x", "+y", "-x")); C = Vector((.5, .5, 0)); k.lathe([(0, .345), (.09, .345), (.09, .405), (0, .405)], "cast_iron", at=C, n=12, cap=False); k.bar(C - X * .475 + Z * .372, C + X * .475 + Z * .372, .10, .03, up=Z)
    with k.moves("turntable", C + Z * H, (0, 0, 1), motion.setting(-90, 90)):
        k.lathe([(.0, .400), (.335, .400), (.335, .425), (0, .425)], "paint", at=C, n=24, cap=False)
        for i in (-2, -1, 0, 1, 2): y = i * .112; half = math.sqrt(.312 ** 2 - y * y); roller(k, C + Vector((0, y, H)), X, .026, half, 0, n=8); [k.box((.014, .03, .060), "trim", at=C + Vector((s * half, y, .420)), bevel=0) for s in (-1, 1)]
        k.arrow(C + Vector((0, .056, .4255)), "out", .10)
    ends(k, ("in", "in", (.5, 1, H), "+y"), ("out", "out", (.5, 0, H), "-y"), ("left", "out", (0, .5, H), "-x"), ("right", "out", (1, .5, H), "+x")); k.collide((.02, .02, 0), (.98, .98, .52))

def merger(k):
    table(k, ("+x", "-x")); path = straight(1, 0); half = .20
    with k.moves("belt", (.5, .5, H), (0, 0, 1), motion.run()):
        for down, way in ((0, 1), (BACK, -1)): sweep(k, [(p - Z * down, a, u) for p, a, u in path], [(-WIDE, -THICK), (WIDE, -THICK), (WIDE, 0), (-WIDE, 0)], "belt", run=[0, way * 1.0], tone=.5)
    for y in (.17, .5, .83): roller(k, Vector((.5, y, H)), X, .026, .47)
    roller(k, Vector((.5, .5, H)), X, .024, .474, BACK + THICK); [k.box((.012, .03, .10), "paint", at=(.5 + s * .47, .5, .32), bevel=0) for s in (-1, 1)]; [k.box((.044, .94, .010), "steel", at=(.5 + s * .318, .5, H - .012), bevel=0) for s in (-1, 1)]
    for s, side in ((-1, "left_flap"), (1, "right_flap")):                                       # a flap on each side, hinged beside the belt
        p = Vector((.5 + s * .318, .5 + .23, H + .012)); k.rod(p - Z * .03, p + Z * .12, .010, "steel", n=6)
        with k.moves(side, p, (0, 0, 1), motion.setting(0, -s * 62), bearing=.03): k.box((.014, .44, .095), "trim", at=p + Vector((0, -.225, .004)), bevel=.004, tone=.5); k.lathe([(.011, 0), (.018, 0), (.018, .10), (.011, .10)], "trim", at=p, n=8, closed=True)
    ends(k, ("in", "in", (.5, 1, H), "+y"), ("out", "out", (.5, 0, H), "-y"), ("left", "in", (0, .5, H), "-x"), ("right", "in", (1, .5, H), "+x")); k.collide((.02, .02, 0), (.98, .98, .52))

def end(k):
    r, y0 = .0675 - THICK / 2, .30; c = Vector((.5, y0, H - .0675)); rails(k, straight(1, .13)); stay(k, Vector((.5, .55, H)), X, Z)
    n = 6; run_, vs = [0.0], [(Vector((.5, 1, H)), X, Z)]
    for i in range(n): a = math.pi / 2 + i * math.pi / (n - 1); o = Vector((0, math.cos(a), math.sin(a))); vs.append((c + o * .0675, X, o))
    vs.append((Vector((.5, 1, H - BACK)), X, -Z))
    for (p, _, _), (q, _, _) in zip(vs, vs[1:]): run_.append(run_[-1] + (q - p).length)
    with k.moves("belt", (.5, .5, H), (0, 0, 1), motion.run()): sweep(k, vs, [(-WIDE, -THICK), (WIDE, -THICK), (WIDE, 0), (-WIDE, 0)], "belt", run=run_, tone=.5)
    roller(k, Vector((.5, .55, H)), X); roller(k, Vector((.5, .87, H)), X); comes_back(k, Vector((.5, .75, H)), X); legs(k, Vector((.5, .80, H)), X); legs(k, Vector((.5, .20, H)), X)
    with k.moves("drum", c, (1, 0, 0), motion.turn(142), bearing=.08): k.lathe([(0, -.30), (r, -.30), (r, .30), (0, .30)], "cast_iron", at=c, rot=X.to_track_quat("Z", "Y").to_matrix(), n=10, cap=False); k.rod(c - X * .37, c + X * .425, .016, "steel", n=6, bevel=0); k.lathe([(0, -.018), (.062, -.018), (.062, .018), (0, .018)], "trim", at=c + X * .405, rot=X.to_track_quat("Z", "Y").to_matrix(), n=12, cap=False); [k.box((.003, .022, .022), "dark", at=c + Vector((.4225, math.cos(b) * .036, math.sin(b) * .036 - .011)), bevel=0) for b in (0, 3.14)]
    for s in (-1, 1): k.box((.022, .12, .10), "cast_iron", at=c + Vector((s * (RAIL + .012), 0, -.05)), bevel=0)
    m = Vector((.60, .42, .175)); k.lathe([(0, -.15), (.055, -.15), (.078, -.12), (.078, .12), (0, .12)], "paint", at=m, rot=X.to_track_quat("Z", "Y").to_matrix(), n=10, cap=False, heat=.12); k.box((.26, .19, .10), "paint", at=(m.x - .015, m.y, .010), bevel=0); k.box((.40, .24, .014), "cast_iron", at=(m.x + .02, m.y, 0), bevel=0)      # the motor
    k.rod(m + X * .11, Vector((.915, m.y, m.z)), .014, "steel", n=6, bevel=0); k.lathe([(0, -.018), (.036, -.018), (.036, .018), (0, .018)], "trim", at=(.905, m.y, m.z), rot=X.to_track_quat("Z", "Y").to_matrix(), n=10, cap=False); k.belt_drive((.905, c.y, c.z), .062, (.905, m.y, m.z), .036, X, .030)
    k.box((2 * RAIL + .05, .045, .14), "timber", at=(.5, .115, H + .015), bevel=.008); k.box((2 * RAIL + .05, .014, .20), "paint", at=(.5, .088, H - .05), bevel=.004); [k.bolt((.5 + s * .24, .081, H + .09), (0, -1, 0), .012) for s in (-1, 1)]
    ends(k, ("in", "in", (.5, 1, H), "+y")); k.hand("take off", (.5, .3, H + .1)); k.collide((.06, .06, 0), (.94, 1, .60))

PIECES = {"belt_1": dict(cells=(1, 1, 1), build=lambda k: run(k, 1), triangles=1500), "belt_4": dict(cells=(1, 4, 1), build=lambda k: run(k, 4), triangles=6000), "belt_right": dict(cells=(1, 1, 1), build=corner, triangles=1500), "belt_left": dict(cells=(1, 1, 1), build=other_hand, triangles=1500),
          "belt_slope": dict(cells=(1, 4, 2), build=slope, triangles=6000), "belt_splitter": dict(cells=(1, 1, 1), build=splitter, triangles=1500), "belt_merger": dict(cells=(1, 1, 1), build=merger, triangles=1500), "belt_end": dict(cells=(1, 1, 1), build=end, triangles=1500)}
# for the pictures: down the slope, through merger and splitter, round both corners, to three ends
LAYOUT = [("belt_slope", (2, 5, 0), 2), ("belt_merger", (2, 4, 0), 0), ("belt_1", (2, 3, 0), 0), ("belt_splitter", (2, 2, 0), 0), ("belt_right", (3, 2, 0), 1), ("belt_end", (3, 1, 0), 0), ("belt_1", (2, 1, 0), 0), ("belt_end", (2, 0, 0), 0), ("belt_4", (0, 0, 0), 0)]
