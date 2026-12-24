"""Fans, a set of three that move air: out of a hall that gets too hot, into a furnace that needs wind.
wall_fan, 2 x 1 x 2 m, a disc fan of about 1915, fills an opening in a wall, .3 m thick, in the middle of its cell: anchor bolts hold a frame of channel iron in the wall; a plate towards the hall and a housing of riveted sheet and angle iron outside are bolted to its two faces; four cast feet hold what stands on a floor. On the plate sits a heavy cast ring with ribs and a round cream mouth. Eight blades of plate, riveted to the arms of a cast hub, draw the hall's air through it. Behind them the motor stands on a shelf in a cast ring, whose three arms end in the rim of the throat; before them three more cast arms carry the bearing at the end of the shaft.
Inside, where people are, hoops and bars of flat iron, riveted where they cross, keep hands out; the wire comes in on a cast bracket, its pipe runs over the plate to the switch. Outside six louvres hang on pins in cast blocks: the wind of the fan lifts them, their arms and the cream rod make them go together, and the rod's weight shuts them when the fan stands.
roof_vent, 2 x 2 x 2 m, stands on a roof over a hole. A curb of riveted plate and angle iron, stiffened by cast knees, keeps rain and snow out; the propeller lies flat in the riveted throat and blows upwards; the air turns under the wide hood and leaves all round through the bird mesh.
A cast ring like the wall fan's ends the throat. Six cast brackets on its flange carry the hood, a cone of riveted plate, and the motor hangs from the crown on a plate: once the brackets are unbolted, a crane lifts it all off by the eye. The step on the curb's side is for whoever climbs up there. The switch stands on a corner of the curb, a pipe takes the wire to the motor.
blower, 2 x 2 x 2 m, a steel plate blower for furnaces, about 1910. Air goes in at the eye, ten vanes that grow out of the hub throw it outwards, the casing grows on its way round and gathers it, and it leaves by the square mouth at the foot: past the damper, through the piece that turns square into round, into the pipe.
The wheel hangs on the end of its shaft; two bearings on trestles carry it, between them is the pulley, and a flat belt comes up from the motor, which slides on rails to pull the belt tight. The small door in the casing is for cleaning, the dial by the lever shows the blast in the pipe."""
FAMILY = "air"
import math
from mathutils import Matrix, Vector
from kit import motion

X, Y, Z, tau = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau
def way(deg, r=1.0, z=0.0): return Vector((math.cos(math.radians(deg)) * r, math.sin(math.radians(deg)) * r, z))
def circle(r, z, n=48): return [way(i * 360 / n, r, z) for i in range(n)]
def square(w, h, z, n=48):
    """The edge of a rectangle, its points at the same angles as those of circle(): the two make a loft."""
    return [Vector((p.x, p.y, 0)) * min(w / 2 / max(abs(p.x), 1e-9), h / 2 / max(abs(p.y), 1e-9)) + Z * z for p in circle(1, 0, n)]
def torus(k, r, z, wire, mat="steel", n=40, m=5, at=(0, 0, 0), **q): k.lathe([(r + wire * math.cos(i * tau / m), z + wire * math.sin(i * tau / m)) for i in range(m)], mat, at=at, n=n, closed=True, **q)

def sq(r, z, c=.006): return [Vector((u * (r - c * (j == e)), v * (r - c * (j != e)), z)) for u, v, e in ((1, 1, 1), (-1, 1, 0), (-1, -1, 1), (1, -1, 0)) for j in (0, 1)]      # a square with cut corners, r: half its width
def rim(k, section, mat="paint", **q):
    """Rolled iron or sheet led round a square. section: pairs of (half the square's width, z), once round."""
    k.loft([sq(r, z) for r, z in section], mat, closed=True, **q)
def stud(k, p, out, size=.0145, mat="paint"): k.lathe([(size, 0), (0, size * .66)], mat, at=p, rot=Vector(out).to_track_quat("Z", "Y").to_matrix(), n=6, cap=False, back=False)      # the head of a rivet, six triangles
def rivets(k, r, z, out, along, sides=(0, 1, 2, 3), size=.0145, mat="paint"):
    """Rivets on such a square, at the places `along` each side: 0 bottom, 1 right, 2 top, 3 left. out: the way they look, on the bottom side."""
    for i in sides:
        with k.place((0, 0, 0), turn=90 * i): [stud(k, (t, -r, z), out, size, mat) for t in along]

def mouth(k, T, z, high, deep, ribs=16, skip=360, at=(0, 0, 0)):
    """A cast ring round a throat of radius T. Its flange lies at height z on a plate, bolts and ribs stand in turn round its barrel; `high` above the plate it has a flat face, and inside that the round mouth in cream, whose lining goes `deep` below the plate. skip: no bolt at every so many degrees, something else stands there."""
    W, F, L, top = T + .050, T + .165, T + .118, z + high
    with k.place(at):
        k.lathe([(F, z - .002), (F, z + .023), (F - .008, z + .031), (W + .014, z + .031), (W, z + .045), (W, top - .048), (W + .012, top - .036), (L, top - .036), (L, top - .009), (L - .009, top), (T + .050, top), (T + .050, top - .03), (T + .012, z - .002)], "paint", n=48, closed=True)
        k.lathe([(T + .056, top - .012), (T + .056, top - .001), (T + .049, top + .004), (T + .034, top + .002), (T + .016, top - .013), (T + .004, top - .042), (T, top - .080), (T, z - deep), (T + .014, z - deep), (T + .016, top - .060)], "trim", n=48, closed=True)
        for i in range(ribs):
            with k.place((0, 0, 0), turn=360 / ribs * (i + .5)): k.casting([(W - .004, z + .026), (F - .004, z + .026), (F - .004, z + .042), (L - .010, top - .033), (W - .004, top - .033)], (0, .011, 0), (0, -.011, 0), up=Z, edge=.004)
            if i * 360 / ribs % skip or skip == 360: k.bolt(way(360 / ribs * i, F - .036, z + .030), Z, .016)

