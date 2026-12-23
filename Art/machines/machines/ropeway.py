"""Freight ropeway, a set of three: station 4 x 8 x 5 m, tower 2 x 2 x 10 m, bucket 1 x 1 x 2 m. It carries ore over snow and rivers. Single-rope system of Hodgson and Roe, mines, 1870 to 1930.
One endless steel rope carries the buckets and pulls them. It runs all day at walking pace: over small wheels on the towers, and in the station round one large wheel that lies flat.
A bucket hangs on the rope by the weight on its clip alone. At the station's mouth the two small wheels beside the clip run up a rail that rises 6 cm: the clip leaves the rope, the bucket stands still while the rope runs on.
Then a man pushes it round. On the right he lifts the catch and the tub tips by itself over the hopper, whose chute leads to the belt; on the left the lift's hopper fills it: a pull at a rope opens the gate. The rail leads it back down onto the rope.
station: the wheel turns on a fixed pin on a cast stand; a motor with a worm gear drives the small bevel wheel that meshes with the toothed ring under its spokes. All that stands on a carriage on rollers;
  a rope from the carriage goes over a small wheel to cast-iron slabs between the legs behind: their weight pulls the carriage back and keeps the ropeway tight. Stairs lead to the platform from where the drive is looked after, a ladder to the lift's head; the pole on a post reaches the tubs' catches.
tower: four angle irons on concrete, between them struts and crossed braces riveted to gusset plates; a cross-arm, and at each end two wheels in a cradle that rocks, so that both carry the same. The rope lies on top, so a clip can pass; the hanger is bent outwards to clear the wheels.
bucket: a riveted tub on two pins below the middle of its load, so that it tips when the catch is lifted; `tub` is set by the game, `ore` is how full it is."""
FAMILY = "move"
import itertools, math, random
from contextlib import nullcontext
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import X, Y, Z, onto

ROPE, BIG, SMALL, TURNS = .014, 1.0, .125, 3                   # radius of the rope; of the flat wheel and the small ones, to the middle of the rope; turns of the flat wheel a minute
HIGH, LIFTED, ARM, RAIL, AXLE = 3.6, .06, .10, .17, .075       # the rope in the station; how far the rail lifts a clip off it; how far out from the rope the hanger, the rail and the wheels on it are; the height of these wheels' axles above the rope
PIN, RIM, CX, CY = 1.68, .240, 2.0, 5.6                                  # how far below the rope a tub's pins are, and how far above them its rim; the middle of the flat wheel
smooth = lambda t: (lambda q: q * q * (3 - 2 * q))(min(1, max(0, t)))

# ---- the bucket ----
TUB = [(.300, RIM), (.293, -.045), (.272, -.145), (.230, -.225), (.168, -.277), (.090, -.304)]          # half of its cut, from the pins: (out, up)

