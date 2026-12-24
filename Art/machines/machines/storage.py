"""Where things wait: crate, 1 x 1 x 1 m, filled by hand, and bin, 2 x 2 x 2 m, between two belts; its lift reaches 2.95 with the insulator on top.
crate: a stout box of planks in corner irons on two runners. A barrow goes in between the runners, two people lift it by the rope handles.
  The planks of its front stand apart: ore shows in the gaps up to where the heap ends.
bin: a works ore bin of about 1910. The lift throws things into a chute over the rim; the floor and two walls slope to one gate, the front is upright, so the load runs out by itself,
  over the sill and a short apron onto the rollers. A handwheel turns a pinion in two bearings and lifts the gate by its rack; the gate runs in two cast guides.
  Planks take the wear, angle iron takes the load: a ring under the walls, four legs, ties and braces; a tie rod keeps the long walls together. The chute is bolted to the head of the lift, two struts carry its middle.
  The barred slot over the gate shows from far how full it is: a cross bar for each quarter, and above the ore one looks into the bin. The ladder is for looking in.
  The switch of the lift's motor hangs on the lift, the wire comes in on top of it; what falls past the buckets is raked out by the small door at its foot.
Every part of the kind `level` is contents and gets the same number from the game; the crate has four: the heap, and three strips of its side that close up under it.
  gate, gate_wheel and gate_ore (what runs out under it) get one number too: 1 while it works, 16 cm of the opening's 32; gate_ore stays at 0 when the bin is empty."""
FAMILY = "hold"
import math, random
import bmesh
from mathutils import Euler, Matrix, Vector
from mathutils.bvhtree import BVHTree
from kit import motion
from kit.shared import onto

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))

def crack(k, p, q, wide, out):
    """A thin dark crack in a timber from p to q, widest two fifths along, on the face that looks to `out`: 2 triangles."""
    p, q, out = Vector(p), Vector(q), Vector(out); s = (q - p).cross(out).normalized() * wide / 2; m = p.lerp(q, .4); k.add([v + out * .0018 for v in (p, m + s, q, m - s)], [[0, 1, 2, 3]], "timber", soot=1, tone=0, back=False)

def nail(k, at, u, v, r=.0075, n=6):
    """The flat head of a nail, u and v along the face it sits in. n=4: a square one, as cut nails have."""
    at = Vector(at) + u.cross(v) * .0022; k.add([at + (u * math.cos((i + .5) * math.tau / n) + v * math.sin((i + .5) * math.tau / n)) * r for i in range(n)], [list(range(n))], "steel", soot=.45, tone=.3, back=False)

def planks(k, a, b, c, d, rows=1, thick=.045, gap=0, cracks=None, nails=(), **q):
    """Planks one above the other, each of its own shade, with cracks along the grain. a, b, c, d: corners of the wall's inner face as seen from outside, from the lower left one round to the upper left. gap: how far apart they lie.
    cracks: how many in each, else about two a metre. nails: how far from the left end (from the right one if negative) a pair of them goes through each plank."""
    a, b, c, d = (Vector(p) for p in (a, b, c, d)); u = (b - a).normalized(); n = u.cross(d - a).normalized(); v = n.cross(u); e = gap / (d - a).dot(v)
    for i in range(rows):
        s, t = i * (1 + e) / rows, (i + 1) * (1 + e) / rows - e; p = (a.lerp(d, s), b.lerp(c, s), b.lerp(c, t), a.lerp(d, t)); r = k.dice("plank", p[0], p[2]).uniform
        k.casting([((w - a).dot(u), (w - a).dot(v)) for w in p], a, a + n * thick, "timber", up=v, edge=.010, tone=r(.05, .95), soot=r(0, .38), **q); m = max(1, round((b - a).length * 2.2)) if cracks is None else cracks
        for j in range(m):
            left, right = ((p[g] - a).dot(u) for g in (0, 1)); far, high = right - left, (p[3] - p[0]).dot(v); g = min(r(.16, .42), far * .7); x = left + .03 + (far - g - .06) * min(1, max(0, (j + r(0, 1)) / m)); y = high * (.16 + .68 * ((j * .37 + r(0, .5)) % 1)); base = p[0] - u * left + n * thick
            crack(k, base + u * x + v * y, base + u * (x + g) + v * (y + r(-.007, .007)), r(.0035, .0065), n)
        for x in nails: w = (p[0] if x >= 0 else p[1]) + u * x + n * thick; [nail(k, w + v * (p[3] - p[0]).dot(v) * h + u * r(-.004, .004), u, v) for h in (.27, .73)]

