"""Tanks for water or oil: tank_small, 2 x 2 x 3 m, and tank_large, 4 x 4 x 4 m with a railing above it.
How the real one works (about 1910): rings of bent steel plate, every second one lapped over its neighbours and riveted, stand on a firm foot and carry a low cone of a roof.
  Water comes in at the back, goes up outside and falls in through the roof; it leaves in front at the foot, through a gate valve. What is too much runs down the thin pipe into a gully in the floor; the cock beside it empties the rest.
  Board: a float inside hangs on a chain that comes out of the roof, over two wheels and down to a pointer on two guide rods. The float rises, the pointer sinks: at the lowest mark the tank is full. A small full tank is painted there, an empty one beside the highest mark, and between them a wedge, widest below.
  Manhole with a bolted cover on a swinging arm, to go in and scrape; hatch in the roof, to look at the float; vent, so that air can go in and out.
tank_small stands on sleepers and has a plain ladder. tank_large stands on a ring of dressed stone; a caged ladder leads to a platform with a railing, from where one oils the wheels and opens the hatch.
Moving: `pointer` and the pieces of its chain, chain_1 and so on, all of the kind `level` and all with the same number, how full the tank is; the pieces slide over one another as the pointer goes up. out_valve is the valve's wheel."""
FAMILY = "hold"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.parts import PORT_HEIGHT as H
from kit.shared import X, Y, Z, onto, tau

WARM = dict(heat=.10)                                                         # what the water touches

def way(a): return Vector((math.cos(math.radians(a)), math.sin(math.radians(a)), 0))
def sides(R): return max(20, min(44, round(R * 48)))                          # corners of a shell, as in the kit's drum

def rivet(k, board=None):
    """Round heads for all rivets of this tank, at 7 triangles: it has hundreds, and the kit's have six corners and 18. board: x of the level board's sides; none behind it."""
    def head(at, axis, r=.011, mat="paint", **q):
        w = k.frame @ Vector(at)
        if board and board[0] < w.x < board[1] and w.y < 1 and w.z < 2.5: return
        r *= k.style.bolt; k.lathe([(r, 0), (0, r * .68)], mat, at=at, rot=onto(axis), n=7, cap=False, **{"back": False, **q})
    k.rivet = head

def reach(C, R, p, d):
    """Where the line through p along d (level) comes out of a shell of radius R round C."""
    p = Vector(p); q = p - C; q.z = 0; b = q.dot(d); return p + d * (math.sqrt(b * b - q.dot(q) + R * R) - b)

def pad(k, C, R, p, d, r0, r1, rivets=10, n=20):
    """The riveted plate round a hole in the shell, bent to it. p: a point on the hole's axis, d: the way that looks."""
    s = Z.cross(d); at = lambda r, e, t: reach(C, R + e, Vector(p) + s * r * math.cos(t) + Z * r * math.sin(t), d)
    k.add([at(r, e, i * tau / n) for r, e in ((r1, -.008), (r1, .012), (r0 - .004, .012)) for i in range(n)], [[j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i] for j in (0, 1) for i in range(n)], "paint", smooth=True, back=False, **WARM)
    for i in range(rivets): q = at((r0 + r1) / 2 + .008, .011, (i + .5) * tau / rivets); k.rivet(q, (q.x - C.x, q.y - C.y, 0), .011)

def bend(k, a, d0, d1, rad, r0, r1, mat="cast_iron", n=16, m=6):
    """A cast bend: from a, where it goes along d0, a quarter turn to d1; it may narrow on its way."""
    a, d0, d1 = Vector(a), Vector(d0), Vector(d1); s = d0.cross(d1); rings = []
    for i in range(m + 1):
        t = i / m * math.pi / 2; c = a + d0 * rad * math.sin(t) + d1 * rad * (1 - math.cos(t)); g = d0 * math.cos(t) + d1 * math.sin(t); u = s.cross(g); r = r0 + (r1 - r0) * i / m; rings.append([c + (s * math.cos(j * tau / n) - u * math.sin(j * tau / n)) * -r for j in range(n)][::-1])
    k.loft(rings, mat, **WARM)

def tube(k, path, r, mat, rad, n=16, m=7):
    """The kit's pipe with rounder bends, for right angles only: m steps each."""
    P = [Vector(p) for p in path]; line = [P[0]]
    for a, b, c in zip(P, P[1:], P[2:]): u, w = (a - b).normalized() * rad, (c - b).normalized() * rad; line += [b + u + w - w * math.cos(t) - u * math.sin(t) for t in [i * math.pi / 2 / m for i in range(m + 1)]]
    k.pipe(line + [P[-1]], r, mat, n=n, bend=0, **WARM)