def propeller(k, R, hub=.062):
    """Eight blades of plate, each riveted to an arm of the cast hub; their tips are round like the throat. z looks to where the air comes from, and it turns about z. hub: half its length."""
    pitch = lambda r: math.radians(50 - 28 * max(0, (r / R - .2) / .8) ** .8); thick = lambda r: .036 - .030 * r / R; lift = lambda r: .02 * r + thick(r) / 2 + .003
    def section(d, r, half, t, up=0.0, m=4):
        """Across a blade or its arm at radius r. half: half the angle it covers, seen along the shaft."""
        return [way(d + math.degrees(s * half), r, s * half * r * math.tan(pitch(r)) + .02 * r * (1 - s * s) * (up == 0) + side * t / 2 + up) for side in (1, -1) for j in range(m) for s in [(2 * j / (m - 1) - 1) * side]]
    for i in range(8):
        d = 45 * i + 11; k.loft([section(d, R * q, .285 * e, .010) for q, e in ((.25, .86), (.52, 1), (.955, 1), (1, .92))], "trim")
        k.loft([section(d, r, c / 2 * math.cos(pitch(r)) / r, thick(r), lift(r), 3) for r, c in ((.070, .100), (R * .27, .078), (R * .48, .060), (R * .70, .044))], "cast_iron")
        for q in (.33, .43, .53, .63): r = R * q; stud(k, way(d, r, lift(r) + thick(r) / 2 - .001), Z * math.cos(pitch(r)) - way(d + 90) * math.sin(pitch(r)), .0125, "steel")
    k.lathe([(0, -hub), (.088, -hub), (.098, -hub + .010), (.098, hub - .010), (.088, hub), (.050, hub + .003), (.046, hub + .026), (0, hub + .028)], "cast_iron", n=20, cap=False)

