"""Freight aircraft, 28 x 24 x 9 m (span, length, height): two turbofans, high braced wing, rear ramp. The end of the game: the player builds its parts and flies out.
How the real thing works: the crew climb in by the door in front, whose inner side is a stair. The ramp at the back is one piece, as long as the opening under the tail: closed it is the body's underside, on the drives in its hinge it goes down to a slope of 10 degrees. Freight goes up it and in: hold 2.6 m wide, 2.5 m high, 9.4 m long, flat floor 1.1 m above the ground, wooden planks between steel tracks.
Each engine's fan blows air back over the wing. The wing carries: its flaps, a quarter of its depth, go down and bend the engines' wind downwards too, so it lifts at 170 km/h and needs 600 m of ice. Ailerons roll it, the rudder in the fin turns it, the elevators behind the tailplane lift or lower the nose. Dark strips along all front edges are warmed and shed the ice.
A design of its own. Engines on TOP of the wing's front edge: stones and snow from the wheels never reach them, lorries drive under the wing. The wing is straight, all its ribs up to the braces are alike, so a works with one jig can build it; the braces to the wheel fairings make it light. Its outer part rises a little, clear of snow walls beside the strip.
The nose tapers and hangs low under a band of panes: the crew must see the ground right before the wheels; the radar looks out through its cream cap. Tail: swept up behind the hold so that lorries can load; the fin runs up into a long body that carries the tailplane, above the engines' wind and out of the lorries' way.
Gear: four fat soft tyres in low fairings on the body's sides, two small ones under the nose; so the hold's floor is free of wheel wells and the tyres carry on snow.
Why this size: 8 t of freight and fuel for 1,500 km make 28 t to lift. At 170 km/h that needs 90 m2 of wing: 28 m by 3.2 m. Length: nose and cockpit 5 m, hold 9.4 m, the opening behind it 5.6 m, and as much tail as the fin needs for a lever. Real ones of 8 to 11 t: span 28 to 32 m, length 22 to 28 m, height 8.6 to 9.6 m.
Height 9 instead of 8 m: if one engine stops, the other pulls with 60 kN 3.5 m beside the middle; the fin alone must hold the nose straight at low speed, which takes 15 m2: 4.4 m high on a body whose roof is 4 m above the ground, and the tailplane above it."""
CELLS, FAMILY = (28, 24, 9), "move"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
# the body's outline at places along it: y, half its width, underside, roof, radius of its lower and its upper corners, where the opening's edge lies (half its width)
BODY = [(.06, .13, 1.60, 1.86, .13, .13, 0), (.16, .31, 1.43, 2.03, .3, .3, 0), (.40, .54, 1.255, 2.21, .5, .5, 0), (.66, .705, 1.145, 2.325, .6, .6, 0), (.95, .84, 1.06, 2.42, .7, .7, 0), (1.55, 1.07, .92, 2.58, .8, .5, 0), (2.05, 1.21, .85, 2.70, .8, .34, 0), (2.90, 1.42, .82, 3.50, .8, .9, 0), (3.62, 1.55, .79, 3.86, .75, 1.15, 0), (4.17, 1.61, .78, 4.00, .75, 1.05, 1.30), (4.93, 1.62, .78, 4.02, .75, 1.05, 1.30),
        (14.5, 1.62, .78, 4.02, .75, 1.05, 1.30), (16.3, 1.60, 1.565, 4.02, .65, 1.0, 1.30), (18.2, 1.50, 2.39, 4.02, .50, .75, 1.30), (20.1, 1.22, 3.20, 3.99, .30, .40, 1.06), (21.6, .86, 3.58, 3.96, .18, .19, 0), (23.0, .42, 3.70, 3.92, .11, .11, 0), (23.7, .13, 3.77, 3.88, .05, .05, 0)]
AT = {row[0]: i for i, row in enumerate(BODY)}
SILL = {2.05: [(1.16, 2.46), (.95, 2.60), (.66, 2.68), (.34, 2.70)]}                                     # under the windscreen, where the panes begin: spread evenly

