"""Flat belts on rollers: a set of pieces on the 1 m grid. Everything in them runs from the back (+y) to the front (-y), the way the cream arrows point.
How it works: an endless belt of canvas and rubber lies on steel rollers between two side rails. Its upper half carries, its lower half comes back underneath. Cream guides on both sides keep things on it;
they go on in one line into the cream cheeks of every machine's port. Rails, guides and the ribs of the belt meet from piece to piece without a gap.
At both ends of a piece the belt goes round a drum in two bearings on the rails (the brass caps are for grease), so a line may end anywhere; its upper half lies flat to 2.4 cm before the edge and turns down there in a small round, so that things still pass on to the next piece.
  belt_1, belt_4      straight, 1 m and 4 m
  belt_left, _right   a quarter turn on rollers that stand like the spokes of a wheel
  belt_slope, _down   climbs one cell in four metres; belt_slope_down is the same piece the other way round
  belt_splitter       one in, up to three out: a turntable with rollers takes each thing round to the way out whose turn it is. A motor under it turns it, steel plates close the corners round it
  belt_merger         up to three in, one out: two slides bring things from the sides, a flap on each holds them back while the belt is taken. The iron head on each hinge turns the flap
  belt_end            the belt goes round its drum, which a motor turns from below; things stop at a timber buffer, to be picked up by hand
The belt itself is a part of its own. Its second UV counts metres from where things come in, always up to a multiple of .25 m, the distance of its ribs, and holds its speed: 1 metre a second."""
FAMILY = "move"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.parts import PORT_HEIGHT as H
from kit.shared import X, Y, Z, onto

WIDE, RAIL, THICK, BACK = .295, .336, .012, .135           # half the belt; the middle of the guides, in line with the cheeks of the ports; how thick it is; how far below the other half comes back
ROUND = (THICK + BACK) / 2                                 # from the middle of a drum to the outside of the belt that goes round it
NOSE = .024                                                # so round is the upper edge of a belt at the end of a piece. A larger one would leave a wide groove between two pieces, where things have to pass
BELT, GUIDE = [(-WIDE, -THICK), (WIDE, -THICK), (WIDE, 0), (-WIDE, 0)], [(-.025, .073), (.025, .073), (.025, .086), (.019, .091), (-.019, .091), (-.025, .086)]

def sweep(k, path, outline, mat, run=None, **q):
    """Pulls an outline (points: across, up) along a path of (place, across, up). run: metres along the belt at each place."""
    vs, uv, n = [], [], len(outline)
    for i, (p, a, u) in enumerate(path):
        for x, z in outline: vs.append(p + a * x + u * z); uv.append((run[i], 1.0) if run else None)
    fs = [[i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j] for i in range(len(path) - 1) for j in range(n)] + [list(range(n)), [(len(path) - 1) * n + j for j in range(n)][::-1]]; k.add(vs, fs, mat, along=uv if run else None, **q)

# ---- ways to go: (place, across, up). Across x up is the way things go ----
def straight(y0, y1, z=H, x=.5): return [(Vector((x, y0, z)), X, Z), (Vector((x, y1, z)), X, Z)]
def turned(t, off=0.0):
    """A place t of the way through the quarter turn, from the back to the right-hand side as you look at the front. off: metres straight on from there."""
    a = Vector((math.cos(t * math.pi / 2), math.sin(t * math.pi / 2), 0)); return Vector((1, 1, H)) - a * .5 + a.cross(Z) * off, a, Z
def curve(n): return [turned(i / n) for i in range(n + 1)]
def climb():
    P = [(4.0, .5), (3.72, .5), (3.55, .524), (.45, 1.476), (.28, 1.5), (0, 1.5)]; out = []
    for i, (y, z) in enumerate(P): d = Vector((0, P[min(i + 1, 5)][0] - P[max(i - 1, 0)][0], P[min(i + 1, 5)][1] - P[max(i - 1, 0)][1])).normalized(); d = Vector((0, -1, 0)) if i in (0, 5) else d; out.append((Vector((.5, y, z)), X, Vector((0, d.z, -d.y))))
    return out