def shell(k, C, R, z0, z1, rings, seams, turn, gap):
    """Rings of plate, a strap over each upright joint from seam to seam, an angle iron round the foot and one under the roof."""
    s = (z1 - z0) / rings; N = sides(R); flat = math.cos(math.pi / N); k.drum((C.x, C.y, (z0 + z1) / 2), Z, R, z1 - z0, rings=rings, gap=gap, dish=False, tone=.5, **WARM)
    for i in range(rings):
        q = R + (.010 if i % 2 else 0); m = max(8, round(tau * (q * (1 + flat) / 2 - .001) / gap)) / 360; lo, hi = z0 + i * s + (.018 if i == 0 else .003), z0 + (i + 1) * s - (.018 if i == rings - 1 else .003)      # m: rivets in the kit's rows on this ring; a strap lies between two of them
        for j in range(seams):
            d = way((math.floor((turn + (j + (i % 2) / 2) * 360 / seams) * m) + .5) / m)
            with k.face(C + d * q * flat, d, Z): k.box((.10, hi - lo, .017), "paint", at=(0, (lo + hi) / 2, -.006), bevel=0, tone=.5, **WARM); [k.rivets((x, z0 + i * s + .036, .010), (x, z0 + (i + 1) * s - .036, .010), Z, gap * 1.15, .011) for x in (-.027, .027)]
    for z, e in ((z0 - .030, 1), (z1 + .030, -1)): line = [(R - .006, z), (R + .055, z), (R + .055, z + e * .012), (R + .012, z + e * .012), (R + .012, z + e * .044), (R - .006, z + e * .044)]; k.lathe(line[::e], "paint", at=(C.x, C.y, 0), n=N, closed=True, **WARM)

def roof(k, C, R, z, rise, seams, turn, gap=.24, inner=.15):
    """A low cone of plates, a strap over each joint. Returns how high it is at a distance from the middle."""
    e = R + .070; top = lambda r: z + .014 + (rise - .014) * (1 - r / e); k.lathe([(0, z + .001), (e, z + .001), (e, z + .014), (0, z + rise)], "paint", at=(C.x, C.y, 0), n=sides(R) if R < 1 else 66, cap=False, heat=.05)
    for j in range(seams): d = way(turn + j * 360 / seams); a, b = C + d * (e - .012) + Z * top(e - .012), C + d * inner + Z * top(inner); n = (d * (rise - .014) + Z * e).normalized(); k.bar(a, b, .055, .016, "paint", up=n, edge=0); k.rivets(a.lerp(b, .05) + n * .007, b + n * .007, n, gap, .011)
    return top

def vent(k, at, r=.06):
    """A pipe under a hat: air goes in and out, snow does not."""
    at = Vector(at); k.lathe([(0, -.03), (r * 1.9, -.03), (r * 1.9, .014), (r, .022), (r, .13), (0, .13)], "paint", at=at, n=16, cap=False); k.lathe([(0, .15), (r * 2.2, .10), (r * 2.25, .106), (r * 1.2, .185), (0, .205)], "paint", at=at, n=18, cap=False)
    for i in range(3): d = way(i * 120 + 30); k.bar(at + d * r + Z * .06, at + d * r * 1.05 + Z * .165, .024, .008, "paint", up=d, edge=0)

def hatch(k, at, a, r=.19):
    """A round lid in the roof. a: where its hinge is."""
    at = Vector(at); k.lathe([(0, -.05), (r, -.05), (r, .055), (0, .055)], "paint", at=at, n=20, cap=False); k.lathe([(0, .056), (r + .022, .042), (r + .022, .066), (r * .9, .078), (0, .092)], "cast_iron", at=at, n=20, cap=False)
    with k.place(at, a - 90):
        k.box((.09, .10, .014), "cast_iron", at=(0, r + .01, .062), bevel=.003); k.rod((-.07, r + .045, .062), (.07, r + .045, .062), .012, "steel", n=8, bevel=0); [k.box((.022, .040, .10), "cast_iron", at=(s * .058, r + .042, -.03), bevel=0) for s in (-1, 1)]
        k.pipe([(-.06, -r * .55, .08), (-.06, -r * .55, .13), (.06, -r * .55, .13), (.06, -r * .55, .08)], .009, "steel", n=6, bend=.025)

