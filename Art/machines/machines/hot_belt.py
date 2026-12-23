"""Plate conveyor for hot things: a set of pieces on the 1 m grid, with the same cells, ports and lines as the rubber belts. It carries what would burn a belt: glowing blooms, plates, castings, coke, at half the speed of the belt.
How it works: steel plates lie one behind the other on two endless chains. Every plate has a roller at both ends, and the rollers run on rails left and right. The front edge of each plate is turned up over the plate before it, so nothing falls through. At both ends of a piece the chains go round toothed wheels on a shaft, so a line may end anywhere; the plates come back underneath, upside down, on a rail of their own. Cream guides keep things on the plates; they stand in one line with those of the belts and with the cheeks of every port.
  hot_1, hot_4         straight, 1 m and 4 m
  hot_right, hot_left  a quarter turn: the plates are wedges, pulled by one chain under their middle; their rollers, two at the wide end and one at the narrow, are joined by links and run on two round rails
  hot_slope, _down     climbs one cell in four metres, or goes down as much; at both bends one plate at a time tips over; a motor of its own under the head pulls it up by a belt
  hot_splitter         one in, up to three out: a turntable, steel rollers in a ring, takes each thing round to the way out whose turn it is; a motor under one corner turns it by a pinion in the teeth of the ring
  hot_merger           up to three in, one out: from the sides things roll over two rollers and a steel sill onto the plates, a flap on each side holds them back while the plates are taken
  hot_end              a motor turns the end shaft through a pinion and a large wheel and so pulls the whole line; things stop at an iron buffer and are taken off with tongs
The plates move by one plate and start again, 240 times a minute: 30 metres. All pieces keep the same time, so plates pass from piece to piece without a gap."""
FAMILY = "move"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.parts import PORT_HEIGHT as H
from kit.shared import X, Y, Z, onto

P, HALF, THICK, DROP, ROLL, RATE = .125, .30, .008, .020, .018, 240      # from plate to plate; half a plate's width; its thickness; how far the chain lies below its top; a roller; plates a minute
ROUND = P * 2 / math.pi                                                  # the end wheels: four plates go round them
BACK, SHAFT, RAIL = 2 * (ROUND + DROP), P, .336                          # how far below the plates come back; from the edge to the end shaft; the middle of the guides, in line with the cheeks of the ports
GUIDE = [(-.025, .073), (.025, .073), (.025, .086), (.019, .091), (-.019, .091), (-.025, .086)]
SIDE = [(.006, -.140), (.036, -.140), (.036, -.132), (.014, -.132), (.014, -.034), (.006, -.034)]                         # the side iron: its web outside the rollers, a foot outwards
TRACK, LOWER = [(-.027, -.048), (.007, -.048), (.007, -.0395), (-.027, -.0395)], [(x, z + .0085) for x, z in ((-.027, -.008), (.006, -.008), (.006, -.036), (.014, -.036), (.014, 0), (-.027, 0))]      # what the rollers run on, and what the chains slide on on their way back
NOSE, FLAT = ((0, .002, -THICK), (1, 0, -THICK), (1, 0, .007), (1, -.006, .013), (1, -.020, .013), (1, -.030, 0), (0, .002, 0)), ((0, .002, -THICK), (1, 0, -THICK), (1, 0, 0), (0, .002, 0))      # a plate from the side: which end, along, up
LOW = ((0, 0, -THICK), (1, 0, -THICK), (1, 0, .005), (1, -.008, .008), (1, -.017, 0), (0, 0, 0))      # a plate on its way round an end wheel: shorter and lower, so that its corners turn under the plates that pass above
APRON = ("plates", "plates_back", "front_wheels", "back_wheels", "plates_foot", "plates_head", "bend_foot", "bend_head", "back_foot", "back_head", "back_bend_foot", "back_bend_head")

def sweep(k, path, outline, mat, **q):
    """Pulls an outline (points: across, up) along a path of (place, across, up)."""
    n = len(outline); k.add([p + a * x + u * z for p, a, u in path for x, z in outline], [[i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j] for i in range(len(path) - 1) for j in range(n)] + [list(range(n)), [(len(path) - 1) * n + j for j in range(n)][::-1]], mat, **q)

# ---- ways to go: (place, across, up). Across x up is the way things go ----
def straight(y0, y1, z=H, x=.5): return [(Vector((x, y0, z)), X, Z), (Vector((x, y1, z)), X, Z)]
def turned(t):
    """A place t of the way through the quarter turn, from the back to the right-hand side as you look at the front."""
    a = Vector((math.cos(t * math.pi / 2), math.sin(t * math.pi / 2), 0)); return Vector((1, 1, H)) - a * .5, a, Z
def down(path, more=0.0): return [(p - Z * (BACK + more), a, u) for p, a, u in path]
def curve(n, t0=0.0, t1=1.0): return [turned(t0 + (t1 - t0) * i / n) for i in range(n + 1)]

# ---- plates, chains, wheels ----
def plate(k, m, f, a, shape=NOSE, half=HALF, ends=None, heat=.28):
    """One plate. m: the middle of its top, f: the way it goes, a: across. ends: its rear and front edge, each (middle, across), where it is a wedge."""
    u = f.cross(a); (s, b), (e, c) = ends or ((m - f * P / 2, a), (m + f * P / 2, a)); vs, n = [], len(shape)
    for q in (-half, half): S, E = s + b * q, e + c * q; g = (E - S).normalized(); vs += [(E if r else S) + g * x + u * z for r, x, z in shape]
    k.add(vs, [[i, (i + 1) % n, n + (i + 1) % n, n + i] for i in range(n)] + [list(range(n))[::-1], list(range(n, 2 * n))], "steel", heat=heat, tone=.5)

