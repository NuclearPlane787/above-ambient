"""Flanged steel pipe, .25 m across, that carries water and steam: eight shapes on the 1 m grid, each bare, insulated (_warm) and heat-traced (_traced).
How it works: every piece ends in a cast flange whose face lies on the edge of the cell, so two pieces or a piece and a machine's port meet face to face, and eight bolts go through both.
  pipe_1, pipe_4   straight, lying in cast chairs, a strap over it   pipe_corner   from the back to the right-hand side   pipe_tee   back to front, a branch to the right
  pipe_riser       a bend with a foot cast on, bolted to a post, up and out in front at 2.5 m; two of them, face to face, cross over people           pipe_end     a blind flange with a cock to drain it
  pipe_valve       a stop valve: the wheel turns the screw in the yoke, which lifts the gate in the body                            pipe_wall    through a wall .30 thick between two rings, packed with rope; three stones carry it, they vanish in the wall
bare: loses heat, and water freezes in it. _warm: a jacket of zinc sheet over cork, steel bands, a cone at each end that leaves the bolts free; bends are made of gores.
_traced: a copper-clad heating cable, a turn every .16 m, held by clips. It begins in a cast box on the stand, one length to each side, and ends in a brass cap, where its core is soldered to the copper that leads the current back. The current comes up in a steel pipe from the floor; a lamp on the box burns while it is on."""
FAMILY = "move"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.parts import PORT_HEIGHT as H
from kit.shared import X, Y, Z, onto, tau

R, WARM, RIM, THICK, RING, WIRE = .125, .200, .200, .024, .169, .010          # radius of the pipe, of its jacket and its flange; how thick a flange is; its bolts' circle, as on the ports of machines; the cable
N, M, J = 16, 18, 20                                                          # corners round a pipe, a flange, a jacket
STEAM, SKIN = dict(heat=.20), dict(heat=.04)

# ---- the way a pipe goes ----
class Way:
    """The middle line through some points, its corners rounded. way(s): place, across, up and the way on, s metres along. level: it turns lying flat; if not, `across` stays x."""
    def __init__(w, *points, bend=.40, level=True):
        P = [Vector(p) for p in points]; w.level, w.bend, w.parts, w.long, a = level, bend, [], 0.0, P[0]
        for i, b in enumerate(P[1:], 1):
            d = (b - P[i - 1]).normalized(); last = i == len(P) - 1; q = b if last else b - d * bend; w.parts.append((w.long, a, d, None)); w.long += (q - a).length
            if not last: e = (P[i + 1] - b).normalized(); w.parts.append((w.long, q, d, e)); w.long += bend * math.pi / 2; a = b + e * bend
    def __call__(w, s):
        s0, p, d, e = next((q for q in w.parts[::-1] if q[0] <= s + 1e-6), w.parts[0]); v = (s - s0) / w.bend; t = d * math.cos(v) + e * math.sin(v) if e else d; c = Z.cross(t) if w.level else X
        return p + d * w.bend * math.sin(v) + e * w.bend * (1 - math.cos(v)) if e else p + d * (s - s0), c, t.cross(c), t
    def stops(w, a, b, n=6):
        """Where a skin from a to b needs a ring: at both ends and all through the bends, n steps in each."""
        return [a, *(s for s0, _, _, e in w.parts if e for i in range(n + 1) for s in [s0 + w.bend * math.pi / 2 * i / n] if a + .02 < s < b - .02), b]

def skin(k, way, line, mat, n=N, **q):
    """A skin round the way: line is (metres along, radius) or (metres, half its width, half its height)."""
    vs = []
    for s, *r in line: p, a, u, _ = way(s); vs += [p + a * r[0] * math.cos(i * tau / n) + u * r[-1] * math.sin(i * tau / n) for i in range(n)]
    k.add(vs, [[i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j] for i in range(len(line) - 1) for j in range(n)], mat, smooth=True, back=False, **q)

def head(k, at, axis, r=.018, n=6, mat="steel", **q): k.lathe([(r, 0), (r, r * .85)], mat, at=at, rot=onto(axis), n=n, smooth=False, **q)      # a nut (six sides) or the square head of a bolt (four), half the triangles of the kit's