def manhole(k, C, R, a, z, r, side=1):
    """Neck, bolted cover, and the arm it swings away on; side: where the arm stands, 1 right."""
    d = way(a); at = C + d * R + Z * z; pad(k, C, R, at, d, r, r + .080, 14, 24)
    with k.face(at, d, Z):
        k.lathe([(0, -.09), (r, -.09), (r, .058), (r + .056, .058), (r + .056, .078), (0, .078)], "paint", n=22, cap=False, **WARM); k.lathe([(0, .080), (r + .054, .080), (r + .054, .096), (r + .048, .101), (r * .86, .101), (r * .70, .120), (0, .128)], "cast_iron", n=22, cap=False, **WARM)
        [k.bolt((math.cos(t) * (r + .030), math.sin(t) * (r + .030), .100), Z, .0124) for t in [(i + .5) * tau / 10 for i in range(10)]]
        for x in (-1, 1): k.pipe([(x * r * .42 - .045, -r * .30, .115), (x * r * .42 - .045, -r * .30, .165), (x * r * .42 + .045, -r * .30, .165), (x * r * .42 + .045, -r * .30, .115)], .009, "steel", n=5, bend=.02)
        x, q = side * (r + .135), .150; k.pipe([(x, -.17, q), (x, r + .115, q), (0, r + .115, q), (0, r * .30, q)], .013, "steel", n=8, bend=.07); low = math.sqrt(R * R - x * x) - R
        for y in (-.12, .08): k.rod((x, y - .028, q), (x, y + .028, q), .029, "cast_iron", n=10, bevel=0); k.box((.026, .042, q - low), "cast_iron", at=(x, y, low), bevel=0); k.box((.075, .085, .018), "cast_iron", at=(x, y, low - .004), rot=Matrix.Rotation(math.asin(x / R), 3, "Y"), bevel=0)      # two eyes on brackets
        k.rod((x, -.158, q), (x, -.146, q), .021, "steel", n=8, bevel=0); k.box((.040, .070, .050), "cast_iron", at=(0, r * .34, .112), bevel=.006)

def gauge(k, x, y, wheel, full, go, parts, wide, lo, hi, inner, top, posts, wall, rs=.07):
    """The board with its marks and wedge, guide rods, pointer, chain, and the two wheels on their frame. y: where the chain hangs; wheel: height of the wheels' axis; full: where the pointer stands when the tank is full, `go` below where it is when empty;
    parts: pieces of moving chain; inner: y of the second wheel; top(y): height of the roof there; posts: where the frame stands on it; wall: y of the shell behind the board."""
    f = y + .036; big = wide / .36; more = .050; eye = full + .070 * big; s = go / parts; link = s / 8 / .72; mark = lambda pts: k.add([(a, f - .0022, b) for a, b in pts], [list(range(len(pts)))], "dark", tone=.5, back=False, frost=.1)
    with k.place((x, 0, 0)):
        k.box((wide + more, .020, hi - lo), "porcelain", at=(more / 2, f + .010, lo), bevel=.003, frost=.3)                           # little frost, or nobody could read it; wider on the right, so that the pointer covers nothing there
        for e in (-1, 1): k.box((.028, .038, hi - lo + .054), "paint", at=(more / 2 + e * ((wide + more) / 2 + .012), f + .012, lo - .027), bevel=.006); k.box((wide + more, .036, .028), "paint", at=(more / 2, f + .012, hi if e > 0 else lo - .028), bevel=0)
        for i in range(11): z, w, h = full + go * i / 10, *((.105 * big, .015 * big) if i % 5 == 0 else (.062 * big, .008 * big)); a = .016 - wide / 2; mark([(a, z - h), (a + w, z - h), (a + w, z + h), (a, z + h)])
        a = wide / 2 - .016 + more; u = a - more - .084 * big; block = lambda z, *q: [mark([(a - u / 2 + b * u, z + c * u), (a - u / 2 + d * u, z + c * u), (a - u / 2 + d * u, z + e * u), (a - u / 2 + b * u, z + e * u)]) for b, c, d, e in q]
        for z in (full, full + go): block(z, (-.5, -.75, .5, -.62), (-.42, -.62, -.30, .47), (.30, -.62, .42, .47), (-.5, .47, .5, .60), (-.11, .60, .11, .75))          # the tank itself, small: a full one where the pointer stands when it is full, an empty one at the other end, a wedge between
        block(full, (-.25, -.57, .25, .42)); lift = .75 * u + .030; mark([(a - .070 * big, full + lift), (a, full + lift), (a, full + go - lift), (a - .006, full + go - lift)])
        for z in [lo + .16 + (hi - lo - .32) * i / 2 for i in range(3)]: [k.box((.040, wall - f - .012, .040), "paint", at=(e * (wide / 2 - .045), (wall + f + .012) / 2, z), bevel=0) for e in (-1, 1)]
        for e in (-1, 1): k.rod((e * .046, y, lo + .02), (e * .046, y, hi - .02), .0055, "steel", n=6, bevel=0); [k.box((.024, .046, .020), "cast_iron", at=(e * .046, y + .017, z), bevel=0) for z in (lo + .025, hi - .045)]
        # the wheels between two flat irons on posts, the chain over them and into the roof
        for e in (-1, 1):
            k.bar((e * .037, y - .012, wheel), (e * .037, inner + rs + .06, wheel), .050, .010, "paint", up=X); [k.bar((e * .0335, p, top(p) - .012), (e * .0335, p, wheel + .01), .045, .008, "paint", up=X, edge=0) for p in posts]; [k.box((.045, .10, .012), "paint", at=(e * .055, p, top(p) - .003), bevel=0) for p in posts]; [k.bolt((e * .062, p + q, top(p) + .009), Z, .010) for p in posts for q in (-.032, .032)]
            [k.rod((e * .040, c, wheel), (e * .056, c, wheel), .025, "cast_iron", n=10, bevel=0) for c in (y + rs, inner)]; e > 0 and rs > .08 and [k.oiler((.040, c, wheel + .022)) for c in (y + rs, inner)]
        for c in (y + rs, inner):
            k.rod((-.066, c, wheel), (.066, c, wheel), .011, "steel", n=8, bevel=0)
            with k.face((0, c, wheel), X): k.lathe([(rs * .76, -.011), (rs + .013, -.016), (rs - .008, -.004), (rs - .008, .004), (rs + .013, .016), (rs * .76, .011)], "trim", n=16, closed=True); k.rod((0, 0, -.026), (0, 0, .026), .020, "trim", n=10, bevel=0); [k.box((.016, rs * .7, .014), "trim", at=(way(b).x * rs * .47, way(b).y * rs * .47, -.007), rot=Matrix.Rotation(math.radians(b + 90), 3, "Z"), bevel=0) for b in (20, 110, 200, 290)]
        h = .070 if rs > .08 else .034; k.lathe([(0, -.03), (.062, -.03), (.062, .012), (.040, .016), (.040, h), (.026, h), (.026, .014), (0, .014)], "cast_iron", at=(0, inner + rs, top(inner + rs)), n=12, cap=False)
        c = rs * .707; k.chain([(0, y, eye + go), (0, y, wheel), (0, y + rs - c, wheel + c), (0, y + rs, wheel + rs), (0, inner, wheel + rs), (0, inner + c, wheel + c), (0, inner + rs, wheel), (0, inner + rs, top(inner + rs) + .03)], link, .0055)
        for j in range(1, parts):                                                                                                    # each piece rises a little more than the one above it: empty, all of them lie one on the other under the wheel
            with k.moves(f"chain_{j}", (0, y, eye + go - j * s), -Z, motion.level(round(go * j / parts, 4))): k.chain([(0, y, eye + go - (j - 1) * s), (0, y, eye + go - j * s)], link, .0055)
        with k.moves("pointer", (0, y, full), -Z, motion.level(go)):
            k.chain([(0, y, eye + s), (0, y, eye)], link, .0055); k.box((.026, .012, .055 * big), "cast_iron", at=(0, y - .004, full + .030 * big), bevel=0)
            k.box((.128, .012, .090), "cast_iron", at=(0, y - .021, full - .045), bevel=0); [k.lathe([(.0085, -.034), (.0155, -.034), (.0155, .034), (.0085, .034)], "cast_iron", at=(e * .046, y, full), n=8, closed=True) for e in (-1, 1)]
            with k.face((0, y - .026, full), -Y): k.casting([(a * big, b * big) for a, b in ((-.150, 0), (-.060, -.078), (-.060, -.030), (.018, -.030), (.034, -.052), (.062, -.052), (.048, 0), (.062, .052), (.034, .052), (.018, .030), (-.060, .030), (-.060, .078))], (0, 0, 0), (0, 0, .014), "dark", up=Y, edge=.003, frost=.1); k.bolt((0, 0, .013), Z, .017, "brass")