def rollers(k, m, a, u, n=8, at=(.309, .309), wide=.024):
    """The two rollers a plate runs on. at: where they begin, on both sides of its middle."""
    for s, x in zip((-1, 1), at): stub(k, m - u * DROP + a * s * x, a * s, ROLL, wide, n, foot=n > 6, heat=.2, tone=.5)

def pin(k, m, f, a, u, g, n=6): disc(k, m + f * .050 + a * g * .3124 - u * DROP, a * g, .0085, n, "steel")      # of the chain, between two rollers

def stretch(k, name, p, q, n, a=X, roll=8, shape=NOSE, skip=0):
    """n plates side by side from p to q, places on their upper side, with their chains. They move by one plate and start again. skip: so many at the end belong to another part."""
    f = q - p; s = f.length / n; f = f.normalized(); u = f.cross(a); e = p + f * s * (n - skip)
    with k.moves(name, (p + q) / 2, f, motion.loop(round(s, 5), RATE), mates=APRON):
        for i in range(n - skip): m = p + f * s * (i + .5); plate(k, m, f, a, shape, heat=.28 if shape is NOSE else .16); roll and rollers(k, m, a, u, roll)
        for g in (-1, 1): k.bar(p + a * g * .305 - u * DROP, e + a * g * .305 - u * DROP, .012, .022, "cast_iron", up=u, edge=0, heat=.2, tone=.5); [pin(k, p + f * s * (i + .5), f, a, u, g, min(6, roll - 1)) for i in range(n - skip if roll else 0)]

def tips(k, name, m0, f0, m1, f1, a=X, roll=8, shape=NOSE):
    """One plate on its way through a bend: from m0, where it points along f0, to m1 and f1. That is a turn about one point."""
    q = math.atan2(a.dot(f0.cross(f1)), f0.dot(f1)); u = f0.cross(a)
    with k.moves(name, (m0 + m1) / 2 + a.cross(m1 - m0) / (2 * math.tan(q / 2)), a, motion.loop(0, RATE, degrees=round(math.degrees(q), 3)), mates=APRON):
        plate(k, m0, f0, a, shape); roll and rollers(k, m0, a, u, roll); [k.bar(m0 - f0 * P / 2 + a * g * .305 - u * DROP, m0 + f0 * P / 2 + a * g * .305 - u * DROP, .012, .022, "cast_iron", up=u, edge=0, heat=.2, tone=.5) for g in (-1, 1)]; [pin(k, m0, f0, a, u, g) for g in (-1, 1) if roll]

def star(k, at, a, r0, r1, n, wide, mat="cast_iron", turned=0.0, tip=.14, **q):
    """A toothed wheel. tip: half the width of a tooth's end, as a part of the way to the next tooth; 0: pointed."""
    k.extrude([(r * math.cos(t), r * math.sin(t)) for i in range(n) for r, e in ((r0, 0), *(((r1, .5 - tip), (r1, .5 + tip)) if tip else ((r1, .5),))) for t in [turned + (i + e) * math.tau / n]], at - a * wide / 2, at + a * wide / 2, mat, up=Z, edge=0, tone=.5, **q)

def wheels(k, end, way, hand=1, half=HALF, reach=(.352, .352), shaft=SHAFT, more=None, under=True, at=(-1, 1), n=8, held=(-1, 1)):
    """The shaft at one end of a piece, its toothed wheels and the plates that go round with them. way: 1 where the plates go down, -1 where they come up. hand: -1 in a piece that is mirrored; more: what else turns with it; under: other plates pass above; held: on which sides it has a bearing on the iron."""
    e, a, _ = end; d = a.cross(Z); c = e - d * way * shaft - Z * BACK / 2
    with k.moves("front_wheels" if way > 0 else "back_wheels", c, a, motion.loop(0, RATE, degrees=90 * hand), bearing=.13, mates=(*APRON, "pinion")):
        k.lathe([(.015, -reach[0]), (.015, reach[1])], "steel", at=c, rot=onto(a), n=8, tone=.5); [star(k, c + a * s * (half + .005), a, ROUND - .006, ROUND + (.020 if len(at) > 1 else .010), 8, .012, tip=0, heat=.2) for s in at]
        for q in ((0, 90) if way > 0 else (180, 270)) if len(at) > 1 else ((90, -90) if way > 0 else (270,)):      # in the corner one comes up inside: it closes the gap that opens between wedges and straight plates while they move
            m = Matrix.Rotation(math.radians(q), 3, a); u = m @ Z; f = m @ d; hidden = under and q in (0, 180, -90); p = c + u * (.076 if under else BACK / 2); plate(k, p, f, a, FLAT if hidden else LOW if under else NOSE, half, ends=((p - f * .047, a), (p + f * .040, a)) if under else None)
            if not hidden: rollers(k, c + u * BACK / 2, a, u, n, *(((half + .009,) * 2,) if len(at) > 1 else ((half - .004,) * 2, .037)))
        if more: more(c)
    for s in held: bearing(k, c, a * s, cap=s < 0 or not more)

# ---- the frame ----
def stub(k, at, axis, r, h, n, mat="steel", foot=False, **q):
    """A short round piece that sits on something: its foot, which nobody sees, is left open."""
    way = -1 if k.frame.to_3x3().determinant() < 0 else 1      # in a mirror the corners of a face run the other way round
    k.add([(r * math.cos(i * math.tau / n), r * math.sin(i * math.tau / n), z) for z in (0, h) for i in range(n)], [f[::way] for f in [[i, (i + 1) % n, n + (i + 1) % n, n + i] for i in range(n)] + [list(range(n, 2 * n))] + [list(range(n))[::-1]] * foot], mat, m=Matrix.Translation(at) @ onto(axis).to_4x4(), back=False, **q)