def flange(k, p, out, n=6, mouth=True, sides=M, **q):
    """A flange whose face lies at p and looks along `out`; it slopes back a little to the rim, so a groove shows where two meet. n: nuts on the way in have six sides, heads on the way out four. mouth: False where a lid lies on it."""
    with k.face(p, out):
        k.lathe([(R - .003, -THICK), (RIM, -THICK), (RIM, -.003)] + ([(0, -.002)] if mouth else []), "cast_iron", n=sides, cap=False, back=False, **q)
        if mouth: k.add([((R - .011) * math.cos(i * tau / 12), (R - .011) * math.sin(i * tau / 12), 0) for i in range(12)], [list(range(12))], "dark", back=False)
        for i in range(8): a = (i + .5) * tau / 8; head(k, (math.cos(a) * RING, math.sin(a) * RING, -THICK), -Z, .020 if n == 4 else .018, n, **q)

# ---- what makes the three kinds ----
def band(k, way, s, r, wide=.034, mat="steel", clasp=True, up=.6, n=J, **q):
    """A steel band round it, with its clasp."""
    skin(k, way, [(s - wide / 2, r - .004), (s - wide / 2, r + .005), (s + wide / 2, r + .005), (s + wide / 2, r - .004)], mat, n, **q)
    if clasp: p, a, u, t = way(s); o = -a * math.cos(up) + u * math.sin(up); k.box((.050, wide * .8, .014), mat, at=p + o * r, rot=Matrix((t.cross(o), t, o)).transposed(), bevel=0)

def jacket(k, way, a=.085, b=None, bands=(), c=.065):
    """Zinc sheet with a cone at each end. In a bend it is made of gores, each reaching a little over the next."""
    b = b or way.long - a; S = way.stops(a + c, b - c, 5); line = [(a, R - .003), (a + c, WARM)]
    for s in S[1:-1]: line += [(s, WARM - .001), (s, WARM + .004)]
    skin(k, way, line + [(b - c, WARM), (b, R - .003)], "zinc", J, **SKIN)
    for s in bands: band(k, way, s, WARM + .002, **SKIN)
    for (s0, _, _, e), s1 in zip(way.parts, [q[0] for q in way.parts[1:]] + [way.long]):          # the seam along it
        s0, s1 = max(s0, a + c), min(s1, b - c)
        if not e and s1 - s0 > .2: (p, h, u, t), v = way(s0), math.radians(180 + 180 / J); o = h * math.cos(v) + u * math.sin(v); k.bar(p + o * WARM * .988, p + o * WARM * .988 + t * (s1 - s0), .024, .008, "zinc", up=o, edge=0, **SKIN)