def pipe_end(k, side, cell, name, flow, r=.125, deep=.052, mat="cast_iron", leg=0, sign=1):
    """The kit's pipe_port with holes for the bolts of the next pipe, and with its arrow on a plate over the flange, where one reads it standing: flat behind the flange it would be hidden, and on small tanks there is no room. leg: how far in it has a leg."""
    with k.on(side, cell + .5):
        with k.place((0, 0, H), rot=onto((0, -1, 0))):
            e = min(.14, deep - .006); k.lathe([(0, -deep), (r, -deep), (r, -.036), (r - .002, -.028)], mat, n=24, cap=False, back=False); k.lathe([(r - .015, -.006), (r - .015, -e), (0, -e)], "dark", n=24, cap=False, back=False, frost=0)
            k.lathe([(r - .016, -.002), (r * 1.60, -.002), (r * 1.62, -.006), (r * 1.62, -.026), (r - .004, -.036), (r - .016, -.008)], "trim", n=32, closed=True)
            for i in range(8): a = (i + .5) * tau / 8; o = Vector((math.cos(a), math.sin(a), 0)) * r * 1.35; k.bolt(o - Z * .028, (0, 0, -1), .0124); k.add([o + way(j * 45) * .0135 - Z * .0004 for j in range(8)], [list(range(8))], "dark", tone=.5, back=False, frost=0)
        k.box((.045, .012, .086), "paint", at=(0, .034, H + r * 1.62 - .03), bevel=0)
        with k.place((0, .050 * sign, H + r * 1.62 + .030 + .055 * sign), rot=Matrix.Rotation(math.radians(52), 3, "X")): k.box((.13 * sign, .14 * sign, .010), "paint", at=(0, 0, -.010), bevel=0, frost=.3); k.arrow((0, 0, 0), flow, .11 * sign)
        if leg: k.box((.05, .05, H - r - .045), "paint", at=(0, leg, .045), bevel=.005); k.foot((0, leg, 0), .13); k.box((.16, .07, .03), "paint", at=(0, leg, H - r - .022), bevel=.006)
        k.port("pipe", name, (0, 0, H), "-y", way=flow)