def disc(k, at, axis, r, n, mat): k.add([Vector(at) + onto(axis) @ Vector((r * math.cos(i * math.tau / n), r * math.sin(i * math.tau / n), 0)) for i in range(n)], [list(range(n))], mat, tone=.5, back=False)
def rivet(k, at, axis, r=.015, mat="paint", n=5):
    """A round head in five triangles."""
    way = -1 if k.frame.to_3x3().determinant() < 0 else 1; k.add([(r * math.cos(i * math.tau / n), r * math.sin(i * math.tau / n), 0) for i in range(n)] + [(0, 0, r * .42)], [[i, (i + 1) % n, n][::way] for i in range(n)], mat, m=Matrix.Translation(at) @ onto(axis).to_4x4(), smooth=True, tone=.5, back=False)
def nut(k, at, axis, r=.011, n=6): stub(k, at, axis, r * k.style.bolt, r * k.style.bolt * .8, n)

def bearing(k, c, out, cap=True):
    """Carries one end of a shaft, c its middle: a cast flange with two bolts on the side iron, and a brass cap to grease it by."""
    with k.face(c + out * (RAIL + .012), out):
        k.extrude([(-.048, -.012), (-.018, -.032), (.018, -.032), (.048, -.012), (.048, .012), (.018, .032), (-.018, .032), (-.048, .012)], (0, 0, 0), (0, 0, .014), "cast_iron", up=Y, edge=0)
        if cap: k.lathe([(.021, 0), (.017, .018)], "brass", at=(0, 0, .013), n=8)
        [nut(k, (e * .035, 0, .014), Z, .008, 4) for e in (-1, 1)]

def tightener(k, y, way=Y):
    """On the long pieces a screw on each side pulls the bearings of the back shaft, so that the chains stay tight. y: where that shaft lies; way: from the middle of the piece to it."""
    for s in (-1, 1): p = Vector((.5 + s * (RAIL + .031), y, H - BACK / 2)); k.lathe([(.008, 0), (.008, .150)], "steel", at=p - way * .195, rot=onto(way), n=6); k.box((.034, .014, .056), "cast_iron", at=p - way * .150 - Z * .028, bevel=0); nut(k, p - way * .157, -way, .013)

def flip(o, s): return [(s * (RAIL + x), z) for x, z in (o if s > 0 else o[::-1])]
def irons(k, path, sides=(-1, 1), guide=None, track=None, lower=None, low=LOWER):
    """The side irons, the cream guides above them, and what the rollers run on: track above, lower for the way back, each a path of its own."""
    for s in sides:
        sweep(k, path, flip(SIDE, s), "paint"); sweep(k, guide or path, flip(GUIDE, s), "trim", tone=.5)
        if track: sweep(k, track, flip(TRACK, s), "steel")
        if lower: sweep(k, lower, flip(low, s), "paint")

def stay(k, p, a, u, sides=(-1, 1)):
    """What holds the guide on the side iron."""
    m = Matrix((a.cross(u), a, u)).transposed()
    for s in sides: k.box((.038, .012, .148), "paint", at=p + a * s * (RAIL + .019) + u * -.072, rot=m, bevel=0); nut(k, p + a * s * (RAIL + .025) + u * -.050, a * s, .010, 5)

def sill(k):
    """Under the first plate where no plate comes up round a wheel: it closes the gap that opens there while the plates move on. It hangs on a bar below the chains."""
    k.box((.590, .120, .030), "steel", at=(.5, .939, H - .0425), bevel=0, heat=.2); k.box((.688, .016, .026), "paint", at=(.5, .950, H - .066), bevel=0)

def shoe(k, at, rot, way, bolts):
    """The cast shoe that all posts stand in, in two steps, with half the triangles of the kit's. way: where its bolts lie."""
    k.box((.12, .12, .016), "cast_iron", at=at, rot=rot, bevel=0); k.box((.092, .092, .026), "cast_iron", at=at + Z * .016, rot=rot, bevel=0, taper=.86); [nut(k, at + way.normalized() * e * .066 + Z * .016, Z, .010, 5) for e in bolts]

def legs(k, p, a, sides=(-1, 1), tie=True, out=.037, bolts=(-1, 1)):
    """A pair of legs at p, outside the side irons."""
    d = a.cross(Z); m = Matrix((a, Z.cross(a), Z)).transposed()
    for s in sides: q = p + a * s * (RAIL + out); f = Vector((q.x, q.y, 0)) + a * s * (.010 if out > .03 else 0); k.beam((q.x, q.y, .010), (q.x, q.y, p.z - .045), .046, "L", up=d if s > 0 else -d, edge=0); shoe(k, f, m, a * s - d * s, bolts)
    if tie: [k.box((2 * (RAIL + out) + .036, .010, .040), "paint", at=(p.x, p.y, z), rot=m, bevel=0) for z in ([.14] if p.z < .8 else [.14, .62])]

def sign(k, at, turn=0, rot=None, side=1):
    """An arrow on a plate beside the guide, as on the ports of machines: the way things go. A strut holds it on the side iron. side: -1 where that lies to its +x."""
    with k.place(at, turn, rot):
        with k.place((0, 0, .012), rot=Matrix.Rotation(side * math.radians(32), 3, "Y")): k.box((.13, .15, .010), "paint", at=(0, 0, -.010), bevel=0); k.arrow((0, 0, 0), "out", .115)      # it leans outwards: that is where people walk
        k.bar((-side * .080, 0, -.135), (side * .010, 0, -.006), .022, .008, "paint", up=Z, edge=0)