def cable(k, way, a, b, r=R, turns=None, clips=1, by=(), n=14, first=0.0, box=None, cap=True):
    """The heating cable from a to b, up the left side, over the top and on, a turn every .16 m. r: radius of what it lies on, a number or a function of the metres along. clips: one every so many turns. cap: a brass cap closes its end; not where a box does.
    by: (turns, metres along) it has to come through, to get past a branch or a foot; n: steps in a turn; first: the turn it begins at, 0 on the left side, below 0 under it; box: height of the lid of the box it comes straight up from."""
    turns = turns or max(1, round(abs(b - a) / .16 * 2) / 2); m = round((turns - first) * n); rad = r if callable(r) else lambda s: r; vs = []; spot = []; K = [(first, a), *by, (turns, b)]
    for i in range(m + 1):
        c = first + (turns - first) * i / m; (c0, s0), (c1, s1) = next(q for q in zip(K, K[1:]) if c <= q[1][0] + 1e-6); step = (s1 - s0) / (c1 - c0); s = s0 + step * (c - c0); v = math.pi - tau * c; p, h, u, t = way(s); q = rad(s)
        o = h * math.cos(v) + u * math.sin(v); on = ((h * math.sin(v) - u * math.cos(v)) * q * tau + t * step).normalized(); w = on.cross(o); spot.append((p, o, w, on, q)); vs += [p + o * (q - .005) + w * WIRE, p + o * (q + .017) + w * WIRE * .55, p + o * (q + .017) - w * WIRE * .55, p + o * (q - .005) - w * WIRE]
    if box: vs = [Vector((p.x, p.y, box)) for p in vs[:4]] + vs; m += 1
    k.add(vs, [[i * 4 + j, (i + 1) * 4 + j, (i + 1) * 4 + (j + 1) % 4, i * 4 + (j + 1) % 4] for i in range(m) for j in range(4 if box and not i else 3)], "copper", smooth=True, back=False, tone=.6, heat=.15)
    m = len(spot) - 1; clip = lambda i, size, mat, sink: (lambda p, o, w, on, q: k.box(size, mat, at=p + o * (q - sink), rot=Matrix((w, o.cross(w), o)).transposed(), bevel=0))(*spot[i]); [clip(i, (.052, .018, .026), "cast_iron", .005) for i in range(0 if first else 1, m - n // 3, n * clips)]
    if cap: clip(m, (.032, .056, .032), "brass", .006)

def lid(k, at, out, wide, high):
    """The lid of a cable box: a brass screw and a lamp that burns while the cable is on."""
    with k.face(at, out): k.box((wide, high, .010), "steel", bevel=0); head(k, (-wide * .33, high * .28, .010), Z, .009, 5, "brass"); k.lathe([(.016, 0), (.014, .010), (0, .014)], "lamp", at=(wide * .20, -high * .08, .010), n=6, cap=False)

def supply(k, x, y, z): k.lathe([(.012, .010), (.012, z)], "steel", at=(x, y, 0), n=6); k.lathe([(.026, 0), (.020, .026)], "cast_iron", at=(x, y, 0), n=6)      # the steel pipe that brings the current out of the floor

def joint(k, at, turn=0):
    """A small box where two cables are joined."""
    m = Matrix.Rotation(turn, 3, "Z"); at = Vector(at); k.box((.075, .075, .044), "cast_iron", at=at, rot=m, bevel=0); k.box((.066, .066, .008), "steel", at=at + Z * .043, rot=m, bevel=0)

LID = .284                                                                    # where the cables come out of a box on a stand
def outlet(k, way, s, low=.205):
    """The box where the cables begin, on the left side of a stand."""
    p, a, _, t = way(s); f = Vector((p.x, p.y, 0)); k.box((.135, .115, .085), "cast_iron", at=f - a * .1075 + Z * low, rot=Matrix((a, Z.cross(a), Z)).transposed(), bevel=0); lid(k, f - a * .173 + Z * (low + .0425), -a, .125, .095); q = f - a * .153; supply(k, q.x, q.y, low + .005)

# ---- what it stands on ----
def chair(k, way, s, r=R):
    """A cast chair with a rib, a strap over the pipe holds it down. r: radius of what lies in it; both run on straight inside it, where nobody sees them."""
    p, a, _, t = way(s); m = Matrix((a, Z.cross(a), Z)).transposed(); c = lambda q, v: (q * math.cos(math.radians(v)), q * math.sin(math.radians(v)))
    side = [(.120, .014 - H), (.120, .032 - H), (.072, .056 - H), (.046, .100 - H), (.040, -r - .085), c(r + .030, -58), c(r + .028, -30), (r + .074, -.056), (r + .074, -.022)]
    k.extrude(side + [c(r, -10), c(r * .7, -90), c(r, -170)] + [(-x, z) for x, z in side[::-1]], p - t * .026, p + t * .026, "cast_iron", up=Z, edge=0)
    f = Vector((p.x, p.y, 0)); k.box((.250, .150, .016), "cast_iron", at=f, rot=m, bevel=0, taper=(.95, .92)); k.box((.018, .138, H - r - .055), "cast_iron", at=f + Z * .010, rot=m, bevel=0, taper=(1, .36)); [head(k, f + a * e * .095 + t * e * .050 + Z * .016, Z, .016, 4) for e in (-1, 1)]
    arc = lambda q: [c(q, 22.5 * i) for i in range(1, 8)]; k.extrude([(r + .070, -.0225), (r + .070, -.014), (r + .012, -.014)] + arc(r + .010) + [(-r - .012, -.014), (-r - .070, -.014), (-r - .070, -.0225)], p - t * .020, p + t * .020, "steel", up=Z, edge=0)
    [head(k, p + a * e * (r + .044) - Z * .014, Z, .014, 6) for e in (-1, 1)]

def rest(k, at, top, wide=.085, flare=.120, foot=.22, warm=0):
    """A foot cast on: the column under a fitting. top: how high it reaches, into the fitting; warm: how high the jacket's lower side lies, for a zinc cuff there."""
    f = Vector((at[0], at[1], 0)); k.box((foot, foot, .018), "cast_iron", at=f, bevel=0, taper=.94); k.loft([k.oblong(f + Z * z, w, w, w * .28, 1) for z, w in ((.012, wide * 1.8), (.085, wide), (top - .15, wide), (top - .02, flare))], "cast_iron"); q = foot / 2 - .030; [head(k, f + Vector((x * q, y * q, .018)), Z, .016, 4) for x, y in ((-1, -1), (1, 1))]
    if warm: k.loft([k.oblong(f + Z * z, w, w, w * .28, 1) for z, w in ((warm - .042, wide + .006), (warm + .024, wide + .062))], "zinc", **SKIN)

def duckfoot(k, at, warm):
    """The riser's: the foot cast on its bend stands on a post of its own, flange on flange with four bolts."""
    f = Vector((*at, 0)); w = .110; q = .115; z = .335; lofts = lambda *r: k.loft([k.oblong(f + Z * h + Y * (y[0] if y else 0), b, b, b * .28, 1) for h, b, *y in r], "cast_iron")
    k.box((.29, .29, .018), "cast_iron", at=f, bevel=.006); lofts((.012, w * 1.7), (.105, w), (z - .05, w), (z - .008, w * 1.25)); k.box((.26, .016, .20), "cast_iron", at=f + Z * .012, bevel=0, taper=(.35, 1)); k.box((.016, .26, .20), "cast_iron", at=f + Z * .012, bevel=0, taper=(1, .35))
    for h in (z - .0235, z + .0015): k.box((.200, .200, .022), "cast_iron", at=f + Z * h, bevel=.003)
    lofts((z + .018, w * 1.25), (z + .06, w), (.50, w), (.74, .095, .045))      # it leans into the bend, so the two meet in a clean line
    for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1)): head(k, f + Vector((x * q, y * q, .018)), Z, .018, 4); head(k, f + Vector((x * .078, y * .078, z + .0235)), Z, .014, 6); head(k, f + Vector((x * .078, y * .078, z - .0235)), -Z, .014, 4)
    if warm: k.loft([k.oblong(f + Z * h, b, b, b * .28, 1) for h, b in ((.425, w + .010), (.61, .162))], "zinc", **SKIN)