def clip(k, C, R, p, r, z):
    """Holds an upright pipe to the shell: a band round it on an arm that stands on edge, the thicker the pipe the stronger."""
    p = Vector((p[0], p[1], z)); d = Vector((p.x - C.x, p.y - C.y, 0)); L = d.length; d.normalize(); s = d.cross(Z); h, t = .014 + r * .12, .007 + r * .05; k.lathe([(r - .002, -h), (r + t, -h), (r + t, h), (r - .002, h)], "cast_iron", at=p, n=12 if r < .1 else 16, closed=True)
    k.bar(C + d * (R - .008) + Z * z, C + d * (L - r - .004) + Z * z, .030 + r * .4, .008 + r * .08, "cast_iron", up=s, edge=0); w, h = .060 + r * .32, .050 + r * .75; k.box((w, .016, h), "cast_iron", at=C + d * (R + .006) + Z * (z - h / 2), rot=Matrix((s, d, Z)).transposed(), bevel=0)
    if r > .1: [k.bolt(C + d * (R + .013) + s * e * w * .32 + Z * (z + q * h * .34), d, .0124) for e in (-1, 1) for q in (-1, 1)]

def drain(k, C, R, z1, over, cock, off, grate, z, long, r=.045):
    """What is too much runs down outside into a gully let into the floor, the cock empties the rest there. over, cock: their directions on the shell; off: how far before it the pipe runs; grate: direction, distance, size; z, long: the cock's height and length."""
    a, far, w, l = grate
    with k.place(C + way(a) * far, a - 90): k.box((w, l, .026), "cast_iron", bevel=.009); k.box((w - .07, l - .07, .003), "dark", at=(0, 0, .0255), bevel=0, frost=0); n = round((w - .07) / .045); [k.box((.014, l - .05, .012), "steel", at=((w - .07) * ((i + .5) / n - .5), 0, .025), bevel=0) for i in range(n)]
    d = way(over); q = C + d * (R + off); a = C + d * (R - .02) + Z * z1; k.pipe([a, (q.x, q.y, z1), (q.x, q.y, .072)], r, "paint", n=11, bend=.10, heat=.05); pad(k, C, R, a, d, r, r + .055, 6, 16); k.lathe([(r - .002, 0), (r + .012, 0), (r + .012, .030), (r - .002, .036)], "cast_iron", at=(q.x, q.y, .070), n=14, closed=True)
    m = max(2, round((z1 - .5) / 1.0)); [clip(k, C, R, q, r, .55 + (z1 - .80) * i / (m - 1)) for i in range(m)]
    d = way(cock); a = C + d * R + Z * z; e = long - .07; k.rod(a - d * .02, a + d * .020, .040, "brass", n=12, bevel=0); k.rod(a, a + d * (long - .03), .017, "brass", n=10, bevel=0); k.lathe([(0, -.034), (.024, -.026), (.030, 0), (.024, .026), (.014, .034), (.014, .052), (0, .052)], "brass", at=a + d * e, n=10, cap=False); k.pipe([a + d * (long - .04), a + d * long, a + d * long - Z * .085], .016, "brass", n=8, bend=.03); s = Z.cross(d); k.lever(a + d * e + Z * .044, a + d * e + Z * .050 - s * .11, .008, "brass")          # its lever turns away from the pipe

def plate(k, C, R, a, z):
    """The maker's plate on a block that takes up the round of the shell."""
    d = way(a)
    with k.face(C + d * R + Z * z, d, Z): k.box((.27, .155, .034), "paint", at=(0, 0, -.010), bevel=.004); k.nameplate((0, 0, .024), Z)