def ends(k, *ways):
    """Ports: (name, way, place, facing)."""
    for name, way, at, facing in ways: k.port("item", name, at, facing, way=way)

def motor(k, at, axis, r, half, up, stand=None, n=12, ribs=10):
    """An electric motor with a quarter of the triangles of the kit's: ribs all round, two end shields, and on the side `up` the box where the wire comes in, in a pipe out of the floor. stand: the height of what it is bolted on, by two cast blocks on a plate; without it, it hangs."""
    at = Vector(at)
    with k.face(at, axis, up):
        k.extrude([(q * math.cos((i + e) * math.tau / ribs), q * math.sin((i + e) * math.tau / ribs)) for i in range(ribs) for q, e in ((r * .83, 0), (r, .32), (r, .68))], (0, 0, -half * .60), (0, 0, half * .60), "paint", up=Y, edge=0, heat=.12); k.box((half * .66, r * .54, half * .66), "paint", at=(0, r * 1.06, -half * .33), bevel=0, heat=.12)
        for e in (-1, 1): k.lathe([(r * 1.04, e * half * .55), (r * 1.04, e * half * .76), (r * .40, e * half)], "paint", n=n, heat=.12)
    if stand is not None:
        k.box((half * 1.56, r * 2.3, .012), "cast_iron", at=(at.x, at.y, stand), bevel=0)
        for e in (-1, 1): k.box((.034, r * 1.9, at.z - r * .78 - stand), "cast_iron", at=(at.x + e * half * .44, at.y, stand), bevel=0, taper=(1, .74)); nut(k, (at.x + e * half * .65, at.y - r * .86, stand + .012), Z, .010, 5)
    p = at + Vector(up) * r * 1.46; k.lathe([(.011, 0), (.011, p.z)], "steel", at=(p.x, p.y, 0), n=6); k.lathe([(.027, 0), (.022, .020)], "cast_iron", at=(p.x, p.y, 0), n=6)

def mark(k, at, wide):
    """The works' plate as on every machine, two mountains in a ring, with a third of the kit's triangles."""
    h, w = wide * .52, wide / 2; c = h * .19; u, v = w * .92, h * .42
    with k.face(at, -Y):
        k.box((wide, h, .005), "brass", bevel=0); flat = lambda pts, z, mat, fs=None: k.add([(x, y, z) for x, y in pts], fs or [list(range(len(pts)))], mat, tone=.5, back=False)
        flat([(-u, c - v), (c - u, -v), (u - c, -v), (u, c - v), (u, v - c), (u - c, v), (c - u, v), (-u, v - c)], .0066, "dark"); flat([(r * h * math.cos(i * math.pi / 6), r * h * math.sin(i * math.pi / 6)) for r in (.34, .27) for i in range(12)], .0084, "brass", [[i, (i + 1) % 12, 12 + (i + 1) % 12, 12 + i] for i in range(12)])
        flat([(x * h, y * h) for x, y in ((-.225, -.12), (.225, -.12), (.11, .07), (.05, 0), (-.06, .16))], .0084, "brass"); [flat([(e * .42 * h - .002, -.02 * h), (e * .84 * h, -.02 * h), (e * .84 * h, .02 * h), (e * .42 * h - .002, .02 * h)][::e], .0084, "brass") for e in (-1, 1)]

# ---- the pieces ----
def there(y0, y1, z=H): return Vector((.5, y0, z)), Vector((.5, y1, z))
def run(k, length):
    path, n, free = straight(length, 0), round(length / P), .235; stretch(k, "plates", *there(length, 0), n); stretch(k, "plates_back", *there(0, length, H - BACK), n, roll=0, shape=FLAT)
    irons(k, path, track=straight(length - free, free), lower=down(path)); wheels(k, path[1], 1); wheels(k, path[0], -1)
    for i in range(round(length)): y = i + .5; stay(k, Vector((.5, y - .21, H)), X, Z); stay(k, Vector((.5, y + .21, H)), X, Z)
    for y in ([.5] if length < 2 else [.5, 2.0, 3.5]): legs(k, Vector((.5, y, H)), X)
    length > 2 and tightener(k, length - SHAFT)
    for y in ([] if length < 2 else [1.25, 2.75]): [k.box((.012, .20, .066), "paint", at=(.5 + s * (RAIL + .018), y, H - .118), bevel=0) for s in (-1, 1)]; [nut(k, (.5 + s * (RAIL + .024), y + e * .06, H - .085), (s, 0, 0)) for s in (-1, 1) for e in (-1, 1)]      # where two side irons are joined
    for y, s in ([(.5, 1)] if length < 2 else [(1.0, -1), (3.0, 1)]): sign(k, (.5 + s * .425, y, H + .085), side=s)
    ends(k, ("in", "in", (.5, length, H), "+y"), ("out", "out", (.5, 0, H), "-y")); k.collide((.13, 0, 0), (.87, length, .52))