# ---- the pieces ----
def pipe(k, way, a=THICK / 2, b=None, n=6, bare=True):
    """bare: it gets a ring .11 from each end. Dirt and frost are worked out at the corners of a skin; those inside a flange lie in the dark, and a pipe with no others looks dirty and never freezes."""
    b = b or way.long - THICK / 2; S = way.stops(a, b, n); skin(k, way, [(s, R) for s in sorted(S + [s for s in (.11, b - .10) if bare and min(abs(s - q) for q in S) > .03])], "paint", **STEAM)
def ends(k, *ways):
    """Ports: (name, way, place, facing)."""
    for name, way, at, facing in ways: k.port("pipe", name, at, facing, way=way)
def closed(k, way, first=True, last=True, **q):
    """The flanges at both ends of a piece."""
    if first: p, _, _, t = way(0); flange(k, p, -t, 6, **STEAM)
    if last: p, _, _, t = way(way.long); flange(k, p, t, 4, **STEAM, **q)
IN, OUT = ("in", "in", (.5, 1, H), "+y"), ("out", "out", (.5, 0, H), "-y")

def straight(k, kind, length):
    way = Way((.5, length, H), (.5, 0, H)); warm = kind == "warm"; pipe(k, way, bare=not warm); closed(k, way); at = [.5] if length < 2 else [1.0, 3.0]
    for s in at: chair(k, way, s, WARM + .002 if warm else R)
    if warm: jacket(k, way, bands=[.25 + .5 * i for i in range(round(length * 2))])
    if kind == "traced":
        c = 1 if length < 2 else 2; [outlet(k, way, s) for s in at]; cable(k, way, at[0] - .045, .062, clips=c, box=LID); cable(k, way, at[-1] + .045, length - .062, clips=c, box=LID)
        if c > 1: [cable(k, way, s + e * .045, 2 - e * .012, turns=6.25, clips=2, box=LID, cap=False) for s, e in ((1, 1), (3, -1))]; joint(k, way(2)[0] + Z * (R - .010))      # between the stands one length, joined on top in the middle
    ends(k, ("in", "in", (.5, length, H), "+y"), OUT); k.collide((.22, 0, 0), (.78, length, .72))