def half(y, w, zb, zt, rb, rt, s):
    """The right half of the body's outline, from the middle of its underside (0) by the opening's edge (2), the side (6 to 9) and the round shoulder to the middle of its roof (14)."""
    rb, rt = (min(r, w * .97, (zt - zb) * .485) for r in (rb, rt)); a = math.acos(max(-1, min(1, (s - w + rb) / rb))) if w - rb < s < w else math.radians(70); lo, hi = zb + rb, zt - rt
    arc = lambda q: (w - rb + rb * math.cos(q), lo - rb * math.sin(q)); up = lambda d: (w - rt + rt * math.cos(math.radians(d)), hi + rt * math.sin(math.radians(d)))
    return [(0, zb), (w - rb, zb), arc(a), arc(a * .75), arc(a / 2), arc(a / 4), (w, lo), (w, lo + (hi - lo) * .34), (w, lo + (hi - lo) * .56), (w, hi), *SILL.get(y, [up(22.5), up(45), up(67.5), (w - rt, zt)]), (0, zt)]

def outline(row): h = half(*row); return [Vector((x, row[0], z)) for x, z in h] + [Vector((-x, row[0], z)) for x, z in h[13:0:-1]]      # 28 places; the face from place j on has its twin on the left at 27 - j

def skin(k, rings, mat, caps=(None, None), inside=False, **q):
    """A smooth skin over rings of places. mat(i, j): the stuff of the face between rings i and i + 1 at place j, None leaves it open; caps: the stuff of both ends. Its faces look outwards, or inwards."""
    n, m = len(rings[0]), len(rings); V = [Vector(p) for r in rings for p in r]; F = [(mat(i, j) if callable(mat) else mat, [i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j]) for i in range(m - 1) for j in range(n)] + [(caps[0], list(range(n))[::-1]), (caps[1], [(m - 1) * n + j for j in range(n)])]
    c = sum(V, Vector()) / len(V); size = sum((V[f[0]] - c).dot((V[a] - c).cross(V[b] - c)) for _, f in F for a, b in zip(f[1:], f[2:])); flip = (size < 0) != inside
    for i, stuff in enumerate(dict.fromkeys(s for s, _ in F if s)): k.add([] if i else V, [[v - len(V) * (i > 0) for v in (f[::-1] if flip else f)] for s, f in F if s == stuff], stuff, **{"smooth": stuff != "glass", **q})      # all stuffs share the corners made with the first one: so light runs over their borders without a hard edge

def vane(k, stations, profile, up, mat, caps=("zinc", "zinc"), **q):
    """Wing, fin, flap, brace: a skin over cuts. stations: (front edge, back edge, half its thickness); profile: (0 front to 1 back, height in half thicknesses), all round."""
    up = Vector(up); skin(k, [[Vector(a).lerp(Vector(b), x) + up * z * h for x, z in profile] for a, b, h in stations], mat, caps, **q)

WING = [(1, .62), (.74, .90), (.47, 1.0), (.24, .90), (.085, .56), (.02, .28), (0, 0), (.02, -.24), (.085, -.46), (.35, -.82), (.70, -.70), (1, -.42)]      # up to the hinge of the flaps
FLAP = [(1, .05), (.40, .75), (.10, .90), (0, .10), (.07, -.60), (.45, -.45), (1, -.05)]
TURN = [(1, .05), (.12, .97), (0, .55), (0, -.55), (.12, -.90), (1, -.05)]                                                             # aileron: its nose fills the wing's open back
EVEN = [(1, .70), (.62, 1), (.28, .97), (.07, .58), (0, 0), (.07, -.58), (.28, -.97), (.62, -1), (1, -.70)]                          # fin and tailplane, the same on both sides
SHOE = [(1, .36), (.84, .82), (.5, 1), (.16, .82), (0, .36), (0, -.36), (.16, -.82), (.5, -1), (.84, -.82), (1, -.36)]                             # what holds the ends of the braces
BACK = [(1, .06), (.12, .66), (0, 0), (.12, -.66), (1, -.06)]                                                                       # rudder, elevator
DROP = [(1, .08), (.55, .85), (.22, 1), (0, 0), (.22, -1), (.55, -.85), (1, -.08)]                                                   # braces
ICE = lambda a, b, stuff="zinc": lambda i, j: "dark" if a <= j <= b else stuff                                                       # the warmed strip along a front edge

def plan(x):
    """The wing at x from the middle: front edge y, chord, height."""
    t = max(0, abs(x) - 7.6) / 6; return 8.6 + .45 * t, 3.6 - 1.5 * t, 4.17 + .26 * t