def corner(k, hand=1):
    """To the right as you look at its front; the other hand is its mirror."""
    C = Vector((1, 1, 0)); at = lambda t, z=H: (turned(t)[0] + Z * (z - H), turned(t)[1])
    for name, z, way, shape in (("plates", H, 1, NOSE), ("plates_back", H - BACK + .009, -1, FLAT)):
        with k.moves(name, C + Z * z, (0, 0, 1), motion.loop(0, RATE, degrees=15 * way * hand), mates=APRON):
            for i in range(6):
                (p, a), (q, b), (m, c) = at((i + (way < 0)) / 6, z), at((i + (way > 0)) / 6, z), at((i + .5) / 6, z); plate(k, m, c.cross(Z) * way, c, shape, ends=((p, a), (q, b)), half=HALF if way > 0 else .325)
                if way > 0:
                    stub(k, m + c * .305 - Z * DROP, c, ROLL, .028, 6, heat=.2, tone=.5)
                    for e in (.25, .75): p, a = at((i + e) / 6); stub(k, p - a * .304 - Z * DROP, -a, ROLL, .030, 7, heat=.2, tone=.5)      # the wide end of a wedge runs on two rollers
                    for e, x in ((.5, .3056), (.95, .3122)): p, a = at((i + e) / 6); disc(k, p - a * x - Z * DROP, -a, .0085, 5, "steel")
            if way > 0: [sweep(k, curve(6), [(s * x, z) for x, z in ((.299, -.0375), (.311, -.0375), (.311, -.0015), (.299, -.0015))[::s]], "cast_iron", heat=.2, tone=.5) for s in (-1, 1)]      # the links between the rollers, so high that nobody looks through under the plates
    irons(k, curve(7), (-1,), guide=curve(10), track=curve(4, .2, .8), lower=down(curve(5))); irons(k, curve(4), (1,), track=curve(2, .3, .7), lower=down(curve(3))); [wheels(k, turned(t), way, hand, .24, (.352, .345), at=(0,), held=(-1,)) for t, way in ((1, 1), (0, -1))]
    k.extrude([(.836, .836), (.932, .836), (.932, .861), (.8904, .8904), (.861, .932), (.836, .932)], (0, 0, H - .133), (0, 0, H - .067), "cast_iron", up=Y, edge=0)      # one casting on the inner iron carries the inner ends of both shafts
    for t in (.27, .73): p, a, _ = turned(t); stay(k, p, a, Z, (-1,))
    for t in (.14, .86): p, a, _ = turned(t); legs(k, p, a, sides=(-1,), tie=False, bolts=(1,))
    p, a, _ = turned(.2); stay(k, p, a, Z, (1,)); p, a, _ = turned(.5); legs(k, p, a, tie=False, out=.030, sides=(1,), bolts=(-1,)); legs(k, p, a, tie=False, sides=(-1,), bolts=(1,)); sign(k, p - a * .425 + Z * .085, 45, side=-1)
    ends(k, ("in", "in", (.5, 1, H), "+y"), ("out", "out", (1, .5, H), "+x")); k.collide((.13, .13, 0), (1, 1, .52))

def other_hand(k):
    with k.place((1, 0, 0), mirror=True): corner(k, -1)

def slope(k, falls=False):
    """Climbs towards the front. Two plates lie level at each end, 29 on the slope between; there they are half a millimetre further apart, so that it comes out even. falls: the other piece, which goes down towards the front; its motor sits under the back, the upper end, and holds the plates back."""
    lo, hi = (H + 1, H) if falls else (H, H + 1); yy = lambda y: 4 - y if falls else y; back = lambda line: line[::-1] if falls else line; inside = -Y if falls else Y          # how high it is behind and in front; all that belongs to the upper end stands at the other end
    foot, head, n = Vector((.5, 4 - 2 * P, lo)), Vector((.5, 2 * P, hi)), 29; d = (head - foot).normalized(); u = d.cross(X); s = (head - foot).length / n; F = -Y
    for low in (0, 1):
        z = -Z * BACK * low; b = "back_" if low else ""; q = dict(roll=0, shape=FLAT) if low else {}; a0, a1, b0, b1 = (v + z for v in (Vector((.5, 4, lo)), foot, head, Vector((.5, 0, hi))))
        if not low: stretch(k, "plates_foot", a0, a1, 2, skip=1); tips(k, "bend_foot", a1 - F * P / 2, F, a1 + d * P / 2, d); stretch(k, "plates", a1, b0, n, skip=1); tips(k, "bend_head", b0 - d * P / 2, d, b0 + F * P / 2, F); stretch(k, "plates_head", b0, b1, 2)
        else: stretch(k, "back_head", b1, b0, 2, skip=1, **q); tips(k, "back_bend_head", b0 + F * P / 2, -F, b0 - d * P / 2, -d, **q); stretch(k, "plates_back", b0, a1, n, skip=1, **q); tips(k, "back_bend_foot", a1 + d * P / 2, -d, a1 - F * P / 2, -F, **q); stretch(k, "back_foot", a1, a0, 2, **q)
    m = (d + F).normalized().cross(X); path = [(Vector((.5, 4, lo)), X, Z), (foot, X, m), (head, X, m), (Vector((.5, 0, hi)), X, Z)]; on = lambda y: foot + (head - foot) * ((foot.y - y) / (foot.y - head.y))
    irons(k, path, track=[(on(y), X, u) for y in (3.70, .36)], lower=down(path, .005)); wheels(k, *((path[-1], 1) if falls else (path[0], -1))); tightener(k, yy(4 - SHAFT), inside)
    gx, ra, rb, m = .420, .103, .042, Vector((.66, yy(.180), H + .630)); wheels(k, *((path[0], -1) if falls else (path[-1], 1)), reach=(.352, gx + .035), more=lambda c: k.pulley(c + X * gx, X, ra, .05)); a, b = Vector((.5 + gx, yy(SHAFT), H + 1 - BACK / 2)), Vector((.5 + gx, m.y, m.z))      # what climbs needs a motor of its own: under the head, on a shelf between the last legs, it turns the end shaft by a belt; its wire comes up in a pipe clipped to the cross pieces
    with k.moves("motor_pulley", b, X, motion.turn(RATE / 4 * ra / rb), bearing=.03): k.pulley(b, X, rb, .05); k.lathe([(.012, m.x + .11 - b.x), (.012, .035)], "steel", at=b, rot=onto(X), n=8)
    k.belt_drive(a, ra, b, rb, X, .042, turns=RATE / 4); motor(k, m, X, .078, .130, inside, m.z - .105); z = m.z - .105; k.box((.34, .240, .012), "paint", at=(m.x, yy(.185), z - .012), bevel=0); k.box((.748, .012, .110), "paint", at=(.5, yy(.311), z - .118), bevel=0); [k.box((.044, .034, .024), "cast_iron", at=(m.x, yy(.296), h), bevel=0) for h in (.148, .628, z - .080)]
    for e in (-1, 1): x = m.x + e * .13; k.extrude(back([(yy(.306), z - .110), (yy(.306), z - .006), (yy(.075), z - .006), (yy(.075), z - .024)]), (x - .005, 0, 0), (x + .005, 0, 0), "paint", up=Z, edge=0)
    for y in (3.45, 2.85, 2.25, 1.65, 1.05, .45): stay(k, on(yy(y)), X, u)
    for y in (3.55, 2.45, 1.35, .31): legs(k, on(yy(y)) - Z * .02, X)
    for y, e in ((3.0, 1), (.8, -1)): sign(k, on(y) + X * .425 * e + u * .085, rot=Matrix((X, -d, u)).transposed(), side=e)
    for e in (-1, 1): x = .5 + e * (RAIL + .062); k.bar((x, yy(2.45), .20), (x, yy(1.35), on(yy(1.35)).z - .22), .034, .010, up=X, edge=0); k.bar((x, yy(1.35), .20), (x, yy(.31), 1.24), .034, .010, up=X, edge=0)      # the tall legs are braced
    ends(k, ("in", "in", (.5, 4, lo), "+y"), ("out", "out", (.5, 0, hi), "-y")); [k.collide((.13, i if falls else 3 - i, 0), (.87 if i < 3 else .94, (i if falls else 3 - i) + 1, z)) for i, z in enumerate((.78, 1.05, 1.32, 1.52))]