def corner(k, kind):
    way = Way((.5, 1, H), (.5, .5, H), (1, .5, H)); m = way.long / 2; pipe(k, way); closed(k, way); chair(k, way, m, WARM + .002 if kind == "warm" else R)
    if kind == "warm": jacket(k, way, bands=(.17, way.long - .17))
    if kind == "traced": outlet(k, way, m); cable(k, way, m - .045, .062, box=LID); cable(k, way, m + .045, way.long - .062, box=LID)
    ends(k, IN, ("out", "out", (1, .5, H), "+x")); k.collide((.24, .24, 0), (1, 1, .72))

def tee(k, kind):
    way, side = Way((.5, 1, H), (.5, 0, H)), Way((.5, .5, H), (1, .5, H)); warm = kind == "warm"; pipe(k, way, bare=not warm); closed(k, way); closed(k, side, first=False); rest(k, (.5, .5), H - .06, warm=.30 * warm)
    skin(k, side, [(.02, .172, .1235), (.112, .172, .1235), (.140, .143, .1240), (.180, R - .0002), *([] if warm else [(.40, R - .0002)]), (.49, R - .0002)], "paint", **STEAM)      # the branch, its root rounded as in a casting
    if warm: jacket(k, way, bands=(.19, .81)); skin(k, side, [(.02, WARM - .003), (.35, WARM - .003), (.415, R - .003)], "zinc", J, **SKIN); band(k, side, .315, WARM - .001, **SKIN)
    if kind == "traced":
        outlet(k, way, .5); cable(k, way, .455, .062, turns=2, clips=2, by=[(.5, .305)], n=12, box=LID); cable(k, way, .545, .938, turns=2, clips=2, by=[(.5, .695)], n=12, box=LID)
        cable(k, side, .185, .438, turns=1.5, clips=2, n=12); joint(k, (.660, .340, H - .025), math.pi / 4)      # its cable is joined to the other in the corner
    ends(k, IN, OUT, ("right", "out", (1, .5, H), "+x")); k.collide((.24, 0, 0), (1, 1, .72))

def riser(k, kind):
    way = Way((.5, 1, H), (.5, .5, H), (.5, .5, H + 2), (.5, 0, H + 2), level=False); L = way.long; pipe(k, way); closed(k, way); duckfoot(k, (.5, .5), kind == "warm")
    if kind == "warm": jacket(k, way, bands=(.17, .80, 1.33, 1.86, L - .17))
    if not kind: [skin(k, way, [(s - .050, R - .003), (s - .044, R + .013), (s + .044, R + .013), (s + .050, R - .003)], "paint", **STEAM) for s in (.85, L - .85)]      # the sockets that join the straight pipe to its bends
    if kind == "traced":
        s = .90; p = way(s)[0]; k.box((.105, .110, .140), "cast_iron", at=p - X * (R - .008 + .0525) - Z * .07, bevel=0); lid(k, p - X * (R + .096), -X, .120, .150); band(k, way, s, R + .001, clasp=False, n=N)
        q = p - X * (R + .048); supply(k, q.x, q.y, p.z - .065); cable(k, way, s - .050, .062, turns=4.5, by=[(1.75, .562), (2.75, .345)]); cable(k, way, s + .050, L - .062)      # the first one on both sides of the foot
    ends(k, IN, ("out", "out", (.5, 0, H + 2), "-y")); k.collide((.24, .24, 0), (.76, 1, 2.72)); k.collide((.24, 0, 2.28), (.76, .24, 2.72))