def angle(k, a, b, h, g, long=.10, wide=None, **q):
    """An angle iron. Its outer edge runs from a to b and looks out along h and g; its legs reach back from there, `long` against h and `wide` against g."""
    a, b, h, g = (Vector(p) for p in (a, b, h, g)); w = wide or long; c = h * long / 2 + g * w / 2; first = h.cross(b - a).dot(g) > 0
    k.beam(a - c, b - c, long if first else w, "L", "paint", wide=w if first else long, up=-h if first else -g, **q)

def crust(k, x0, x1, y, z0, z1, grid=(8, 1)):
    """The side of a heap as it presses into a row of gaps: a wall of single stones that looks to the front."""
    k.rubble(lambda u, v, h: (x0 + (x1 - x0) * u, y + .054 - (h if h < .030 else .080 - .050 * math.exp((.030 - h) / .07)), z0 + (z1 - z0) * v), lambda u, v: .030, grid, (.04, .05), 0, "ore", .007, heat=.1, broken=True)

def along(t, *line):
    """Straight lines through the points (t, value), level beyond the last ones."""
    for (a, p), (b, q) in zip(line, line[1:]):
        if t <= b: return p + (q - p) * max(0, (t - a) / (b - a))
    return line[-1][1]

def ore(k, plan, top, grid, foot=.06, rough=.018, big=(0, .1, .12)):
    """A bed of broken ore. plan(u, v): the places it covers, u and v from 0 to 1; top(x, y): how high it lies there; foot(x, y): where its sides end, or how far below the top. big: how many larger stones lie on it, and their size."""
    low = foot if callable(foot) else lambda x, y: top(x, y) - foot
    def spot(u, v, h): x, y = plan(u, v); return x, y, low(x, y) + h
    def rise(u, v): x, y = plan(u, v); return top(x, y) - low(x, y)
    k.rubble(spot, rise, grid, big[1:], big[0], "ore", rough, heat=.1, broken=True)