def roller(k, p, a, half, hold, r=.025, n=10, low=2):
    """A roller whose top is at p, half: half its length; its axle goes on to `hold` on both sides. What nobody sees from above, the lowest part of both, is left out."""
    b, c = a.cross(Z), p - Z * r; way = 1 if k.frame.to_3x3().determinant() < 0 else -1; arc = [b * r * math.sin(t) + Z * r * math.cos(t) for t in [(i - (n - 2 * low) / 2) * math.tau / n for i in range(n - 2 * low + 1)]]; m = len(arc)
    k.add([c + a * s * half + o for s in (-1, 1) for o in arc], [[i, m + i, m + i + 1, i + 1][::way] for i in range(m - 1)], "steel", heat=.2, smooth=True, tone=.5, back=False); [k.add([c + a * s * half + o for o in arc], [list(range(m))[::-way * s]], "steel", heat=.2, tone=.5, back=False) for s in (-1, 1)]
    k.add([c + a * s * hold + b * x + Z * z for s in (-1, 1) for x, z in ((-.009, -.009), (.009, -.009), (.009, .009), (-.009, .009))], [[i, (i + 1) % 4, 4 + (i + 1) % 4, 4 + i][::way] for i in (1, 2, 3)], "steel", tone=.5, back=False)

def table(k, through, ways):
    """The frame of splitter and merger: a square bed on four legs. ways: whether things come in or go out, for each side from the front on to the right; through: the sides where plates go through, the others have rollers."""
    for q, way in enumerate(ways):
        with k.place((.5, .5, 0), turn=q * 90):
            if q in through: k.box((.87, .010, .040), "paint", at=(0, -.438, .14), bevel=0)
            else: k.beam((-.488, -.478, H - .100), (.488, -.478, H - .100), .076, "U", wide=.036, edge=0); [roller(k, Vector((0, y, H)), X, .306, .345) for y in (-.4705, -.4065)]
            c = Vector((-.438, -.438, 0)); k.beam(c + Z * .010, c + Z * (H - .007), .052, "O", edge=.005); shoe(k, c, None, X + Y, (-1,)); k.extrude([(-.4905, H - .140), (-.362, H - .140), (-.362, H + .066), (-.4905, H - .0075)], (.362, 0, 0), (.4905, 0, 0), "paint", up=Z, edge=0)      # the head of plate bolted on it, slanted like a desk
            for x, z in ((-.470, H - .118), (-.384, H - .118)): rivet(k, (x, -.4905, z), -Y, .014, "steel"); rivet(k, (-.4905, x, z), -X, .014, "steel")
            path = [(Vector((-RAIL, -.5, H)), X, Z), (Vector((-RAIL, -RAIL, H)), X + Y, Z), (Vector((-.5, -RAIL, H)), Y, Z)]; sweep(k, path, [(-.030, -.135), (0, -.135), (0, .075), (-.030, .075)], "paint"); sweep(k, path, GUIDE, "trim", tone=.5)
            with k.place((.43, -.43, H + .029), rot=Matrix.Rotation(math.atan2(.078, .1365), 3, "X")): k.box((.116, .128, .009), "paint", at=(0, 0, -.004), bevel=0); k.arrow((0, 0, .005), way, .100); [nut(k, (e * .046, -.053, .005), Z, .007, 4) for e in (-1, 1)]      # the enamel plate with the arrow, as on every port