def body(k):
    nose, pane = AT[.95], AT[2.05]; glass = {(pane, h) for h in range(9, 14)} | {(pane + 1, 9)}; hinge, end, door = AT[14.5], AT[20.1], AT[4.17]
    def stuff(i, j):
        h = min(j, 27 - j)
        if hinge <= i < end and h < 2 or i == door and 3 <= j <= 8: return None                      # the ramp's opening; the crew's door, on the left as the pilots sit
        return "trim" if i < nose else "glass" if (i, h) in glass else "paint" if h == 7 else "steel" if h < 3 and i < hinge else "zinc"
    R = [outline(row) for row in BODY]; skin(k, R, stuff, ("trim", "lamp"))
    def seam(y, w, zb, zt, rb, rt, s): skin(k, [outline((y + d, w + e, zb - e, zt + e, rb, rt, s)) for d, e in ((-.045, -.002), (0, .012), (.045, -.002))], "steel", back=False)      # straps over the joints of the plates
    for y in (5.07, 7.0, 14.44): seam(y, *BODY[AT[14.5]][1:])
    def cap(d, e): p = [a.lerp(b, abs(d) / abs(b.y - a.y)) for a, b in zip(R[nose], R[nose - 1 if d < 0 else nose + 1])]; return [q + Vector((q.x, 0, q.z - 1.74)) * e for q in p]
    skin(k, [cap(-.045, -.003), cap(0, .014), cap(.045, -.003)], "steel", back=False)
    def frame(p, q): m = (p + q) / 2; k.bar(p, q, .05, .035, "trim", up=m - Vector((0, m.y + .45, 2.35)), edge=0)      # bars between the panes
    S, T, V = R[pane:pane + 3]
    for r in (S, T): [frame(r[j], r[j + 1]) for j in range(9, 19)]
    for j in range(9, 20): frame(S[j], T[j])
    for a, b in ((9, 10), (19, 18)): frame(T[a], V[a]); frame(T[b], V[b]); frame(V[a], V[b])
    # hold: lining, floor, bulkhead, the wall at the floor's end, the wall behind the opening
    def inner(y, w, z0, zc, c): h = [(w, z0), (w, zc - c), (w - c * .3, zc - c * .3), (w - c, zc)]; return [Vector((x, y, z)) for x, z in h] + [Vector((-x, y, z)) for x, z in h[::-1]]
    sill = lambda y: (R[AT[y]][2].x, R[AT[y]][2].z); fore = [inner(5.05, 1.30, 1.1, 3.62, .38), inner(14.5, 1.30, 1.1, 3.62, .38)]; aft = [inner(min(y, 20.06), *sill(y), zc, c) for y, zc, c in ((14.5, 3.62, .38), (16.3, 3.62, .38), (18.2, 3.64, .36), (20.1, 3.76, .22))]
    skin(k, fore, lambda i, j: "steel" if j == 7 else "trim", ("trim", None), inside=True); skin(k, aft, lambda i, j: None if j == 7 else "trim", (None, "trim"), inside=True)
    E = R[hinge]; k.add([fore[1][0], fore[1][7], E[26], E[27], E[0], E[1], E[2]], [[0, 1, 2, 3, 4, 5, 6]], "steel", back=False)
    P = [R[i][2] for i in range(hinge, end + 1)]; N, U = Vector((0, .396, -.918)), Vector((0, -.918, -.396)); path = [(p, -X) for p in P[:-1]] + [(P[-1], U - X)]; path += [(Vector((-p.x, p.y, p.z)), Vector((-d.x, d.y, d.z))) for p, d in path[::-1]]
    k.loft([[p + d * a + N * b for a, b in ((-.012, .015), (.06, .015), (.06, -.12), (-.012, -.12))] for p, d in path], "trim", smooth=False)      # the frame round the opening, which the ramp closes against
    A = lambda q: Vector((math.cos(q), 0, -math.sin(q))); turn = ((3, .72), (4, .48), (5, .24), (6, 0), (9, 0)); up = lambda h: -Z if h == 9 else 0 * Z; path = [(R[door][h], Y + up(h), A(q)) for h, q in turn] + [(R[door + 1][h], up(h) - Y, A(q)) for h, q in turn[::-1]]
    k.loft([[p + d * a + n * b for a, b in ((-.012, .012), (.045, .012), (.045, -.06), (-.012, -.06))] for p, d, n in path], "trim", smooth=False)      # and one round the crew's door
    for y in (6.7, 8.3, 9.9, 11.5, 13.1, 14.42, 16.1, 17.7):                                         # ribs in the hold
        z0 = 1.1 if y < 14.5 else .98 + (y - 14.5) * .437; a, b = inner(0, 1.31, z0, 3.65, .38), inner(0, 1.258, z0, 3.578, .345)
        k.loft([[p + Y * (y - .04), q + Y * (y - .04), q + Y * (y + .04), p + Y * (y + .04)] for p, q in zip(a, b)], "paint", smooth=False)
    for i in range(5): k.box((.40, 9.41, .03), "timber", at=((i - 2) * .52, 9.775, 1.092), bevel=0, tone=.2 + .15 * (i * 2 % 5))
    for i in range(4): k.box((.10, 9.43, .045), "steel", at=((i - 1.5) * .52, 9.775, 1.092), bevel=0)
    for y in (7.4, 10.5, 13.6): k.box((.50, .16, .04), "lamp", at=(0, y, 3.585), bevel=0)
    # crew: one looks through the door into the cockpit: its floor, the raised deck the pilots sit on
    k.add([(-1.36, 3.60, 1.13), (1.36, 3.60, 1.13), (1.488, 4.17, 1.13), (1.494, 5.06, 1.13), (-1.494, 5.06, 1.13), (-1.488, 4.17, 1.13)], [[0, 1, 2, 3, 4, 5]], "steel", back=False)
    k.add([(-1.20, 2.16, 1.84), (1.20, 2.16, 1.84), (1.38, 2.90, 1.84), (1.49, 3.60, 1.84), (-1.49, 3.60, 1.84), (-1.38, 2.90, 1.84), (-1.36, 3.60, 1.10), (1.36, 3.60, 1.10)], [[0, 1, 2, 3, 4, 5], [7, 6, 4, 3]], "steel", back=False); k.box((.05, .76, .11), "steel", at=(1.435, 4.55, 1.025), bevel=0)
    # windows, and a way out in need, on both sides
    for s in (-1, 1):
        ring = lambda y, z, w, h, c, x: [Vector((s * x, y + s * u, z + v)) for u, v in ((w - c, -h), (w, c - h), (w, h - c), (w - c, h), (c - w, h), (-w, h - c), (-w, c - h), (c - w, -h))]
        for y, z in ((6.04, 2.62), (8.2, 2.66), (10.4, 2.66), (12.6, 2.66)): k.loft([ring(y, z, .17, .21, .08, 1.612), ring(y, z, .15, .19, .07, 1.640)], "trim", smooth=False); k.add(ring(y, z, .11, .15, .05, 1.644), [[*range(8)]], "glass", back=False)
        k.loft([[Vector((s * x, 6.04 + a * (.33 + e), 2.26 + b * (.62 + e))) for x, e in ((1.612, 0), (1.632, 0), (1.632, -.035), (1.612, -.035))] for a, b in ((1, -1), (1, 1), (-1, 1), (-1, -1))], "steel", closed=True, smooth=False); k.box((.05, .16, .035), "steel", at=(s * 1.635, 6.18, 1.80), bevel=0)