def mixed(*what):
    """Soot for a bed of ore (see k.rubble, whose stones have 8 corners each): every stone has a shade of its own."""
    r = random.Random(repr(what)); shades = [r.choice((0, .06, .18, .35, .55, .78, .98)) for _ in range(97)]; n = itertools.count(); return lambda p: shades[next(n) // 8 % 97]

def block(k, x, y, wide, high, batter=0.0, deep=None):
    """A foundation: it comes straight out of the ground, only its upper edges are broken."""
    k.loft([k.oblong((x, y, z), wide - w, (deep or wide) - w, .030, 1) for z, w in ((0, 0), (high - .025, batter), (high, batter + .045))], "concrete", smooth=False)

def hanging(k, tub="tub", run=0, ore="ore", catch=True):
    """A bucket with its hanger. The middle of the rope runs through the origin along y; outwards, away from towers and wheel, is -x. tub, ore: names of its moving parts; without a name the tub is fixed, or empty."""
    # clip: its narrow keel sits on the rope and fits into the grooves of the wheels it passes; beside it the two wheels for the station's rail
    k.casting([(-.150, .028), (.150, .028), (.150, .052), (.078, .112), (-.078, .112), (-.150, .052)], (.038, 0, 0), (-.048, 0, 0), "cast_iron", up=Z, edge=.006); k.box((.020, .270, .040), "cast_iron", at=(0, 0, -.006), bevel=.003)
    for s in (-1, 1):
        k.lathe([(0, -.028), (.063, -.028), (.063, -.019), (.050, -.013), (.050, .013), (.063, .019), (.063, .028), (0, .028)], "trim", at=(-RAIL, s * .10, AXLE), rot=onto(X), n=16, cap=False); k.rod((-.02, s * .10, AXLE), (-RAIL - .040, s * .10, AXLE), .013, "steel", n=8); k.bolt((-RAIL - .038, s * .10, AXLE), -X, .014)
    # hanger: a flat bar that goes out round the wheels of the towers and comes back under the rope; on its pin the bow whose legs carry the tub at both ends
    with k.face((0, 0, 0), -Y): k.band([(-.02, .068, 0), (-.094, .068, 0), (-ARM - .010, .050, 0), (-ARM - .010, -.60, 0), (-.086, -.68, 0), (-.032, -.735, 0), (0, -.768, 0), (0, -.86, 0)], .042, .070, "cast_iron", edge=.006)
    with k.face((0, 0, 0), X): k.band([(-.45, -PIN, 0), (-.45, -1.00, 0), (-.425, -.915, 0), (-.365, -.850, 0), (-.28, -.825, 0), (.28, -.825, 0), (.365, -.850, 0), (.425, -.915, 0), (.45, -1.00, 0), (.45, -PIN, 0)], .018, .064, "cast_iron", edge=.004)
    k.box((.078, .120, .080), "cast_iron", at=(0, 0, -.872), bevel=.010); k.rod((-.052, 0, -.806), (.052, 0, -.806), .017, "steel", n=10); [k.rod((0, s * .432, -PIN), (0, s * .470, -PIN), .050, "cast_iron", n=14, bevel=0) for s in (-1, 1)]
    T = RIM - PIN
    # catch: its nose stands between two ears on the rim; somebody lifts the handle, or a stop beside the rail does
    k.rod((0, -.436, T + .14), (0, -.478, T + .14), .016, "steel", n=10); k.box((.026, .012, .19), "steel", at=(0, -.428, T - .005), bevel=.003, loose=True)
    if catch: k.lever((0, -.470, T + .14), (-.20, -.470, T + .045), .010)
    # tub: a bent sheet between two ends, angle iron round the rim, two bands, rivets along the seams
    P = [Vector(p) for p in TUB]; line = P + [Vector((-p.x, p.y)) for p in P[::-1]]
    def grown(d):
        """The cut of the tub, d further out."""
        n = len(line); E = [(line[i + 1] - line[i]).normalized() for i in range(n - 1)]; N = [E[0]] + [(a + b) / (1 + a.dot(b)) for a, b in zip(E, E[1:])] + [E[-1]]; return [p + Vector((-e.y, e.x)) * d for p, e in zip(line, N)]
    flat = lambda out, y0, y1, mat, **q: k.extrude([(p.x, p.y) for p in out], (0, y0, -PIN), (0, y1, -PIN), mat, up=Z, edge=0, **q)
    with k.moves(tub, (0, 0, -PIN), -Y, motion.setting(0, 130, run=run), bearing=.08) if tub else nullcontext():
        flat(grown(0) + grown(-.012)[::-1], -.392, .392, "paint", smooth=True)
        for s in (-1, 1): flat(line, *sorted((s * .390, s * .402)), "paint"); k.rod((0, s * .400, -PIN), (0, s * .414, -PIN), .078, "cast_iron", n=16, bevel=0); k.rod((0, s * .412, -PIN), (0, s * .488, -PIN), .024, "steel", n=10); [k.rivet((math.cos(a) * .056, s * .414, -PIN + math.sin(a) * .056), Y * s, .010, "steel") for a in (.8, 2.35, 3.93, 5.5)]
        for s in (-1, 1): flat(grown(.009) + grown(-.004)[::-1], s * .21 - .026, s * .21 + .026, "steel", smooth=True)
        k.loft([[Vector((a * (.310 + d), b * (.409 + d), T + z)) for d, z in ((-.017, -.028), (-.017, .002), (-.013, .006), (.013, .006), (.017, .002), (.017, -.028))] for a, b in ((1, 1), (-1, 1), (-1, -1), (1, -1))], "steel", closed=True, smooth=False)
        for s in (-1, 1):
            for a, b, n in zip(line, line[1:], (2, 1, 1, 1, 1, 2, 1, 1, 1, 1, 2)): [k.rivet((q.x * .93, s * .402, -PIN + q.y * .93), Y * s, .010) for q in [a.lerp(b, (i + .5) / n) for i in range(n)]]
        for s in (-1, 1): k.box((.014, .014, .105), "steel", at=(s * .026, -.424, T - .005), bevel=0)
    if ore:                                                                                    # goes down as the game empties the tub
        with k.moves(ore, (0, 0, -PIN), Z, motion.level(.30)): k.rubble(lambda u, v, h: ((u - .5) * .545, (v - .5) * .755, T - .10 + h), lambda u, v: .055 + .165 * (1 - (2 * u - 1) ** 2) * (1 - (2 * v - 1) ** 2), (7, 10), (.045, .075), 7, "ore", .020, soot=mixed("tub"), broken=True)

def bucket(k):
    with k.place((.5, .5, 2.0)): hanging(k); k.port("rope", "clip", (0, 0, 0), "+z"); k.hand("tip", (-.20, -.47, RIM - PIN + .05), "-y")
    k.collide((.18, .02, 0), (.82, .98, .75)); k.collide((.28, .02, .75), (.56, .98, 2.10))

# ---- small wheels ----
def sheave(k, name, at, way):
    """A small wheel under the rope, which lies on its top. way: 1 where the rope runs to -y, -1 where it comes back."""
    with k.moves(name, at, (way, 0, 0), motion.turn(TURNS * BIG / SMALL), bearing=.05): k.sheave(at, (1, 0, 0), SMALL, rope=ROPE)

# ---- the tower ----
def mast(k, levels, half, lean):
    """Steelwork as it was built then: four angle irons, their edges outwards; between them struts and crossed braces of angle iron, riveted to a gusset plate at every joint. One brace lies before the plates, the other behind them, with a washer where they cross.
    levels: heights of the struts; half(z): from the middle to the outside; lean: how much narrower it gets a metre."""
    leg = lambda z: .10 if z < 3.4 else .09 if z < 5.7 else .08; rivet = lambda p, out, z: k.lathe([(.0145, 0), (0, .0095)], "paint", at=(p[0], p[1], out), n=8 if z < 4 else 6, cap=False, back=False)
    for a, b in ((.318, 3.45), (3.45, 5.75), (5.75, 9.10)):
        for x in (-1, 1): [k.angle((1 + x * half(a), 1 + y * half(a), a), (1 + x * half(b), 1 + y * half(b), b), X * x, Y * y, leg(a), edge=.003 if a < 1 else 0) for y in (-1, 1)]
    for o in (-Y, X, Y, -X):
        r = Z.cross(o); u = (Z - o * lean).normalized(); flat = lambda p, z: Vector((p[0], p[1], z))
        with k.place(Vector((1, 1, 0)) + o * half(0), rot=Matrix((r, u, r.cross(u))).transposed()):              # x along the struts, y up the face, z out of it
            for i, z in enumerate(levels):
                y, H, L, last, fine = z / u.z, half(z), leg(z - .1), i == len(levels) - 1, z < 3.6; q = 1 if fine else .55 + .45 * (H - .29) / .56; g, h = .26 * q, .20 * q; lo, hi = -.0245 if not i else -h, .030 if last else h; edge = lambda d: half((y + d) * u.z)
                plate = [(edge(lo) - .014, y + lo), (edge(hi) - .014, y + hi)] + ([(H - g, y + hi)] if last else [(H - L - .015, y + hi), (H - g, y + .055 * q)]) + ([(H - L - .015, y + lo)] if i else [(H - g, y + lo)]); i and plate.insert(-1, (H - g, y - .055 * q)); w = .05 if z < 5.8 else .04; s = 1 if i else -1
                k.angle((.016 - H, y + s * w / 2, .0092), (H - .016, y + s * w / 2, .0092), Y * s, -Z, w, .04, edge=0)
                for e in (-1, 1):
                    k.extrude(plate if e > 0 else [(-a, b) for a, b in plate[::-1]], (0, 0, -.002), (0, 0, .010), "paint", up=Y, edge=0)
                    for d in (-.165, -.095, .095, .165) if fine else (-.12, .12): lo < d * q < hi and rivet((e * (edge(d * q) - .046), y + d * q), .0095, z)
                    [rivet((e * (H - d), y - s * .004), .0170, z) for d in ((.046, .046 + .13 * q) if fine else (.046,))]
                if last: continue
                z1 = levels[i + 1]; y1, H1 = z1 / u.z, half(z1); c, b = L / 2, .045 if z < 5.7 else .038
                for e in (1, -1):
                    p, t = Vector((-e * (H - c), y)), Vector((e * (H1 - c), y1)); d = (t - p).normalized(); up = Vector((-d.y, d.x)) * e; cut = (.036 + b / 2 * abs(d.x)) / d.y if e > 0 else (L - c + .009 + b / 2 * d.y) / abs(d.x); p, t = p + d * cut, t - d * cut
                    if z < 5.7: k.angle(flat(p + up * b / 2, .0092 if e > 0 else -.0012), flat(t + up * b / 2, .0092 if e > 0 else -.0012), flat(up, 0), -Z * e, b, .032, edge=0)
                    else: k.bar(flat(p, .0132 if e > 0 else -.0052), flat(t, .0132 if e > 0 else -.0052), b, .008, up=Z, edge=0)
                    for v, f in ((p, 1), (t, -1)): [rivet(v + d * f * a, .0170 if e > 0 else .0095, z if f > 0 else z1) for a in ((.026, .064) if (z if f > 0 else z1) < 3.6 else (.022,))]
                if z < 5.7: m = p + d * abs(p.x / d.x); k.box((.055, .055, .0115), "paint", at=(0, m.y, -.002), bevel=0); rivet(m, .0170, z)

def tower(k):
    foot, head, z0, z1, top = .85, .29, .320, 9.10, 9.62; half = lambda z: foot + (head - foot) * (z - z0) / (z1 - z0); levels = (z0 + .025, 1.88, 3.45, 4.60, 5.75, 6.67, 7.60, 8.10, 8.60, 9.055)
    # 1. mast: bays that get lower towards the top; under each leg a plate, bolted to a foundation of concrete
    mast(k, levels, half, (foot - head) / (z1 - z0))
    for x in (-1, 1):
        for y in (-1, 1): p = Vector((1 + x * .80, 1 + y * .80, 0)); block(k, p.x, p.y, .39, .30, .035); k.box((.27, .27, .022), "cast_iron", at=p + Z * .298, bevel=.004); [k.bolt(p + Vector((x * a, y * b, c)), Z, .0124) for a, b, c in ((.105, .105, .319), (-.105, -.105, .319), (.085, -.105, .327), (-.105, .085, .327))]
    # 2. ladder up the front
    at = lambda z, x: Vector((1 + x, 1 - half(z) - .10, z))
    for s in (-1, 1): k.bar(at(.006, s * .19), at(9.05, s * .19), .014, .055, "paint", up=X); [k.bar(at(z, s * .19) - Y * .02, at(z, s * .19) + Y * .088, .034, .012, "paint", up=Z) for z in levels[:-1]]
    for s in (-1, 1): k.box((.085, .070, .020), "cast_iron", at=(1 + s * .19, .052, 0), bevel=.004)
    for i in range(31): k.rod(at(.30 + i * .28, -.19), at(.30 + i * .28, .19), .014, "steel", n=6, bevel=0)
    for e in (-1, 1):                                                                          # a plate to stand on at each side of the ladder, with a railing: from there one oils the wheels
        x, c = 1 + e * .315, 8.30; k.deck((x - .115, .12), (x + .115, .665), c, slats="y"); o = x + e * .095; [k.rod((o, y, c - .06), (o, y, c + 1.05), .019, "paint", n=8) for y in (.14, .645)]; [k.rod((o, .14, c + z), (o, .645, c + z), w, "paint", n=8) for z, w in ((1.05, .021), (.55, .015))]
        k.bar((x, .16, c - .09), (x, 1 - half(7.61) - .03, 7.61), .045, .012, "paint", up=X)
    # 3. cross-arm: two channels on the head of the mast, braced from below
    k.box((.62, .62, .030), "paint", at=(1, 1, z1 - .010), bevel=.004)
    for s in (-1, 1): k.beam((.10, 1 + s * .055, 9.18), (1.90, 1 + s * .055, 9.18), .13, "U", wide=.055, up=-Z * s); [k.bolt((x, 1 + s * .085, 9.18), Y * s, .015) for x in (.84, 1.16)]
    for e in (-1, 1):
        for s in (-1, 1): k.beam((1 + e * (half(8.25) - .012), 1 + s * (half(8.25) - .06), 8.25), (1 + e * .66, 1 + s * .075, 9.13), .055, "L", up=Y * s)
        k.box((.014, .15, .15), "paint", at=(1 + e * .60, 1, 9.10), bevel=.003)
        # 4. cradle: two cheeks on a pin that rests in a block on the end of the arm; between them two wheels
        x = 1 + e * .85; k.box((.074, .19, .10), "cast_iron", at=(x, 1, 9.235), bevel=.008, taper=(1, .7))
        for s in (-1, 1): k.casting([(-.25, .035), (-.25, -.030), (-.06, -.225), (.06, -.225), (.25, -.030), (.25, .035), (.20, .050), (.10, -.055), (-.10, -.055), (-.20, .050)], (x + s * .050, 1, top - SMALL), (x + s * .061, 1, top - SMALL), "paint", up=Z, edge=.002)
        k.rod((x - .063, 1, 9.300), (x + .063, 1, 9.300), .024, "steel", n=12); [k.bolt((x + s * .062, 1, 9.300), X * s, .012) for s in (-1, 1)]
        for i, y in enumerate((.80, 1.20)):
            sheave(k, f"wheel_{'out' if e < 0 else 'back'}_{i + 1}", (x, y, top - SMALL), -e); k.rod((x - .063, y, top - SMALL), (x + .063, y, top - SMALL), .018, "steel", n=10); [k.bolt((x + s * .062, y, top - SMALL), X * s, .012) for s in (-1, 1)]
        k.port("rope", "out" if e < 0 else "back", (x, 1, top), "-y" if e < 0 else "+y")
    k.collide((.02, .02, 0), (1.98, 1.98, 2.0)); k.collide((.32, .24, 2.0), (1.68, 1.68, 5.0)); k.collide((.5, .40, 5.0), (1.5, 1.5, 9.1)); k.collide((.56, .10, 8.2), (1.44, .70, 9.4)); k.collide((.05, .72, 9.1), (1.95, 1.28, 9.66))

# ---- the station ----
def way():
    """The clip's way through the station: in line with the rope at the mouth, out to the side before the wheel, round behind it, and the same on the other side. Places, and the way out from the middle at each."""
    half = [(1.0, y) for y in (.05, .35, .70, 1.10, 1.9)] + [(1 - .25 * smooth(i / 7), 1.9 + 2.0 * i / 7) for i in range(1, 8)] + [(CX - 1.25 * math.cos(math.radians(9 * i)), CY + 1.25 * math.sin(math.radians(9 * i))) for i in range(11)]
    P = [Vector((x, y, 0)) for x, y in half + [(2 * CX - x, y) for x, y in half[-2::-1]]]; n = len(P); return P, [Z.cross((P[min(i + 1, n - 1)] - P[max(i - 1, 0)]).normalized()) for i in range(n)]
rail_top = lambda y: HIGH + AXLE - .050 - .012 + (LIFTED + .012) * smooth((y - .05) / 1.05)

def filled(at, bottom, top, height, shift, base):
    """The floor for a bed of ore `base` above the lower opening of a hopper with these measures (see k.hopper): it follows the slanting walls and ends 3 mm inside the sheet."""
    def spot(u, v, h): t = (base + h) / height; return at + Vector([shift[i] * t + (q - .5) * (bottom[i] + (top[i] - bottom[i]) * t + .006) for i, q in enumerate((u, v))] + [base + h])
    return spot

def station(k):
    L, R, F, M, B = .14, 3.86, .34, 3.60, 7.12                                                    # the posts: left and right, front, middle, back
    # 1. hall: six posts on concrete, beams along the sides, ties across, a sheet roof over the back two thirds
    for x in (L, R):
        for y in (F, M, B): block(k, x, y, .28, .12); k.box((.20, .22, .020), "cast_iron", at=(x, y, .117), bevel=.004); [k.bolt((x + a * .078, y + b * .088, .137), Z, .012) for a in (-1, 1) for b in (-1, 1)]; k.beam((x, y, .13), (x, y, 4.10), .14, "I", wide=.11, up=Y)
        k.beam((x, .06, 4.17), (x, 7.95, 4.17), .16, "I", wide=.11)
        for y, s in ((F, 1), (M, -1), (M, 1), (B, -1)): k.beam((x, y + s * .065, 3.50), (x, y + s * .56, 4.095), .055, "L", up=X if x > 2 else -X)
    for y in (F, M, 4.30, 7.30): k.beam((L + .05, y, 4.17), (R - .05, y, 4.17), .15, "I", wide=.10)
    for s, x in ((1, L), (-1, R)): k.beam((x + s * .05, F, 3.55), (x + s * .46, F, 4.10), .055, "L", up=Y)
    k.roof((.016, 7.98, 4.402), (.016, 4.20, 4.402), (1.984, 0, .53)); k.roof((3.984, 4.20, 4.402), (3.984, 7.98, 4.402), (-1.984, 0, .53)); k.extrude([(-.15, -.034), (0, .004), (.15, -.034), (.15, -.022), (0, .018), (-.15, -.022)], (2, 4.19, 4.972), (2, 7.985, 4.972), "zinc", up=Z, edge=0)
    k.beam((2, 4.30, 4.235), (2, 4.30, 4.80), .07, "O")
    for x, y in ((2, F), (1.38, 4.30), (2.72, 4.30)):                                               # lamps over the mouth and over the places where people work
        k.rod((x, y, 3.93), (x, y, 4.10), .012, "steel", n=8, bevel=0); k.lathe([(0, .135), (.030, .130), (.045, .085), (.100, .062), (.180, .010), (.180, -.004), (.168, -.002), (.095, .048), (0, .052)], "trim", at=(x, y, 3.82), n=22, cap=False); k.lathe([(0, -.062), (.040, -.048), (.058, -.010), (.050, .030), (.028, .056)], "lamp", at=(x, y, 3.82), n=14, cap=False, back=False)
    # 2. the rail, and the brackets that hold it from outside, where no hanger passes
    P, N = way(); cut = [(-.008, -.085), (.008, -.085), (.008, -.028), (.014, -.021), (.014, -.004), (.009, 0), (-.009, 0), (-.014, -.004), (-.014, -.021), (-.008, -.028)]; k.loft([[p + n * (RAIL + a) + Z * (rail_top(p.y) + b) for a, b in cut] for p, n in zip(P, N)], "steel")
    def held(p, n, back=False):
        """A cast bracket from a beam above down to the rail at p, bent round the wheels that pass inside it."""
        h = p + n * .31; tie = not back and min(abs(p.y - F), abs(p.y - M)) < .1; u = (4.095 if tie else 4.125) - rail_top(p.y)
        with k.place(p + n * RAIL + Z * rail_top(p.y), rot=Matrix((n, Z, n.cross(Z))).transposed()):                       # x outwards, y up, z along the rail
            k.casting([(.006, -.084), (.058, -.102), (.116, -.090), (.158, -.050), (.178, .012), (.170, .090), (.170, u - .010), (.112, u - .010), (.112, .060), (.106, .022), (.090, -.012), (.060, -.028), (.006, -.032)], (0, 0, -.022), (0, 0, .022), "paint", up=Y, edge=.006)
            k.box((.012, .050, .12), "paint", at=(.012, -.057, -.06), bevel=0); [k.bolt((-.008, -.057, q), -X, .012) for q in (-.040, .040)]; k.box((.16, .0145, .075), "paint", at=(.141, u - .007, -.0375), bevel=0); [k.bolt((.141 + q, u - .014, 0), -Y, .0124) for q in (-.058, .058)]
        if back: k.beam((h.x, 7.27, 4.17), (h.x, h.y - .085, 4.17), .09, "I")
        elif not tie: s = 1 if h.x > 2 else -1; k.beam((L + .04 if s < 0 else R - .04, h.y, 4.17), (h.x - s * .085, h.y, 4.17), .09, "I")
    def spot(y=None, deg=None, side=-1):
        if deg is not None: n = Vector((side * math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0)); return Vector((CX, CY, 0)) + n * 1.25, n
        x = 1 - .25 * smooth((y - 1.9) / 2); return Vector((x if side < 0 else 4 - x, y, 0)), Vector((side, 0, 0))
    for s in (-1, 1): [held(*spot(y=y, side=s)) for y in (F, 1.95, M, 5.02)]; held(*spot(deg=37, side=s)); held(*spot(deg=72, side=s), back=True)
    # 3. the rope, and at the mouth the two small wheels it runs over
    k.rope([(1, 0, HIGH), (1, CY, HIGH)] + [(CX - math.cos(a), CY + math.sin(a), HIGH) for a in [math.pi * i / 24 for i in range(1, 24)]] + [(3, CY, HIGH), (3, 0, HIGH)], ROPE)
    for x, s, name in ((1, 1, "roller_out"), (3, -1, "roller_back")):
        sheave(k, name, (x, F, HIGH - SMALL), s); k.rod((x - s * .062, F, HIGH - SMALL), (x + s * .15, F, HIGH - SMALL), .022, "steel", n=12); k.bolt((x - s * .060, F, HIGH - SMALL), -X * s, .012); k.bolt((x + s * .15, F, HIGH - SMALL), X * s, .018)
        k.casting([(-.050, -.055), (.050, -.055), (.060, .05), (.100, .625), (-.100, .625), (-.060, .05)], (x + s * .092, F, HIGH - SMALL), (x + s * .128, F, HIGH - SMALL), "paint", up=Z, edge=.004); k.port("rope", "out" if s > 0 else "back", (x, 0, HIGH), "-y")
    # 4. table with the carriage on it: legs, beams, braces; four rollers under a plate
    for x in (1.5, 2.5):
        for y in (4.72, 6.20): block(k, x, y + (.06 if y > 5 else 0), .30, .12, deep=.42 if y > 5 else .30); k.box((.20, .20, .020), "cast_iron", at=(x, y, .117), bevel=.004); [k.bolt((x + a * .078, y + b * .078, .137), Z, .012) for a in (-1, 1) for b in (-1, 1)]; k.beam((x, y, .13), (x, y, 2.67), .12, "I", wide=.12, up=Y)
        k.beam((x, 4.58, 2.74), (x, 6.42, 2.74), .16, "I", wide=.12); s = 1 if x > 2 else -1; k.bar((x + s * .014, 4.76, .46), (x + s * .014, 6.16, 2.50), .070, .012, up=X); k.bar((x - s * .014, 6.16, .46), (x - s * .014, 4.76, 2.50), .070, .012, up=X); k.bolt((x + s * .020, 5.46, 1.48), X * s, .016)
        for y in (4.86, 5.72): k.rod((x - .055, y, 2.866), (x + .055, y, 2.866), .046, "steel", n=16); k.rod((x - .10, y, 2.866), (x + .10, y, 2.866), .016, "steel", n=8); [k.box((.030, .10, .085), "cast_iron", at=(x + e * .082, y, 2.830), bevel=.004) for e in (-1, 1)]
    for y, z in ((4.72, 2.58), (6.20, 2.47), (6.20, 1.75)): k.beam((1.50, y, z), (2.50, y, z), .10, "I")
    top = 2.96; k.box((1.24, 1.34, .052), "paint", at=(2, 5.26, top - .052), bevel=.008)
    for s in (-1, 1): k.beam((2 + s * .592, 4.60, 2.868), (2 + s * .592, 5.92, 2.868), .092, "U", wide=.046, up=Z * s); [k.bolt((2 + s * .592, y, top - .001), Z, .012) for y in (4.68, 4.98, 5.55, 5.84)]; [k.lathe([(0, 0), (.030, 0), (.026, .020), (0, .020)], "cast_iron", at=(2 + s * .612, y, 2.866), rot=onto(X * s), n=12, cap=False) for y in (4.86, 5.72)]
    # 5. the wheel on its stand: a pin that stands still, a hub that turns on it, a ring of teeth below the spokes
    C = Vector((CX, CY, HIGH)); k.lathe([(0, 0), (.30, 0), (.30, .034), (.24, .050), (.165, .15), (.135, .30), (.135, .470), (0, .470)], "paint", at=(CX, CY, top), n=32, cap=False); [k.bolt((CX + math.cos(a) * .27, CY + math.sin(a) * .27, top + .034), Z, .016) for a in [i * math.tau / 8 + .2 for i in range(8)]]
    for i in range(6): a = i * math.tau / 6 + .5; k.box((.024, .13, .24), "paint", at=(CX + math.cos(a) * .18, CY + math.sin(a) * .18, top + .03), rot=Matrix.Rotation(a - math.pi / 2, 3, "Z"), bevel=.004, taper=(1, .45))
    k.rod((CX, CY, 3.40), (CX, CY, 3.835), .055, "steel", n=16); k.lathe([(0, 3.782), (.10, 3.782), (.10, 3.812), (.075, 3.826), (0, 3.826)], "cast_iron", at=(CX, CY, 0), n=20, cap=False); k.oiler((CX, CY, 3.834)); n, r = 60, .62
    with k.moves("rope_wheel", C, Z, motion.turn(TURNS), bearing=.17, mates=("pinion",)):
        k.flywheel(C, Z, .945, width=.135, spokes=6, hub=.17, rim=.080); k.rod(C - Z * .160, C + Z * .178, .125, "trim", n=24)
        k.lathe([(.93, -.084), (1.046, -.084), (1.053, -.064), (.988, -.017), (.988, .017), (1.053, .064), (1.046, .084), (.93, .084)], "trim", at=C, n=56, closed=True)
        k.lathe([(r - .055, 3.475), (r + .055, 3.475), (r + .055, 3.578), (r - .055, 3.578)], "cast_iron", at=(CX, CY, 0), n=48, closed=True)
        for i in range(n): a = i * math.tau / n; o = Vector((math.cos(a), math.sin(a), 0)); k.box((.040, .094, .040), "cast_iron", at=Vector((CX, CY, 3.478)) + o * r, rot=Matrix((o.cross(Z) * -1, o, -Z)).transposed(), bevel=0, taper=(.55, 1))
    # 6. its drive: motor, worm gear in a round case, shaft with the bevel wheel
    q = r * 11 / n; W = Vector((CX, 4.79, 3.452 - q)); S = Vector((CX, CY - r, W.z)); w = W.z - .155; k.box((.36, .26, .13), "paint", at=(CX, W.y, top - .003), bevel=.012); k.box((.44, .30, .022), "paint", at=(CX, W.y, top - .002), bevel=.004); [k.bolt((CX + a * .200, W.y + b * .125, top + .020), Z, .013) for a in (-1, 1) for b in (-1, 1)]; k.rod((CX - .22, W.y, w), (CX + .20, W.y, w), .078, "paint", n=18); k.rod((CX - .235, W.y, w), (CX - .215, W.y, w), .092, "cast_iron", n=18)
    D = Vector((CX - .315, W.y, w)); k.rod(D - X * .050, D + X * .10, .028, "steel", n=12); k.lathe([(0, -.030), (.098, -.030), (.098, .030), (0, .030)], "trim", at=D, rot=onto(X), n=28, cap=False); k.lathe([(.098, -.021), (.110, -.021), (.110, .021), (.098, .021)], "steel", at=D, rot=onto(X), n=24, a0=math.radians(-60), a1=math.radians(236), closed=True)      # a band brake on the worm's shaft, and its lever over the edge of the platform
    j = Vector((D.x, 4.625, top)); k.box((.075, .060, .085), "cast_iron", at=j - Z * .002, bevel=.006); k.lever(j + Z * .070, j + Vector((0, -.215, .345)), .013); k.rod(j + Vector((-.046, 0, .070)), j + Vector((.046, 0, .070)), .012, "steel", n=8); k.rod(j + Vector((0, -.040, .135)), D + Vector((0, -.060, -.090)), .009, "steel", n=6); k.box((.030, .045, .030), "cast_iron", at=D + Vector((0, -.050, -.118)), bevel=.003)
    k.lathe([(0, -.080), (.165, -.080), (.182, -.064), (.182, -.014), (.200, -.014), (.200, .014), (.182, .014), (.182, .064), (.165, .080), (0, .080)], "paint", at=W, rot=onto(-Y), n=32, cap=False); [k.bolt(W + Vector((math.cos(a) * .140, -.080, math.sin(a) * .140)), -Y, .013) for a in [i * math.tau / 8 + .39 for i in range(8)]]; k.lathe([(0, .078), (.066, .078), (.060, .100), (0, .100)], "cast_iron", at=W, rot=onto(-Y), n=18, cap=False)
    with k.moves("pinion", S, Y, motion.turn(round(TURNS * n / 11, 2)), bearing=.05, mates=("rope_wheel",)): k.rod(W + Y * .06, S + Y * .19, .034, "steel", n=14); k.gear(S, Y, q, .090, teeth=11)
    k.bearing(S + Y * .125, Y, .034, drop=.10); k.box((.20, .11, W.z - .10 - top + .006), "paint", at=(CX, S.y + .125, top - .003), bevel=.008); m = Vector((2.43, W.y, w))
    k.motor(m, -X, r=.13, length=.34, shaft=.05, drop=.165); k.rod((2.195, W.y, w), (2.275, W.y, w), .058, "cast_iron", n=16); k.box((.34, .30, w - .165 - top + .004), "paint", at=(m.x, W.y, top - .002), bevel=.006)
    # 7. what keeps the rope tight: slabs that hang from the carriage by a rope over a small wheel
    g = Vector((CX, 6.18, top - .030 - .14)); k.sheave(g, X, .14, rope=ROPE, spokes=5); k.rod(g - X * .10, g + X * .10, .020, "steel", n=12); [k.box((.022, .13, g.z - 2.52 + .05), "paint", at=(CX + s * .075, g.y, 2.52), bevel=.004) for s in (-1, 1)]; [k.bolt(g + X * s * .098, X * s, .016) for s in (-1, 1)]
    k.rope([(CX, 5.92, top - .030), (CX, g.y, top - .030)] + [g + Vector((0, math.sin(a), math.cos(a))) * .14 for a in [math.pi / 2 * i / 7 for i in range(1, 8)]] + [(CX, g.y + .14, 1.42)], ROPE); k.rod((CX, 5.90, top - .030), (CX, 5.99, top - .030), .030, "cast_iron", n=12)
    y = g.y + .14; [k.box((.79 - .02 * (i % 2), .29, .108), "cast_iron", at=(CX, y, .56 + i * .110), bevel=.010) for i in range(7)]; k.rod((CX, y, .54), (CX, y, 1.44), .024, "steel", n=10); k.box((.11, .07, .12), "steel", at=(CX, y, 1.335), bevel=.008); k.rod((CX - .075, y, 1.41), (CX + .075, y, 1.41), .014, "steel", n=8)
    for s in (-1, 1):
        x = CX + s * .425; k.beam((x + s * .012, y, .15), (x + s * .012, y, 2.60), .060, "L", up=Y); k.box((.09, .075, .035), "cast_iron", at=(x + s * .012, y + .022, .118), bevel=.004); [k.box((.09, .060, .012), "paint", at=(x + s * .045, y - .045, z), bevel=.003) for z in (1.15, 2.50)]
    k.balk((1.665, y, .0755), (2.335, y, .0755), .20, .150)                                      # it catches the slabs if the rope breaks
    # 8. platform before the drive, and the stairs; its front posts go up to the tie
    p = 1.80; k.deck((1.50, 3.60), (2.50, 4.665), p); k.stairs((2, 1.35, 0), Y, p, .70)
    for x in (1.54, 2.46): k.beam((x, 3.645, .045), (x, 3.645, 4.10), .070, "O"); k.foot((x, 3.645, 0), .15); [k.rod((x, 3.65, p + z), (x, 4.55, p + z), r_, "paint", n=8) for z, r_ in ((1.05, .021), (.55, .015))]; k.rod((x, 4.55, p - .02), (x, 4.55, p + 1.06), .019, "paint", n=8)
    # 9. ore comes in: port, lift, hopper with a gate, and a runner that turns towards the waiting tub
    k.item_port("+y", 3, "items", "in", deep=.55, legs=2, fine=True)
    with k.on("+y", 3.55, into=.55): k.lift(spout=(.70, 3.545), port=-.05, drive=-1)
    H = Vector((.38, 6.45, 3.0)); k.hopper(H, (.28, .26), (.50, .62), .46, shift=(-.015, .16)); k.rubble(filled(H, (.28, .26), (.50, .62), .46, (-.015, .16), .34), lambda u, v: .03 + .11 * (1 - (2 * u - 1) ** 2) * (1 - (2 * v - 1.1) ** 2 * .8), (6, 7), (.04, .07), 6, soot=mixed("store"), broken=True)
    for y, x1 in ((6.262, .68), (6.985, .68)): k.beam((.07, y, 3.395), (x1, y, 3.395), .07, "L", up=Z)
    k.beam((.07, 6.262, .045), (.07, 6.262, 3.42), .065, "L", up=Y); k.foot((.075, 6.262, 0), .13); k.rod((.655, 6.258, 3.345), (.700, 6.520, 4.140), .013, "steel", n=8); k.bolt((.655, 6.258, 3.348), -Z, .016)
    foot = k.trough((.38, 6.585, 2.965), -Y, (.512, 5.815, 2.425), (.52, -.85, 0), (.27, .21), .125)
    for s in (-1, 1): k.box((.010, .31, .23), "steel", at=(.38 + s * .146, 6.445, 2.795), bevel=0)
    k.box((.31, .010, .19), "steel", at=(.38, 6.590, 2.945), bevel=0); k.rubble(lambda u, v, h: foot((1 - 2 * v) * .74, .04 + u * .90) + Vector((0, 0, h + .001)), lambda u, v: .030 * (1 - (2 * v - 1) ** 2) + .012, (10, 4), (.03, .05), 6, "ore", .010, broken=True)
    e = sorted((foot(q, .70) - Z * .017 for q in (-1, 1)), key=lambda p: p.x); k.bar(e[0] + (e[0] - e[1]) * .06, e[1] + (e[1] - e[0]) * .06, .040, .012); k.beam((.085, 6.235, 2.10), e[0].lerp(e[1], .22) - Z * .020, .045, "L", up=Y)                # a prop under it, from the hopper's leg
    k.box((.262, .012, .20), "cast_iron", at=(.38, 6.278, 2.875), bevel=.003); k.rod((.38, 6.278, 3.06), (.38, 6.278, 3.30), .012, "steel", n=8)
    k.bar((.10, 6.225, 3.24), (.42, 6.225, 3.30), .034, .012, "steel", up=Y); k.rod((.30, 6.262, 3.277), (.30, 6.205, 3.277), .013, "steel", n=8); k.rope([(.115, 6.225, 3.235), (.115, 6.225, 1.462)], .008, "rope"); [k.rod((.115, 6.225, z), (.115, 6.225, z + .032), .015, "rope", n=7) for z in (1.474, 3.196)]; k.lathe([(.045 + .009 * math.cos(a), .009 * math.sin(a)) for a in [i * math.tau / 6 for i in range(6)]], "steel", at=(.115, 6.225, 1.42), rot=onto(Y), n=14, closed=True)
    with k.place((.75, CY, HIGH + LIFTED)): hanging(k, None, ore="load")
    # 10. ore goes out: a tub tips over the hopper, a chute leads to the port
    with k.place((3.25, 4.5, HIGH + LIFTED), 180): hanging(k, "tub", run=1, ore=None)
    U = Vector((3.22, 4.5, .86)); k.hopper(U, (.34, .42), (1.0, 1.05), .56, shift=(.11, 0)); k.item_port("+x", 4, "items out", "out", deep=.56, fine=True)
    a, b = Vector((3.02, 4.5, .845)), Vector((3.47, 4.5, .515)); k.chute(a, b, .44, .17); k.box((.012, .46, .20), "steel", at=(3.022, 4.5, .80), bevel=0); k.box((.014, .43, .17), "cast_iron", at=(3.405, 4.5, .745), bevel=.003); [k.box((.38, .010, .20), "steel", at=(3.215, 4.5 + s * .223, .74), bevel=0) for s in (-1, 1)]
    k.rubble(filled(U, (.34, .42), (1.0, 1.05), .56, (.11, 0), .33), lambda u, v: .03 + .10 * (1 - (2 * u - 1) ** 2) * (1 - (2 * v - 1) ** 2), (9, 9), (.045, .08), 8, soot=mixed("below"), broken=True); d = (b - a).normalized(); up = Vector((-d.z, 0, d.x)); k.rubble(lambda u, v, h: a + (b - a) * (.12 + .86 * u) + Y * (v - .5) * .40 + up * (h + .001), lambda u, v: .025 * (1 - (2 * v - 1) ** 2) + .010, (6, 5), (.04, .07), 4, broken=True)
    for x in (2.85, 3.80):
        for y in (4.0, 5.0): k.beam((x, y, .045), (x, y, 1.40), .055, "L", up=Y if (x < 3) == (y < 4.5) else -Y); k.foot((x, y, 0), .13)
        k.bar((x, 4.0, .30), (x, 5.0, .30), .045, .010, up=X) if x < 3 else None
    for y in (4.0, 5.0): k.bar((2.85, y, .30), (3.80, y, 1.05), .045, .010, up=Y); k.bar((2.85, y + .012, 1.05), (3.80, y + .012, .30), .045, .010, up=Y)
    x, y = R, M + .107; k.rod((x, y, .62), (x, y, 2.26), .015, "timber", n=8); k.rod((x, y, 2.20), (x, y, 2.31), .019, "steel", n=8); k.pipe([(x, y, 2.30), (x, y, 2.42), (x - .075, y, 2.42), (x - .075, y, 2.35)], .008, "steel", n=6, bend=.05); [k.box((.052, .075, .014), "steel", at=(x, M + .102, z), bevel=0) for z in (.95, 2.05)]      # on the post a pole with a hook: with it one lifts the catch and pulls the tubs along
    # 11. switch on the front right post, wires in on top; pipes from it to both motors
    k.switch_post((R, .265, 1.42), name="power", post=False, wire=False, board=(.22, .32), moves="main_switch", needle="load_needle"); k.wire_port("power", (R, F, 4.248)); pipe = lambda *pts: k.pipe(pts, .012, "steel", n=8, bend=.05)
    pipe((R + .035, F, 4.10), (R + .035, F, 1.50), (R + .035, .262, 1.44)); pipe((R - .035, .262, 1.44), (R - .035, F, 1.50), (R - .035, F, 4.03), (R - .07, F + .12, 4.05), (R - .07, 3.53, 4.05), (2.515, 3.53, 4.05), (2.515, 3.62, 3.95), (2.515, 3.66, 2.82), (2.515, 4.505, 2.82))
    k.box((.075, .070, .105), "paint", at=(2.512, 4.53, 2.770), bevel=.006); [k.rod(a, b, .017, "cast_iron", n=8) for a, b in (((2.515, 4.53, 2.752), (2.515, 4.53, 2.775)), ((2.44, 4.722, 3.323), (2.44, 4.745, 3.323)))]        # the motor slides with its carriage: a cable hangs to it in a loop
    k.rope([(2.515, 4.53, 2.765)] + [(2.561 - .046 * math.cos(a), 4.53, 2.590 - .058 * math.sin(a)) for a in [math.pi * i / 8 for i in range(9)]] + [(2.607, 4.53, 2.90), (2.600, 4.532, 3.02), (2.580, 4.540, 3.12), (2.550, 4.560, 3.205), (2.515, 4.597, 3.270), (2.480, 4.642, 3.308), (2.452, 4.690, 3.323), (2.44, 4.735, 3.323)], .010, "dark")
    pipe((R - .07, 3.45, 4.05), (R - .07, 4.225, 4.05), (1.38, 4.225, 4.05), (1.38, 4.30, 4.075)); pipe((R - .07, .30, 4.05), (R - .07, .415, 4.05), (2.0, .415, 4.05), (2.0, .34, 4.075))
    pipe((2.62, 3.53, 4.05), (.215, 3.53, 4.05), (.215, 7.12, 4.05), (.215, 7.228, 4.12), (.831, 7.228, 4.12), (.831, 7.228, 3.90)); k.box((.09, .05, .09), "paint", at=(2.56, 3.53, 4.005), bevel=.006)
    k.plate((.15, .268, 1.52), -Y, .26, .20, .010); k.nameplate((.15, .256, 1.52), wide=.20)
    k.hand("push off", (.75, CY - .42, 1.9), "-x"); k.hand("gate", (.115, 6.225, 1.42), "-x"); k.hand("tip", (3.45, 4.97, 2.2), "+x")
    # 12. a ladder to the lift's head and a plate to stand on before its motor: they hang from the tie at the back
    for s in (-1, 1): x = 1.34 + s * .19; k.bar((x, 7.42, .020), (x, 7.42, 4.092), .014, .055, up=X); k.box((.10, .09, .024), "cast_iron", at=(x, 7.42, 0), bevel=.004); k.box((.060, .13, .012), "paint", at=(x, 7.365, 4.084), bevel=0); k.bolt((x, 7.325, 4.085), -Z, .012)
    for i in range(14): k.rod((1.15, 7.42, .30 + i * .28), (1.53, 7.42, .30 + i * .28), .014, "steel", n=6, bevel=0)
    q = 2.70; k.deck((.86, 7.36), (1.125, 7.80), q, slats="y"); k.rod((.880, 7.380, q - .06), (.880, 7.335, 4.10), .016, "paint", n=8); k.bar((.885, 7.42, q - .09), (1.140, 7.42, 2.20), .045, .012, up=Y)
    for x in (.880, 1.105): k.rod((x, 7.780, q - .06), (x, 7.780, q + 1.05), .019, "paint", n=8)
    for z, w in ((1.05, .021), (.55, .015)): k.rod((.880, 7.350, q + z), (.880, 7.780, q + z), w, "paint", n=8); k.rod((.880, 7.780, q + z), (1.105, 7.780, q + z), w, "paint", n=8)
    # 13. where nobody can walk: the back is closed all round, the platform and its stairs are open
    k.collide((0, 3.46, 0), (4, 8, p)); k.collide((0, 3.46, p), (1.48, 8, 5)); k.collide((2.52, 3.46, p), (4, 8, 5)); k.collide((1.48, 4.59, p), (2.52, 8, 5)); k.collide((1.48, 3.46, 4.08), (2.52, 4.59, 5))
    for x in (0, 3.72): k.collide((x, .02, 0), (x + .28, .48, 4.25))
    k.collide((.28, .24, 4.08), (3.72, .44, 4.25)); [k.collide((1.65, y, 0), (2.35, 3.46, h)) for y, h in ((1.35, .18), (1.60, .54), (2.10, .90), (2.60, 1.26), (3.10, 1.62))]; [k.collide((2 + s * .38 - .03, 1.49, 0), (2 + s * .38 + .03, 3.46, 1.9)) for s in (-1, 1)]

PIECES = {"ropeway_station": dict(cells=(4, 8, 5), build=station, triangles=60000), "ropeway_tower": dict(cells=(2, 2, 10), build=tower, triangles=14000), "ropeway_bucket": dict(cells=(1, 1, 2), build=bucket, triangles=4000, floor=False)}
# for the pictures: the tower 3 m before the station's mouth, in line with its ropes; a bucket put down beside them
LAYOUT = [("ropeway_station", (3, 6, 0), 0), ("ropeway_tower", (4, 1, 0), 0), ("ropeway_bucket", (2, 2, 0), 0)]