# ---- the belt and what it runs on ----
def metres(path):
    """How far along the path each of its places is."""
    at = [0.0]
    for p, q in zip(path, path[1:]): at.append(at[-1] + (q[0] - p[0]).length)
    return at

def belt(k, path, total, run=None, under=None, stop=False):
    """The endless belt, one ring: along the top, round the edge and down to the drum, round that, back underneath and up round the other drum. total: what the UV counts up to along the top; run: the UV at each place there;
    under: another path for the lower half; stop: nothing follows at the far end, so there the belt goes round from the top of the drum."""
    def nose(end, way, far):
        """The round edge at an end, from the upper side to the end face, and the metres from the end of the path to each of its places, along the belt. far: to the next place of the path; a line close before the edge keeps the rest of the belt flat in the light."""
        e, a, _ = end; out = a.cross(Z) * way; c = e - (out + Z) * NOSE; arc = [math.pi / 6 * i for i in range(4)]; flat = [NOSE + .008] * (far > .04)
        return [(e - out * x, a, Z) for x in flat] + [(c + (out * math.sin(q) + Z * math.cos(q)) * NOSE, a, out * math.sin(q) + Z * math.cos(q)) for q in arc], flat + [NOSE - q * NOSE for q in arc]
    def drum_side(end, way, stop=False, n=4):
        e, a, _ = end; out = a.cross(Z) * way; c = e - Z * ROUND - out * (0 if stop else ROUND); return [(c + o * ROUND, a, o) for o in [out * math.cos(q) + Z * math.sin(q) for q in ([math.pi * (.5 - i / 6) for i in range(1, 7)] if stop else [-math.pi / 2 * i / n for i in range(n + 1)])]]
    m = metres(path); run = run or [s * total / m[-1] for s in m]; first, u0 = nose(path[0], -1, m[1]); last, u1 = nose(path[-1], 1, m[-1] - m[-2]) if not stop else ([path[-1]], [0]); top = first[::-1] + path[1:-1] + last; run = [run[0] + s for s in u0[::-1]] + run[1:-1] + [run[-1] - s for s in u1]
    ring = top + drum_side(path[-1], 1, stop) + [(p - Z * BACK - u * THICK, a, -u) for p, a, u in (under or path)[-2:0:-1]] + drum_side(path[0], -1, n=3 if stop else 4)[::-1] + top[:1]
    at, n = metres(ring), len(top) - 1; whole = round((run[-1] - run[0] + at[-1] - at[n]) * 4) / 4      # all round a whole number of ribs, so that they come back without a jump
    with k.moves("belt", (.5, .5, H), (0, 0, 1), motion.run()): sweep(k, ring, BELT, "belt", run + [run[-1] + (s - at[n]) * (whole + run[0] - run[-1]) / (at[-1] - at[n]) for s in at[n + 1:]], tone=.5, smooth=True)

def nut(k, at, axis, r=.011, n=6): r *= k.style.bolt; k.lathe([(r, 0), (r, r * .8)], "steel", at=at, rot=onto(axis), n=n, smooth=False)      # a bolt's head with half the triangles of the kit's

def roller(k, p, a, r=.028, half=RAIL - .009, low=THICK, mat="steel", n=10):
    """Under p, across. half: how far it reaches to both sides, or to each."""
    lo, hi = half if isinstance(half, tuple) else (half, half); k.lathe([(r, 0), (r, lo + hi)], mat, at=p - Z * (low + r) - a * lo, rot=onto(a), n=n)