def ramp(k):
    """The ramp as it stands while it is loaded. It covers the whole opening, so there is no other door."""
    L, B, a = 5.88, 3.95, math.radians(10.1); P = Vector((0, 14.54, 1.06)); c, s = math.cos(a), math.sin(a); at = lambda u, v, x=0: Vector((x, P.y + u * c + v * s, P.z - u * s + v * c)); wide = lambda u: 1.22 - max(0, u - B) / (L - B) * .235
    with k.moves("ramp", P, X, motion.setting(31.4, 0, run=1), bearing=.36):
        def cut(u, t): w, e = wide(u), min(.10, t / 2); return [at(u, v, x) for x, v in ((-w, .03), (-w, e - t), (.12 - w, -t), (w - .12, -t), (w, e - t), (w, .03))]
        k.loft([cut(.03, .26), cut(B, .11), cut(L, .02)], "zinc", smooth=False)
        rot = Matrix.Rotation(-a, 3, "X")
        for i in range(5): e = B if i in (0, 4) else L - .08; k.box((.40, e - .08, .02), "timber", at=at((e + .08) / 2, .025, (i - 2) * .50), rot=rot, bevel=0, tone=.2 + .15 * (i * 2 % 5))
        for i in range(13): u = .35 + i * .44; k.box((2 * wide(u) - .06, .06, .022), "steel", at=at(u, .044), rot=rot, bevel=0)
        for x in (-.80, 0, .80): k.rod((x - .2, P.y, P.z), (x + .2, P.y, P.z), .055, "cast_iron", n=10, bevel=0)
    for x in (-1.10, -.40, .40, 1.10): k.rod((x - .19, P.y, P.z), (x + .19, P.y, P.z), .068, "steel", n=10, bevel=0)      # the drives in the hinge

