"""Two things that hand heat on: heat_exchanger, 2 x 4 x 2 m, from one liquid to another; radiator, 4 x 1 x 3 m, from a liquid to the air.
heat_exchanger, shell and tube: the hot liquid comes in on top of the channel, the short drum in front, which a wall inside parts into two halves. It runs to the back through 400 thin tubes, bent like hairpins under the dished cover, comes back through their lower halves and leaves below the channel.
The cold liquid comes in below at the back, winds its way round the tubes between plates that make it cross them again and again, and leaves on top in front, where they are hottest. The brass edge between two flanges is the plate all tubes are rolled into: it keeps the liquids apart.
Hot pipes wear zinc jackets, cold ones are painted; a dial shows how hot the liquid comes in. The front saddle is bolted fast, on the back one the drum slides, because it grows when it gets hot.
Why so large: tubes come in fixed lengths; 4.9 m, bent in the middle, makes 2.4 m, with channel and cover 4 m. 400 hairpins of 19 mm fill a drum .84 m across: 120 square metres, which pass on 1 to 2 megawatts between two flows of water 20 degrees apart. Its height is what the pipes need: from .5 m a bend, a flange, the drum, a flange and a bend make 2 m. Its width: the pipes come down beside the drum.
To clean the tubes the nuts come off the cover in front; it hangs by a shackle from the davit, whose nut on top takes up its weight, and is swung aside. Then the whole bundle is pulled out forwards: the 3 m before it must stay free of all that can't be moved. So the pipes leave to the sides, and exchangers stand in a row, their covers to the aisle.
radiator: hot liquid comes in at the back on the right, rises to the thick pipe on top, sinks through twenty upright tubes, cools, gathers in the pipe below and leaves at the other end: so the way is equally long through every tube. On each tube a sheet is welded, on the sheet stand four fins: they give the heat to the air.
There is no fan: warm air rises between the fins and draws cold air in below. So the fins stand upright, and .37 m under the lower pipe is free. Air in the liquid gathers on top, where a thin copper pipe leads it down to a cock at hand height; below is a cock to drain it, on the riser at the back a valve and a dial.
Why so large: the taller, the better it draws; but the air gets warmer on its way up, and beyond some 2 m more height brings little. So it grows in length. 80 fins of 1.7 x .28 m have 75 square metres and give some 20 kilowatts at 80 degrees, enough for a hall of 250 square metres. It is 1 m deep because of its feet: on narrower ones it would fall over."""
FAMILY = "air"
import math
from mathutils import Vector
from kit.parts import PORT_HEIGHT as H
from kit.shared import X, Y, Z, onto, tau

def nuts(k, at, axis, circle, count, r=.020, n=6):
    """Nuts in a ring round `at`: six sides, or the square heads of bolts with n=4."""
    m = onto(axis)
    for i in range(count): a = (i + .5) * tau / count; k.lathe([(r, 0), (r, r * .85)], "steel", at=Vector(at) + m @ Vector((math.cos(a) * circle, math.sin(a) * circle, 0)), rot=m, n=n, smooth=False)

def tube(k, path, r, mat, bend=.15, n=12, step=.39, **q):
    """A pipe whose bends are true arcs of radius `bend`, with a joint every `step` radians. k.pipe makes a bend tighter where the way before it is short; a thick pipe then folds on the inside."""
    P = [Vector(p) for p in path]; line = [P[0]]
    for a, b, c in zip(P, P[1:], P[2:]):
        u, w = (a - b).normalized(), (c - b).normalized(); h = u.angle(w) / 2; f = math.pi - 2 * h; o = b + (u + w).normalized() * bend / math.sin(h); e, g = b + u * bend / math.tan(h) - o, b + w * bend / math.tan(h) - o; m = max(2, round(f / step))
        line += [o + (e * math.sin(f * (1 - i / m)) + g * math.sin(f * i / m)) / math.sin(f) for i in range(m + 1)]
    k.pipe(line + [P[-1]], r, mat, n=n, bend=0, **q)