# ---- in a wall ----
def wall_fan(k):
    with k.face((1, .5, 1), -Y):                                                                                    # x to the right, y up, z towards the hall; the wall reaches from z -.15 to .15
        # 1. channel iron in the opening of the wall with its anchor bolts; outside, sheet with a flange is bolted on, its edge is angle iron, riveted
        nine = [i * .21 for i in range(-4, 5)]; five = nine[::2]; r, z = .945, .296
        rim(k, [(.997, -.150), (.997, -.139), (.972, -.136), (.972, .136), (.997, .139), (.997, .150), (.900, .150), (.900, -.150)])
        rim(k, [(q, -h) for q, h in ((.992, .1495), (.992, .160), (r, .160), (r, z + .002), (r - .010, z + .002), (r - .010, .1495))])
        rim(k, [(q, -h) for q, h in ((r + .008, z - .036), (r + .008, z + .005), (r + .005, z + .008), (r - .040, z + .008), (r - .040, z - .001), (r - .001, z - .001), (r - .001, z - .036))])
        rivets(k, r - .016, -z - .008, -Z, nine); rivets(k, r + .008, .015 - z, -Y, nine, (1, 2, 3))
        for i in (1, 2, 3):
            with k.place((0, 0, 0), turn=90 * i): [k.bolt((t, -(r + 1.000) / 2, -.160), -Z, .012) for t in five]; [k.bolt((t, -.971, 0), -Y, .015) for t in (-.42, .42)]; k.box((.100, .009, .092), "paint", at=(0, -.9485, -.256), bevel=0)
        for q in (-.07, .07): rivets(k, .972, q, -Y, (-.90, -.80, .80, .90), (1, 2, 3))
        for q in (-.232, -.186): rivets(k, .953, q, -Y, (-.030, .030), (1, 2, 3))
        # 2. towards the hall a plate, flat iron riveted round its edge and bolted to the channel iron; on it the cast ring with its ribs and its round mouth
        k.loft([square(1.98, 1.98, .1495), circle(.800, .1495), circle(.800, .1615), square(1.98, 1.98, .1615)], "paint", closed=True); rim(k, [(.994, .150), (.994, .171), (.991, .1745), (.929, .1745), (.926, .172), (.926, .1600)])
        for i in range(4):
            with k.place((0, 0, 0), turn=90 * i): [k.bolt((t, -.960, .1740), Z, .0124) for t in (five if i else five[1:4])]
        rivets(k, .960, .1740, Z, [t * .105 for t in range(-9, 10) if t % 4 and (abs(t) < 9)]); mouth(k, .735, .160, .185, .160)
        # 3. three cast arms on the face of the ring carry the bearing before the propeller; between them the guard, three hoops and six bars of flat iron, riveted where they cross
        for d in (30, 150, 270):
            o, q = way(d), way(d + 90); k.loft([[o * u + q * w * a + Z * (h * b + e) for a, b in ((1, 0), (1, .4), (.30, .56), (.22, 1), (-.22, 1), (-.30, .56), (-1, .4), (-1, 0))] for u, w, h, e in ((.055, .066, .072, .312), (.20, .050, .066, .312), (.64, .034, .054, .312), (.735, .046, .042, .340), (.843, .056, .030, .340))], "cast_iron"); [k.bolt(o * .816 + q * e + Z * .3525, Z, .015) for e in (-.034, .034)]
        k.lathe([(0, .296), (.068, .296), (.078, .306), (.078, .376), (.068, .386), (.048, .389), (.045, .406), (.038, .411), (0, .413)], "cast_iron", n=22, cap=False); [k.bolt(way(90 * i, .058, .3865), Z, .010) for i in range(4)]; k.oiler((0, .074, .341), Y)
        for r, n in ((.21, 22), (.385, 34), (.56, 42)): k.lathe([(r + .016, .3145), (r + .016, .3230), (r - .016, .3230), (r - .016, .3145)], "steel", n=n, closed=True)
        for d in (70, 110, 190, 230, 310, 350):
            with k.place((0, 0, 0), rot=Matrix((way(d), Z, way(d - 90))).transposed()): k.band([(.196, .3265, 0), (.690, .3265, 0), (.750, .3525, 0), (.842, .3500, 0)], .009, .036, "steel", edge=0)
            [stud(k, way(d, r, .3305), Z, .0145, "steel") for r in (.21, .385, .56)]; k.bolt(way(d, .816, .3545), Z, .0124)
        # 4. propeller; behind it the motor on its shelf in a cast ring, whose three arms end in the rim of the throat
        with k.moves("fan", (0, 0, .13), Z, motion.turn(180)):
            k.rod((0, 0, .19), (0, 0, .300), .027, "steel", n=14)
            with k.place((0, 0, .13)): propeller(k, .715)
        k.motor((0, 0, -.06), Z, r=.115, length=.23, shaft=.10, drop=.148); k.box((.30, .026, .148), "paint", at=(0, -.160, -.136), bevel=.005)
        k.lathe([(.186, -.095), (.186, .020), (.216, .020), (.226, .010), (.226, -.085), (.216, -.095)], "paint", n=24, closed=True); k.lathe([(.733, .024), (.733, -.088), (.807, -.088), (.807, -.066), (.769, -.058), (.765, .024)], "paint", n=40, closed=True)
        for d in (30, 150, 270):
            o, q = way(d), way(d + 90); k.loft([[o * u + q * w * a + Z * (h * b - .035) for a, b in ((1, .6), (.6, 1), (-.6, 1), (-1, .6), (-1, -.6), (-.6, -1), (.6, -1), (1, -.6))] for u, w, h in ((.205, .040, .055), (.30, .028, .050), (.64, .022, .040), (.75, .036, .045))], "paint"); [k.bolt(o * .782 + q * e + Z * -.088, -Z, .013) for e in (-.035, .035)]
        # 5. the wire comes in at the upper left on a cast bracket, its pipe is clipped to the plate on its way to the switch, and goes on behind the panel to the motor
        k.box((.13, .064, .215), "cast_iron", at=(-.795, .780, .160), bevel=.010); [k.bolt((-.795 + e * .045, .780, .374), Z, .010, "brass") for e in (-1, 1)]; k.wire_port("power", (-.795, .811, .328), Y); k.nameplate((-.800, .656, .1610), Z)
        k.pipe([(-.735, .779, .300), (-.655, .779, .300), (-.600, .950, .207), (.570, .950, .207), (.625, .930, .272), (.680, .930, .272)], .012, "steel", n=8, bend=.05); [k.box((.030, .040, .036), "cast_iron", at=(x, .950, .1730), bevel=.004) for x in (-.32, .32)]
        k.pipe([(.79, .70, .260), (.79, .70, -.099), (.640, .370, -.099), (.240, .139, -.106), (.020, .124, -.106), (.020, .124, -.080)], .012, "steel", n=8, bend=.05); [k.box((.25, .050, .092), "cast_iron", at=(.805, y, .160), bevel=.006) for y in (.650, .890)]
        # 6. louvres outside, curved sheets whose lips lie over each other; their pins turn in cast blocks; on the left (from the hall) the arms, the rod that joins them and its weight
        names = [f"louvre_{i + 1}" for i in range(6)]; h, r = -.222, .075; s, c = r * math.sin(math.radians(35)), r * math.cos(math.radians(35)); slat = [(.005, .030), (-.005, .030), (-.005, 0), (.008, -.09), (.020, -.18), (.026, -.250), (.044, -.276), (.050, -.268), (.036, -.243), (.030, -.178), (.018, -.088), (.005, 0)]
        for i, n in enumerate(names):
            y = .885 - .30 * i
            with k.moves(n, (0, y, h), X, motion.setting(0, 70, run=1), mates=["louvre_rod"]):
                k.extrude(slat, (-.770, y, h), (.862, y, h), "paint", up=Y, edge=0, smooth=True); [k.rod((p, y, h), (q, y, h), .010, "steel", n=6, bevel=0) for p, q in ((-.930, -.75), (.84, .930))]
                k.bar((-.805, y, h), (-.805, y - s * 1.22, h - c * 1.22), .030, .014, "trim", up=X, edge=0); k.rod((-.850, y - s, h - c), (-.792, y - s, h - c), .008, "steel", n=6, bevel=0)
            for x in (-.876, .886): k.box((.036, .074, .037), "cast_iron", at=(x, y, -.245), bevel=0); [k.lathe([(.011, 0), (0, .009)], "steel", at=(x, y + e * .025, -.245), rot=Matrix.Rotation(math.pi, 3, "X"), n=6, cap=False, back=False) for e in (-1, 1)]
        with k.moves("louvre_rod", (-.830, 0, h - c), Y, motion.shifting(0, 2 * s, run=1), mates=names):                 # it goes straight up, the arms swing: so their pins sit in slots, and half way they stand .014 further out
            k.bar((-.830, -.615 - s - .17, h - c - .007), (-.830, .885 - s + .03, h - c - .007), .042, .016, "trim", up=X, edge=0); k.rod((-.830, -.615 - s - .20, h - c - .007), (-.830, -.615 - s - .09, h - c - .007), .028, "cast_iron", n=14)
            for i in range(6): k.add([(-.8392, .885 - .30 * i - s + e * .0095, h - c - .007 + q * .0165) for q, e in ((1, -1), (1, 1), (-1, 1), (-1, -1))], [[0, 1, 2, 3]], "dark", back=False)
        for x, w in ((-.857, .166), (.903, .074)): k.box((w, 1.88, .008), "paint", at=(x, 0, -.209), bevel=0)
        k.box((1.80, .055, .010), "paint", at=(0, -.915, -.2555), bevel=0)
        k.hand("switch", (.79, .70, .42), "+z")
    k.switch_post((1.805, .250, 1.775), -Y, post=False, wire=False, moves="switch", needle="load_needle")
    # 7. cast feet for a fan that stands on a floor: heavy ones with ribs in front, bolted to the plate, two small ones behind
    for x in (.19, 1.81):
        k.box((.25, .235, .030), "cast_iron", at=(x, .2175, 0), bevel=.007); k.box((.23, .042, .235), "cast_iron", at=(x, .319, .010), bevel=.007); [k.casting([(.112, .026), (.302, .026), (.302, .228), (.268, .228), (.215, .110), (.112, .052)], (x + e - .010, 0, 0), (x + e + .010, 0, 0), "cast_iron", up=Z, edge=.004) for e in (-.055, .055)]
        [k.bolt((x + e, .150, .029), Z, .015) for e in (-.095, .095)]; [k.bolt((x + e, .299, .195), -Y, .0124) for e in (-.092, 0, .092)]; k.bolt((x, .150, .029), Z, .015)
        y = .804; k.box((.15, .21, .022), "cast_iron", at=(x, y + .075, 0), bevel=.004); k.box((.13, .0255, .098), "cast_iron", at=(x, y + .005, .002), bevel=0); k.extrude([(y + .165, .02), (y + .014, .086), (y + .014, .02)], (x - .009, 0, 0), (x + .009, 0, 0), "cast_iron", up=Z, edge=0)
        [k.bolt((x + e * .050, y + .130, .022), Z, .0124) for e in (-1, 1)]; [k.bolt((x + e * .042, y + .017, .068), Y, .012) for e in (-1, 1)]
    k.collide((0, .06, 0), (2, 1, 2))

