"""Railway, a set of four on standard gauge: it carries thousands of tonnes across the map where belts would be too long.
How it works: 1. A belt brings ore to the port at the back of the loading station; a belt with cleats climbs with it into a hood, and a chute leads it over the rim into the bin above the track.
2. The bin holds one wagon's load. The man on the platform sees over the wagon's rim; his lever swings the two jaws of the gate apart, the ore falls, and the locomotive draws the wagon on under it.
3. The locomotive is diesel-electric: a diesel engine and a generator under the long hood, a motor on each of its four axles; the radiator stands at the end of the hood, the fan on the roof draws air through it.
4. Over the pit somebody pulls the lever on the wagon: four doors in its floor swing down, the sloping ends let everything slide out through the grid between the rails. The pit is deepest at its far end:
from there a covered trough leads under the rail into the foot of a bucket lift, and from the lift's head the ore slides down to the port on the left.
Why this size: track 3 x 4 x 1, sleepers 2.5 m long on a bed of broken stone 3 m wide, six in 4 m as on a main line. Wagon 3 x 10 x 4: the American twin hopper of about 1920, 42 cubic metres, 50 tonnes on four axles; its length is two slopes of 36 degrees, or ore would stay in it.
Locomotive 3 x 12 x 4: a shunter of 600 hp and 70 tonnes; engine, generator and radiator in a row make the hood 7 m long, behind it a cab of 2.8 m. Both are as wide and as high as a railway lets them be.
Loading station 6 x 16 x 8 instead of 4 x 16 x 6. Width: 3 m for the track must be whole cells, so 1 m for the legs and the lift on the left and 2 m for belt, stair and platform on the right. Height: 4.4 m are free under the gate,
and a bin for 50 tonnes of ore, 24 cubic metres, is 2.7 m high if it is no longer than half a wagon; the belt must end 1 m above it. It climbs 8 m on 11 m of ground, 36 degrees, twice what a smooth belt can do: hence the cleats.
Length: from the middle of the gate to the pit it is 10 m, one wagon, so one empties while the next is filled. The lift is 4.2 m high, so that its chute falls at 44 degrees along the pit."""
FAMILY = "move"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
TOP, R, MID = .40, .46, 1.5                                 # top of the rail above the ground; radius of a wheel; middle of a vehicle and of the track piece
COUPLER = 1.05                                              # its height above the rail

# ---- cheap shapes ----
def block(k, lo, hi, mat="paint", bevel=0, **q): k.box([b - a for a, b in zip(lo, hi)], mat, at=((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]), bevel=bevel, **q)
def tube(k, a, b, r=.018, mat="paint", n=None, **q): k.rod(a, b, r, mat, n=n or (5 if k.name == "loading_station" else 6), bevel=0, **q)
def across(k, outline, x0, x1, mat="paint", **q): k.extrude(outline, (min(x0, x1), 0, 0), (max(x0, x1), 0, 0), mat, up=Z, edge=0, **q)      # outline: (y, z), anticlockwise as seen from +x
def lengthwise(k, outline, x, y0, y1, mat="paint", **q): k.extrude(outline, (x, y0, 0), (x, y1, 0), mat, up=Z, edge=0, **q)                 # outline: (from the middle, z), the same left and right

def studs(k, rows, out, r=.016, mat="paint"):
    """Rivets of six smooth faces, in rows (from, to, how many) on a plate that looks to `out`."""
    o = Vector(out).normalized(); s = o.orthogonal().normalized(); t = o.cross(s); vs, fs = [], []
    for a, b, n in rows:
        for i in range(n): p = Vector(a).lerp(Vector(b), (i + .5) / n); c = len(vs); vs += [p + (s * math.cos(j * math.pi / 3) + t * math.sin(j * math.pi / 3)) * r for j in range(6)] + [p + o * r * .55]; fs += [[c + j, c + (j + 1) % 6, c + 6] for j in range(6)]
    k.add(vs, fs, mat, back=False, smooth=True)

def fence(k, points, high=1.0, knee=True, gap=1.4):
    """A hand rail on posts along points at floor height."""
    P = [Vector(p) for p in points]
    for a, b in zip(P, P[1:]):
        n = max(1, round((b - a).length / gap)); [tube(k, a.lerp(b, i / n) - Z * .01, a.lerp(b, i / n) + Z * high) for i in range(n + (b == P[-1]))]
        for h in (high, high * .52) if knee else (high,): tube(k, a + Z * h, b + Z * h, .020 if h == high else .014)

def stones(k, spot, rise, grid, mat="ore", rough=.05, big=1.0):
    """Broken stone in a large bin, about 10 triangles a stone; the kit's rubble() has none over .16 m. spot(u, v, h) and rise(u, v) as there. Small ones lie beside large ones, each tilted its own way and in a shade of its own, dark between them."""
    nu, nv = grid; r = k.dice("stones", Vector(spot(0, 0, 0)), nu, nv).uniform; hold = lambda t: min(1, max(0, t)); at = lambda u, v, h: Vector(spot(hold(u), hold(v), h)); mu, mv = max(2, round(nu * .6)), max(2, round(nv * .6))
    U, V = at(1, .5, 0) - at(0, .5, 0), at(.5, 1, 0) - at(.5, 0, 0); way = (lambda f: f) if U.cross(V).z > 0 else (lambda f: f[::-1]); d = (U.length / nu + V.length / nv) / 2 * big; edge = lambda t, n: min(1 - .002 * n, max(.002 * n, t))
    k.add([at(i / mu, j / mv, max(.001, rise(i / mu, j / mv) - rough * .6)) for i in range(mu + 1) for j in range(mv + 1)], [way([c, c + mv + 1, c + mv + 2, c + 1]) for i in range(mu) for j in range(mv) for c in [i * (mv + 1) + j]], mat, soot=.8, tone=0, back=False, loose=True)
    for i in range(nu):
        for j in range(nv):
            u, v, s = (i + .5 + r(-.36, .36)) / nu, (j + .5 + r(-.36, .36)) / nv, d * (r(.62, .95) if r(0, 1) < .62 else r(1.05, 1.42)); m = Matrix.Rotation(r(0, 6.3), 3, "Z") @ Matrix.Rotation(r(-.55, .55), 3, "X"); top = rise(u, v) + r(-1, .2) * rough; vs = []
            for z in (-1, 1):
                for q in range(4): t = (q + z * .25 + r(-.17, .17)) * math.pi / 2; w = m @ Vector((math.cos(t) * s * (r(.58, .82) if z < 0 else r(.40, .70)), math.sin(t) * s * (r(.52, .76) if z < 0 else r(.36, .62)), z * s * r(.20, .42))); vs.append(at(edge(u + w.x / U.length if abs(U.x) > .1 else u + w.y / U.length, q + 2 + 2 * z), edge(v + w.y / V.length if abs(U.x) > .1 else v + w.x / V.length, 5 - q + z), max(.001, top + w.z)))
            k.add(vs, [way(f) for f in [[3, 2, 1, 0], [4, 5, 6, 7]] + [f for q in range(4) for f in ([q, (q + 1) % 4, 4 + q], [(q + 1) % 4, 4 + (q + 1) % 4, 4 + q])]], mat, soot=r(0, .5), loose=True)