def branch(k, at, d, r, neck, n=12, heat=0.0):
    """A branch on a vessel, its flange and the pipe's flange on it. at: on the skin; neck: from there to where the two meet. n: sides of the flanges; with 16 or fewer, for those below in the shade, both are one rim with four bolts."""
    q, t = r + .075, .026; d = Vector(d); part = lambda line, n: k.lathe(line, "paint", at=at, rot=onto(d), n=n, cap=False, back=False, heat=heat)
    fine = n > 16; part([(r + .045, -.035), (r, .028), (r, neck - t + .002)], 12 if fine else 10); part([(r - .006, neck - t), (q, neck - t), *([(q, neck), (q - .010, neck)] if fine else []), (q - .010 * fine, neck + t), (r - .006, neck + t)], n); nuts(k, Vector(at) + d * (neck + t), d, r + .040, 6 if fine else 4, .015, 4)

def port(k, side, cell, name, way):
    """The kit's plain pipe port on a stand without bevels: 750 triangles, not 1,050."""
    k.pipe_port(side, cell, name, way, deep=.20, stand=False, plain=True)
    with k.on(side, cell + .5, into=.12): k.box((.13, .13, .022), "cast_iron", bevel=0); k.box((.10, .10, .030), "cast_iron", at=(0, 0, .021), bevel=0, taper=.93); k.box((.05, .05, H - .165), "paint", at=(0, 0, .045), bevel=0); k.box((.16, .07, .03), "paint", at=(0, 0, H - .147), bevel=0)

def cock(k, at, d, side, r=.016):
    """A small brass cock on a thin pipe: it looks along d, its handle stands out to `side`."""
    at, d, side = Vector(at), Vector(d).normalized(), Vector(side).normalized()
    k.lathe([(0, 0), (r, 0), (r * 1.7, r * 1.2), (r * 1.7, r * 3), (r, r * 4), (r * .8, r * 6), (0, r * 6)], "brass", at=at, rot=onto(d), n=6, cap=False)
    k.rod(at + d * r * 2, at + d * r * 2 + side * r * 3, r * .5, "brass", n=6, bevel=0); k.bar(at + d * r * 2 + side * r * 2.7 - d * r * .5, at + d * r * 2 + side * r * 2.7 + d * r * 4.5, r * 1.1, .008, "brass", up=side, edge=0)

def hanger(k, rim, arm):
    """What the cover hangs by. rim: the top of its edge; arm: the axis of the davit's arm above it. A lug, a pin through it, the shackle, an eye bolt through a boss at the arm's end, and the nut on top that takes up the weight."""
    p = Vector(rim) + Z * .042; e = p + Z * .076; arm = Vector(arm); k.extrude([(-.022, -.052), (.022, -.052), (.022, 0), (.0155, .0155), (0, .022), (-.0155, .0155), (-.022, 0)], p - X * .011, p + X * .011, "paint", up=Z, edge=0)
    k.rod(p - X * .046, p + X * .046, .010, "steel", n=8, bevel=0); [k.rod(p + X * s * .015, p + X * s * .035, .0175, "steel", n=8, bevel=0) for s in (-1, 1)]
    k.pipe([p + Vector((x, 0, z)) for x, z in ((-.024, 0), (-.0285, .043), (-.0247, .0573), (-.0143, .0677), (0, .0715), (.0143, .0677), (.0247, .0573), (.0285, .043), (.024, 0))], .009, "steel", n=7, bend=0)
    k.lathe([(.0135, 0), (.022, -.0085), (.0305, 0), (.022, .0085)], "steel", at=e, rot=onto(X), n=12, closed=True); k.rod(e + Z * .020, arm + Z * .062, .0095, "steel", n=6, bevel=0)
    k.rod(arm - Z * .033, arm + Z * .033, .032, "paint", n=10, bevel=0); k.lathe([(.020, 0), (.020, .017)], "steel", at=arm + Z * .033, n=6, smooth=False)