# ---- on a roof ----
def roof_vent(k):
    c = Vector((1, 1, 0)); half = lambda z: .893 - .078 * z                                                          # half: how far the curb's plates stand from the middle at height z; they lean inwards
    # 1. flange on the roof; curb of plate with angle iron at its corners, straps over its joints and flat iron round its foot, all riveted; cast knees hold the deck, whose edge is angle iron; a step on its side
    for e in (-1, 1):
        k.box((1.97, .13, .016), "paint", at=(1, 1 + e * .92, 0), bevel=.004); k.box((.13, 1.72, .016), "paint", at=(1 + e * .92, 1, 0), bevel=.004)
        for t in (-.80, -.27, .27, .80): k.bolt((1 + t, 1 + e * .948, .016), Z, .0124); k.bolt((1 + e * .948, 1 + t, .016), Z, .0124)
    with k.place(c):
        k.loft([sq(half(.004), .004), sq(half(.445), .445)], "paint"); k.loft([sq(.892, .440), sq(.892, .474)], "paint"); rim(k, [(.902, .412), (.902, .480), (.899, .4835), (.850, .4835), (.850, .472), (.890, .472), (.890, .412)]); rivets(k, .902, .444, -Y, [i * .18 - .81 for i in range(10)])
        rim(k, [(half(.014) + .011, .012), (half(.085) + .011, .085), (half(.085) - .004, .087), (half(.014) - .004, .012)]); rivets(k, half(.052) + .011, .052, -Y, [i * .15 - .825 for i in range(12)])
        for i in range(4):
            with k.place((0, 0, 0), turn=90 * i):
                k.angle((half(.080) + .012, -half(.080) - .012, .080), (half(.430) + .012, -half(.430) - .012, .430), X, -Y, .085, edge=0)
                for t in (-.40, .40): k.bar((t, -half(.080) - .005, .080), (t, -half(.430) - .005, .430), .090, .012, "paint", up=-Y, edge=0)
                for t in (-.635, .635): k.casting([(-.965, .012), (-half(.012) + .010, .012), (-half(.42) + .010, .420), (-.888, .420), (-.888, .385), (-half(.30) - .040, .270), (-half(.13) - .044, .130), (-.965, .044)], (t - .020, 0, 0), (t + .020, 0, 0), "cast_iron", up=Z, edge=.006)
        for z in (.140, .250, .360): rivets(k, half(z) + .011, z, -Y, (-.422, -.378, .378, .422, .035 - half(z), half(z) - .035))
    k.nameplate((1, 1 - half(.245) + .0005, .245), (0, -1, .078), wide=.28)
    k.box((.108, .38, .016), "steel", at=(1.918, 1, .236), bevel=.004); [k.box((.012, .35, .005), "steel", at=(1.918 + e, 1, .251), bevel=0) for e in (-.022, .003, .028)]
    for y in (.85, 1.15): k.extrude([(1.862, .100), (1.888, .100), (1.962, .222), (1.962, .238), (1.862, .238)], (0, y + .006, 0), (0, y - .006, 0), "paint", up=Z, edge=0); k.box((.012, .062, .150), "paint", at=(1.880, y, .095), bevel=0); [stud(k, (1.8855, y + e * .020, z), X, .0145, "steel") for e in (-1, 1) for z in (.125, .210)]
    with k.place(c):
        # 2. throat of riveted plate, angle iron holds it on the deck; on its upper flange the cast ring with its ribs and its cream lip; below it is dark
        T, z = .712, .810; k.lathe([(.782, .470), (.782, z + .003), (.764, z + .003), (.764, .470)], "paint", n=48, closed=True); k.lathe([(.872, .4715), (.872, .495), (.796, .498), (.793, .562), (.778, .562), (.778, .4715)], "paint", n=48, closed=True); k.lathe([(.877, z - .020), (.877, z + .001), (.778, z + .001), (.778, z - .020)], "paint", n=48, closed=True)
        for i in range(24): stud(k, way(15 * i + 7.5, .793, .530), way(15 * i + 7.5)); stud(k, way(15 * i + 7.5, .781, z - .055), way(15 * i + 7.5))
        for i in range(12): k.bolt(way(30 * i + 15, .838, .4955), Z, .0124)
        for d in (30, 120, 210, 300): k.lathe([(.780, .555), (.7905, .555), (.7905, z - .015), (.780, z - .015)], "paint", n=2, a0=math.radians(d - 3.2), a1=math.radians(d + 3.2), closed=True); [stud(k, way(d + e, .790, h), way(d)) for e in (-1.7, 1.7) for h in (.60, .66, .72)]
        mouth(k, T, z, .175, .325, ribs=18, skip=60); k.lathe([(0, .479), (.768, .479)], "dark", n=32, cap=False)
        # 3. six cast brackets on the flange of the ring carry the hood; under each a cast knee; between ring and hood the mesh that keeps birds out
        for i in range(6):
            with k.place((0, 0, 0), turn=60 * i):                                                                   # x now points outwards
                k.casting([(.832, z + .034), (.876, z + .034), (.873, .960), (.877, 1.080), (.894, 1.180), (.922, 1.265), (.952, 1.330), (.957, 1.392), (.868, 1.443), (.862, 1.330), (.842, 1.225), (.828, 1.100), (.831, .990)], (0, .025, 0), (0, -.025, 0), "cast_iron", up=Z, edge=.008)
                k.box((.084, .150, .022), "cast_iron", at=(.834, 0, z + .029), bevel=.005); [k.bolt((.850, e * .052, z + .050), Z, .013) for e in (-1, 1)]; k.casting([(.779, .640), (.800, .640), (.872, z - .060), (.872, z - .018), (.779, z - .018)], (0, .014, 0), (0, -.014, 0), "cast_iron", up=Z, edge=.005)
                k.bar((.28, 0, 1.782), (.92, 0, 1.387), .012, .050, "paint", up=(.6, 0, 1))
            [k.bolt(way(60 * i + e, .9750, 1.372), way(60 * i + e), .0124) for e in (-1.7, 1.7)]
        n, z0, z1 = 27, .978, 1.506
        for i in range(n):
            for s in (-1, 1): k.pipe([way(360 / n * (i + s * 3.5 * j / 3), .772 + s * .004, z0 + (z1 - z0) * j / 3) for j in range(4)], .0056, "cast_iron", n=3, bend=0)
        # 4. hood: a steep cone of eight plates, straps riveted over their joints, a hoop of flat iron riveted round its edge, a cast crown with the eye for a crane
        k.lathe([(.976, 1.332), (.976, 1.410), (.956, 1.410), (.956, 1.332)], "paint", n=48, closed=True); k.lathe([(.965, 1.392), (.965, 1.404), (.180, 1.8817), (.180, 1.8655), (.948, 1.392)], "paint", n=48, closed=True); slope = Vector((.815, 0, -.496)).normalized(); up = Vector((.496, 0, .815)).normalized(); top = Vector((.150, 0, 1.900))
        for i in range(8):
            with k.place((0, 0, 0), turn=45 * i + 22.5): k.bar(top + slope * .050 + up * .002, top + slope * .936 + up * .002, .100, .013, "paint", up=up, edge=0); [stud(k, top + slope * (.126 + .120 * j + .060 * (e > 0)) + Y * e * .028 + up * .008, up) for j in range(7) for e in (-1, 1) if j < 6 or e > 0]
        for i in range(30): stud(k, way(12 * i + 6, .9745, 1.372), way(12 * i + 6))
        k.lathe([(0, 1.80), (.206, 1.846), (.226, 1.853), (.226, 1.878), (.212, 1.888), (.130, 1.900), (.100, 1.925), (.066, 1.940), (0, 1.944)], "cast_iron", n=26, cap=False); [k.bolt(way(45 * i, .184, 1.891), Z, .0124) for i in range(8)]
        k.lathe([(.029 + .011 * math.cos(j * tau / 6), .011 * math.sin(j * tau / 6)) for j in range(6)], "steel", at=(0, 0, 1.957), rot=Matrix.Rotation(math.pi / 2, 3, "X"), n=16, closed=True)
    # 5. propeller, flat in the throat; the motor hangs from the crown with its feet on a plate
    with k.face((1, 1, .895), -Z):
        with k.moves("fan", (0, 0, 0), Z, motion.turn(160)): propeller(k, .692)
    with k.place(c, turn=-135):                                                                                     # y points to the corner in front on the right
        k.motor((0, 0, 1.25), -Z, r=.14, length=.34, shaft=.21, drop=.18); k.box((.29, .026, .78), "paint", at=(0, -.192, 1.06), bevel=.005); [k.casting([(0, 0), (.11, 0), (0, -.24)], (s * .13 - .006, -.203, 1.838), (s * .13 + .006, -.203, 1.838), up=Z, edge=.002) for s in (-1, 1)]
        k.pipe([(0, 1.01, 1.255), (0, .19, 1.255)], .012, "steel", n=8); k.rod((0, .757, 1.255), (0, .788, 1.255), .032, "cast_iron", n=14)
        # 6. the switch on the corner of the curb, the wire on top of its post
        k.switch_post((0, 1.03, .474), Y, "power", high=.93, moves="switch", needle="load_needle", opens=30)
        k.hand("switch", (0, 1.25, 1.45), "+y")
    k.collide((0, 0, 0), (2, 2, 1.9))