def wing(k):
    def cut(x, tip=1.0): y, c, z = plan(x); y += c * (1 - tip) * .4; c *= tip; return Vector((x, y, z)), Vector((x, y + c * .74, z)), c * .0835 * (tip if tip < 1 else 1)
    ice = ICE(4, 7); vane(k, [cut(-13.95, .55), cut(-13.6), cut(-7.6), cut(7.6), cut(13.6), cut(13.95, .55)], WING, Z, lambda i, j: "dark" if j == 11 and 0 < i < 4 else ice(i, j))      # its back wall, before which flaps and ailerons stand, lies in the dark
    def flap(x0, x1, deg, mat, gap=.025):                                                              # flaps stand down for the take-off, ailerons level
        d = math.radians(deg); st = []
        for x in (x0, x1): y, c, z = plan(x); a = Vector((x, y + c * .74 + gap, z + (.045 if gap > 0 else .015))); st.append((a, a + Vector((0, math.cos(d), -math.sin(d))) * c * .27, c * (.032 if gap > 0 else .046)))
        vane(k, st, FLAP if gap > 0 else TURN, Z, mat, (mat, mat) if gap > 0 else (None, mat))
    for s in (-1, 1):
        flap(s * 1.75, s * 7.5, 22, "zinc"); flap(s * 7.62, s * 10.05, 22, "zinc")
        (y0, c0, z0), (y1, c1, z1) = plan(10.17), plan(13.59); p, q = Vector((s * 10.17, y0 + c0 * .74, z0 + .015)), Vector((s * 13.59, y1 + c1 * .74, z1 + .015))
        with k.moves("aileron_left" if s > 0 else "aileron_right", p, q - p, motion.swing(14, 6), bearing=.17): flap(s * 10.17, s * 13.59, 0, "trim", -.012)
        for x in (10.5, 11.9, 13.3): y, c, z = plan(x); k.box((.06, .16, c * .0905), "steel", at=(s * x, y + c * .74, z - c * .0368), bevel=0)      # their hinges
        for x in (2.1, 5.0, 7.55, 9.85):                                                               # the flaps' rails in their covers, whose back ends go down with the flap
            y, c, z = plan(x); low = lambda u: z + .045 - math.tan(math.radians(22)) * ((u - .74) * c - .025)
            k.loft([[Vector((s * x + u * w, yy, zz + v * h)) for u, v in ((-1, 1), (-1, -.4), (0, -1), (1, -.4), (1, 1))] for yy, zz, w, h in ((y + c * .45, z - .16, .03, .04), (y + c * .72, z - .16, .07, .16), (y + c * .90, low(.90) - .13, .055, .12), (y + c * 1.02, low(1.0) - .06, .02, .03))], "zinc", smooth=False)
        a, b = Vector((s * 2.10, 10.55, 1.62)), Vector((s * 7.55, 10.05, 3.98)); d = (b - a).normalized(); n = d.cross(Y) * s                         # brace, each end in a shoe on a plate
        vane(k, [(p - Y * .24, p + Y * .24, .062) for p in (a + d * .5, b - d * .5)], DROP, n, "paint", (None, None))
        for p, d in ((a, d), (b, -d)): vane(k, [(q - Y * w, q + Y * w, t) for q, w, t in ((p - d * .32, .36, .15), (p + d * .70, .31, .105), (p + d * .74, .28, .08))], SHOE, n, "steel", (None, "steel"))
        k.box((.64, .92, .05), "steel", at=(s * 2.00, 10.55, 1.705), bevel=0); k.box((1.04, .86, .06), "steel", at=(s * 7.36, 10.05, 3.885), bevel=0)
        k.box((.05, .30, .05), "lamp", at=(s * 13.93, 9.75, 4.40), bevel=0)
    back = lambda x: 2.97 + math.sqrt(1.05 ** 2 - max(0, x - .57) ** 2) - .05                          # just under the body's round shoulder, so that the fairing over the wing grows out of it without a joint
    k.loft([[Vector((w * u, y, back(w) + (top - back(w)) * v)) for u, v in ((-1, 0), (-.93, .24), (-.78, .70), (-.45, .95), (0, 1), (.45, .95), (.78, .70), (.93, .24), (1, 0))] for y, w, top in ((7.0, .5, 4.0), (7.9, 1.10, 4.36), (8.9, 1.35, 4.60), (11.2, 1.35, 4.58), (12.8, 1.15, 4.32), (14.2, .5, 4.0))], "zinc")