def sleeper(k, a, b, wide, high):
    """The kit's balk with other ends: growth rings that run out at the edges, as in a timber sawn from one side of a trunk. Closed ones in the middle read as a stamped mark."""
    a, b = Vector(a), Vector(b); L = (b - a).length; d = (b - a) / L; w, h = wide / 2 - .006, high / 2 - .006; r = k.dice("sleeper", a, b).uniform; ink = dict(soot=1, tone=0, back=False)
    with k.place(a, rot=Matrix((d, Z.cross(d), Z)).transposed()):
        k.box((L, wide, high), "timber", at=(L / 2, 0, -high / 2), bevel=.006)
        for x, e in ((-.0018, -1), (L + .0018, 1)):
            c = Vector((x, r(-.8, .8) * w, -h * r(1.05, 1.5))); at = lambda R, t: c + Vector((0, math.cos(t), math.sin(t))) * R; inside = lambda p: abs(p.y) < w and abs(p.z) < h
            for i in range(4):
                R = -c.z - h + 2 * h * (i + r(.55, .85)) / 3.7; run = []
                for t in [j * math.pi / 48 for j in range(50)]:
                    if inside(at(R, t)): run.append(t); continue
                    if len(run) > 4: m = max(2, round((run[-1] - run[0]) / .42)); T = [run[0] + (run[-1] - run[0]) * j / m for j in range(m + 1)]; k.add([at(R + q, t) for t in T for q in (-.0022, .0022)], [[2 * j, 2 * j + 1, 2 * j + 3, 2 * j + 2][::e] for j in range(m)], "timber", **ink)
                    run = []
            t = r(1.2, 1.9); q = [at(-c.z - h * .7, t), at(-c.z + h * .1, t + .018), at(-c.z + h * .75, t + .03), at(-c.z + h * .1, t - .018)]; k.add(q, [[3, 2, 1, 0][::e]], "timber", **ink)          # a crack from the heart outwards
        for e in (-1, 1):
            for z in (-.3, .35): u, g = r(.05, .3) * L, r(.3, .5) * L; z = (z + r(-.2, .2)) * h; q = [(u, z), (u + g * .4, z - .004), (u + g, z + .003), (u + g * .4, z + .004)]; k.add([(b, e * (wide / 2 + .0018), c) for b, c in q], [[0, 1, 2, 3][::-e]], "timber", **ink)

def small(k):
    rivet(k, (.84, 1.16)); C, R, z0, z1 = Vector((1, 1.02, 0)), .80, .19, 2.58
    # 1. sleepers, shell, roof
    for x, h in ((-.60, .58), (-.20, .84), (.20, .84), (.60, .58)): sleeper(k, (1 + x, C.y - h, .08), (1 + x, C.y + min(h, .55 if x > .5 else 9), .08), .20, .161)
    shell(k, C, R, z0, z1, 3, 2, 20, .16); top = roof(k, C, R, z1 + .030, .11, 6, 30); vent(k, C + Z * top(0))
    # 2. the way in: up the back, over the edge, down through the roof
    pipe_end(k, "+y", 1, "in", "in"); P, r = Vector((.5, 1.813, 0)), .075; bend(k, (.5, 1.950, H), -Y, Z, .137, .125, r); d = (P - C).normalized(); B = C + d * .50; k.box((.05, .05, .40), "paint", at=(.5, 1.845, .045), bevel=0); k.foot((.5, 1.845, 0), .13)
    tube(k, [P + Z * .63, P + Z * 2.86, B + Z * 2.86, B + Z * (top(.5) - .02)], r, "paint", .14, 14, 6); k.flange(P + Z * .655, Z, r, "cast_iron", 4); k.flange(B + Z * (top(.5) + .022), Z, r, "cast_iron", 4); [clip(k, C, R, P, r, z) for z in (1.25, 2.05)]
    # 3. the way out: nozzle, gate valve
    pipe_end(k, "-y", 1, "out", "out"); r = .08; k.rod((1.5, .29, H), (1.5, .50, H), r, "cast_iron", n=16, bevel=0, **WARM); pad(k, C, R, (1.5, .3, H), -Y, r, r + .075, 10, 20)
    k.valve((1.5, .176, H), Y, r, length=.25, name="out_valve"); k.box((.05, .05, .345), "paint", at=(1.5, .176, .045), bevel=0); k.foot((1.5, .176, 0), .13); k.hand("valve", (1.5, .10, .92))
    # 4. manhole, board, ladder, hatch, drain, plate
    manhole(k, C, R, 227.5, .61, .19, 1); k.hand("manhole", (.32, .34, .61))
    gauge(k, 1, .112, 2.79, .46, 1.80, 4, .40, .33, 2.42, .54, lambda y: top(abs(y - C.y)), (.34, .53), .235)
    with k.place((.042, C.y, 0), 90): ladder(k, 2.60, .158, .36, (.40, 1.35, 2.30)); [k.rod((-.18, 0, .28 + i * .28), (.18, 0, .28 + i * .28), .013, "steel", n=6, bevel=0) for i in range(9)]
    for e in (-1, 1): y = C.y + e * .18; k.pipe([(.042, y, 2.50), (.042, y, 2.92), (.36, y, 2.92), (.36, y, top(.66) - .01)], .016, "paint", n=7, bend=.12); k.rod((.36, y, top(.66) - .01), (.36, y, top(.66) + .010), .034, "paint", n=10, bevel=0); k.box((.05, .09, .012), "cast_iron", at=(.045, y, 0), bevel=0)
    hatch(k, (.60, C.y - .02, top(.40)), 90, .15); drain(k, C, R, 2.43, 59, 44, .11, (51.5, .98, .34, .26), .25, .145); plate(k, C, R, 241, 1.42)
    k.collide((0, 0, 0), (2, 2, 1.9)); k.collide((.02, .08, 1.9), (1.85, 1.92, 2.94))