def bearing(k, c, out, cap=True):
    """Carries one end of a drum, c its middle: a cast flange with two bolts on the rail, and a brass cap to grease it by."""
    with k.face(c + out * (RAIL - .006), out):
        k.extrude([(-.046, -.010), (-.016, -.030), (.016, -.030), (.046, -.010), (.046, .010), (.016, .030), (-.016, .030), (-.046, .010)], (0, 0, 0), (0, 0, .014), "cast_iron", up=Y, edge=0)
        if cap: k.lathe([(.020, 0), (.016, .020)], "brass", at=(0, 0, .013), n=8)
        [nut(k, (e * .033, 0, .014), Z, .008, 4) for e in (-1, 1)]

def drum(k, end, way, half=RAIL - .009, held=(-1, 1)):
    """The drum a belt goes round at one end of a piece, and its bearings on the sides named."""
    e, a, _ = end; p = e - a.cross(Z) * way * ROUND; roller(k, p, a, ROUND - THICK, half); [bearing(k, p - Z * ROUND, a * s) for s in held]
def drums(k, path, **q): drum(k, path[0], -1, **q); drum(k, path[-1], 1, **q)

def spoke(k, middle, out):
    """A roller of the corner: thin on the inside, thick on the outside, level on top."""
    a, b = middle + out * .166, middle + out * .817; r0, r1 = .012, .030; a = a - Z * (THICK + r0); b = b - Z * (THICK + r1); d = b - a; k.lathe([(r0, 0), (r1, d.length)], "steel", at=a, rot=onto(d), n=10)

def comes_back(k, p, a, out=RAIL - .014):
    """The roller under the lower half, between two hangers. out: how far they are from the middle."""
    roller(k, p, a, .024, out, BACK + THICK); [k.box((.052, .010, .130), "paint", at=p + a * s * out - Z * (BACK + THICK + .024 + .040), rot=Matrix((a.cross(Z), a, Z)).transposed(), bevel=0) for s in (-1, 1)]

# ---- the frame ----
def rails(k, path, sides=(-1, 1), lip=False, guide=None):
    """Side rails and the cream guides above them. lip: the rail reaches in to the edge of the belt; guide: the guides' own path, if they end elsewhere."""
    U = [(-.013, -.124), (.024, -.124), (.024, -.116), (-.005, -.116), (-.005, -.012), (.024, -.012), (.024, -.004)] + ([(-.038, -.004), (-.038, -.012), (-.013, -.012)] if lip else [(-.013, -.004)])
    for s in sides: flip = lambda o: [(s * (RAIL + x), z) for x, z in (o if s > 0 else o[::-1])]; sweep(k, path, flip(U), "paint"); sweep(k, guide or path, flip(GUIDE), "trim", tone=.5)

def stay(k, p, a, u, sides=(-1, 1)):
    """What holds the guide on the rail."""
    d = a.cross(u)
    for s in sides: m = Matrix((d, a, u)).transposed(); k.box((.036, .012, .086), "paint", at=p + a * s * (RAIL + .004) + u * -.010, rot=m, bevel=0); nut(k, p + a * s * (RAIL + .010) + u * .030, a * s, .010)

def shoe(k, at, rot, way, bolts):
    """The cast shoe that all posts stand in, in two steps, with half the triangles of the kit's. way: where its bolts lie."""
    k.box((.12, .12, .016), "cast_iron", at=at, rot=rot, bevel=0); k.box((.092, .092, .026), "cast_iron", at=at + Z * .016, rot=rot, bevel=0, taper=.86); [nut(k, at + way.normalized() * e * .066 + Z * .016, Z, .010, 5) for e in bolts]

def legs(k, p, a, sides=(-1, 1), tie=True):
    """A pair of legs under the rails at p."""
    d = a.cross(Z); m = Matrix((a, Z.cross(a), Z)).transposed()
    for s in sides: q = p + a * s * (RAIL + .006); f = Vector((q.x, q.y, 0)) + a * s * .012; k.beam((q.x, q.y, .010), (q.x, q.y, p.z - .02), .046, "L", up=d if s > 0 else -d, edge=0); shoe(k, f, m, a * s - d * s, (-1, 1))
    if tie: [k.box((2 * RAIL + .054, .010, .040), "paint", at=(p.x, p.y, z), rot=m, bevel=0) for z in ([.14] if p.z < .8 else [.14, .62])]