# ---- liquid to liquid ----
def heat_exchanger(k):
    R, F, C, N, B, up = .42, .525, 1.20, 28, 16, 1.885                                       # drum, its flanges, height of its axis; sides of the drum (a flange has 48); bolts in a joint; height of the pipes above it
    at = lambda y, x=1, z=C: Vector((x, y, z)); hot, warm = dict(heat=.22), dict(heat=.10)
    drum = lambda line, n=48, mat="paint", **q: k.lathe(line, mat, at=at(0), rot=onto(Y), n=n, cap=False, back=False, **q)              # line: (radius, y), its outside from front to back
    # 1. ports: what is hot goes from right to left, what is cold from left to right
    port(k, "+x", 0, "hot in", "in"); port(k, "-x", 3, "hot out", "out"); port(k, "-x", 0, "cold in", "in"); port(k, "+x", 1, "cold out", "out")
    # 2. piers and saddles; the web of a saddle fits the drum, a plate lies between
    for y in (1.35, 2.68):
        k.extrude([(-.18, 0), (.18, 0), (.18, .282), (.162, .30), (-.162, .30), (-.18, .282)], (.52, y, 0), (1.48, y, 0), "concrete", up=Z, edge=0); k.box((.88, .24, .022), "paint", at=(1, y, .298), bevel=0); [k.lathe([(.022, 0), (.022, .022)], "steel", at=(1 + s * .405, y + e * .07, .320), n=4, smooth=False) for s, e in ((-1, -1), (1, 1))]
        k.extrude([(-.362, .315 - C), (.362, .315 - C)] + [((R + .008) * math.cos(math.radians(a)), (R + .008) * math.sin(math.radians(a))) for a in (-32, -52, -71, -90, -109, -128, -148)], at(y - .012), at(y + .012), "paint", up=Z, edge=0)
        k.lathe([(R - .004, y - .13), (R + .014, y - .13), (R + .014, y + .13), (R - .004, y + .13)], "paint", at=at(0), rot=onto(Y), n=8, a0=math.radians(210), a1=math.radians(330), closed=True)
        for x in (-.36, -.18, 0, .18, .36): k.box((.018, .20, C - math.sqrt(R * R - x * x) - .32), "paint", at=(1 + x, y, .318), bevel=0)
    # 3. the drum: cover with ribs, channel, the plate that holds the tubes, shell, dished cover. Two flanges are one rim, with the edge of their gasket on it; the cover's studs are screwed into the channel's flange, so there are no nuts behind
    drum([(0, .100), (F - .008, .100), (F, .108), (F, .200), (R - .01, .200)], **warm); drum([(F + .0015, .148), (F + .0015, .152)], mat="dark"); drum([(0, .092), (.172, .092), (.178, .074), (.198, .074), (.206, .102)], 30, **warm)
    for i in range(8): a = (i + .5) * tau / 8; o = Vector((math.cos(a), 0, math.sin(a))); k.bar(at(.090) + o * .190, at(.090) + o * .430, .024, .032, "paint", up=Y, edge=0)
    drum([(R, .195), (R, .805)], N, **warm); drum([(R - .01, .800), (F, .800), (F - .006, .850)], **warm)
    drum([(F - .006, .850), (F - .006, .905)], mat="brass")
    drum([(F - .006, .905), (F, .955), (R - .01, .955)]); drum([(R, .950), (R, 3.430)], N)
    drum([(R - .003, 2.008), (R + .005, 2.020), (R - .003, 2.032)], N - 4, a0=-tau * 5 / N, a1=tau * (N - 9) / N)                          # the shell is rolled from two plates: a weld round it, and one along each, not in one line
    for i, y0, y1 in ((3, .950, 2.020), (N // 2 - 3, 2.020, 3.430)): o = Vector((-math.cos(i * tau / N), 0, math.sin(i * tau / N))); k.extrude([(-.011, -.004), (.011, -.004), (0, .005)], at(y0) + o * R, at(y1) + o * R, "paint", up=o, edge=0)
    drum([(R - .01, 3.425), (F, 3.425), (F, 3.524), (R - .01, 3.524)], 40); drum([(F + .0015, 3.472), (F + .0015, 3.476)], 40, "dark"); drum([(R, 3.519), (R, 3.640), (R * .955, 3.730), (R * .82, 3.810), (R * .55, 3.875), (0, 3.905)], 30, **warm)
    for y, d, n in ((.100, -Y, 6), (.800, -Y, 4), (.955, Y, 4), (3.425, -Y, 4), (3.524, Y, 4)): nuts(k, at(y), d, F - .046, B, .022, n)
    # 4. branches and pipes: two on the channel, two on the shell. On top a jacketed and a painted one bend over to the right and come down there
    for y, d, r, n, q in ((.50, 1, .085, 20, hot), (.50, -1, .085, 16, warm), (1.25, 1, .10, 20, {}), (3.10, -1, .10, 16, {})): branch(k, at(y) + Z * d * (R - .004), Z * d, r, .090, n, **q)
    over = lambda y, y1, r, mat, **q: tube(k, [(1, y, 1.712), (1, y, up), (1.62, y1, up), (1.62, y1, H), (1.83, y1, H)], r, mat, **q)
    over(.50, .50, .110, "zinc", step=.31, heat=.10); over(1.25, 1.50, .100, "paint"); tube(k, [(1, .50, .688), (1, .50, H), (.17, .50, H)], .110, "zinc", heat=.06); tube(k, [(.17, 3.50, H), (.48, 3.50, H), (1, 3.10, H), (1, 3.10, .688)], .100, "paint", n=10)
    # 5. what a person reads and works: a dial on the hot pipe, nameplate, the davit that takes the cover, cocks for air and to drain it, eyes to lift the drum by
    k.gauge((1.62, .345, 1.45), -Y, .070, name="needle"); k.nameplate((1, .092, C), -Y, .26)
    for z in (1.04, 1.36): k.rod((.415, .172, z - .036), (.415, .172, z + .036), .040, "paint", n=10, bevel=0); k.box((.085, .026, .050), "paint", at=(.475, .172, z - .025), bevel=0)
    tube(k, [(.415, .172, 1.04), (.415, .172, 1.93), (1, .124, 1.93)], .026, "paint", .17, 10, .23); hanger(k, (1, .124, C + F), (1, .124, 1.93))
    cock(k, (1, 3.20, C + R - .004), Z, X); cock(k, (1, 2.10, C - R + .004), -Z, -X)
    for y in (1.85, 2.85): k.box((.022, .13, .095), "paint", at=(1, y, C + R - .008), bevel=0, taper=(1, .6)); [k.lathe([(.017, 0), (0, 0)], "dark", at=(1 + e * .0125, y, C + R + .048), rot=onto(X * e), n=8, cap=False, back=False) for e in (-1, 1)]
    k.hand("cover", (1, 0, C)); k.collide((0, 0, 0), (2, 4, 1.9))

# ---- liquid to air ----
def radiator(k):
    low, high, y, r, gap, wide = H, 2.70, .42, .125, .172, .28; warm = dict(heat=.20)               # the thick pipes' axes and radius, how far the tubes stand apart, how deep the fins are
    first = 2 - gap * 9.5; z0, z1 = low + r + .13, high - r - .13
    # 1. ports; in: up the back to the top; out: straight from the lower pipe
    k.pipe_port("+y", 0, "in", "in", deep=.16); k.pipe_port("+y", 3, "out", "out", deep=.16)
    tube(k, [(3.5, .852, H), (3.5, .73, H), (3.5, .73, high), (3.5, y + .08, high)], .070, "paint", .11, **warm); k.rod((.5, .852, H), (.5, y + .08, H), .070, "paint", n=12, bevel=0, heat=.15)
    k.lathe([(.125, 0), (.070, .05)], "paint", at=(.5, .845, H), rot=onto(-Y), n=16, cap=False, back=False); [k.lathe([(.108, -.070), (.108, .012), (.094, .034), (.070, .044)], "paint", at=(x, y + .100, z), rot=onto(Y), n=16, cap=False, back=False, **warm) for x, z in ((3.5, high), (.5, low))]
    # 2. two posts on feet, stayed to the back; they carry both pipes by bolted flanges
    for s, x in ((1, .08), (-1, 3.92)):
        k.beam((x, .05, .06), (x, .95, .06), .12, "I", wide=.15, edge=0); k.beam((x, y, .115), (x, y, 2.92), .16, "I", wide=.12, up=Y, edge=0); k.beam((x, y + .06, 1.62), (x, .90, .11), .07, "L", up=X, edge=0); [k.lathe([(.020, 0), (.020, .018)], "steel", at=(x + e * .05, q, .012), n=6, smooth=False) for e in (-1, 1) for q in (.10, .90)]
        for z in (low, high): k.box((.016, .41, .41), "paint", at=(x + s * .066, y, z - .205), bevel=0); k.lathe([(0, .070), (.185, .070), (.185, .100), (r + .02, .102), (r, .130)], "paint", at=(x, y, z), rot=onto(X * s), n=32, cap=False, back=False, **warm); nuts(k, (x + s * .100, y, z), X * s, .158, 8, .015)
    for z in (low, high): k.lathe([(r, .17), (r, 3.83)], "paint", at=(0, y, z), rot=onto(X), n=20, cap=False, back=False, **warm)
    # 3. twenty tubes, each with a sheet welded on along both sides, which carries four fins and ends in a gusset above and below them; flat bars front and back keep the fins apart
    for i in range(20):
        x = first + i * gap; k.lathe([(.028, low + .10), (.028, high - .10)], "paint", at=(x, y, 0), n=10, cap=False, back=False, **warm); k.box((.108, .008, z1 - z0 - .008), "paint", at=(x, y, z0 + .004), bevel=0, **warm); k.box((.108, .012, .052), "paint", at=(x, y, z1 - .006), bevel=0, taper=(.56, 1), **warm); k.box((.0605, .012, .052), "paint", at=(x, y, z0 - .046), bevel=0, taper=(1.785, 1), **warm)
        for e in (-.054, -.018, .018, .054): k.box((.010, wide, z1 - z0), "paint", at=(x + e, y, z0), bevel=0, **warm)
    for z in (.95, 1.60, 2.25): [k.box((gap * 19.95, .008, .032), "paint", at=(2, y + e * (wide / 2 + .002), z - .016), bevel=0, **warm) for e in (-1, 1)]
    k.box((.30, .012, .17), "paint", at=(2, y - wide / 2 - .010, 1.515), bevel=0); k.nameplate((2, y - wide / 2 - .016, 1.60), -Y, .24)
    k.box((.050, .110, .032), "paint", at=(3.5, .612, 2.234), bevel=0); k.lathe([(.068, 2.230), (.082, 2.230), (.082, 2.270), (.068, 2.270)], "steel", at=(3.5, .73, 0), n=12, closed=True)
    # 4. valve and dial on the riser, the air pipe with its cock at hand height, the drain
    k.valve((3.5, .73, 1.10), Z, .070, up=-X, name="valve"); k.gauge((3.5, .845, 1.62), Y, .062, name="needle")
    k.rod((.36, y, high + r - .012), (.36, y, high + r + .024), .024, "brass", n=8, bevel=0); k.pipe([(.36, y, high + r - .01), (.36, y, 2.94), (.36, y - .115, 2.94), (.08, y - .115, 2.94), (.08, y - .115, 1.40)], .013, "copper", n=8, bend=.04); [k.box((.050, .036, .024), "cast_iron", at=(.08, y - .100, z), bevel=0) for z in (1.55, 2.10, 2.65)]; cock(k, (.08, y - .115, 1.405), -Z, -Y)
    k.rod((.80, y, low - r + .01), (.80, y, low - r - .06), .016, "brass", n=8, bevel=0); cock(k, (.80, y, low - r - .05), -Z, -Y)
    k.hand("valve", (3.0, 1, 1.10), "+y"); k.collide((0, 0, 0), (4, 1, 2.95))

PIECES = {"heat_exchanger": dict(cells=(2, 4, 2), build=heat_exchanger), "radiator": dict(cells=(4, 1, 3), build=radiator)}
LAYOUT = None                                                                                # side by side, 1 m apart; then the picture `near` looks at the first of them