def pocket(k, spot, kind):
    """A cleat across the belt and the ore that lies against it: a small uneven heap, highest at the cleat, two kinds by turns. spot(x across, y up the belt, h above it)."""
    r = k.dice("pocket", kind).uniform; xs, ys, high = (-.25, -.10, .08, .25), (.012, .12, .27, .46), (.12, .17, .10, 0)
    k.add([spot(x, y, h) for x in (-.27, .27) for y, h in ((-.013, 0), (-.013, .115), (.013, .115), (.013, 0))], [[0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 2, 1, 0], [4, 5, 6, 7]], "steel", loose=True, back=False)
    P = [spot(x + r(-.04, .04) * (0 < i < 3), y + r(-.03, .03) * (0 < j < 3), max(.002, high[j] * (.5 if i in (0, 3) else 1) * r(.65, 1.15))) for i, x in enumerate(xs) for j, y in enumerate(ys)]
    for i in range(3):
        for j in range(3): c = 4 * i + j; [k.add([P[a] for a in f], [[0, 1, 2]], "ore", soot=r(0, .5), back=False, loose=True) for f in ((c, c + 1, c + 5), (c, c + 5, c + 4))]

def engine(k, at, axis, r=.13, long=.42):
    """A motor for few triangles: a ribbed case between two shields. at: its middle."""
    at, a = Vector(at), Vector(axis); k.extrude([(q * math.cos(i * math.pi / 10), q * math.sin(i * math.pi / 10)) for i in range(20) for q in [r * (1 - .13 * (i % 2))]], at - a * long * .34, at + a * long * .34, "paint", up=Z, edge=0)
    for e in (-1, 1): k.lathe([(0, e * long * .33), (r * .97, e * long * .33), (r * .95, e * long * .42), (r * .55, e * long * .5), (0, e * long * .5)], "paint", at=at, rot=onto(a), n=9, cap=False)

def louvres(k, x, y, wide, high, n, z=.018, deep=.035):
    """Slats that lean out of a plate and keep the rain out, in the space of k.face: x, y their middle."""
    h, vs, fs = high / n, [], []
    for i in range(n): b, t, c = y - high / 2 + i * h, y - high / 2 + (i + .92) * h, len(vs); vs += [(x - wide / 2, t, z), (x + wide / 2, t, z), (x + wide / 2, b, z + deep), (x - wide / 2, b, z + deep), (x - wide / 2, b, z), (x + wide / 2, b, z)]; fs += [[c + j for j in f] for f in ((3, 2, 1, 0), (4, 5, 2, 3), (4, 3, 0), (1, 2, 5))]
    k.add(vs, fs, "paint", back=False)

def light(k, at, axis, r=.15, mat="lamp"):
    """A lamp in an iron can with a cream ring."""
    with k.face(at, axis): k.lathe([(0, -.24), (r * .6, -.24), (r, -.10), (r, .02), (0, .02)], "cast_iron", n=12, cap=False); k.lathe([(r * .88, .015), (r * 1.10, .015), (r * 1.10, .050), (r * .88, .050)], "trim", n=14, closed=True); k.lathe([(0, .030), (r * .90, .024)], mat, n=14, cap=False)

def window(k, at, axis, wide, high):
    with k.face(at, axis): k.box((wide + .10, high + .10, .016), "trim", bevel=0); k.box((wide, high, .022), "glass", bevel=0)

# ---- what both vehicles stand on, and what joins them ----
def wheels(k, name, y):
    """Two wheels on an axle. The flanges are parts of the body: they are round, so nobody sees that they stand still; and they are cut off level with the rail, because nothing may reach below z 0."""
    c = (MID, y, R)
    with k.moves(name, c, X, motion.turn(60)):
        tube(k, (MID - .97, y, R), (MID + .97, y, R), .07, "steel", 10)
        for s in (-1, 1):
            rot = onto(X * s); k.lathe([(0, .714), (R, .714), (R, .815), (.390, .815), (.365, .780), (.150, .780), (.125, .845), (0, .845)], "steel", at=c, rot=rot, n=24, cap=False)
            k.add([(.255 * math.cos(a) + .058 * math.cos(b), .255 * math.sin(a) + .058 * math.sin(b), .782) for i in range(5) for a in [i * math.tau / 5] for b in [j * math.tau / 8 for j in range(8)]], [[8 * i + j for j in range(8)] for i in range(5)], "dark", m=Matrix.Translation(c) @ rot.to_4x4(), back=False)
    f = R + .028; a = math.asin(R / f); ring = [(y + f * math.cos(t), R + f * math.sin(t)) for t in [-a + (math.pi + 2 * a) * i / 22 for i in range(23)]]
    for s in (-1, 1): across(k, ring, MID + s * .680, MID + s * .712, "steel")

def truck(k, y, base, under, shape):
    """A frame on two axles that turns under the vehicle. base: from axle to axle; under: what it carries; shape: its side, (along, z)."""
    for s in (-1, 1):
        across(k, [(y + a, z) for a, z in shape], MID + s * .885, MID + s * .975, "cast_iron")
        for e in (-1, 1): block(k, (MID + s * .97 - .11, y + e * base / 2 - .13, R - .16), (MID + s * .97 + .11, y + e * base / 2 + .13, R + .15), "cast_iron", .010); block(k, (MID + s * 1.085 - .012, y + e * base / 2 - .09, R - .10), (MID + s * 1.085 + .012, y + e * base / 2 + .09, R + .10), "steel")
        for e in (-1, 0, 1): tube(k, (MID + s * 1.01, y + e * .125, .30), (MID + s * 1.01, y + e * .125, .60), .052, "steel", 8)
        for z in (.27, .60): block(k, (MID + s * 1.01 - .07, y - .22, z), (MID + s * 1.01 + .07, y + .22, z + .035), "cast_iron")
    block(k, (MID - .96, y - .19, .50), (MID + .96, y + .19, .78), "cast_iron"); tube(k, (MID, y, .76), (MID, y, under + .01), .20, "cast_iron", 12)

def coupler(k, side, name, deep):
    """In the middle of an end, its face exactly on the edge of the cells. deep: from there to the end of the frame. A hose for the brakes hangs beside it."""
    with k.on(side, MID):
        k.box((.40, .06, .34), "trim", at=(0, deep - .02, COUPLER - .17), bevel=0); k.box((.26, .06, .24), "dark", at=(0, deep - .025, COUPLER - .12), bevel=0); k.box((.14, deep - .16, .17), "cast_iron", at=(0, (deep + .16) / 2, COUPLER - .085), bevel=0)
        k.extrude([(-.12, .26), (-.14, .12), (-.20, .03), (-.15, .0), (-.05, .06), (.0, .10), (.03, .0), (.12, .0), (.17, .06), (.12, .26)], (0, 0, COUPLER - .15), (0, 0, COUPLER + .15), "cast_iron", up=Y, edge=0)
        block(k, (.035, .012, COUPLER - .11), (.150, .075, COUPLER + .11), "steel"); tube(k, (.085, .075, COUPLER - .19), (.085, .075, COUPLER + .19), .030, "steel", 8); tube(k, (.06, .20, COUPLER + .24), (-1.22, deep - .05, COUPLER + .24), .013, "steel"); tube(k, (-1.22, deep - .05, COUPLER + .25), (-1.22, deep - .10, COUPLER - .10), .013, "steel"); tube(k, (.06, .20, COUPLER + .25), (.06, .20, COUPLER + .14), .013, "steel"); block(k, (-1.10, deep - .06, COUPLER + .20), (-1.05, deep + .02, COUPLER + .28), "cast_iron")
        k.pipe([(.36, deep + .02, COUPLER - .06), (.36, deep - .20, COUPLER - .08), (.30, .10, COUPLER - .42)], .024, "belt", n=6, bend=.10); k.port("rope", name, (0, 0, COUPLER), "-y")