def sign(k, at, turn=0, rot=None, side=1):
    """An arrow on a plate beside the guide, as on the ports of machines: the way things go. A strut holds it on the rail. side: -1 where the rail lies to its +x."""
    with k.place(at, turn, rot):
        with k.place((0, 0, .012), rot=Matrix.Rotation(side * math.radians(32), 3, "Y")): k.box((.13, .15, .010), "paint", at=(0, 0, -.010), bevel=0); k.arrow((0, 0, 0), "out", .115)      # it leans outwards: that is where people walk
        k.bar((-side * .058, 0, -.093), (side * .010, 0, -.006), .022, .008, "paint", up=Z, edge=0)

def ends(k, *ways):
    """Ports: (name, way, place, facing)."""
    for name, way, at, facing in ways: k.port("item", name, at, facing, way=way)

def motor(k, at, axis, r, half, up, n=10):
    """An electric motor with a fifth of the triangles of the kit's: a smooth frame, open at both ends, a dark hollow with the bearing in its middle, and on the side `up` the box where the wire comes in, in a pipe out of the floor."""
    with k.face(at, axis, up):
        k.lathe([(r * .74, -half * .86), (r, -half * .80), (r, half * .80), (r * .74, half * .86)], "paint", n=n, heat=.12, cap=False, back=False); k.box((r * .8, r * .44, half * .66), "paint", at=(0, r * 1.06, -half * .33), bevel=0, heat=.12)
        for e in (-1, 1): k.lathe([(r * .745, e * half * .85), (r * .30, e * half * .66)][::e], "dark", n=n, heat=.12, cap=False, back=False); k.lathe([(r * .30, e * half * .66), (r * .28, e * half), (0, e * half)][::e], "paint", n=8, heat=.12, cap=False, back=False)
    p = Vector(at) + Vector(up) * r * 1.12; k.lathe([(.012, 0), (.012, p.z)], "steel", at=(p.x, p.y, 0), n=6); k.lathe([(.030, 0), (.024, .024)], "cast_iron", at=(p.x, p.y, 0), n=6)

# ---- the pieces ----
def run(k, length):
    path = straight(length, 0); belt(k, path, length); rails(k, path); drums(k, path)
    for i in range(round(length * 3)): roller(k, Vector((.5, length - (i + .5) / 3, H)), X)
    for i in range(round(length)): y = i + .5; stay(k, Vector((.5, y - .25, H)), X, Z); stay(k, Vector((.5, y + .25, H)), X, Z); comes_back(k, Vector((.5, y + (.0 if length < 2 else .22), H)), X)
    for y in ([.5] if length < 2 else [.5, 2.0, 3.5]): legs(k, Vector((.5, y, H)), X)
    for y in ([] if length < 2 else [1.25, 2.75]): [k.box((.012, .20, .076), "paint", at=(.5 + s * (RAIL + .002), y, .408), bevel=0) for s in (-1, 1)]; [nut(k, (.5 + s * (RAIL + .008), y + e * .06, .446), (s, 0, 0)) for s in (-1, 1) for e in (-1, 1)]      # where two rails are joined
    for y, s in ([(.5, 1)] if length < 2 else [(1.0, -1), (3.0, 1)]): sign(k, (.5 + s * .415, y, H + .085), side=s)
    ends(k, ("in", "in", (.5, length, H), "+y"), ("out", "out", (.5, 0, H), "-y")); k.collide((.13, 0, 0), (.87, length, .52))