def engine(k, x, name):
    c = Vector((x, 0, 5.16)); circle = lambda y, r, n=22: [Vector((x + r * math.sin(i * math.tau / n), y, c.z + r * math.cos(i * math.tau / n))) for i in range(n)]
    skin(k, [circle(*q) for q in ((7.16, .66), (6.72, .665), (6.48, .71), (6.40, .77), (6.48, .83), (6.85, .875), (7.95, .885), (9.0, .79), (9.95, .61), (9.93, .575), (9.45, .56))], lambda i, j: ("steel", "steel", "steel", "steel", "steel", "paint", "zinc", "zinc", "dark", "dark")[i], ("dark", "dark"))
    k.lathe([(0, 0), (.37, 0), (.33, .62), (.29, .62), (.17, .82), (0, 1.12)], "steel", at=(x, 9.43, c.z), rot=onto(Y), n=14)
    k.loft([[Vector((x + u * w, y, z)) for u, z in ((-1, 4.30), (1, 4.30), (.75, zt), (-.75, zt))] for y, w, zt in ((8.45, .10, 4.42), (8.95, .34, 4.62), (10.0, .30, 4.70), (10.9, .10, 4.52))], "zinc", smooth=False)      # the saddle on the wing
    k.rod((x, 7.17, c.z), (x, 6.93, c.z), .11, "steel", n=10, bevel=0)
    with k.moves(name, (x, 6.86, c.z), Y, motion.turn(120), bearing=.2):
        k.lathe([(0, .30), (.06, .27), (.13, .16), (.175, .02), (.18, -.09), (0, -.09)], "zinc", at=(x, 6.86, c.z), rot=onto(-Y), n=12); k.box((.05, .10, .10), "trim", at=(x + .10, 6.70, c.z - .05), bevel=0)
        for i in range(16):
            a = i * math.tau / 16; r, t = Vector((math.sin(a), 0, math.cos(a))), Vector((math.cos(a), 0, -math.sin(a))); o = Vector((x, 6.86, c.z)); V = []
            for q, ax, tg in ((.15, .075, .02), (.638, .035, .095)):
                d = Y * ax + t * tg; n = r.cross(d).normalized() * .007; V += [o + r * q - d - n, o + r * q + d - n, o + r * q + d + n, o + r * q - d + n]
            k.add(V, [[0, 1, 2, 3], [4, 7, 6, 5], [0, 4, 5], [0, 5, 1], [1, 5, 6, 2], [3, 6, 7], [3, 2, 6], [3, 7, 4, 0]], "steel", tone=i % 2 * .5)