# ---- the pieces ----
def track(k):
    """Two rails on six sleepers in a bed of broken stone. Every line across it is the same at both ends, so pieces join without a seam."""
    r = k.dice("bed", 1.0).uniform; cols = [-1.49, -1.43, -1.36, -1.29, -1.10, -.92, -.62, -.42, -.20, .0, .20, .42, .62, .92, 1.10, 1.29, 1.36, 1.43, 1.49]; n, rows, V = len(cols), 21, []
    noise = [[(r(-.05, .05), r(-.07, .07), r(-.045, .030)) for _ in cols] for _ in range(rows)]
    for j in range(rows + 1):
        for i, x in enumerate(cols): a, b, c = noise[j % rows][i]; edge = i in (0, n - 1); z = 0 if edge else min(.205, (1.49 - abs(x)) * 1.05) + c; V.append((MID + x + (0 if edge else a * .7), min(4, max(0, 4 * j / rows + (b if 0 < j < rows else 0))), max(0, z)))
    foot = len(V); V += [(V[j * n + i][0], 4.0 * (j > 0), 0) for j in (0, rows) for i in range(n)]
    faces = [f for j in range(rows) for i in range(n - 1) for q in [(j * n + i, j * n + i + 1, (j + 1) * n + i + 1, (j + 1) * n + i)] for f in ((q[0], q[1], q[2]), (q[0], q[2], q[3]))] + [f for i in range(1, n - 2) for f in ((foot + i, foot + i + 1, i + 1, i), (rows * n + i, rows * n + i + 1, foot + n + i + 1, foot + n + i))]
    for f in faces: k.add([V[c] for c in f], [list(range(len(f)))], "stone", soot=r(0, 1) ** 2 * .75, back=False)      # each face in a shade of its own: that makes single stones of them
    for i in range(6):
        y = (i + .5) * 4 / 6; block(k, (MID - 1.25, y - .125, .07), (MID + 1.25, y + .125, .234), "timber", .010)
        for s in (-1, 1): x = MID + s * .7525; block(k, (x - .15, y - .09, .230), (x + .15, y + .09, .250), "cast_iron"); [block(k, (x + e * .082 - .022, y + e * .04 - .02, .248), (x + e * .082 + .022, y + e * .04 + .02, .276), "steel") for e in (-1, 1)]
    half = [(.066, .248), (.066, .259), (.012, .274), (.008, .290), (.008, .354), (.035, .364), (.035, .394), (.029, .400)]
    for s in (-1, 1): lengthwise(k, half + [(-x, z) for x, z in half[::-1]], MID + s * .7525, 0, 4, "steel")
    k.port("rope", "rail_front", (MID, 0, TOP), "-y"); k.port("rope", "rail_back", (MID, 4, TOP), "+y"); k.collide((0, 0, 0), (3, 4, .34))