def corner(k):
    """To the right as you look at its front; the other hand is its mirror."""
    C = Vector((1, 1, H)); out = lambda t: -turned(t)[1]; path, at = [], []
    for i in range(3):                                                                      # each rib lies between two lines side by side, so it is as wide outside as inside
        for t, off in ((0, 0), (0, .025), (1, 0), (2, 0)): path.append(turned((3 * i + t) / 9, off)); at.append(.25 * i + t / 12 + off)
    belt(k, path + [turned(1)], .75, at + [.75], curve(4)); rails(k, curve(8), (-1,), guide=curve(12)); rails(k, curve(5), (1,), lip=True); drums(k, path[:1] + [turned(1)], half=(RAIL - .022, RAIL - .017), held=(-1,))
    for t in (0, 1): p, a, _ = turned(t); k.box((.034, .050, .060), "cast_iron", at=p + a * .353 + a.cross(Z) * (1 - 2 * t) * ROUND - Z * (ROUND + .030), rot=Matrix((a, Z.cross(a), Z)).transposed(), bevel=0)      # the drums' inner bearings
    for t in (.32, .50, .68): spoke(k, C, out(t))
    for t in (.25, .75): stay(k, C + out(t) * .5, -out(t), Z, (-1,))
    for t in (.12, .88): legs(k, C + out(t) * .5, -out(t), sides=(-1,), tie=False)
    o = out(.5); stay(k, C + o * .5, -o, Z, (1,)); legs(k, C + o * .5, -o); comes_back(k, C + o * .5, -o); sign(k, C + o * .915 + Z * .085, 45, side=-1)
    ends(k, ("in", "in", (.5, 1, H), "+y"), ("out", "out", (1, .5, H), "+x")); k.collide((.13, .13, 0), (1, 1, .52))

def other_hand(k):
    with k.place((1, 0, 0), mirror=True): corner(k)

def slope(k, way=1):
    """way: 1 climbs towards the front, -1 comes down: turned half round, and the belt runs the other way."""
    with k.place((.5, 2, 0), turn=90 - 90 * way), k.place((-.5, -2, 0)):
        path = climb(); belt(k, path if way > 0 else [(p, -a, u) for p, a, u in path[::-1]], 4.25); rails(k, path); drums(k, path); (y0, z0), (y1, z1) = (3.55, .524), (.45, 1.476); on = lambda y: Vector((.5, y, H if y > 3.72 else 1.5 if y < .28 else z0 + (y0 - y) / (y0 - y1) * (z1 - z0))); d = Vector((0, y1 - y0, z1 - z0)).normalized(); u = Vector((0, d.z, -d.y))
        for i in range(12): y = 3.79 - i * .325; p = on(y); level = y > 3.72 or y < .28; roller(k, p, X, low=THICK if level else THICK / u.z + .001)
        for y in (3.86, 3.3, 2.6, 1.9, 1.2, .5, .14): level = y > 3.72 or y < .28; stay(k, on(y), X, Z if level else u)
        for y in (3.05, 2.1, 1.0): comes_back(k, on(y), X)
        for y in (3.72, 2.35, 1.2, .16): legs(k, on(y), X)
        for y, s in ((2.95, 1), (.85, -1)): sign(k, on(y) + X * .415 * way * s + u * .085, rot=Matrix((X * way, -d * way, u)).transposed(), side=s)
        for s in (-1, 1): k.bar((.5 + s * (RAIL + .036), 2.35, .20), (.5 + s * (RAIL + .036), 1.2, on(1.2).z - .20), .034, .010, up=X, edge=0); k.bar((.5 + s * (RAIL + .036), 1.2, .20), (.5 + s * (RAIL + .036), .16, 1.24), .034, .010, up=X, edge=0)      # the tall legs are braced
        ends(k, ("in" if way > 0 else "out", "in" if way > 0 else "out", (.5, 4, H), "+y"), ("out" if way > 0 else "in", "out" if way > 0 else "in", (.5, 0, H + 1), "-y")); [k.collide((.13, 3 - i, 0), (.87, 4 - i, z)) for i, z in enumerate((.70, .95, 1.25, 1.52))]