# ---- for a furnace ----
def blower(k):
    xc, zc, M = 1.18, 1.10, 40; Rr = lambda t, d=0.0: .64 + .18 * t + d
    # the casing's edge as seen from the front: from the tongue over the top round to the foot, then to the mouth on the left. d: how far outside it
    def spiral(d=0.0): a0 = 360 - 180 + math.degrees(math.asin((.38 - d) / (.64 + d))); return [way(a0 - (a0 + 90) * j / M, Rr(j / M, d)) for j in range(M + 1)]
    with k.face((xc, .5, zc), -Y):                                                                                  # x to the right, y up, z towards who stands in front; 0 is the middle of the wheel
        # 1. casing: the sheet that runs round, two flat sides riveted to it, the front one with the eye in it
        line = [Vector((-.68, -.38, 0))] + spiral() + [Vector((-.68, -.82, 0))]; k.band(line, .012, .484, "paint", edge=0, smooth=True)
        P = spiral(.030); foot, tongue = P[-1], P[0]; edge = P + [foot.lerp(tongue, j / 6) for j in range(1, 6)]
        for z, r in ((.240, .345), (-.250, .070)):
            eye = [p.normalized() * r for p in edge]; k.loft([[p + Z * q for p in e] for q, e in ((z, edge), (z, eye), (z + .010, eye), (z + .010, edge))], "paint", closed=True, smooth=False)
            k.extrude([(-.68, -.35), (-.68, -.85), (foot.x, foot.y), (tongue.x, tongue.y)], (0, 0, z), (0, 0, z + .010), "paint", up=Y, edge=0, smooth=False)
        for s in (1, -1):
            for j in range(0, M + 1, 2): k.rivet(spiral(.013)[j] + Z * s * .2495, Z * s, .012)
            for x in (-.60, -.42, -.24): k.rivet((x, -.834, s * .2495), Z * s, .012)
            for d in ((12, 48, 132, 172, -14, -76) if s > 0 else (10, 50, 90, 130, 170, -30, -70)): o, R = way(d), Rr((211.5 - d) / 301.5); a = .474 if s > 0 else .13; k.beam(o * a + Z * s * .270, o * (R - .046) + Z * s * .270, .042, "L", "paint", wide=.044, up=Z * s, edge=0); [k.rivet(o * (a + (R - a) * q) - o.cross(Z) * s * .005 + Z * s * .2565, Z * s, .010) for q in ((.15, .73) if s > 0 else (.15, .5, .82))]
        for d in (165, 105, 45, -20):                                                                                # laps where one sheet ends on the next
            o, R = way(d), Rr((216.4 - d) / 306.4); k.box((.075, .008, .470), "paint", at=o * (R + .004) - Z * .235 + o * .002, rot=Matrix.Rotation(math.radians(d - 90), 3, "Z"), bevel=.003); [k.rivet(way(d + e, R + .0095, z), o, .011) for e in (-1.6, 1.6) for z in (-.17, -.057, .057, .17)]
        # 2. eye: a flange, the cream bell-mouth, a guard of rods
        k.lathe([(.347, .248), (.470, .248), (.470, .260), (.462, .266), (.347, .266)], "paint", n=60, closed=True); [k.bolt(way(30 * i + 15, .452, .265), Z, .012) for i in range(12)]
        k.lathe([(.335, .212), (.334, .262), (.341, .292), (.360, .318), (.390, .333), (.424, .333), (.433, .326), (.424, .318), (.394, .318), (.372, .306), (.357, .286), (.351, .258), (.350, .212)], "trim", n=60, closed=True)
        for i in range(8):
            k.rod(way(45 * i + 22.5, .03, .349), way(45 * i + 22.5, .402, .349), .0065, "steel", n=6, bevel=0)
            with k.place((0, 0, 0), turn=45 * i + 22.5): k.box((.036, .030, .017), "steel", at=(.408, 0, .331), bevel=0); k.bolt((.411, 0, .347), Z, .010, "brass")                       # clips that hold rod and ring on the bell-mouth
        for r, n in ((.13, 28), (.23, 38), (.33, 48), (.412, 60)): torus(k, r, .3385, .0062, n=n)
        k.lathe([(0, .336), (.045, .336), (.045, .358), (.036, .364), (0, .366)], "cast_iron", n=16, cap=False)
        # 3. wheel on the end of its shaft: hub, back plate, ten vanes that grow out of the hub, a ring that joins them in front; pulley and collar
        with k.moves("wheel", (0, 0, 0), -Z, motion.turn(120)):
            k.rod((0, 0, .06), (0, 0, -1.04), .035, "steel", n=16); k.lathe([(0, -.20), (.150, -.20), (.150, -.18), (.090, -.15), (.082, .070), (.070, .085), (.040, .088), (0, .088)], "cast_iron", n=22, cap=False); k.bolt((0, 0, .086), Z, .036, "brass")
            k.lathe([(0, -.212), (.548, -.212), (.548, -.202), (0, -.202)], "paint", n=40, cap=False); k.lathe([(.352, .186), (.548, .186), (.548, .196), (.352, .196)], "steel", n=40, closed=True)
            for i in range(10):
                side = [way(36 * i + 30 * (max(0, r - .13) / .413) ** 1.4, r) for r in (.076, .13, .19, .25, .31, .37, .43, .49, .543)]; n = [(b - a).normalized().cross(Z) * .005 for a, b in zip(side, side[1:] + [side[-1] * 2 - side[-2]])]
                k.loft([[p + q + Z * -.204, p - q + Z * -.204, p - q + Z * top, p + q + Z * top] for p, q in zip(side, n) for top in [.045 + .143 * min(1, max(0, p.length - .076) / .234) ** .7]], "trim")
            k.pulley((0, 0, -.67), Z, .19, .11); k.rod((0, 0, -.985), (0, 0, -1.015), .058, "steel", n=16)
        k.lathe([(.040, -.250), (.095, -.250), (.095, -.268), (.080, -.276), (.040, -.276)], "cast_iron", n=20, closed=True); [k.bolt(way(90 * i + 45, .080, -.268), -Z, .010) for i in range(4)]
        # 4. a door for cleaning, nameplate, eye for a crane
        k.casting([(.352, -.532), (.584, -.532), (.584, -.340), (.352, -.340)], (0, 0, .246), (0, 0, .266), "paint", up=Y, edge=.005); k.casting([(.372, -.512), (.564, -.512), (.564, -.360), (.372, -.360)], (0, 0, .262), (0, 0, .278), "cast_iron", up=Y, edge=.005)
        for x, y in ((.390, -.494), (.546, -.494), (.390, -.378), (.546, -.378)): k.bolt((x, y, .277), Z, .012, "brass")
        k.pipe([(.420, -.436, .274), (.420, -.436, .310), (.516, -.436, .310), (.516, -.436, .274)], .008, "steel", n=6, bend=.02); k.nameplate((0, .592, .250), Z)
        k.box((.10, .030, .16), "paint", at=(-.02, .716, -.08), bevel=.006); k.lathe([(.034 + .011 * math.cos(j * tau / 6), .011 * math.sin(j * tau / 6)) for j in range(6)], "steel", at=(-.02, .768, 0), rot=Matrix.Rotation(math.pi / 2, 3, "Y"), n=16, closed=True)
        # 5. damper in the mouth: a leaf on a spindle; its lever is held by a nut on a cast quadrant
        d = Vector((-.545, -.60, 0))
        with k.moves("damper", d, Z, motion.setting(0, 80, run=1), bearing=.05):
            k.rod(d + Z * -.285, d + Z * .368, .014, "steel", n=10); k.box((.010, .400, .410), "steel", at=d + Z * -.205, bevel=0); k.lever(d + Z * .345, d + way(80, .42, .345), .013); k.rod(d + way(80, .215, .3005), d + way(80, .215, .372), .013, "brass", n=8); k.rod(d + Z * .3005, d + Z * .364, .028, "cast_iron", n=14)
        k.gauge((-.560, .190, .300), Z, .056, name="blast"); k.pipe([(-.560, .140, .302), (-.560, .030, .302), (-.622, -.090, .302), (-.622, -.306, .302), (-.622, -.306, .130), (-.622, -.392, .130)], .008, "copper", n=8, bend=.03)      # the blast behind it, on a gauge
        k.box((.034, .022, .066), "cast_iron", at=(-.622, -.110, .248), bevel=.003); k.rod((-.622, -.352, .130), (-.622, -.378, .130), .017, "brass", n=10)
        k.rod(d + Z * .248, d + Z * .298, .046, "cast_iron", n=18); k.rod(d + Z * -.248, d + Z * -.275, .046, "cast_iron", n=18); k.lathe([(.192, 0), (.238, 0), (.238, .010), (.192, .010)], "cast_iron", at=d + Z * .290, n=14, a0=math.radians(68), a1=math.radians(172), closed=True)
        for a in (74, 166): k.bar(d + way(a, .03, .294), d + way(a, .20, .294), .030, .010, "cast_iron", up=Z)
    # 6. from the square mouth to the round pipe, and the port
    with k.face((.50, .5, .50), -X):
        for a, b in ((-.016, -.0015), (.0015, .016)): k.loft([k.oblong((0, 0, q), w, h, .006) for w, h, q in ((.572, .532, a), (.572, .532, b), (.476, .435, b), (.476, .435, a))], "paint", closed=True, smooth=False)
        k.loft([square(.490, .450, .005, 32), square(.490, .450, .040, 32), circle(.129, .246, 32), circle(.129, .270, 32), circle(.117, .270, 32), circle(.117, .246, 32), square(.466, .426, .040, 32), square(.466, .426, .005, 32)], "paint", closed=True); k.flange((0, 0, .262), Z, .125)
        [k.bolt((x, y, .0155), Z, .013) for x in (-.264, 0, .264) for y in (-.244, .244)]; [k.bolt((x, 0, .0155), Z, .013) for x in (-.264, .264)]
    k.pipe_port("-x", 1, "air", "out", deep=.236, plate="slate")
    # 7. frame of channel iron on cast pads; angle irons hold the casing, two trestles the bearings
    x0, x1, y0, y1, h = .46, 1.95, .195, 1.90, .16; bar = lambda a, b: k.beam((*a, h - .07), (*b, h - .07), .14, "U", "paint", wide=.06)
    bar((x0, y0 + .03), (x1, y0 + .03)); bar((x1, y1 - .03), (x0, y1 - .03)); bar((x0 + .03, y1 - .058), (x0 + .03, y0 + .058)); bar((x1 - .03, y0 + .058), (x1 - .03, y1 - .058)); [bar((x0 + .058, y), (x1 - .058, y)) for y in (.78, .93, 1.42)]; bar((.90, 1.45), (.90, y1 - .058))
    for y in (y0 + .032, y1 - .032): [k.box((.010, .050, h - .034), "paint", at=(x, y, .027), bevel=0) for x in (x0 + .007, x1 - .007)]
    for x in (x0 + .07, (x0 + x1) / 2, x1 - .07):
        for y, s in ((y0 + .015, -1), (y1 - .015, 1)): k.box((.14, .15, .022), "cast_iron", at=(x, y, 0), bevel=.004); [k.bolt((x + e * .040, y + s * .046, .022), Z, .014) for e in (-1, 1)]
    for x in (xc - .34, xc + .34):
        for y, s in ((.220, -1), (.780, 1)): k.beam((x, y, h - .004), (x, y, .555), .060, "L", "paint", up=Y * s); k.box((.12, .072, .014), "paint", at=(x, y, h), bevel=.003); [k.bolt((x + e * .042, y, h + .014), Z, .012) for e in (-1, 1)]; [k.bolt((x + .010, .5 + s * .2555, z), Y * s, .013) for z in (.42, .51)]
    for y in (.93, 1.42):
        k.bearing((xc, y, zc), Y, .035, .12); k.box((.32, .13, .046), "paint", at=(xc, y, zc - .165), bevel=.008)
        for s in (-1, 1): k.beam((xc + s * .37, y, h - .004), (xc + s * .125, y, zc - .150), .085, "U", "paint", wide=.05, up=Y * s); k.box((.15, .13, .014), "paint", at=(xc + s * .37, y, h), bevel=.003); [k.bolt((xc + s * .37 + s * .052, y + e * .045, h + .014), Z, .012) for e in (-1, 1)]
        k.bar((xc - .246, y, .50), (xc + .246, y, .50), .060, .012, "paint", up=Y)
    a, b = Vector((xc + .352, .895, .315)), Vector((xc + .206, 1.455, .800)); q = Vector((.955, 0, .295)); k.bar(a, b, .050, .012, "paint", up=q); [k.bolt(a.lerp(b, t) + q * .005, q, .012) for t in (.035, .125, .875, .965)]
    # 8. motor on rails, a screw to tighten the belt
    mx, my, mz = .675, 1.62, .396; [k.box((.47, .052, .046), "cast_iron", at=(.695, y, h), bevel=.006) for y in (1.53, 1.71)]; k.motor((mx, my, mz), -Y, r=.16, length=.40, shaft=.305, drop=.19)
    k.box((.030, .052, .062), "cast_iron", at=(.478, 1.71, h + .040), bevel=.004); k.rod((.452, 1.71, .2175), (.542, 1.71, .2175), .010, "steel", n=8); k.bolt((.463, 1.71, .2175), -X, .016)
    with k.moves("motor_pulley", (mx, 1.17, mz), Y, motion.turn(240)): k.pulley((mx, 1.17, mz), Y, .095, .11)
    k.belt_drive((xc, 1.17, zc), .191, (mx, 1.17, mz), .096, Y, .085, turns=120)
    # 9. the switch, with the wire on top of its post; a pipe takes it along the frame to the motor
    k.switch_post((.28, 1.08, 0), -X, "power", moves="switch", needle="load_needle", opens=30)
    k.box((.050, .060, .090), "cast_iron", at=(.335, 1.08, 1.30), bevel=.006); k.pipe([(.328, 1.08, 1.32), (.328, 1.08, .110), (.446, 1.08, .110), (.446, 1.64, .110), (.446, 1.64, .569), (.620, 1.64, .569)], .012, "steel", n=8, bend=.05); [k.box((.034, .030, .036), "cast_iron", at=(.446, y, .092), bevel=.003) for y in (1.22, 1.50)]; [k.box((.034, .036, .024), "cast_iron", at=(.320, 1.08, z), bevel=.003) for z in (.45, .90)]
    k.hand("switch", (.03, 1.08, 1.45), "-x"); k.hand("damper", (.70, .13, .92))
    k.collide((0, 0, 0), (2, 2, 1.9))

PIECES = {"wall_fan": dict(cells=(2, 1, 2), build=wall_fan, triangles=15000, floor=False), "roof_vent": dict(cells=(2, 2, 2), build=roof_vent, triangles=15000), "blower": dict(cells=(2, 2, 2), build=blower, triangles=22000)}
LAYOUT = [("wall_fan", (0, 0, 0), 0), ("blower", (3, 0, 0), 0), ("roof_vent", (6, 0, 0), 0)]            # the blower in the middle: the picture `near` looks there