def valve(k, kind):
    way = Way((.5, 1, H), (.5, 0, H)); shape = [(THICK / 2, .134), (.17, .138), (.38, .184), (.62, .184), (.83, .138), (1 - THICK / 2, .134)]; skin(k, way, shape, "cast_iron", **STEAM); closed(k, way); rest(k, (.5, .5), .365, warm=.30 * (kind == "warm"))
    c = Vector((.5, .5, H)); k.lathe([(.096, .12), (.096, .206), (.134, .206), (.134, .250), (.050, .262), (.046, .302), (0, .302)], "cast_iron", at=c, n=10, cap=False, heat=.15)      # neck, bonnet and the gland that keeps the stem tight
    for i in range(4): v = (i + .5) * tau / 4; head(k, c + Vector((math.cos(v) * .112, math.sin(v) * .112, .250)), Z, .017, 4)
    for e in (-1, 1): k.bar(c + Vector((e * .078, 0, .246)), c + Vector((e * .044, 0, .398)), .050, .018, "cast_iron", up=X, edge=0)                                                        # the yoke, a brass nut in its bridge
    k.box((.125, .056, .030), "cast_iron", at=c + Z * .388, bevel=0); k.lathe([(.027, .41), (.027, .428)], "brass", at=c, n=8); k.lathe([(.014, .29), (.014, .475)], "steel", at=c, n=6)
    with k.moves("wheel", c + Z * .452, (0, 0, 1), motion.setting(0, 720), bearing=.05):
        w = c + Z * .452; k.lathe([(.165 + .017 * math.cos(i * tau / 5), .015 * math.sin(i * tau / 5)) for i in range(5)], "trim", at=w, n=14, closed=True); k.lathe([(0, -.022), (.030, -.022), (.030, .016), (0, .016)], "trim", at=w, n=7, cap=False)
        for i in range(5): v = i * tau / 5; o = Vector((math.cos(v), math.sin(v), 0)); k.lathe([(.016, .024), (.012, .156)], "trim", at=w, rot=onto(o, Z), n=4, cap=False, back=False, smooth=False)
    if kind == "warm": jacket(k, way, bands=(.25, .75)); k.lathe([(.100, WARM - .02), (.112, WARM - .02), (.112, WARM + .005), (.094, WARM + .005)], "steel", at=c, n=12, cap=False)
    if kind == "traced":
        def on(s): i = next(i for i, q in enumerate(shape[1:]) if q[0] >= s); (a, r), (b, q) = shape[i], shape[i + 1]; return r + (q - r) * (s - a) / (b - a)
        outlet(k, way, .5); [cable(k, way, .5 + e * .045, .5 + e * .438, on, turns=1.7, clips=1, by=[(.20, .5 + e * .160)], first=-.15, n=12, box=LID) for e in (-1, 1)]      # it lies down on the belly right above the box and passes the neck on both sides
    ends(k, IN, OUT); k.hand("valve", (.5, .5, H + .45), "-x"); k.collide((.22, 0, 0), (.78, 1, .97))

def wall(k, kind):
    """The wall itself is the builder's: .30 thick, from y .35 to .65, with a round hole of .24 in radius; the rings are bolted to it. The three stones carry the sleeve where no wall stands yet; their faces lie 2 mm inside the wall's, so there nobody sees them."""
    way = Way((.5, 1, H), (.5, 0, H)); warm = kind == "warm"; pipe(k, way, bare=not warm); closed(k, way); q = WARM + .002 if warm else R + .026
    for z, h in ((0, .29), (.29, .28), (.57, .29)): k.box((.66, .296, h), "stone", at=(.5, .5, z), bevel=.012)
    for s in (.35, .65):
        p, a, u, t = way(s); o = t if s > .5 else -t
        with k.face(p, o):
            k.lathe([(.300, -.004), (.300, .022), (q + .036, .030), (q + .028, .050), (q, .050)], "cast_iron", n=20, cap=False, back=False)
            if not warm: k.lathe([(q + .004, .044), (R - .004, .044)], "rope", n=20, cap=False, back=False)
            for i in range(6): v = (i + .5) * tau / 6; head(k, (math.cos(v) * .268, math.sin(v) * .268, .0225), Z, .020, 4)
    if warm: jacket(k, way, bands=(.22, .78))
    if kind == "traced":
        k.box((.130, .080, .110), "cast_iron", at=(.308, .290, H - .055), bevel=0); lid(k, (.308, .253, H), -Y, .138, .120); supply(k, .300, .285, H - .050)
        cable(k, way, .725, .938, clips=2, n=12); cable(k, way, .32, .062, clips=2, n=12)
    ends(k, IN, OUT); k.collide((.17, 0, 0), (.83, 1, .86))