def table(k, belts, ways):
    """The frame of splitter and merger: a square bed on four legs. ways: whether things come in or go out, for each side from the front on to the right; belts: the sides where a belt goes through, the others have rollers. Rollers and drums run in the cheeks at its corners, and the cream guides go round on them."""
    for q, way in enumerate(ways):
        with k.place((.5, .5, 0), turn=q * 90):
            if q in belts: k.box((.87, .010, .040), "paint", at=(0, -.438, .14), bevel=0)
            else: k.beam((-.488, -.478, H - .100), (.488, -.478, H - .100), .076, "U", wide=.036, edge=0); [roller(k, Vector((0, y, H)), X, .028, .350, 0, n=7) for y in (-.4655, -.4075)]
            c = Vector((-.438, -.438, 0)); k.beam(c + Z * .010, c + Z * (H - .007), .052, "O", edge=.005); shoe(k, c, None, X + Y, (-1,)); k.extrude([(-.4985, H - .140), (-.362, H - .140), (-.362, H + .066), (-.4985, H - .012)], (.362, 0, 0), (.4985, 0, 0), "paint", up=Z, edge=0)      # the head of plate bolted on it, slanted like a desk
            path = [(Vector((-RAIL, -.5, H)), X, Z), (Vector((-RAIL, -RAIL, H)), X + Y, Z), (Vector((-.5, -RAIL, H)), Y, Z)]; sweep(k, path, [(-.030, -.135), (0, -.135), (0, .075), (-.030, .075)], "paint"); sweep(k, path, GUIDE, "trim", tone=.5)
            with k.place((.43, -.43, H + .029), rot=Matrix.Rotation(math.atan2(.078, .1365), 3, "X")): k.box((.116, .128, .009), "paint", at=(0, 0, -.004), bevel=0); k.arrow((0, 0, .005), way, .100); [nut(k, (e * .046, -.053, .005), Z, .007, 4) for e in (-1, 1)]      # the enamel plate with the arrow, as on every port

def splitter(k):
    table(k, (), ("out", "out", "in", "out")); C = Vector((.5, .5, 0))
    for q in range(4):                                                                      # plates between the round table and the rollers
        with k.place(C, turn=q * 90): k.extrude([(-.376, -.376), (0, -.376)] + [(-.346 * math.sin(i * math.pi / 8), -.346 * math.cos(i * math.pi / 8)) for i in range(5)] + [(-.376, 0)], (0, 0, H - .020), (0, 0, H - .009), "cast_iron", up=Y, edge=0)
    with k.moves("turntable", C + Z * H, (0, 0, 1), motion.setting(-90, 90, run=.5)):
        k.lathe([(0, .446), (.334, .446), (.334, .478), (.313, .478)], "trim", at=C, n=20, cap=False, tone=.5); k.lathe([(.313, .478), (0, .478)], "paint", at=C, n=20, cap=False); k.arrow(C + Vector((0, -.281, .478)), "out", .055)
        for i in (-2, -1, 0, 1, 2): y = i * .112; half = math.sqrt(.312 ** 2 - y * y); k.extrude([(.026 * math.cos(j * math.pi / 4), .026 * math.sin(j * math.pi / 4)) for j in range(5)], C + Vector((-half, y, .474)), C + Vector((half, y, .474)), "steel", up=Z, edge=0, smooth=True)      # the upper half of a roller; the table hides the rest
    k.bar(C - X * .475 + Z * .372, C + X * .475 + Z * .372, .10, .03, up=Z); k.lathe([(.06, .380), (.06, .448)], "cast_iron", at=C, n=10); motor(k, C + Z * .262, Z, .066, .098, -Y, 7)
    ends(k, ("in", "in", (.5, 1, H), "+y"), ("out", "out", (.5, 0, H), "-y"), ("left", "out", (0, .5, H), "-x"), ("right", "out", (1, .5, H), "+x")); k.collide((.02, .02, 0), (.98, .98, .52))