def tail(k):
    T = Vector((0, 23.02, 8.62)); hinge = lambda z, d=0: Vector((0, 21.55 + (z - 4.75) * .2853 + d, z)); front = ICE(3, 4, "paint")
    vane(k, [(Vector((0, 17.0, 3.90)), Vector((0, 21.30, 3.90)), .20), (Vector((0, 18.6, 4.75)), hinge(4.75), .19), (Vector((0, 20.87, T.z)), hinge(T.z), .115)], EVEN, X, lambda i, j: "dark" if j == 8 else front(i, j))            # the fin; its top ends inside the body that carries the tailplane
    with k.moves("rudder", hinge(4.42), hinge(8.31) - hinge(4.42), motion.swing(16, 6), bearing=.2): vane(k, [(hinge(4.42, -.015), hinge(4.42, 1.28), .17), (hinge(8.36, -.015), hinge(8.36, .92) + Z * .10, .105)], BACK, X, "trim", (None, "trim"))
    vane(k, [(hinge(3.9, -.15), hinge(3.9, 1.35), .16), (hinge(4.39, -.1), hinge(4.39, 1.25), .14)], BACK, X, "zinc")            # the foot of the fin under the rudder
    for z in (4.9, 6.4, 7.9): k.box((.34 - (z - 4.75) * .035, .16, .06), "steel", at=hinge(z), bevel=0)            # hinges
    k.lathe([(0, 0), (.13, .10), (.215, .38), (.27, 1.0), (.275, 1.75), (.23, 2.45), (.14, 3.05), (0, 3.68)], "zinc", at=(0, 20.24, T.z), rot=onto(Y), n=14)
    vane(k, [(Vector((x, a, T.z)), Vector((x, 23.0, T.z)), h) for x, a, h in ((-5.0, 21.95, .055), (-4.75, 21.78, .085), (0, 21.05, .15), (4.75, 21.78, .085), (5.0, 21.95, .055))], EVEN, Z, ICE(3, 4))
    k.rod((-4.6, T.y - .012, T.z), (4.6, T.y - .012, T.z), .028, "steel", n=6, bevel=0)                  # the elevators' hinge
    with k.moves("elevators", T, X, motion.swing(12, 5), bearing=.2):
        for s in (-1, 1): vane(k, [(T + X * s * .20, T + X * s * .20 + Y * .82, .125), (T + X * s * 4.72, T + X * s * 4.72 + Y * .58, .072)], BACK, Z, "trim", ("trim", "trim"))
    k.box((.09, .09, .10), "lamp", at=(0, 21.7, T.z + .265), bevel=0)

def tyre(k, at, r, w):
    rot = onto(X); k.lathe([(.55 * r, -.42 * w), (.86 * r, -.5 * w), (r, -.26 * w), (r, .26 * w), (.86 * r, .5 * w), (.55 * r, .42 * w)], "dark", at=at, rot=rot, n=20, closed=True); k.lathe([(0, -.36 * w), (.2 * r, -.36 * w), (.34 * r, -.24 * w), (.57 * r, -.34 * w), (.57 * r, .34 * w), (.34 * r, .24 * w), (.2 * r, .36 * w), (0, .36 * w)], "trim", at=at, rot=rot, n=12)

def gear(k):
    pod = lambda s, y, w, lo, hi, x=1.84: [Vector((s * x + w * math.cos(q), y, (lo + hi) / 2 + (hi - lo) / 2 * math.sin(q))) if abs(math.sin(q)) < .4 else Vector((s * x + w * .80 * math.copysign(1, math.cos(q)), y, hi if math.sin(q) > 0 else lo)) if abs(math.cos(q)) > .5 else Vector((s * x + w * .4 * math.copysign(1, math.cos(q)), y, hi + .04 if math.sin(q) > 0 else lo)) for q in [math.radians(d) for d in (0, 20, 45, 75, 105, 135, 160, 180, 200, 225, 255, 285, 315, 340)]]
    for s in (-1, 1):
        skin(k, [pod(s, *q) for q in ((8.25, .10, 1.10, 1.28), (8.42, .24, .99, 1.37), (8.8, .43, .86, 1.51), (9.4, .57, .765, 1.64), (10.1, .63, .72, 1.70), (11.8, .63, .72, 1.70), (12.7, .55, .77, 1.64), (13.5, .38, .90, 1.53), (14.1, .16, 1.10, 1.38))], lambda i, j: "steel" if 9 <= j <= 11 else "zinc", ("zinc", "zinc"))
        for y in (10.18, 11.62): k.box((.52, 1.22, .03), "dark", at=(s * 2.02, y, .70), bevel=0); tyre(k, (s * 2.02, y, .56), .56, .44); k.rod((s * 1.62, y, .56), (s * 2.02, y, .56), .06, "steel", n=8, bevel=0); k.box((.10, .16, .36), "steel", at=(s * 1.68, y, .50), bevel=0)
        k.lathe([(.088, 0), (.06, .025), (0, .035)], "lamp", at=(s * 1.84, 8.249, 1.19), rot=onto(-Y), n=10, cap=False, back=False)
    y = 2.72; [tyre(k, (e * .21, y, .40), .40, .24) for e in (-1, 1)]; k.rod((-.3, y, .40), (.3, y, .40), .05, "steel", n=8, bevel=0); k.rod((0, y, .38), (0, y, .66), .05, "steel", n=10, bevel=0); k.rod((0, y, .60), (0, y, .90), .085, "cast_iron", n=10, bevel=0); k.rod((0, y + .06, .62), (0, y + .75, .84), .035, "steel", n=8, bevel=0)
    k.box((.76, 1.30, .06), "dark", at=(0, 2.85, .785), bevel=0); [k.box((.025, 1.24, .34), "zinc", at=(e * .415, 2.85, .47), rot=Matrix.Rotation(e * -.14, 3, "Y"), bevel=0) for e in (-1, 1)]
    k.lathe([(0, 0), (.09, 0), (.09, .03), (.07, .045), (0, .045)], "lamp", at=(0, y - .085, .72), rot=onto(-Y), n=12)