def locomotive(k):
    # 1. two trucks, the frame with its end beams, tank and air bottles between the trucks
    for i, y in enumerate((1.55, 3.75, 8.25, 10.45), 1): wheels(k, f"axle_{i}", y)
    for y in (2.65, 9.35): truck(k, y, 2.2, 1.0, [(-1.42, .36), (-.78, .36), (-.48, .22), (.48, .22), (.78, .36), (1.42, .36), (1.42, .60), (.75, .88), (-.75, .88), (-1.42, .60)])
    coupler(k, "-y", "coupler_front", .50); coupler(k, "+y", "coupler_back", .50)
    block(k, (1.15, .55, .98), (1.85, 11.45, 1.41), "cast_iron"); block(k, (.07, .50, 1.40), (2.93, 11.50, 1.435), "steel")
    for x in (.09, 2.79): block(k, (x, .55, 1.16), (x + .12, 11.45, 1.41), "cast_iron")
    for y in (.50, 11.38): block(k, (.08, y, .84), (2.92, y + .12, 1.405), "paint", .012); [block(k, (x, y + (-.22 if y < 6 else .06), .27), (x + .85, y + (.06 if y < 6 else .34), .31), "timber") for x in (.16, 1.99)]; [block(k, (x, y + .03, .30), (x + .05, y + .06, .86), "cast_iron") for x in (.22, .90, 2.05, 2.73)]
    tank = [(-1.02, 1.0), (-1.02, .55), (-.82, .36), (.82, .36), (1.02, .55), (1.02, 1.0)]; lengthwise(k, tank, MID, 4.62, 7.38, "paint"); [lengthwise(k, [(x * 1.012, z - .012) for x, z in tank], MID, y, y + .07, "cast_iron") for y in (5.1, 6.83)]
    for s in (-1, 1): tube(k, (MID + s * 1.20, 4.55, 1.02), (MID + s * 1.20, 7.45, 1.02), .145, "cast_iron", 12); [block(k, (MID + s * 1.20 - .03, y, 1.10), (MID + s * 1.20 + .03, y + .06, 1.41), "cast_iron") for y in (4.9, 7.0)]; tube(k, (MID + s * .90, 6.0, .70), (MID + s * 1.09, 6.0, .80), .045, "brass", 8)
    for y, s in ((.50, -1), (11.50, 1)): studs(k, [((MID + e * .30, y, z), (MID + e * 1.38, y, z), 8) for e in (-1, 1) for z in (.90, 1.34)], (0, s, 0), .020)
    # 2. the hood: doors with louvres all along it, the radiator behind its grille at the end, fan and exhaust on the roof
    lengthwise(k, [(-.86, 1.42), (.86, 1.42), (.86, 3.02), (.79, 3.21), (.60, 3.32), (-.60, 3.32), (-.79, 3.21), (-.86, 3.02)], MID, 1.15, 8.2)
    for s in (-1, 1):
        for i in range(7):
            with k.face((MID + s * .858, 2.72 + i * .80, 2.30), (s, 0, 0)): k.box((.75, 1.46, .018), "paint", bevel=0); louvres(k, 0, .44, .56, .46, 6); louvres(k, 0, -.38, .56, .52, 6); k.box((.035, .13, .030), "steel", at=(.31, -.02 + .25, .016), bevel=0)
        with k.face((MID + s * .858, 1.75, 2.30), (s, 0, 0)): k.box((.98, 1.46, .018), "paint", bevel=0); louvres(k, 0, .44, .82, .46, 5, deep=.045); louvres(k, 0, -.38, .82, .52, 5, deep=.045)
        block(k, (MID + s * .880 - .006, 1.15, 1.60 + .57), (MID + s * .880 + .006, 8.2, 1.60 + .69), "trim")
    with k.face((MID, 1.15, 2.30), (0, -1, 0)):
        k.box((1.42, 1.56, .012), "dark", bevel=0); [k.box((.028, 1.48, .030), "steel", at=(x * .108, 0, .012), bevel=0) for x in range(-6, 7)]; [k.box((1.54, .09, .06), "trim", at=(0, y, 0), bevel=0) for y in (-.79, .79)]; [k.box((.09, 1.50, .06), "trim", at=(x, 0, 0), bevel=0) for x in (-.725, .725)]
    k.box((.22, .20, .18), "cast_iron", at=(MID, 1.32, 3.31), bevel=0); light(k, (MID, 1.26, 3.60), (0, -1, 0), .16)
    fan = (MID, 2.05, 3.40); k.lathe([(.60, -.10), (.60, .10), (.55, .10), (.55, -.10)], "trim", at=fan, n=22, closed=True); k.lathe([(0, -.072), (.56, -.072)], "dark", at=fan, n=22, cap=False)
    with k.moves("fan", fan, Z, motion.turn(150)):
        k.rod(Vector(fan) - Z * .06, Vector(fan) + Z * .05, .09, "steel", n=10, bevel=0)
        for i in range(6): k.box((.44, .17, .014), "steel", at=Vector(fan) + Matrix.Rotation(i * math.pi / 3, 3, "Z") @ Vector((.29, 0, -.007)), rot=Matrix.Rotation(i * math.pi / 3, 3, "Z") @ Matrix.Rotation(math.radians(24), 3, "X"), bevel=0)
    tube(k, Vector(fan) - Z * .10, Vector(fan) - Z * .055, .05, "cast_iron", 8); [k.bar(Vector(fan) + Vector((-.58, y, .098)), Vector(fan) + Vector((.58, y, .098)), .022, .014, "steel", up=Z, edge=0) for y in (-.2, .2)]
    tube(k, (MID, 5.1, 3.30), (MID, 5.1, 3.70), .13, "cast_iron", 12, soot=.5); k.lathe([(0, 3.702), (.10, 3.702)], "dark", at=(MID, 5.1, 0), n=12, cap=False); block(k, (MID - .24, 4.8, 3.31), (MID + .24, 5.4, 3.36), "cast_iron")
    # 3. the cab: windows all round, over the hood too; a door at the back, a lamp there as well
    block(k, (.08, 8.16, 1.43), (2.92, 10.95, 3.46), "paint", .02); lengthwise(k, [(-1.45, 3.42), (1.45, 3.42), (1.45, 3.50), (1.12, 3.68), (.58, 3.80), (0, 3.84), (-.58, 3.80), (-1.12, 3.68), (-1.45, 3.50)], MID, 8.02, 11.10, "cast_iron")
    for s in (-1, 1):
        for y in (8.98, 10.12): window(k, (MID + s * 1.418, y, 2.90), (s, 0, 0), .86, .70)
        
        with k.face((MID + s * 1.14, 8.16, 2.41), (0, -1, 0)): k.box((.50, 1.94, .012), "trim", bevel=0); k.box((.42, 1.87, .024), "paint", bevel=0); k.box((.34, .72, .030), "trim", at=(0, .46, 0), bevel=0); k.box((.25, .63, .036), "glass", at=(0, .46, 0), bevel=0); k.box((.03, .13, .05), "brass", at=(s * .17, -.08, .02), bevel=0)
        window(k, (MID + s * .98, 10.948, 2.92), (0, 1, 0), .56, .66); block(k, (MID + s * 1.422 - .008, 8.16, 2.17), (MID + s * 1.422 + .008, 10.95, 2.29), "trim")
    block(k, (.08, 10.945, 2.17), (2.92, 10.957, 2.29), "trim")
    with k.face((MID, 10.95, 2.44), (0, 1, 0)): k.box((.74, 1.92, .024), "paint", bevel=0); k.box((.56, .72, .032), "trim", at=(0, .48, 0), bevel=0); k.box((.46, .62, .038), "glass", at=(0, .48, 0), bevel=0); k.box((.10, .03, .06), "brass", at=(.27, -.10, .02), bevel=0)
    light(k, (MID + .75, 11.08, 3.58), (0, 1, 0), .13); k.nameplate((.078, 9.55, 1.86), (-1, 0, 0), .36)
    # 4. steps at the four corners, hand rails along the way beside the hood and across the ends
    for x, s in ((.07, 1), (2.93, -1)):
        for y0, y1 in ((.63, .99), (11.01, 11.37)): [block(k, (min(x + s * .01, x + s * .29), y0, z), (max(x + s * .01, x + s * .29), y1, z + .03), "steel") for z in (.34, .70, 1.05)]; [block(k, (min(x, x + s * .30), y, .325), (max(x, x + s * .30), y + .018, 1.18), "cast_iron") for y in (y0 - .012, y1 - .006)]
        e = x + s * .06; fence(k, [(e, 1.10, 1.43), (e, 8.14, 1.43)], 1.0, False, 1.42); fence(k, [(e, .57, 1.43), (e + s * .85, .57, 1.43)], 1.0, True, .9); fence(k, [(e, 11.44, 1.43), (e + s * .85, 11.44, 1.43)], 1.0, True, .9)
    for y in (11.0,): k.hand("driver", (MID, 11.5, 2.4), "+y")
    k.collide((.05, 0, 0), (2.95, 12, 1.44)); k.collide((.62, 1.05, 1.44), (2.38, 8.2, 3.35)); k.collide((.05, 8.1, 1.44), (2.95, 11.1, 3.85))