def merger(k):
    table(k, (0, 2), ("out", "in", "in", "in")); path = straight(1, 0); belt(k, path, 1); drums(k, path, half=.350, held=())
    for y in (.25, .5, .75): roller(k, Vector((.5, y, H)), X, half=.350)
    comes_back(k, Vector((.5, .5, H)), X, RAIL - .004)
    for s in (-1, 1): k.box((.030, .70, .112), "paint", at=(.5 + s * .351, .5, H - .124), bevel=0); k.box((.076, .94, .010), "steel", at=(.5 + s * .334, .5, H - .012), bevel=0)      # the rails go on under the slides
    for s, side in ((-1, "left_flap"), (1, "right_flap")):                                       # a flap on each side, hinged beside the belt, and the head that turns it
        p = Vector((.5 + s * .318, .5 + .23, H + .012)); k.lathe([(.010, -.03), (.010, .12)], "steel", at=p, n=6)
        with k.moves(side, p, (0, 0, 1), motion.setting(0, -s * 62, run=0), bearing=.04): k.bar(p + Vector((0, -.005, .052)), p + Vector((0, -.445, .052)), .095, .014, "trim", up=X, edge=.004, tone=.5); k.lathe([(.018, 0), (.018, .10)], "trim", at=p, n=8)
        k.lathe([(.034, .108), (.034, .152), (.022, .164)], "cast_iron", at=p, n=10); f = Vector((.5 + s * .348, .848, H)); k.box((.026, .026, .075), "paint", at=f + Z * .070, bevel=0); k.bar(f + Z * .139, p + Z * .127, .026, .012, "paint", up=Z, edge=0); w = Vector((.5 + s * .377, .877, 0)); k.pipe([w + Z * H, w + Z * (H + .125), p + Vector((s * .026, .010, .125))], .009, "steel", n=10, bend=0)
    ends(k, ("in", "in", (.5, 1, H), "+y"), ("out", "out", (.5, 0, H), "-y"), ("left", "in", (0, .5, H), "-x"), ("right", "in", (1, .5, H), "+x")); k.collide((.02, .02, 0), (.98, .98, .52))

def end(k):
    c, r, turn = Vector((.5, .14, H - ROUND)), .062, onto(X); path = straight(1, .08); rails(k, path, guide=straight(1, .12)); stay(k, Vector((.5, .42, H)), X, Z); drum(k, path[0], -1); roller(k, Vector((.5, .52, H)), X); legs(k, Vector((.5, .80, H)), X, tie=False); legs(k, Vector((.5, .26, H)), X)
    belt(k, straight(1, c.y), 1 - c.y, stop=True)
    with k.moves("drum", c, (1, 0, 0), motion.turn(142), bearing=.08):
        k.lathe([(ROUND - THICK - .001, -.31), (ROUND - THICK - .001, .31)], "steel", at=c, rot=turn, n=10); k.lathe([(.016, -.345), (.016, .426)], "steel", at=c, rot=turn, n=6); k.lathe([(r, -.018), (r, .018)], "trim", at=c + X * .405, rot=turn, n=11)
        for i in range(4): a = i * math.pi / 2 + .4; k.add([c + Vector((.4255, math.cos(a) * .039 + math.cos(j * math.pi / 3) * .012, math.sin(a) * .039 + math.sin(j * math.pi / 3) * .012)) for j in range(6)], [list(range(6))], "dark", back=False)
    bearing(k, c, -X); bearing(k, c, X, cap=False); k.lathe([(.026, 0), (.024, .034)], "cast_iron", at=c + X * (RAIL + .004), rot=turn, n=8); k.lathe([(.009, 0), (.009, .018)], "brass", at=c + Vector((RAIL + .026, 0, .024)), n=5)
    m = Vector((.725, .47, .175)); motor(k, m, X, .075, .14, -Y); k.box((.20, .13, .09), "paint", at=(m.x, m.y, .012), bevel=0, taper=(1, .75)); k.box((.27, .20, .014), "cast_iron", at=(m.x, m.y, 0), bevel=0); [nut(k, m + Vector((e * .115, e * .080, .014 - m.z)), Z, n=4) for e in (-1, 1)]
    k.lathe([(.013, .12), (.013, .204)], "steel", at=m, rot=turn, n=6); k.lathe([(.036, -.018), (.036, .018)], "trim", at=(.905, m.y, m.z), rot=turn, n=10); drive(k, c + X * .405, r, Vector((.905, m.y, m.z)), .036, 142)
    for mat, w, o, e in (("timber", .366, (.105, .150, .508, .655), .006), ("paint", .363, (.092, .107, .511, .648), 0)): k.extrude([(o[0], o[2]), (o[1], o[2]), (o[1], o[3]), (o[0], o[3])], (.5 - w, 0, 0), (.5 + w, 0, 0), mat, up=Z, edge=e)      # the buffer, close above the belt, and its plate
    for s in (-1, 1): k.box((.030, .034, .080), "paint", at=(.5 + s * RAIL, .127, .490), bevel=0); nut(k, (.5 + s * .24, .092, H + .08), -Y, .012, 5)
    k.mark((.5, .092, H + .080), .164, 10)
    sign(k, (.085, .62, H + .085), side=-1); ends(k, ("in", "in", (.5, 1, H), "+y")); k.hand("take off", (.5, .3, H + .1)); k.collide((.06, .06, 0), (.94, 1, .60))