def ladder(k, high, off, wide, stays):
    """Two rails and rungs from the floor up, in a space whose y looks away from the tank; off: how far the shell is behind it."""
    for e in (-1, 1): k.bar((e * wide / 2, 0, .008), (e * wide / 2, 0, high), .055, .014, "paint", up=Y); k.box((.10, .08, .014), "cast_iron", at=(e * wide / 2, 0, 0), bevel=0); [k.box((.030, off + .03, .044), "paint", at=(e * wide / 2, -(off + .03) / 2, z), bevel=0) for z in stays]

def cage(k, C, R, a, deck, off, wide=.40, r=.34):
    """A ladder with hoops round whoever climbs it, from the floor to a man's height above the platform."""
    d = way(a); high = deck + 1.05
    with k.place(C + d * (R + off), rot=Matrix((d.cross(Z), d, Z)).transposed()):
        ladder(k, high, off, wide, (.50, 1.45, 2.40, deck - .32)); [k.rod((-wide / 2, 0, .28 + i * .28), (wide / 2, 0, .28 + i * .28), .013, "steel", n=6, bevel=0) for i in range(int((deck - .10) / .28))]
        n = 5; q = math.radians(24); yc = .14
        for i in range(n):
            z = 2.20 + (high - 2.25) * i / (n - 1); k.lathe([(r, z - .025), (r + .010, z - .025), (r + .010, z + .025), (r, z + .025)], "paint", at=(0, yc, 0), n=14, a0=-q, a1=math.pi + q, closed=True)
            for e in (-1, 1): k.bar((e * (wide / 2 - .010), .004, z), (e * (r + .005) * math.cos(q), yc - (r + .005) * math.sin(q), z), .048, .010, "paint", up=Y, edge=0)
        for b in (0, 45, 90, 135, 180): o = way(b); p = Vector((0, yc, 0)) + o * (r - .003); k.bar(p + Z * 2.17, p + Z * (high - .02), .034, .008, "paint", up=o, edge=0)

def platform(k, C, R, a0, a1, r0, r1, z, gate):
    """A floor of plates on the roof's edge: it lies on the cone inside and on brackets outside; its railing leaves a gap where the ladder comes up. gate: from where to where, in degrees."""
    rad = math.radians; n = round((a1 - a0) / 8); s = (a1 - a0) / n; o = (C.x, C.y, 0); at = lambda r, a, h: C + way(a) * r + Z * h
    arc = lambda line, mat, u, v, m: k.lathe(line, mat, at=o, n=m, a0=rad(u), a1=rad(v), closed=True)
    for i in range(n): arc([(r0 + .010, z - .022), (r1 - .004, z - .022), (r1 - .004, z), (r0 + .010, z)], "steel", a0 + i * s + .13, a0 + (i + 1) * s - .13, 2)
    arc([(r0, z - .10), (r0 + .014, z - .10), (r0 + .014, z - .006), (r0, z - .006)], "paint", a0, a1, n); arc([(r1 - .008, z - .11), (r1 + .008, z - .11), (r1 + .008, z - .004), (r1 - .008, z - .004)], "paint", a0, a1, n * 2)
    for a in (a0, a1): k.beam(at(r0, a, z - .055), at(r1, a, z - .055), .09, "O", "paint", wide=.030, edge=0)
    m = 5
    for i in range(m):                                                                                                               # joists, held up by brackets on the shell
        a = a0 + 3 + (a1 - a0 - 6) * i / (m - 1); k.beam(at(r0 + .01, a, z - .060), at(r1 - .005, a, z - .060), .070, "O", "paint", wide=.05, edge=0)
        k.bar(at(R + .005, a, z - .62), at(r1 - .03, a, z - .09), .05, .014, "paint", up=way(a + 90), edge=0); k.box((.09, .016, .16), "paint", at=at(R + .012, a, z - .68), rot=Matrix((way(a).cross(Z), way(a), Z)).transposed(), bevel=0); [k.rivet(at(R + .020, a, z - .68 + h) + way(a + 90) * e * .03, way(a), .011) for e in (-1, 1) for h in (.03, .13)]
    # railing: posts, two rails and a board for the feet, from the ladder round to the inner edge at both ends
    for u, v, end in ((a0, gate[0], a0), (gate[1], a1, a1)):
        r = r1 - .030; m = max(2, round((v - u) / 6)); line = [at(r, u + (v - u) * i / m, 0) for i in range(m + 1)]; tip = at(r0 + .03, end, 0); line = [tip] + line if end == u else line + [tip]
        k.pipe([p + Z * (z + 1.05) for p in line], .021, "paint", n=8, bend=.05); k.pipe([p + Z * (z + .55) for p in line], .015, "paint", n=6, bend=.05); arc([(r + .016, z - .002), (r + .025, z - .002), (r + .025, z + .10), (r + .016, z + .10)], "paint", u, v, m)
        for p in [tip, at(r, end, 0), at(r, (u + v) / 2, 0), at(r, u + v - end, 0)]: k.rod(p + Z * (z - .004), p + Z * (z + 1.05), .019, "paint", n=8, bevel=0); k.rod(p + Z * (z - .008), p + Z * (z + .012), .038, "paint", n=8, bevel=0)