def wagon(k):
    # 1. two trucks, a beam from coupler to coupler, side and end sills
    for i, y in enumerate((1.01, 2.69, 7.31, 8.99), 1): wheels(k, f"axle_{i}", y)
    for y in (1.85, 8.15): truck(k, y, 1.68, .92, [(-1.08, .36), (-.60, .36), (-.32, .20), (.32, .20), (.60, .36), (1.08, .36), (1.08, .58), (.52, .82), (-.52, .82), (-1.08, .58)])
    coupler(k, "-y", "coupler_front", .50); coupler(k, "+y", "coupler_back", .50); block(k, (1.34, .55, .90), (1.66, 9.45, 1.18), "cast_iron")
    for x in (.11, 2.79): block(k, (x, .55, 1.02), (x + .10, 9.45, 1.21), "paint")
    for y in (.50, 9.38): block(k, (.08, y, .98), (2.92, y + .12, 1.27), "paint", .010)
    # 2. the body: its floor is a W, from both ends down to the doors and up to a ridge in the middle
    lip, slope = 3.96, lambda y: 2.80 - (y - .65) * 2.40 / 3.31; far = lambda y: 10 - y; S = [(.65, 3.20), (.65, 2.80), (lip, .40), (4.06, .40), (5.0, 1.34)]; S += [(far(y), z) for y, z in S[:4][::-1]]
    for x in (.125, 2.860): across(k, S, x, x + .015)
    block(k, (.05, .59, 3.16), (.16, 9.41, 3.26), "paint", .008); block(k, (2.84, .59, 3.16), (2.95, 9.41, 3.26), "paint", .008)
    for e, f in ((1, lambda y: y), (-1, far)):
        q = lambda y, z, x=MID: (x, f(y), z); block(k, (.13, min(f(.65), f(.665)), 2.78), (2.87, max(f(.65), f(.665)), 3.20)); block(k, (.155, min(f(.60), f(.70)), 3.165), (2.845, max(f(.60), f(.70)), 3.255), "paint")
        k.bar(q(.655, 2.80), q(lip, .403), 2.73, .015, up=Z, edge=0); k.bar(q(4.56, .955), q(5.0, 1.395), 2.73, .015, up=Z, edge=0); k.bar(q(4.57, .965), q(3.985, .380), .36, .020, up=Z, edge=0); tube(k, q(4.57, .965, .12), q(4.57, .965, 2.88), .026, "steel", 8)
        for x in (.10, 2.90): k.bar(q(.68, 2.79, x), q(lip, .41, x), .05, .06, up=X, edge=0)
        for i, x in enumerate((.73, 2.27)):
            with k.moves(f"door_{(1 if e > 0 else 3) + i}", q(4.57, .965, x), X, motion.setting(0, 45 * e), bearing=.10): k.bar(q(4.556, .951, x), q(3.99, .385, x), 1.13, .018, "steel", up=Z, edge=0); [k.bar(q(4.54, .905, x + d), q(4.03, .395, x + d), .07, .05, "cast_iron", up=Z, edge=0) for d in (-.35, .35)]
        for x in (.92, 2.0): block(k, (x, min(f(.62), f(.70)), 1.26), (x + .08, max(f(.62), f(.70)), 2.79))
    # 3. ribs, those over the slopes end on them; rivets where they hold the sheet
    ribs = (.68, 1.55, 2.42, 3.28, 4.14, 5.0); rows = []
    for y in ribs + tuple(far(y) for y in ribs[:-1]):
        z = 1.20 if y in (.68, 9.32) else max(1.20, slope(min(y, far(y))) - .02)
        for x0, x1 in ((.055, .128), (2.872, 2.945)): block(k, (x0, y - .045, z), (x1, y + .045, 3.17))
        rows.append((y, z))
    for s, x in ((-1, .125), (1, 2.875)): studs(k, [((x, y + d, z + .05), (x, y + d, 3.12), max(2, round((3.1 - z) / .33))) for y, z in rows for d in (-.075, .075) if .7 < y + d < 9.3], (s, 0, 0), .017)
    # 4. ladder and brake wheel at the end, the lever for the doors under the side sill where a man on the ground can reach it
    for i in range(6): tube(k, (.065, .72, 1.42 + i * .30), (.065, 1.51, 1.42 + i * .30), .013, "steel"); tube(k, (2.935, 8.49, 1.42 + i * .30), (2.935, 9.28, 1.42 + i * .30), .013, "steel")
    block(k, (.050, 1.490, 1.19), (.080, 1.535, 2.20)); block(k, (2.920, 8.465, 1.19), (2.950, 8.510, 2.20))                  # the ladder's second upright: below the slope there is no rib its lower rungs could end on
    tube(k, (2.35, .56, 1.20), (2.35, .56, 3.52), .020, "steel"); block(k, (2.31, .55, 2.95), (2.39, .67, 2.99), "cast_iron"); k.lathe([(.20, 0), (.235, 0), (.235, .03), (.20, .03)], "trim", at=(2.35, .56, 3.49), n=16, closed=True); [k.bar(Vector((2.35, .56, 3.505)) - d * .21, Vector((2.35, .56, 3.505)) + d * .21, .03, w, "trim", up=Z, edge=0) for d, w in ((X, .015), (Y, .021))]
    with k.moves("lever", (.075, 5.0, 1.12), X, motion.setting(0, 60, run=0), bearing=.10): k.lever((.075, 5.0, 1.12), (.075, 5.16, .56), .013); k.rod((.055, 5.0, 1.12), (.112, 5.0, 1.12), .05, "cast_iron", n=10, bevel=0)
    for e in (-1, 1): tube(k, (.128, 5.0, 1.07), (.128, 5 + e * .43, .97), .016, "steel")
    k.hand("doors", (.06, 5.1, .65), "-x")
    # 5. the load, a part of its own: one long heap, highest where the gate stood over it
    low = lambda v: max(2.84, 3.175 - .725 * min(.02 + 8.66 * v, 8.68 - 8.66 * v))             # nothing of it lies lower: .37 above the sloping ends, so that it stays above them when it sinks
    with k.moves("load", (MID, 5, 3.0), Z, motion.level(.35)): stones(k, lambda u, v, h: (.145 + 2.71 * u, .67 + 8.66 * v, low(v) + h), lambda u, v: max(.004, 3.01 - low(v) + max(0, .70 - .50 * math.hypot(2.71 * (u - .5), 3.6 * (v - .5)))), (7, 21), rough=.07)
    k.collide((.05, 0, 0), (2.95, 10, 3.26))