def drive(k, a, ra, b, rb, turns, wide=.030, thick=.009):
    """The kit's belt round two pulleys, with a third of its corners. turns: of the pulley at a."""
    d = b - a; L = d.length; u = d / L; w = X.cross(u); q = math.asin((ra - rb) / L); loop = [(a, ra, math.pi / 2 - q + (math.pi + 2 * q) * i / 5) for i in range(6)] + [(b, rb, -math.pi / 2 + q + (math.pi - 2 * q) * i / 4) for i in range(5)]; vs, run, s, last = [], [], 0.0, None
    for c, r, t in loop + loop[:1]:
        o = u * math.cos(t) + w * math.sin(t); p = c + o * r; s += (p - last).length if last else 0; last = p
        for h, x in ((0, -1), (0, 1), (thick, 1), (thick, -1)): vs.append(p + o * h + X * x * wide / 2); run.append((s, math.tau * ra * turns / 60))
    k.add(vs, [[i * 4 + e, (i + 1) * 4 + e, (i + 1) * 4 + (e + 1) % 4, i * 4 + (e + 1) % 4] for i in range(len(loop)) for e in range(4)], "belt", along=run, loose=True, smooth=True)

PIECES = {"belt_1": dict(cells=(1, 1, 1), build=lambda k: run(k, 1), triangles=1500), "belt_4": dict(cells=(1, 4, 1), build=lambda k: run(k, 4), triangles=6000), "belt_right": dict(cells=(1, 1, 1), build=corner, triangles=1500), "belt_left": dict(cells=(1, 1, 1), build=other_hand, triangles=1500),
          "belt_slope": dict(cells=(1, 4, 2), build=slope, triangles=6000), "belt_slope_down": dict(cells=(1, 4, 2), build=lambda k: slope(k, -1), triangles=6000), "belt_splitter": dict(cells=(1, 1, 1), build=splitter, triangles=1500), "belt_merger": dict(cells=(1, 1, 1), build=merger, triangles=1500), "belt_end": dict(cells=(1, 1, 1), build=end, triangles=1500)}
# for the pictures: down the slope, through merger and splitter, straight on and round the corner, to two ends; and a belt by itself
LAYOUT = [("belt_slope_down", (2, 5, 0), 0), ("belt_merger", (2, 4, 0), 0), ("belt_1", (2, 3, 0), 0), ("belt_splitter", (2, 2, 0), 0), ("belt_left", (3, 2, 0), 1), ("belt_end", (3, 1, 0), 0), ("belt_1", (2, 1, 0), 0), ("belt_end", (2, 0, 0), 0), ("belt_4", (0, 0, 0), 0)]