def splitter(k):
    table(k, (), ("out", "out", "in", "out")); C = Vector((.5, .5, 0)); big, small, teeth, few = .330, .0458, 36, 5; pin = C + (X - Y).normalized() * (big + small)
    for q in range(4):                                                                      # plates between the round table and the rollers, riveted down; one has a pocket for the pinion
        arc = [(.352, t) for t in (0, 22.5, 45, 67.5, 90)] if q != 1 else [(.352, 0), (.352, 22.5), (.352, 34.5), (.405, 36.5), (.437, 40.5), (.437, 49.5), (.405, 53.5), (.352, 55.5), (.352, 67.5), (.352, 90)]
        with k.place(C, turn=q * 90): k.extrude([(-.376, -.376), (0, -.376)] + [(-r * math.sin(math.radians(t)), -r * math.cos(math.radians(t))) for r, t in arc] + [(-.376, 0)], (0, 0, H - .020), (0, 0, H - .009), "cast_iron", up=Y, edge=0, heat=.2); [rivet(k, (x, y, H - .009), Z, .012, "steel") for x, y in ((-.345, -.225), (-.225, -.345))]
    with k.moves("turntable", C + Z * H, (0, 0, 1), motion.setting(-90, 90, run=.5), mates=("table_pinion",)):
        top, low, m = H - .016, H - .054, teeth // 2; at = lambda r, i, z: C + Vector((r * math.cos(-math.pi / 4 + i * math.tau / teeth), r * math.sin(-math.pi / 4 + i * math.tau / teeth), z)); n = 2 * teeth
        k.add([at(.3385 if i % 2 == 0 else .3205, i / 2, z) for z in (low, top) for i in range(n)] + [at(.300, 2 * i, z) for z in (low, top) for i in range(m)], [[i, (i + 1) % n, n + (i + 1) % n, n + i] for i in range(n)] + [[2 * n + (i + 1) % m, 2 * n + i, 2 * n + m + i, 2 * n + m + (i + 1) % m] for i in range(m)] + [[n + (4 * i + j) % n for j in range(5)] + [2 * n + m + (i + 1) % m, 2 * n + m + i] for i in range(m)], "trim", tone=.5, back=False)      # the ring the rollers' axles sit in, with teeth all round
        k.add([at(.304, i * 3, H - .055) for i in range(12)], [list(range(12))], "cast_iron", heat=.2, tone=.5); [roller(k, C + Y * i * .112 + Z * H, X, math.sqrt(.300 ** 2 - (abs(i) * .112 + .025) ** 2) - .022, math.sqrt(.306 ** 2 - (i * .112) ** 2), .026) for i in (-2, -1, 0, 1, 2)]
        for e in (-1, 1): k.extrude([(e * x, e * y) for x, y in ((-.158, -.254), (.158, -.254), (.095, -.288), (0, -.303), (-.095, -.288))][::-1], C + Z * (H - .030), C + Z * (top - .001), "cast_iron", up=Y, edge=0, heat=.2)
        k.arrow(C + Vector((0, -.2780, top - .001)), "out", .046)
    with k.moves("table_pinion", pin + Z * H, (0, 0, -1), motion.setting(-90 * teeth / few, 90 * teeth / few, run=.5), bearing=.03, mates=("turntable",)):
        k.extrude([(r * math.cos(t), r * math.sin(t)) for i in range(few) for r, e in ((small - .011, 0), (small + .009, .5)) for t in [math.pi * .75 + (i + e) * math.tau / few]], pin + Z * low, pin + Z * top, "steel", up=Y, edge=0); k.lathe([(.013, .345), (.013, H - .009)], "steel", at=pin, n=5)
    k.bar(C - X * .475 + Z * .372, C + X * .475 + Z * .372, .10, .03, up=Z); k.lathe([(.06, .380), (.06, H - .0555)], "cast_iron", at=C, n=10); k.bar(pin - Y * .205 + Z * .365, pin + Y * .260 + Z * .365, .09, .014, up=Z); motor(k, pin + Z * .262, Z, .066, .098, -Y, None, 7, 5)      # a bar carries the table, another the motor under the pinion
    ends(k, ("in", "in", (.5, 1, H), "+y"), ("out", "out", (.5, 0, H), "-y"), ("left", "out", (0, .5, H), "-x"), ("right", "out", (1, .5, H), "+x")); k.collide((.02, .02, 0), (.98, .98, .52))

def merger(k):
    table(k, (0, 2), ("out", "in", "in", "in")); stretch(k, "plates", *there(1, 0), 8, roll=0); stretch(k, "plates_back", *there(0, 1, H - BACK), 8, roll=0, shape=FLAT)
    for s in (-1, 1): s > 0 and sill(k); [k.box((.036, .94, .012), "steel", at=(.5 + s * .320, .5, H + z - .0125), bevel=0) for z in (-.031, .0085 - BACK)]; k.box((.030, .70, .203), "paint", at=(.5 + s * .351, .5, H - .215), bevel=0); k.box((.068, .66, .010), "steel", at=(.5 + s * .3475, .5, H - .006), bevel=0, heat=.2)      # the sills the things slide over
    for s, side in ((-1, "left_flap"), (1, "right_flap")):                                       # a flap on each side, hinged beside the plates, and the head that turns it
        p = Vector((.5 + s * .330, .5 + .23, H + .012)); k.lathe([(.010, -.03), (.010, .12)], "steel", at=p, n=6)
        with k.moves(side, p, (0, 0, 1), motion.setting(0, -s * 62, run=0), bearing=.04): k.bar(p + Vector((0, -.005, .052)), p + Vector((0, -.445, .052)), .095, .014, "trim", up=X, edge=.004, tone=.5); k.lathe([(.018, 0), (.018, .10)], "trim", at=p, n=8); [k.bar(p + Vector((-g * .010, -.025, z)), p + Vector((-g * .010, -.435, z)), .014, .012, "trim", up=X, edge=0, tone=.5) for g in (-1, 1) for z in (.020, .084)]
        k.lathe([(.034, .108), (.034, .152), (.022, .164)], "cast_iron", at=p, n=10); f = Vector((.5 + s * .348, .848, H)); k.box((.026, .026, .075), "paint", at=f + Z * .070, bevel=0); k.bar(f + Z * .139, p + Z * .127, .026, .012, "paint", up=Z, edge=0); w = Vector((.5 + s * .377, .877, 0)); k.pipe([w + Z * H, w + Z * (H + .125), p + Vector((s * .026, .010, .125))], .009, "steel", n=10, bend=0)
    ends(k, ("in", "in", (.5, 1, H), "+y"), ("out", "out", (.5, 0, H), "-y"), ("left", "in", (0, .5, H), "-x"), ("right", "in", (1, .5, H), "+x")); k.collide((.02, .02, 0), (.98, .98, .52))