def mark(k, at, wide=.150, h=.066):
    """The works' mark, two mountains in a ring, on a small brass plate: the kit's nameplate with a third of its triangles."""
    with k.place(at):
        k.box((wide, h, .008), "brass", bevel=0); flat = lambda pts, z, mat: k.add([(x, y, z) for x, y in pts], [list(range(len(pts)))], mat, tone=.5, back=False); u, v = wide * .46, h * .41; flat([(-u, -v), (u, -v), (u, v), (-u, v)], .0105, "dark")
        k.add([(math.cos(i * tau / 12) * q * h, math.sin(i * tau / 12) * q * h, .013) for q in (.345, .275) for i in range(12)], [[i, (i + 1) % 12, 12 + (i + 1) % 12, 12 + i] for i in range(12)], "brass", tone=.5, back=False); flat([(x * h, y * h) for x, y in ((-.225, -.12), (.225, -.12), (.11, .07), (.05, .0), (-.06, .16))], .013, "brass")
        for e in (-1, 1): flat([(e * .82 * h - .24 * h, -.030 * h), (e * .82 * h + .24 * h, -.030 * h), (e * .82 * h + .24 * h, .030 * h), (e * .82 * h - .24 * h, .030 * h)], .013, "brass")
        for x in (-1, 1): [flat([(x * u * .86 + .0052 * math.cos(i * tau / 5), y * v * .72 + .0052 * math.sin(i * tau / 5)) for i in range(5)], .013, "brass") for y in (-1, 1)]      # four screws

def end(k, kind):
    L, LIP = .855, 20 if kind == "traced" else 24; way = Way((.5, 1, H), (.5, 1 - L, H)); pipe(k, way, b=L - .01, bare=kind != "warm"); closed(k, way, mouth=False, sides=LIP); p = way(L)[0]; chair(k, way, .5, WARM + .002 if kind == "warm" else R)
    with k.face(p, -Y):
        k.lathe([(RIM, .003), (RIM, .026), (.095, .034), (0, .034)], "cast_iron", n=LIP, cap=False, back=False, **STEAM); k.lathe([(RIM - .0015, -.006), (RIM - .0015, .006)], "dark", n=LIP, cap=False, back=False); mark(k, (0, .075, .033)); [head(k, (math.cos(v) * RING, math.sin(v) * RING, .026), Z, .018, 6) for v in [(i + .5) * tau / 8 for i in range(8)]]
    d = p + Vector((0, -.026, -.078)); k.lathe([(.018, 0), (.012, .046), (.019, .046), (.019, .078)], "brass", at=d, rot=onto(-Y), n=6); k.lathe([(.011, -.054), (.011, 0)], "brass", at=d - Y * .060, n=5); k.box((.012, .012, .024), "brass", at=d + Vector((0, -.060, .012)), bevel=0); k.box((.075, .014, .009), "trim", at=d + Vector((0, -.060, .034)), bevel=0)      # the cock that drains it
    if kind == "warm": jacket(k, way, bands=(.22, .66))
    if kind == "traced": outlet(k, way, .5); cable(k, way, .455, .062, clips=3, n=12, box=LID); cable(k, way, .545, L - .062, clips=2, n=12, box=LID)
    ends(k, IN); k.hand("drain", d - Y * .060, "-y"); k.collide((.22, .02, 0), (.78, 1, .72))

SHAPES = {"pipe_1": ((1, 1, 1), lambda k, kind: straight(k, kind, 1), 1500), "pipe_4": ((1, 4, 1), lambda k, kind: straight(k, kind, 4), 4000), "pipe_corner": ((1, 1, 1), corner, 1500), "pipe_tee": ((1, 1, 1), tee, 1500),
          "pipe_riser": ((1, 1, 3), riser, 3000), "pipe_valve": ((1, 1, 1), valve, 1500), "pipe_wall": ((1, 1, 1), wall, 1500), "pipe_end": ((1, 1, 1), end, 1500)}
PIECES = {name + (kind and "_" + kind): dict(cells=cells, build=lambda k, make=make, kind=kind: make(k, kind), triangles=most) for kind in ("", "warm", "traced") for name, (cells, make, most) in SHAPES.items()}
# for the pictures: a ring main of every shape, from left to right bare, insulated and traced: a dead end, the valve, a tee into four metres of pipe, round the back, over the way by two risers, through a wall and back to the tee
LAYOUT = [(name + kind, (x + a, y + 1, 0), q) for x, kind in ((0, ""), (3, "_warm"), (6, "_traced")) for name, a, y, q in (("pipe_end", 0, 0, 0), ("pipe_valve", 0, 1, 0), ("pipe_tee", 0, 2, 0), ("pipe_4", 0, 3, 0), ("pipe_corner", 0, 7, 3), ("pipe_corner", 1, 7, 2), ("pipe_riser", 1, 6, 0), ("pipe_riser", 1, 5, 2), ("pipe_wall", 1, 4, 0), ("pipe_1", 1, 3, 0), ("pipe_corner", 1, 2, 1))]