def details(k):
    # the crew's door: hinged at its foot, five steps on its inner side, two ropes to hold on to
    a, b = Vector((1.47, 4.55, 1.12)), Vector((2.98, 4.55, .10)); u = (b - a).normalized(); n = Vector((-u.z, 0, u.x)); n = n if n.z > 0 else -n; L = (b - a).length; k.bar(a, b, .70, .05, "zinc", up=n, edge=0)
    for i in range(5): z = 1.00 - i * .187; x = 1.47 + (1.15 - z) * 1.48; k.box((.25, .60, .03), "steel", at=(x + .10, 4.55, z - .03), bevel=0)
    for y in (4.226, 4.874): k.rod((2.86, y, .18), (2.86, y, 1.00), .013, "steel", n=6, bevel=0); k.rod((2.86, y, .99), (1.60, y, 2.10), .013, "steel", n=6, bevel=0)
    k.nameplate((1.622, 5.40, 1.62), (1, 0, 0), wide=.36)
    for s in (-1, 1): k.pipe([(s * .92, 1.34, 1.80), (s * 1.10, 1.26, 1.78), (s * 1.10, .84, 1.78)], .014, "steel", n=6, bend=.03)      # probes that feel the speed
    k.lathe([(0, 0), (.17, 0), (.17, .012), (.09, .016), (.09, .06), (.055, .07), (0, .07)], "brass", at=(-2.46, 11.0, 1.21), rot=onto(-X), n=12)      # where the fuel hose is screwed on
    k.box((.03, .30, .42), "zinc", at=(0, 5.6, 4.0), bevel=0); k.box((.03, .26, .30), "zinc", at=(0, 5.4, .50), bevel=0)               # aerials

def build(k):
    with k.place((14, 0, 0)):
        body(k); ramp(k); wing(k); tail(k); gear(k); details(k)
        for s, name in ((-1, "fan_right"), (1, "fan_left")): engine(k, s * 3.5, name)
        k.hand("crew door", (3.05, 4.55, 1.0), "+x"); k.hand("ramp", (0, 20.6, 1.0), "+y"); k.hand("fuel", (-2.50, 11.0, 1.25), "-x")
        for lo, hi in (((-1.12, .06, 0), (1.12, 1.75, 2.7)), ((-1.62, 1.75, 0), (1.62, 5.05, 4.02)), ((-1.62, 5.05, 0), (1.62, 14.5, 1.12)), ((-1.62, 5.05, 1.12), (-1.28, 17.4, 4.02)), ((1.28, 5.05, 1.12), (1.62, 17.4, 4.02)), ((-1.62, 5.05, 3.58), (1.62, 23.7, 4.02)), ((-1.30, 14.5, 0), (1.30, 16.2, .95)), ((-1.30, 16.2, 0), (1.30, 18.2, .61)), ((-1.30, 18.2, 0), (1.30, 20.42, .30)),
                       ((-2.47, 8.25, 0), (-1.62, 14.1, 1.74)), ((1.62, 8.25, 0), (2.47, 14.1, 1.74)), ((-13.98, 8.6, 3.9), (13.98, 12.2, 4.6)), ((-4.4, 6.4, 4.28), (-2.6, 10.6, 6.05)), ((2.6, 6.4, 4.28), (4.4, 10.6, 6.05)), ((-.25, 17.0, 4.0), (.25, 23.9, 8.9)), ((1.62, 4.17, 0), (3.05, 4.93, .95))): k.collide(lo, hi)
    return k