def end(k):
    y0, big, small, teeth, few, gx = 1.5 * P, .160, .050, 16, 5, .420; path = straight(1, .115); axis = Vector((.5, y0, H - BACK / 2)); dz = .205; pin = axis + Vector((0, math.sqrt((big + small) ** 2 - dz ** 2), -dz)); q = math.atan2(pin.z - axis.z, pin.y - axis.y)
    stretch(k, "plates", *there(1, 2 * P), 6, roll=6); stretch(k, "plates_back", *there(P, 1, H - BACK), 7, roll=0, shape=FLAT)
    def gear(c): star(k, c + X * gx, X, big - .010, big + .010, teeth, .024, turned=q - .5 * math.tau / teeth); stub(k, c + X * (gx + .012), X, .126, .004, 12, "trim", tone=.5); stub(k, c + X * (gx - .012), -X, .126, .004, 10, "trim", tone=.5); stub(k, c + X * (gx + .016), X, .034, .012, 6, "cast_iron", tone=.5); [disc(k, c + X * (gx + .0178) + (Y * math.cos(t) + Z * math.sin(t)) * .080, X, .026, 7, "dark") for t in (.3, .3 + math.pi / 2, .3 + math.pi, .3 + 1.5 * math.pi)]
    irons(k, path, guide=straight(1, .19), track=straight(1, y0 + .11), lower=down(straight(1, y0)), low=[(-.027, -.026), (.014, -.026), (.014, .0085), (-.027, .0085)]); wheels(k, (Vector((.5, 0, H)), X, Z), 1, reach=(.352, gx + .02), shaft=y0, more=gear, under=False, n=6)
    stay(k, Vector((.5, .62, H)), X, Z); sill(k); legs(k, Vector((.5, .86, H)), X, tie=False, bolts=(1,)); legs(k, Vector((.5, .32, H)), X, bolts=(1,))
    motor(k, Vector((.69, pin.y, pin.z)), X, .078, .130, -Y, 0, 10, 9)
    with k.moves("pinion", pin + X * gx, (-1, 0, 0), motion.turn(RATE / 4 * teeth / few), bearing=.03, mates=APRON): star(k, pin + X * gx, X, small - .010, small + .010, few, .030, "steel", turned=q + math.pi); k.lathe([(.012, .30), (.012, gx + .03)], "steel", at=pin, rot=onto(X), n=6, tone=.5)
    for s in (-1, 1): k.box((.026, .044, .222), "paint", at=(.5 + s * .361, .172, H - .062), bevel=0); nut(k, (.5 + s * .24, .152, H + .100), -Y, .012, 5)
    k.box((.732, .026, .130), "cast_iron", at=(.5, .180, H + .028), bevel=0, heat=.28); k.box((.70, .016, .104), "paint", at=(.5, .160, H + .041), bevel=0); mark(k, (.5, .152, H + .093), .16)
    sign(k, (.075, .62, H + .085), side=-1); ends(k, ("in", "in", (.5, 1, H), "+y")); k.hand("take off", (.5, .3, H + .1)); k.collide((.06, .04, 0), (.94, 1, .60))

PIECES = {"hot_1": dict(cells=(1, 1, 1), build=lambda k: run(k, 1), triangles=2000), "hot_4": dict(cells=(1, 4, 1), build=lambda k: run(k, 4), triangles=8000), "hot_right": dict(cells=(1, 1, 1), build=corner, triangles=2000), "hot_left": dict(cells=(1, 1, 1), build=other_hand, triangles=2000),
          "hot_slope": dict(cells=(1, 4, 2), build=slope, triangles=8000), "hot_slope_down": dict(cells=(1, 4, 2), build=lambda k: slope(k, True), triangles=8000), "hot_splitter": dict(cells=(1, 1, 1), build=splitter, triangles=2000), "hot_merger": dict(cells=(1, 1, 1), build=merger, triangles=2000), "hot_end": dict(cells=(1, 1, 1), build=end, triangles=2050)}
# for the pictures: down the slope towards the front, round the corner, through merger and splitter; from there to an end in front, up the slope to the back, and straight on round a corner to another end; the long piece stands beside it
LAYOUT = [("hot_4", (0, 1, 0), 0), ("hot_slope_down", (2, 2, 0), 0), ("hot_right", (2, 1, 0), 0), ("hot_merger", (3, 1, 0), 1), ("hot_splitter", (4, 1, 0), 1), ("hot_end", (4, 0, 0), 0), ("hot_slope", (4, 2, 0), 2), ("hot_1", (5, 1, 0), 1), ("hot_left", (6, 1, 0), 1), ("hot_end", (6, 0, 0), 0)]