def crate(k):
    x0, x1, y0, y1, T, top = .07, .93, .05, .95, .035, .985; a0, a1, b0, b1 = x0 + T, x1 - T, y0 + T, y1 - T; low, high = .16, .865          # planks outside and inside; contents along the walls, empty and full
    # 1. runners with sledge noses, boards across them, walls
    for y in (.110, .890): k.casting([(.12, 0), (.88, 0), (.94, .06), (.94, .112), (.06, .112), (.06, .06)], (0, y + .055, 0), (0, y - .055, 0), "timber", up=Z)
    for i in range(4): k.box((.195, .83, .025), "timber", at=(.5 + (i - 1.5) * .1975, .5, .111), bevel=0)
    planks(k, (x0, b0, .100), (x1, b0, .100), (x1, b0, top), (x0, b0, top), 5, T, .05, cracks=1); planks(k, (x1, b1, .111), (x0, b1, .111), (x0, b1, top), (x1, b1, top), 5, T, cracks=1)
    planks(k, (a0, b1, .111), (a0, b0, .111), (a0, b0, top), (a0, b1, top), 5, T, cracks=1); planks(k, (a1, b0, .111), (a1, b1, .111), (a1, b1, top), (a1, b0, top), 5, T, cracks=1)
    r = k.dice("runners").uniform
    for y in (.110, .890):
        for s, x in ((-1, .06), (1, .94)): c = Vector((x, y + r(-.02, .02), .088)); crack(k, c, c + Vector((0, r(.022, .034), r(-.012, .012))), .007, X * s); crack(k, c, c + Vector((0, -r(.016, .030), r(-.014, .014))), .006, X * s)      # the ends have split from the heart
        s = -1 if y < .5 else 1; crack(k, (r(.16, .24), y + s * .055, r(.05, .07)), (r(.60, .78), y + s * .055, r(.05, .07)), .006, Y * s)
    # 2. iron: corners, a band on the rim
    for sx, x in ((-1, x0), (1, x1)):
        for sy, y in ((-1, y0), (1, y1)):
            angle(k, (x + sx * .008, y + sy * .008, .10), (x + sx * .008, y + sy * .008, top), X * sx, Y * sy, .09)
            for z in (.18, .91): k.rivet((x - sx * .045, y + sy * .008, z), Y * sy, .013, "steel"); k.rivet((x + sx * .008, y - sy * .045, z), X * sx, .013, "steel")
            for z in (.375, .550, .725): nail(k, (x - sx * .045, y + sy * .008, z), X * -sy, Z, .010, 4); nail(k, (x + sx * .008, y - sy * .045, z), Y * sx, Z, .010, 4)
    for y in (y0 + T / 2, y1 - T / 2): k.bar((x0 - .006, y, top + .003), (x1 + .006, y, top + .003), T + .012, .008, "paint", up=Z)
    for x in (x0 + T / 2, x1 - T / 2): k.bar((x, b0 + .004, top + .003), (x, b1 - .004, top + .003), T + .012, .008, "paint", up=Z)
    # 3. rope handles, each through a cleat with a knot at both ends
    for s, x in ((-1, x0), (1, x1)):
        k.box((.046, .42, .075), "timber", at=(x + s * .021, .5, .70), bevel=.010); r = x + s * .024
        k.pipe([(r, .37, .78), (r, .37, .68), (r + s * .006, .385, .625), (r + s * .010, .425, .580), (r + s * .011, .47, .561), (r + s * .011, .53, .561), (r + s * .010, .575, .580), (r + s * .006, .615, .625), (r, .63, .68), (r, .63, .78)], .013, "rope", n=5, bend=0)
        for y in (.37, .63): k.lathe([(0, 0), (.022, .008), (.022, .022), (0, .032)], "rope", at=(r, y, .770), n=8, cap=False)
    # 4. contents: a heap; behind the gaps its side in four strips, one under the other, that close up like a telescope as it sinks and end inside the runner
    for i in range(4):
        go = (high - low) * (1 - i / 4); z = low + go
        with k.moves(f"contents_{i + 1}" if i else "contents", (.5, .5, z), Z, motion.level(round(go, 4))):
            if not i: ore(k, lambda u, v: (a0 + (a1 - a0) * u, b0 + (b1 - b0) * v), lambda x, y: z + .035 * (1 - max(abs(x - .5) / .395, abs(y - .5) / .415) ** 1.7), (7, 7), lambda x, y: z - .022, .016, (2, .11, .13))
            crust(k, x0 + .006, x1 - .006, y0 + .053 + .0015 * i, z - .148, z + .004)
    k.nameplate((.5, y0, .910), wide=.20); k.hand("open top", (.5, .05, .985)); k.collide((.02, .03, 0), (.98, .97, 1))