def large(k):
    rivet(k); C, R, z0, z1 = Vector((2, 2, 0)), 1.66, .310, 3.250; deck = 3.47
    # 1. ring of dressed stone with a bed of concrete, shell, roof
    k.brick_round((2, 2, 0), [(1.81, 0), (1.81, .255)], .24, .24, .42, "stone"); k.lathe([(0, .05), (1.775, .05), (1.775, .245), (1.755, .282), (0, .282)], "concrete", at=(2, 2, 0), n=44, cap=False)
    shell(k, C, R, z0, z1, 4, 4, 245, .15); top = roof(k, C, R, z1 + .030, .20, 8, 33); vent(k, C + Z * top(0), .09)
    # 2. the way in: up the back, over the edge, down through the roof
    pipe_end(k, "+y", 3, "in", "in", deep=.44, mat="paint", leg=.15, sign=1.3); r = .125; d = Vector((-1.5, 1.166, 0)).normalized(); P = C + d * 1.90; B = C + d * 1.20; h = 3.68
    q = 3.56 - P.y; bend(k, (.5, 3.56, H), -Y, Z, q, .132, .132, n=18, m=9); tube(k, [P + Z * (H + q), P + Z * h, B + Z * h, B + Z * (top(1.2) - .02)], r, "paint", .24, 18, 8); [k.flange(P + Z * z, Z, r, "cast_iron") for z in (H + q, 2.70)]; k.flange((.5, 3.56, H), Y, r, "cast_iron"); k.flange(B + Z * (top(1.2) + .025), Z, r, "cast_iron"); [clip(k, C, R, P, r, z) for z in (1.35, 2.25)]
    k.box((.11, .12, .44), "cast_iron", at=(.5, 3.33, .040), bevel=.008, taper=.75); k.foot((.5, 3.33, 0), .20)                          # the bend stands on a foot that is cast on it
    # 3. the way out: nozzle, bend, gate valve
    pipe_end(k, "-y", 3, "out", "out", deep=.232, mat="paint", sign=1.3); r = .105; e = way(-40); k.pipe([(3.5, .60, H), (3.5, .741, H), C + e * (R - .03) + Z * H], r, "cast_iron", n=16, bend=.10, **WARM); a = C + e * (R + .10) + Z * H; k.flange(a, e, r, "cast_iron"); pad(k, C, R, a, e, r, r + .085, 12, 22)
    k.valve((3.5, .435, H), Y, r, length=.41, name="out_valve"); k.box((.07, .07, .31), "paint", at=(3.5, .435, .045), bevel=.005); k.foot((3.5, .435, 0), .17); k.hand("valve", (3.5, .25, 1.04))
    # 4. manhole, board, ladder and platform, hatch, drain, plate
    manhole(k, C, R, 294.5, .665, .24, 1); k.hand("manhole", (2.75, .25, .67))
    gauge(k, 2, .225, 3.64, .62, 2.28, 5, .58, .42, 3.08, .95, lambda y: top(abs(y - C.y)), (.52, .80), .36, .085)
    cage(k, C, R, 225, deck, .20); platform(k, C, R, 187, 262, 1.02, 1.80, deck, (217.5, 232.5)); hatch(k, C + way(235.5) * .68 + Z * top(.68), 55.5, .22)
    drain(k, C, R, 3.06, 52, 46, .285, (49, 2.03, .46, .34), .45, .34, .055); plate(k, C, R, 246, 1.42)
    k.collide((0, 0, 0), (4, 4, 1.9)); k.collide((.3, .2, 1.9), (3.7, 3.75, 3.5)); k.collide((.05, .05, 1.9), (1.1, 1.1, 4.5)); k.collide((.2, .2, 3.4), (2.1, 2.2, 4.5))

PIECES = {"tank_small": dict(cells=(2, 2, 3), build=small, triangles=17000), "tank_large": dict(cells=(4, 4, 4), build=large, triangles=28000)}