def station(k):
    M, G = 2.5, 3.0                                           # middle of the track; of the gate, along it
    # 1. four legs on concrete, beams between them, crossed ties on the side where nobody works
    for x in (.6, 4.4):
        for y in (.75, 5.25): block(k, (x - .33, y - .33, 0), (x + .33, y + .33, .30), "concrete", .02); block(k, (x - .22, y - .22, .295), (x + .22, y + .22, .33), "cast_iron"); k.beam((x, y, .32), (x, y, 7.42), .28, "I", "paint", wide=.28, up=Y, edge=0)
        k.beam((x, .88, 4.60), (x, 5.12, 4.60), .26, "I", "paint", wide=.18, up=Z, edge=0)
    for y in (.75, 5.25): k.beam((.60, y, 4.60), (4.40, y, 4.60), .26, "I", "paint", wide=.18, up=Z, edge=0); [k.bar((M + s * 1.88, y, 6.15), (M + s * .30, y, 4.71), .10, .016, up=Y, edge=0) for s in (-1, 1)]
    for d, (a, b) in enumerate(((.40, 4.45), (4.45, .40))): k.bar((.59 + d * .02, .80, a), (.59 + d * .02, 5.20, b), .10, .016, up=X, edge=0)
    # 2. the hopper: straight walls with ribs above, a funnel below, down to the throat; ore in it, a cone where the chute throws it
    x0, x1, y0, y1, z0, z1, z2 = .86, 4.14, .60, 5.40, 5.15, 6.50, 7.40
    k.box((.84, 1.20, z1 - z0), "paint", at=(M, G, z0), bevel=0, taper=((x1 - x0) / .84, (y1 - y0) / 1.20)); block(k, (M - .42, G - .60, 4.72), (M + .42, G + .60, z0 + .02))
    for lo, hi in (((x0, y0 + .004, z1 - .01), (x0 + .02, y1 - .004, z2)), ((x1 - .02, y0 + .004, z1 - .01), (x1, y1 - .004, z2)), ((x0 + .004, y0, z1 - .01), (x1 - .004, y0 + .02, z2)), ((x0 + .004, y1 - .02, z1 - .01), (x1 - .004, y1, z2))): block(k, lo, hi)
    for z, h, o in ((z1 - .08, .16, .11), (z2 - .05, .10, .08)): block(k, (x0 - o, y0 - o, z), (x0 + .01, y1 + o, z + h)); block(k, (x1 - .01, y0 - o, z), (x1 + o, y1 + o, z + h)); block(k, (x0, y0 - o, z), (x1, y0 + .01, z + h)); block(k, (x0, y1 - .01, z), (x1, y1 + o, z + h))
    for i in range(6): y = y0 + .35 + i * (y1 - y0 - .7) / 5; [block(k, (min(x, x + s * .07), y - .04, z1), (max(x, x + s * .07), y + .04, z2 - .02)) for s, x in ((-1, x0), (1, x1))]
    for i in range(4): x = x0 + .4 + i * (x1 - x0 - .8) / 3; [block(k, (x - .04, min(y, y + s * .07), z1), (x + .04, max(y, y + s * .07), z2 - .02)) for s, y in ((-1, y0), (1, y1))]
    studs(k, [((x0 - .11, y0, z1), (x0 - .11, y1, z1), 12)], (-1, 0, 0), .020)
    for s, y in ((-1, y0 - .11), (1, y1 + .11)): studs(k, [((x0, y, z1), (x1, y, z1), 8)], (0, s, 0), .020)
    for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1)): k.beam((M + u * .42, G + v * .60, z0), (M + u * 1.64, G + v * 2.40, z1), .07, "O", "paint", edge=0)
    stones(k, lambda u, v, h: (x0 + .02 + (x1 - x0 - .04) * u, y0 + .02 + (y1 - y0 - .04) * v, 6.55 + h), lambda u, v: .05 + .37 * max(0, 1 - math.hypot(3.24 * (u - .70), 4.76 * (v - .655)) / 1.9), (7, 11), rough=.07, big=1.08)
    # 3. the gate: two jaws round one pin close the throat; the lever on the platform swings them apart by rods and a bell crank; a square chute under them keeps the ore together
    P = Vector((M, G, 5.05)); a = math.degrees(math.asin(.44 / .56))
    for s, n in ((1, "gate_right"), (-1, "gate_left")):
        with k.moves(n, P, Y, motion.setting(0, -43 * s), mates=("gate_left", "gate_right")):
            u, v = (270 - a, 269.4) if s > 0 else (270.6, 270 + a); k.lathe([(.545, -.70), (.565, -.70), (.565, .70), (.545, .70)], "steel", at=P, rot=onto(Y), n=6, a0=math.radians(u), a1=math.radians(v), closed=True)
            for e in (-1, 1): [k.bar(P + Y * e * (.665 + .012 * s), P + Vector((s * math.sin(math.radians(t)) * .55, e * (.665 + .012 * s), -math.cos(math.radians(t)) * .55)), .07, .010, "steel", up=Y, edge=0) for t in (4, a - 3)]
    tube(k, P - Y * .72, P + Y * .83, .045, "cast_iron", 10)
    for s in (-1, 1): block(k, (M + s * .6125 - .0075, G - .755, 4.42), (M + s * .6125 + .0075, G + .755, 4.63), "steel"); block(k, (M - .606, G + s * .7525 - .0075, 4.42), (M + .606, G + s * .7525 + .0075, 4.63), "steel"); [block(k, (M + s * .6125 - .018, G + e * .722 - .020, 4.60), (M + s * .6125 + .018, G + e * .722 + .020, 5.42)) for e in (-1, 1)]
    # 4. the platform on the right with stair, rail, lever, lamp and switchboard
    F = 2.88; block(k, (4.27, .49, F - .03), (5.99, 4.91, F), "steel")
    for lo, hi in (((4.29, .50), (5.97, .58)), ((4.29, 4.82), (5.97, 4.90)), ((5.90, .51), (5.98, 4.89)), ((4.28, .51), (4.36, 4.89))): block(k, (*lo, F - .17), (*hi, F - .02))
    S = 7.30                                                  # the upper platform, at the head of the belt
    for y, z in ((.62, F - .16), (3.64, S - .05), (5.20, S - .05)): block(k, (5.86, y - .05, .10), (5.96, y + .05, z)); block(k, (5.76, y - .15, 0), (5.99, y + .15, .12), "concrete")
    fence(k, [(5.76, 4.885, F), (5.94, 4.885, F), (5.94, .54, F), (4.62, .54, F)], 1.0); fence(k, [(4.32, 1.05, F), (4.32, 3.30, F)], 1.0); fence(k, [(4.32, 4.25, F), (4.32, 4.885, F), (5.04, 4.885, F)], 1.0)
    xs, ya, yb, n = 5.40, 8.90, 4.90, 16
    for i in range(1, n): block(k, (xs - .35, ya - .25 * i - .02, i * .18 - .03), (xs + .35, ya - .25 * (i - 1), i * .18), "steel")
    for s in (-1, 1):
        x = xs + s * .36; k.bar((x, ya - .08, .10), (x, yb + .02, F - .10), .22, .016, up=X, edge=0); p, q = Vector((x, ya - .15, .15)), Vector((x, yb, F)); [tube(k, p.lerp(q, t) - Z * .05, p.lerp(q, t) + Z * 1.0) for t in (0, .33, .67)]; [tube(k, p + Z * h, q + Z * h, r) for h, r in ((1.0, .020), (.52, .014))]
    Q = G + .80; k.box((.20, .24, .70), "cast_iron", at=(4.62, Q, F), bevel=.012, taper=.7); pin = Vector((4.62, Q, F + .76))
    with k.moves("gate_lever", pin, Y, motion.setting(-16, 24), bearing=.10): k.lever(pin, pin + Vector((.05, 0, .62)), .018); k.rod(pin - Y * .06, pin + Y * .06, .055, "steel", n=10, bevel=0)
    tube(k, pin + Vector((-.09, .10, -.04)), (4.50, Q + .10, 4.80), .016, "steel"); k.box((.12, .30, .16), "cast_iron", at=(4.45, Q, 4.70), bevel=0); tube(k, (4.46, Q, 4.84), (M + .30, Q, 4.84), .018, "steel"); k.bar(P + Y * .80, (M + .32, G + .80, 4.82), .07, .02, "cast_iron", up=Y, edge=0); tube(k, pin + Vector((-.09, .13, -.04)), pin + Vector((0, -.02, -.04)), .02, "cast_iron")
    light(k, (4.40, .56, 3.75), (0, -1, 0), .13, "signal"); block(k, (4.32, .585, 3.55), (4.48, .64, 3.95), "cast_iron")
    block(k, (5.50, 1.10, F), (5.88, 1.80, F + 1.15), "paint", .012); block(k, (5.485, 1.18, F + .42), (5.50, 1.72, F + 1.07), "slate"); tube(k, (5.49, 1.45, F + .92), (5.465, 1.45, F + .92), .034, "lamp", 9); [block(k, (5.455, y - .015, F + .52), (5.486, y + .015, F + .78), "copper") for y in (1.36, 1.54)]; k.wire_port("power", (5.69, 1.45, F + 1.148)); k.hand("gate_lever", (4.75, Q, F + 1.2), "+x")
    block(k, (5.878, 1.15, F + .07), (5.884, 1.75, F + 1.08), "dark"); block(k, (5.880, 1.17, F + .09), (5.898, 1.73, F + 1.06)); block(k, (5.895, 1.22, F + .52), (5.920, 1.25, F + .68), "brass"); [block(k, (5.895, 1.36, F + z), (5.901, 1.64, F + z + .03), "dark") for z in (.24, .31, .38)]      # its door and air slots; the same towards the front
    block(k, (5.55, 1.096, F + .07), (5.83, 1.102, F + 1.08), "dark"); block(k, (5.57, 1.082, F + .09), (5.81, 1.100, F + 1.06)); block(k, (5.60, 1.060, F + .52), (5.63, 1.085, F + .68), "brass")
    k.nameplate((5.12, .497, F - .095), wide=.24)
    # 5. the belt that climbs, with cleats, because it is steep: from the port behind to the bin's rim, on a frame with posts beside the stair's foot, not before it
    H, T = Vector((4.5, 4.30, 8.42)), Vector((4.5, 15.38, .30)); d = (H - T).normalized(); up = X.cross(d); up = up if up.z > 0 else -up; L = (H - T).length; on = lambda s, h=0, x=0: T + d * s + up * h + X * x
    k.item_port("+y", 1, "ore", "in", deep=.42, fine=True); k.belt_drive(H, .20, T, .20, X, width=.60, turns=48); tube(k, T - X * .40, T + X * .40, .192, "cast_iron", 12)
    for i in range(6): tube(k, on(1.1 + i * 2.0, .150, -.40), on(1.1 + i * 2.0, .150, .40), .046, "steel", 6)
    for i in range(3): tube(k, on(2.4 + i * 3.6, -.262, -.40), on(2.4 + i * 3.6, -.262, .40), .046, "steel", 6); [k.bar(on(2.4 + i * 3.6, .02, e * .39), on(2.4 + i * 3.6, -.31, e * .39), .06, .012, "paint", up=X, edge=0) for e in (-1, 1)]
    for s in (-1, 1):
        k.beam(on(-.15, .10, s * .40), on(L - .06, .10, s * .40), .20, "U", "paint", up=up, edge=0, wide=.07); k.bar(on(2.31, -.42, s * .40), on(10.49, -.42, s * .40), .07, .07, up=up, edge=0); q = [on(1.0 + i * 1.35, (.02, -.42)[i % 2], s * .40) for i in range(9)]; [k.bar(p, r, .045, .012, up=X, edge=0) for p, r in zip(q, q[1:])]
        block(k, (4.5 + s * .40 - .04, 15.33, .10), (4.5 + s * .40 + .04, 15.43, .36), "cast_iron"); block(k, (4.5 + s * .40 - .09, 15.21, 0), (4.5 + s * .40 + .09, 15.55, .11), "concrete")
        for y in (12.30, 9.35): z = on((T.y - y) / -d.y, -.42).z; block(k, (4.5 + s * .40 - .045, y - .045, .08), (4.5 + s * .40 + .045, y + .045, z + .03)); block(k, (4.5 + s * .40 - .11, y - .14, 0), (4.5 + s * .40 + .11, y + .14, .10), "concrete")
        block(k, (4.5 + s * .40 - .035, 5.16, S - .05), (4.5 + s * .40 + .035, 5.24, 7.78)); block(k, (4.5 + s * .40 - .035, 4.24, S - .01 if s > 0 else 7.42), (4.5 + s * .40 + .045, 4.36, 8.36)); block(k, (4.5 + s * .42 - .055, 4.20, 8.34), (4.5 + s * .42 + .055, 4.40, 8.51), "cast_iron")
    k.bar((4.12, 9.35, 2.3), (4.88, 9.35, 4.2), .06, .012, up=Y, edge=0); k.bar((4.88, 9.37, 2.3), (4.12, 9.37, 4.2), .06, .012, up=Y, edge=0); block(k, (4.10, 12.27, 1.45), (4.90, 12.33, 1.53)); block(k, (4.10, 9.32, 2.22), (4.90, 9.38, 2.32))
    with k.moves("ore_on_belt", on(.9, .22), d, motion.loop(1.4, 43)):
        for i in range(18): s = .18 + i * .70; pocket(k, lambda x, y, h: on(s + y, .207 + h, x), i % 2)
    # 6. its head: the belt runs into a hood, a chute leads the ore from there over the bin's rim; motor and gears stand beside it on a platform with a ladder up to it
    across(k, [(3.39, 8.10), (4.80, 8.02), (4.80, 8.86), (4.15, 8.88), (3.70, 8.76), (3.45, 8.50)], 4.13, 4.87); block(k, (4.15, 4.79, 8.04), (4.85, 4.812, 8.84), "trim"); block(k, (4.21, 4.80, 8.05), (4.79, 4.818, 8.77), "dark")
    lengthwise(k, [(.36, 7.50), (.36, 8.30), (-.36, 8.30), (-.36, 8.02)], 4.5, 3.40, 4.06); block(k, (4.122, 3.44, 7.58), (4.150, 4.02, 7.99), "trim"); block(k, (4.114, 3.48, 7.586), (4.146, 3.98, 7.95), "dark")
    k.chute((4.20, 3.73, 7.60), (3.40, 3.73, 7.027), .50, .17); [k.bar((4.13, 3.73 + e * .247, 7.761), (3.30, 3.73 + e * .247, 7.167), .030, .016, "trim", up=Z, edge=0) for e in (-1, 1)]; stones(k, lambda u, v, h: (4.12 - .68 * v, 3.51 + .44 * u, 7.555 - .487 * v + h), lambda u, v: .07 * (1 - (2 * u - 1) ** 2), (2, 3), rough=.02)
    for y in (3.64, 5.20): block(k, (4.13, y - .06, S - .16), (5.97, y + .06, S - .03))
    block(k, (4.80, 3.56, S - .03), (5.98, 5.30, S), "steel"); block(k, (5.90, 3.59, S - .15), (5.97, 5.27, S - .02))
    fence(k, [(5.44, 3.60, S), (4.99, 3.60, S)], 1.05); fence(k, [(5.94, 3.60, S), (5.94, 5.26, S), (4.99, 5.26, S)], 1.05, True, 1.7)
    tube(k, (4.05, 4.30, 8.42), (5.05, 4.30, 8.42), .035, "steel", 8); block(k, (5.00, 4.12, 8.21), (5.21, 4.48, 8.63), "paint", .012); engine(k, (5.41, 4.30, 8.42), X, .13, .42); block(k, (4.97, 4.13, 8.18), (5.63, 4.47, 8.215), "cast_iron")
    for x in (5.03, 5.52): block(k, (x, 4.18, S - .01), (x + .07, 4.42, 8.19))
    wire = [(5.84, 1.78, F + 1.0), (5.84, 3.575, F + 1.0), (5.84, 3.575, S - .10), (5.555, 4.166, S - .10), (5.555, 4.166, 8.36)]; [tube(k, p, q, .013, "steel", 4) for p, q in zip(wire, wire[1:])]      # from the switchboard to the motor
    for x in (5.50, 5.88): k.bar((x, 3.48, F), (x, 3.48, S + 1.0), .05, .014, up=X, edge=0)
    for i in range(15): tube(k, (5.50, 3.48, F + .28 * (i + 1)), (5.88, 3.48, F + .28 * (i + 1)), .013, "steel", 5)
    for z in (5.0, S - .10): block(k, (5.48, 3.46, z), (5.91, 3.60, z + .03), "cast_iron")
    # 7. the pit between the rails: a grid on dark, concrete on both sides of the track; the track piece runs through it
    block(k, (M - .67, 10.2, 0), (M + .67, 14.52, .262), "dark")
    for i in range(9): x = M + (i - 4) * .15; block(k, (x - .014, 10.15, .255), (x + .014, 14.52, .372), "steel")
    for i in range(6): y = 10.4 + i * .77; block(k, (M - .66, y - .02, .255), (M + .66, y + .02, .345), "cast_iron")
    block(k, (M - .67, 10.0, 0), (M + .67, 10.2, .365), "concrete"); block(k, (M - .67, 15.44, 0), (M + .67, 16.0, .365), "concrete")
    for s in (-1, 1): block(k, (M + s * 1.155 - .325, 10.0, 0), (M + s * 1.155 + .325, 16.0, .362), "concrete", .015)
    for i, (x, y) in enumerate(((2.2, 11.4), (2.75, 12.3), (2.1, 13.4))): k.lump((x, y, .37 + (.17, .13, .20)[i % 3] * .12), (.17, .13, .20)[i % 3])
    # 8. a covered trough leads from the low end of the pit under the rail into the foot of the bucket lift, which stands on the pit's own concrete
    block(k, (M - .67, 14.50, .10), (M + .67, 15.46, .385)); [block(k, (x - .10, 14.95, .38), (x + .10, 14.98, .42), "steel") for x in (M - .33, M + .33)]
    lengthwise(k, [(-.88, .30), (-.88, .74), (-1.04, .58), (-1.665, .43), (-1.665, .30)], 0, 14.50, 15.46); k.bar((1.10, 14.98, .572), (1.60, 14.98, .452), .74, .02, "steel", up=Z, edge=0); block(k, (1.33, 14.72, .50), (1.36, 15.24, .555), "cast_iron")
    block(k, (.03, 14.08, 0), (1.03, 15.94, .30), "concrete", .015); block(k, (.10, 14.30, .29), (.90, 15.64, 1.12)); block(k, (.14, 14.34, 1.11), (.86, 14.86, 3.02))                 # foot, and the leg where the empty buckets come down
    for y in (15.10, 15.59): block(k, (.14, y, 1.11), (.86, y + .02, 3.02))                                                                                                    # the other leg is open on both sides: one sees the full ones go up
    block(k, (.20, 15.335, 1.11), (.80, 15.345, 3.0), "belt")
    for z in (1.50, 2.02, 2.54): [block(k, (x, 14.32 if z == 2.02 else 15.08, z), (x + .03, 15.63, z + .06)) for x in (.115, .855)]
    for z, x, y in ((1.09, .07, 14.27), (2.95, .06, 14.27)): block(k, (x, y, z), (1 - x, 15.67, z + .06)); studs(k, [((x, y + .05, z + .03), (x, 15.62, z + .03), 6)], (-1, 0, 0), .014); studs(k, [((1 - x, y + .05, z + .03), (1 - x, 15.62, z + .03), 6)], (1, 0, 0), .014)
    C = Vector((.50, 14.97, 3.50)); across(k, [(14.08, 2.98), (15.64, 2.98), (15.64, 3.50)] + [(C.y + .67 * math.cos(t), C.z + .66 * math.sin(t)) for t in [math.pi * i / 8 for i in range(1, 8)]] + [(14.30, 3.50), (14.08, 3.36)], .08, .92)
    with k.moves("lift_buckets", (.5, 15.45, 1.0), Z, motion.loop(.40, 75)):
        for i in range(5): z = .92 + .40 * i; across(k, [(15.345, z), (15.41, z), (15.56, z + .16), (15.345, z + .16)], .22, .78, "steel", loose=True); k.add([(.24, 15.35, z + .161), (.76, 15.35, z + .161), (.76, 15.54, z + .161), (.24, 15.54, z + .161), (.42, 15.44, z + .235), (.62, 15.43, z + .22)], [[0, 1, 5, 4], [1, 2, 5], [2, 3, 4, 5], [3, 0, 4]], "ore", loose=True, back=False)
    block(k, (.045, 14.86, 3.39), (.085, 15.08, 3.61), "cast_iron"); tube(k, (.02, 14.97, 3.50), (.10, 14.97, 3.50), .035, "steel", 8); block(k, (.915, 14.86, 3.39), (.935, 15.08, 3.61), "cast_iron")
    engine(k, (.52, 15.82, 3.10), X, .12, .44); tube(k, (.73, 15.82, 3.10), (.95, 15.82, 3.10), .025, "steel", 6); across(k, [(y + r * math.cos(t), z + r * math.sin(t)) for y, z, r, t0 in ((14.97, 3.50, .19, 1.12), (15.82, 3.10, .13, -2.02)) for t in [t0 + math.pi * i / 4 for i in range(5)]], .932, .975, "cast_iron"); block(k, (.28, 15.60, 2.945), (.76, 15.97, 2.98)); k.bar((.52, 15.94, 2.96), (.52, 15.605, 2.56), .06, .02, up=X, edge=0)
    tube(k, (.262, 15.63, .28), (.262, 15.63, 3.06), .013, "steel", 4); tube(k, (.262, 15.63, 3.05), (.34, 15.76, 3.10), .013, "steel", 4)
    for x in (.30, .68): block(k, (x, 15.68, .29), (x + .02, 15.72, 2.95)); [block(k, (x + .004, 15.60, z), (x + .016, 15.70, z + .03)) for z in (1.60, 2.40)]
    for i in range(9): block(k, (.31, 15.69, .56 + .28 * i), (.69, 15.71, .58 + .28 * i), "steel")
    block(k, (.085, 14.62, .44), (.105, 15.12, .94), "cast_iron"); studs(k, [((.085, 14.67, z), (.085, 15.07, z), 3) for z in (.49, .89)], (-1, 0, 0), .016, "steel"); block(k, (.06, 14.80, .66), (.09, 14.94, .70), "steel")
    # 9. from its head the ore slides down to the port
    block(k, (.22, 14.066, 3.0), (.78, 14.09, 3.28), "trim"); block(k, (.26, 14.060, 3.006), (.74, 14.086, 3.24), "dark"); a, b = Vector((.50, 14.16, 3.00)), Vector((.33, 11.74, .575)); k.chute(a, b, .46, .17)
    stones(k, lambda u, v, h: a.lerp(b, .05 + .91 * v) + Vector((.40 * (u - .5), 0, .012 + h)), lambda u, v: .05 * (1 - (2 * u - 1) ** 2), (2, 12), rough=.02, big=.85)
    for x in (.14, .62): block(k, (x, 12.92, .02), (x + .06, 12.98, 1.74)); block(k, (x - .05, 12.87, 0), (x + .11, 13.03, .03), "cast_iron")
    block(k, (.10, 12.925, 1.66), (.72, 12.975, 1.745))
    k.item_port("-x", 4, "ore_out", "out", deep=.56, fine=True); block(k, (.56, 11.18, .40), (.58, 11.82, .72), "steel"); [k.lump((x, y, .5 + s * .30), s) for x, y, s in ((.20, 11.42, .14), (.40, 11.58, .16))]
    # 10. collision
    for y in (.42, 4.92): k.collide((.27, y, 0), (.93, y + .66, 4.4))
    k.collide((4.07, .42, 0), (6, 9.0, 2.88)); k.collide((4.0, 9.0, 0), (5.0, 16, 1.9)); k.collide((4.0, 9.0, 1.9), (5.0, 13.3, 3.4)); k.collide((.45, .40, 4.45), (4.55, 5.60, 7.5)); k.collide((4.0, 3.35, 7.1), (6, 5.4, 8.9)); k.collide((0, 11.0, 0), (1.0, 16, 1.9)); k.collide((0, 14.05, 1.9), (1.0, 16, 4.2)); k.collide((1, 10, 0), (4, 16, .35))

PIECES = {"track": dict(cells=(3, 4, 1), build=track, triangles=1500), "loading_station": dict(cells=(6, 16, 8), build=station), "locomotive": dict(cells=(3, 12, 4), build=locomotive), "wagon": dict(cells=(3, 10, 4), build=wagon)}
# for the pictures: the track runs right through the station; a wagon stands under the gate, the locomotive is coupled to it in front
LAYOUT = [("track", (1, 4 * i, 0), 0) for i in range(8)] + [("loading_station", (0, 16, 0), 0), ("locomotive", (1, 2, TOP), 0), ("wagon", (1, 14, TOP), 0)]