def bin_(k):
    x0, x1, y0, y1, T = .30, 1.95, .25, 1.27, .045; a0, a1, b0, b1 = x0 + T, x1 - T, y0 + T, y1 - T                                       # planks outside and inside
    sill, turn, rim = .58, 1.26, 1.988; g0, g1, gy = 1.28, 1.72, b0 + .05; low, high = 1.235, 1.835                                       # where the gate's opening begins, the slopes end, the walls end; foot of the slopes; contents
    def side(z, s):
        """Where the outside of the left (-1) or right (1) slope comes to the front wall at height z: the wall is cut to a V there."""
        g, a = (g0, a0) if s < 0 else (g1, a1); d, h = a - g, turn - sill; L = math.hypot(d, h); x = g + s * h / L * T + (z - sill + s * d / L * T) * d / h; return max(x0, x) if s < 0 else min(x1, x)
    # 1. planks: the front with the gate's opening and the slot, three upright walls, three slopes with an iron on each hip
    cuts = [.544 + (turn - .544) * i / 4 for i in range(4)] + [turn + (rim - turn) * i / 4 for i in range(5)]
    for i, (p, q) in enumerate(zip(cuts, cuts[1:])):
        l, m, r, s = side(p, -1), side(q, -1), side(p, 1), side(q, 1)
        for e in ([(l, 1.30, 1.30, m), (1.70, r, s, 1.70)] if i < 2 else [(l, r, s, m)] if i < 4 else [(l, 1.41, 1.41, m), (1.59, r, s, 1.59)]): planks(k, (e[0], b0, p), (e[1], b0, p), (e[2], b0, q), (e[3], b0, q), nails=[x - e[0] for x in ((l + .07, 1.215, 1.785) if i < 4 else (.430, 1.355, 1.645, 1.820)) if e[0] + .03 < x < e[1] - .03])
    planks(k, (a0, b1, turn), (a0, b0, turn), (a0, b0, rim), (a0, b1, rim), 4, nails=(.085, -.085)); planks(k, (x1, b1, turn), (x0, b1, turn), (x0, b1, rim), (x1, b1, rim), 4, nails=(.130, -.130)); planks(k, (a1, b0, turn), (a1, b1, turn), (a1, b1, rim), (a1, b0, rim), 4, nails=(.085, -.085))
    planks(k, (g0, gy, sill), (g0, b0, sill), (a0, b0, turn), (a0, b1, turn), 6, cracks=1); planks(k, (g1, gy, sill), (g0, gy, sill), (a0, b1, turn), (a1, b1, turn), 6, cracks=2); planks(k, (g1, b0, sill), (g1, gy, sill), (a1, b1, turn), (a1, b0, turn), 4, cracks=1)
    nl, nb, nr = Vector((sill - turn, 0, a0 - g0)).normalized(), Vector((0, turn - sill, gy - b1)).normalized(), Vector((turn - sill, 0, g1 - a1)).normalized()
    for g, a, n in ((g0, a0, nl), (g1, a1, nr)): o = (n + nb) * (T / 2 + .004); k.bar(Vector((g, gy, sill)) + o, Vector((a, b1, turn)) + o, .10, .012, "paint", up=n + nb)
    for x, w in ((.875 + .0025, 1.065), (1.7475, .315)): k.box((w, .008, rim - turn), "steel", at=(x, b0 + .004, turn), bevel=0)
    k.box((a1 - a0, .008, rim - turn), "steel", at=((a0 + a1) / 2, b1 - .004, turn), bevel=0); [k.box((.008, b1 - b0, rim - turn), "steel", at=(x, (b0 + b1) / 2, turn), bevel=0) for x in (a0 + .004, a1 - .004)]
    # 2. frame: legs, the ring under the walls, the rim, ties, braces, uprights
    for sx, x in ((-1, x0), (1, x1)):
        for sy, y in ((-1, y0), (1, y1)): angle(k, (x + sx * .009, y + sy * .009, .045), (x + sx * .009, y + sy * .009, 1.93), X * sx, Y * sy, .10); k.foot((x - sx * .041, y - sy * .041, 0), .14)
        angle(k, (x + sx * .019, y0 - .007, turn - .0015), (x + sx * .019, y1 + .007, turn - .0015), X * sx, Z, .066, .10); angle(k, (x + sx * .007, y0 + .0005, 1.994), (x + sx * .007, y1 - .0005, 1.994), X * sx, Z, .062, .066)
        angle(k, (x, y0 + .02, .375), (x, y1 - .056, .375), X * sx, Z, .05)
    angle(k, (x0 - .017, y1 + .019, turn - .0035), (x1 + .017, y1 + .019, turn - .0035), Y, Z, .066, .10); k.bar((x0 - .019, y0 - .014, 1.2095), (x1 + .019, y0 - .014, 1.2095), .10, .010, "paint", up=-Y); angle(k, (x0 + .012, y1, .375), (x1 - .012, y1, .375), Y, Z, .05)
    for sy, y in ((-1, y0), (1, y1)): angle(k, (x0 - .009, y + sy * .007, 1.996), (x1 + .009, y + sy * .007, 1.996), Y * sy, Z, .066, .07)
    def brace(a, b, n, out=False):
        """A flat iron between two points on the outside of the planks, bolted at both ends behind a leg (or, out, before it)."""
        a, b = Vector(a), Vector(b); d = (b - a).normalized() * .026; o = n * (.0135 if out else -.005); k.bar(a + o, b + o, .045, .010, "paint", up=n); [k.rivet(p + n * (.0185 if out else .009), n, .014, "steel") for p in (a + d, b - d)]
    brace((x0, y0 + .045, .43), (x0, y1 - .045, 1.12), -X); brace((x1, y1 - .045, .43), (x1, y0 + .045, 1.12), X); brace((x1, y0 + .045, .43), (x1, y1 - .045, 1.12), X, True); k.rod((x1 - .001, .76, .775), (x1 + .010, .76, .775), .022, "paint", n=10, bevel=0); k.rivet((x1 + .0185, .76, .775), X, .014, "steel")
    brace((x0 + .05, y1, .43), (1.07, y1, 1.137), Y); brace((x1 - .05, y1, .43), (1.18, y1, 1.137), Y); k.box((.26, .0105, .15), "paint", at=(1.125, y1 + .004, 1.09), bevel=.003); [k.rivet((x, y1 + .019, 1.207), Y, .014, "steel") for x in (1.05, 1.20)]; [k.rivet((x, y0 - .019, z), -Y, .014, "steel") for x in (x0 + .04, x1 - .04) for z in (1.185, 1.235)]
    k.casting([(.403, 1.162), (1.247, .548), (1.247, .634), (.522, 1.162)], (0, y0 - .0005, 0), (0, y0 - .0125, 0), up=Z, edge=.004); k.extrude([(1.695, .577), (1.767, .577), (1.857, .905), (1.857, 1.169)], (0, y0 - .0005, 0), (0, y0 - .0125, 0), "paint", up=Z, edge=0)
    k.bar((.85, y0 - .004, .89), (.85, y0 - .004, 1.93), .06, .010, "paint", up=-Y); k.bar((x1 + .004, .76, 1.255), (x1 + .004, .76, 1.93), .06, .010, "paint", up=X); [k.bar((x, y1 + .004, 1.255), (x, y1 + .004, 1.93), .06, .010, "paint", up=Y) for x in (.98, 1.45)]
    for z in (1.35, 1.53, 1.71, 1.88):
        for x in (x0 + .04, .85, x1 - .04): k.rivet((x, y0 - .009, z), -Y, .014, "steel")
        for x in (.98, 1.45, x1 - .04): k.rivet((x, y1 + .009, z), Y, .014, "steel")
        for y in (y0 + .04, .76, y1 - .04): k.rivet((x1 + .009, y, z), X, .014, "steel")
        for y in (y0 + .04, y1 - .04): k.rivet((x0 - .009, y, z), -X, .014, "steel")
    k.rod((1.15, y0 - .035, 1.962), (1.15, y1 + .035, 1.962), .012, "steel"); [k.box((.075, .012, .056), "paint", at=(1.15, y + s * .012, 1.934), bevel=.003) for s, y in ((-1, y0), (1, y1))]; [k.bolt((1.15, y + s * .018, 1.962), Y * s, .020) for s, y in ((-1, y0), (1, y1))]
    # 3. gate: guides, sill, apron; plate with its rack; pinion and handwheel on a shaft between the guide and a yoke
    gx, gz, up = 1.275, 1.06, .162; pitch = math.tau * .045 / 10
    for s, x in ((1, gx), (-1, 3 - gx)): k.beam((x, y0 - .0265, .550), (x, y0 - .0265, 1.166), .055, "U", "cast_iron", wide=.06, up=(0, s, 0))
    k.box((.68, .062, .030), "cast_iron", at=(1.5, y0 - .027, .546), bevel=.005); k.box((.40, .114, .012), "steel", at=(1.5, b0 - .002, .566), bevel=0); k.chute((1.5, .208, .573), (1.5, .128, .517), .46, .075)
    k.box((.54, .150, .040), "cast_iron", at=(1.5, .3225, .531), bevel=.005); [k.bolt((x, .3975, .551), Y, .014) for x in (1.33, 1.67)]; k.box((.40, .026, .040), "cast_iron", at=(1.5, .2405, .895), bevel=0)      # a shoe closes the foot of the slopes all round, a lintel the top of the opening
    def slid(name, way, go):
        """A part the game slides `go` metres along `way`. A kit without `shifting` can only turn it: then it follows an arc of 60 m radius, straight and level to about 1 mm."""
        if hasattr(motion, "shifting"): return k.moves(name, (1.5, .218, gz), way, motion.shifting(0, go, run=1))
        return k.moves(name, (61.5, .218, gz), Vector(way).cross(X), motion.setting(0, round(math.degrees(go / 60), 4), run=1))
    with slid("gate", Z, up):
        k.box((.466, .012, .36), "steel", at=(1.5, .218, .578), bevel=.003); [k.box((.30, .016, .030), "steel", at=(1.54, .206, z), bevel=.004) for z in (.62, .84)]
        k.box((.036, .030, .17), "steel", at=(gx + .067, .200, .76), bevel=.003); teeth = [(x, (i + .5) * pitch + e * pitch) for i in range(2, -12, -1) for x, e in ((.0088, .32), (-.0078, .14), (-.0078, -.14), (.0088, -.32))]
        k.extrude([(.04, -11.2 * pitch), (.04, 3.1 * pitch)] + teeth, (gx + .045, .1885, gz), (gx + .045, .156, gz), "cast_iron", up=Z, edge=0)
    k.box((.06, .018, .08), "cast_iron", at=(gx, .188, gz - .04), bevel=.004); k.casting([(.118, -.10), (.197, -.10), (.197, -.066), (.150, -.066), (.150, .066), (.197, .066), (.197, .10), (.118, .10)], (gx - .026, 0, gz), (gx + .026, 0, gz), "cast_iron", up=Z, edge=.005)
    k.oiler((gx, .135, gz + .098))
    with k.moves("gate_wheel", (gx, .075, gz), -Y, motion.setting(0, round(math.degrees(up / .045), 1), run=1), bearing=.05, mates=("gate",)):
        k.gear((gx, .1675, gz), -Y, .045, .020, 10); k.rod((gx, .190, gz), (gx, .09, gz), .013, "steel"); w = .0195
        k.lathe([(.15 + w * math.cos(i * math.tau / 10), w * math.sin(i * math.tau / 10)) for i in range(10)], "trim", at=(gx, .075, gz), rot=onto(-Y), n=44, closed=True); k.lathe([(0, -.0525), (.030, -.0525), (.030, .026), (.025, .031), (0, .031)], "trim", at=(gx, .075, gz), rot=onto(-Y), n=20, cap=False)      # rounder than k.wheel: one stands right before it
        for i in range(5): a = i * math.tau / 5; k.rod((gx, .075, gz), (gx + .15 * math.sin(a), .075, gz + .15 * math.cos(a)), .0110, "trim", n=8, bevel=0)
    # 4. slot: a cream frame, a cross bar for each quarter, two rods that keep the load in
    for x in (1.40, 1.60): k.box((.032, .024, .62), "trim", at=(x, y0 - .010, 1.28), bevel=.005)
    k.box((.236, .036, .036), "trim", at=(1.5, y0 - .014, 1.252), bevel=.006); k.box((.236, .028, .058), "trim", at=(1.5, y0 - .014, 1.872), bevel=.005)
    for i in (1, 2, 3): k.box((.172, .012, .016), "trim", at=(1.5, y0 + .003, low + .030 + (high - low) * i / 4 - .008), bevel=0)
    for x in (1.47, 1.53): k.rod((x, y0 + .009, 1.27), (x, y0 + .009, 1.91), .006, "steel", n=6, bevel=0)
    # 5. contents: a bed that lies highest under the chute, and the side of it behind the slot; the heap that runs out
    with k.moves("contents", (1.125, .76, high), Z, motion.level(round(high - low, 4))):
        ore(k, lambda u, v: (a0 + .003 + (a1 - a0 - .006) * u, .299 + (b1 - .302) * v), lambda x, y: high - .015 + .150 * max(0, 1 - math.hypot((x - .52) / 1.05, (y - .80) / .80)), (17, 11), .09, .022, (5, .12, .16))
        with k.face((1.5, .318, high - .600), -Y): ore(k, lambda u, v: (.30 * u - .15, (.63 + .016 * math.sin(17 * u)) * v), lambda x, y: 0, (4, 9), .05, .012)
    with slid("gate_ore", (0, -.9304, -.3665), .213), k.place((0, .1982, .0781)):                                                      # made as it lies in front of the open gate, then set back behind it: on its way it keeps under the gate's edge, to 2 cm
        r = k.dice("what runs out").uniform; floor = lambda y: along(y, (.122, .4965), (.128, .518), (.208, .574), (.210, .5785), (.36, .5785), (.40, .612)); half = lambda y: along(y, (.034, .022), (.050, .060), (.080, .110), (.120, .162), (.160, .200), (.196, .195)); mid = lambda y: along(y, (.034, 1.476), (.10, 1.488), (.16, 1.5))
        def lie(x, y):
            """How high the slope lies there, by 40 degrees; at its sides it runs out to the floor in front of the gate, and leans against the guides under it."""
            return floor(y) + max(0, along(y, (.030, .500), (.070, .535), (.120, .578), (.212, .655), (.330, .765)) - floor(y)) * (1 - along(y, (.10, 1), (.13, .80), (.196, .30), (.24, .10)) * min(1, abs(x - mid(y)) / half(y)) ** 2)
        n, us, ys = 13, [e / 5 for e in range(-5, 6)], [.034, .042, .055, .070, .090, .110, .127, .145, .165, .185, .212, .260, .330]; k.add([(x, y, max(floor(y) + .0015, lie(x, y) - r(.012, .018))) for u in us for y in ys for x in [mid(y) + u * half(y)]], [[c + n, c, c + 1, c + n + 1] for i in range(len(us) - 1) for j in range(n - 1) for c in [i * n + j]], "rust", soot=.55, tone=.1, loose=True, back=False)      # what shows between the stones
        def stone(x, y, z, s, low):
            """One broken stone: it stays above `low`, inside the cheeks and guides, and under the gate's edge."""
            V, F = k._rock(r); m = Matrix.Rotation(r(0, math.tau), 3, "Z") @ Matrix.Rotation(r(-.6, .6), 3, "X"); d = Vector((r(.85, 1.1), r(.70, .95), r(.60, .85))) * s / 2; V = [Vector((x, y, z)) + m @ Vector((v.x * d.x, v.y * d.y, v.z * d.z)) for v in V]
            if low is None: f = .4965 - min(v.z for v in V); V = [v + Z * f for v in V]
            k.add([(1.5 + max(-1, min(1, (v.x - 1.5) / w)) * w, max(.0205, v.y), min(.734 if .19 < v.y < .25 else 9, max(floor(v.y) + r(.0012, .0030), v.z))) for v in V for w in [.196 if v.y > .185 else .224]], F, "ore", soot=r(0, .35) if r(0, 1) < .66 else r(.65, .90), tone=r(0, 1), loose=True, back=False)
        got = []
        for lo, hi, many in ((.060, .078, 9), (.042, .056, 46), (.027, .038, 170), (.015, .023, 200)):                                          # the large ones first, the small ones in the gaps
            for _ in range(many * 30):
                s, y = r(lo, hi), .036 + .27 * r(0, 1) ** 1.15; x = mid(y) + r(-1, 1) * max(.01, half(y) - s * .25)
                if many and all((Vector((x, y)) - g).length > (.40 if s > .04 else .36) * (s + q) for g, q in got) and (s < .060 or y > .085): got.append((Vector((x, y)), s)); many -= 1; stone(x, y, lie(x, y) + s * .30 - .017, s, 0)
        for x, y, s in ((1.334, .088, .042), (1.368, .044, .022), (1.318, .056, .018), (1.652, .066, .046), (1.690, .100, .030), (1.690, .044, .022), (1.606, .042, .028)): stone(x, y, .55, s, None)      # these have rolled on
    # 6. ports and lift: boards lead things from the rollers into its mouth; switch, wire and conduits; the chute, bolted to its head and carried by two struts
    k.item_port("+y", 1, "in", "in", deep=.255, arrow=-1); k.item_port("-y", 1, "out", "out", deep=.28, arrow=-1, fine=True)
    with k.on("+y", 1.5):
        for s in (-1, 1): p, q = Vector((s * .398, .035, .565)), Vector((s * .156, .272, .565)); k.bar(p, q, .11, .012, "steel", up=(q - p).cross(Z))
        k.bar((-.342, .259, .425), (.342, .259, .425), .06, .012, "paint", up=Y)                                                               # the inner end of the rollers is bolted to the lift
    with k.on("+y", 1.5, into=.26):
        k.lift(2.527); z = 2.527; k.box((.12, .12, .05), "paint", at=(0, .222, z + .195), bevel=.006); k.wire_port("power", (0, .222, z + .245))
        k.pipe([(.03, .205, z + .222), (.371, .205, z + .222), (.371, .205, z + .09)], .012, "steel", n=6, bend=.05); k.pipe([(.03, .26, z + .218), (.21, .37, z + .218), (.21, .37, 1.62), (.215, .28, 1.62), (.215, .28, 1.40)], .012, "steel", n=6, bend=.05)
        k.switch_post((.193, .222, 1.25), X, post=False, wire=False, board=(.20, .28)); k.hand("switch", (.45, .222, 1.25), "+x")
        [k.box((.040, .034, .024), "steel", at=(.202, .37, h), bevel=0) for h in (1.75, 2.40)]                                                         # clips of the pipe
        for e in (-1, 1): k.box((.008, .372, .030), "paint", at=(e * .171, .222, .393), bevel=0); [k.rivet((e * .175, y, .408), X * e, .011) for y in (.075, .369)]      # the rim of the boot
        k.box((.350, .030, .045), "paint", at=(0, .434, 2.399), bevel=0)                                                                      # carries the upper end of the chute
        with k.place((0, .428, 2.472), rot=Matrix((X, (Y - Z).normalized(), (Y + Z).normalized())).transposed()):                       # the chute's own space: y down it, z square to its floor. A lid runs on from the hood, two side plates close the joint
            k.chute((0, 0, 0), (0, .611, 0), .285, .11, end=.235); k.bar((0, -.205, .112), (0, .135, .112), .31, .010, up=Z); k.bar((-.165, .122, .1215), (.165, .122, .1215), .030, .012, up=Z); [k.rivet((x, y, h), Z, .012) for y, h in ((-.186, .117), (.122, .1275)) for x in (-.12, 0, .12)]
            for e in (-1, 1): k.extrude([(-.03, -.02), (.06, -.02), (.06, .110), (-.185, .110)], (e * .148 - .0065, 0, 0), (e * .148 + .0065, 0, 0), "paint", up=Z, edge=0); [k.rivet((e * .1545, .035, h), X * e, .012) for h in (.015, .080)]
            k.beam((-.168, .36, -.028), (.168, .36, -.028), .036, "L", up=-Z, edge=0)
            ore(k, lambda u, v: ((2 * u - 1) * (.1315 - .025 * v), .03 + .575 * v), lambda x, y: .012 + .030 * (1 - (x / .14) ** 2), (4, 9), lambda x, y: -.004, .010)
    for e in (-1, 1): x = .5 + e * .148; k.beam(*[(x, 1.245, 2.0), (x, 1.0691, 2.2057)][::-e], .036, "L", up=X * -e, edge=0); k.rivet((x + e * .018, 1.0855, 2.1865), X * e, .011); k.box((.076, .062, .010), "paint", at=(x, 1.244, 1.994), bevel=.003); k.bolt((x - e * .024, 1.226, 2.004), Z, .011)      # struts from the rim to the angle under the chute
    for w, z in ((.40, 1.30), (.40, 1.95)): k.box((w, .028, .045), "paint", at=(.5, y1 + .020, z), bevel=.004)
    # 7. for people
    k.ladder((x0, .76, 0), -X, 1.97); k.nameplate((.605, y0, 1.53)); k.hand("gate", (gx, .05, gz))
    k.collide((0, 0, 0), (2, 2, 1.9)); k.collide((.28, .23, 1.9), (1.97, 1.29, 2)); k.collide((0, 1.29, 1.9), (.75, 1.75, 2.78)); k.collide((.33, .85, 2), (.68, 1.29, 2.6))

PIECES = {"crate": dict(cells=(1, 1, 1), build=crate, triangles=3000), "bin": dict(cells=(2, 2, 2), build=bin_)}
LAYOUT = [("bin", (0, 0, 0), 0), ("crate", (3, 0, 0), 0)]
