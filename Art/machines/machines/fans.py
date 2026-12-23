"""Fans, a set of three that move air: out of a hall that gets too hot, into a furnace that needs wind.
wall_fan, 2 x 1 x 2 m, fills an opening in a wall, .3 m thick, in the middle of its cell: anchor bolts hold a frame of channel iron in the wall, and the housing of riveted sheet and angle iron is bolted to its two faces; four cast feet hold what stands on a floor. Six broad blades on the shaft of the motor draw the hall's air through the cream bell-mouth; the motor stands on a shelf in a cast ring, whose three arms end in the rim of the throat.
Inside, where people are, a basket of rods keeps hands out; on the panel are the wire, its pipe and the switch. Outside six louvres hang on pins in cast blocks: the wind of the fan lifts them, their arms and the cream rod make them go together, and the rod's weight shuts them when the fan stands.
roof_vent, 2 x 2 x 2 m, stands on a roof over a hole. Flange and curb of sheet keep rain and snow out, the propeller lies flat in the round throat and blows upwards; the air turns under the wide hood and leaves all round through the bird mesh.
Six legs on the flange of the throat carry the hood, the motor hangs from its crown on a plate; under the bolted lid one gets at it, the eyes are for a crane, the step on the curb's side is for whoever climbs up there. The switch stands on a corner of the curb, a pipe takes the wire to the motor.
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
def rivets(k, r, z, out, along, sides=(0, 1, 2, 3), size=.0145, mat="paint"):
    """Rivets on such a square, at the places `along` each side: 0 bottom, 1 right, 2 top, 3 left. out: the way they look, on the bottom side. Six triangles each."""
    for i in sides:
        with k.place((0, 0, 0), turn=90 * i): [k.lathe([(size, 0), (0, size * .74)], mat, at=(t, -r, z), rot=Vector(out).to_track_quat("Z", "Y").to_matrix(), n=6, cap=False, back=False) for t in along]

def propeller(k, R, hub=.062, mat="trim"):
    """Six broad blades, twisted and hollowed like spoons, on a cast spider. z looks to where the air comes from, and it turns about z. hub: half its length."""
    def section(r, chord, thick, lift=0.0, m=5):
        b = math.radians(50 - 29 * max(0, (r / R - .19) / .81) ** .8); out = []
        for side in (1, -1):
            for j in range(m): s = (2 * j / (m - 1) - 1) * side; a = turn + s * chord / 2 * math.cos(b) / r; out.append(Vector((r * math.cos(a), r * math.sin(a), s * chord / 2 * math.sin(b) + .050 * chord * (1 - s * s) + side * thick / 2 + lift)))
        return out
    for i in range(6):
        turn = i * tau / 6 + .2; wide = lambda q: .50 * R * (.42 + 1.16 * q - .60 * q ** 2.2)
        k.loft([section(R * q, wide(q) * e, .010) for q, e in ((.20, .80), (.32, 1), (.46, 1), (.60, 1), (.74, 1), (.87, .98), (.95, .86), (.985, .68), (1, .46))], mat)
        k.loft([section(r, c, t, wide(r / R) * .05 + .011, 3) for r, c, t in ((.055, .085, .040), (R * .20, .078, .024), (R * .30, .066, .020), (R * .385, .046, .016))], "cast_iron")
        for q in (.235, .33): p = section(R * q, .02, .0, wide(q) * .05 + .021, 3)[1]; k.rivet(p, (-.30 * math.sin(-turn), -.30 * math.cos(turn), 1), .011, "steel")
    k.lathe([(0, -hub), (.066, -hub), (.074, -hub + .008), (.074, hub - .006), (.066, hub), (.040, hub + .004), (.036, hub + .022), (0, hub + .026)], "cast_iron", n=20, cap=False)

# ---- in a wall ----
def wall_fan(k):
    with k.face((1, .5, 1), -Y):                                                                                    # x to the right, y up, z towards the hall; the wall reaches from z -.15 to .15
        # 1. channel iron in the opening of the wall with its anchor bolts; before and behind it sheet with a flange, bolted on; its edges are angle iron, riveted
        nine = [i * .21 for i in range(-4, 5)]; five = nine[::2]
        rim(k, [(.997, -.150), (.997, -.139), (.972, -.136), (.972, .136), (.997, .139), (.997, .150), (.900, .150), (.900, -.150)])
        for s, r, z in ((1, .935, .248), (-1, .945, .296)):
            rim(k, [(q, s * h) for q, h in ((.992, .1495), (.992, .160), (r, .160), (r, z + .002), (r - .010, z + .002), (r - .010, .1495))])
            rim(k, [(q, s * h) for q, h in ((r + .008, z - .036), (r + .008, z + .005), (r + .005, z + .008), (r - .040, z + .008), (r - .040, z - .001), (r - .001, z - .001), (r - .001, z - .036))])
            rivets(k, r - .016, s * (z + .008), Z * s, nine); rivets(k, r + .008, s * (z - .015), -Y, nine, (1, 2, 3))
            for i in (1, 2, 3):
                with k.place((0, 0, 0), turn=90 * i): [k.bolt((t, -(r + 1.000) / 2, s * .160), Z * s, .012) for t in five]
        for i in (1, 2, 3):
            with k.place((0, 0, 0), turn=90 * i): [k.bolt((t, -.971, 0), -Y, .015) for t in (-.42, .42)]; k.box((.100, .009, .092), "paint", at=(0, -.9485, -.256), bevel=0)
        for z in (-.07, .07): rivets(k, .972, z, -Y, (-.90, -.80, .80, .90), (1, 2, 3))
        for z in (-.232, -.186): rivets(k, .953, z, -Y, (-.030, .030), (1, 2, 3))
        # 2. panel with a round hole, plates in its corners, the bell-mouth
        k.loft([square(1.868, 1.868, .236), circle(.830, .236), circle(.830, .248), square(1.868, 1.868, .248)], "paint", closed=True)
        for i in range(4):
            with k.place((0, 0, 0), turn=90 * i): k.extrude([(.892, -.892), (.892, -.40)] + [tuple(way(-26 - 9.5 * j, .915).xy) for j in range(5)] + [(.40, -.892)], (0, 0, .246), (0, 0, .2545), "paint", up=Y, edge=0); [k.lathe([(.0145, 0), (0, .0107)], "paint", at=way(d, r, .2545), n=6, cap=False, back=False) for d, r in ((-45, 1.19), (-31, .955), (-59, .955)) if (i, d) != (1, -45)]
        k.lathe([(.886, .243), (.886, .258), (.874, .264), (.852, .266), (.832, .256), (.816, .232), (.806, .195), (.800, .12), (.800, .0), (.814, .0), (.814, .16), (.838, .243)], "trim", n=48, closed=True)
        # 3. basket of rods before it
        k.lathe([(.850, .262), (.880, .262), (.880, .273), (.850, .273)], "steel", n=48, closed=True); [k.bolt(way(15 + 30 * i, .866, .272), Z, .011) for i in range(12)]
        rise = lambda r: .420 - (r - .09) * .080
        for i in range(12): k.pipe([way(30 * i, .06, rise(.06)), way(30 * i, .790, rise(.790)), way(30 * i, .838, .334), way(30 * i, .866, .266)], .007, "steel", n=5, bend=0)
        for r, n in ((.22, 26), (.37, 32), (.52, 40), (.67, 46), (.81, 52)): torus(k, r, rise(r) - .011, .006, n=n, m=4)
        k.lathe([(0, .408), (.095, .408), (.100, .413), (.100, .426), (.090, .434), (0, .438)], "paint", n=24, cap=False); [k.bolt(way(90 * i + 45, .062, .434), Z, .012, "brass") for i in range(4)]
        # 4. propeller; behind it the motor on its shelf in a cast ring, whose three arms end in the rim of the throat
        with k.moves("fan", (0, 0, .13), Z, motion.turn(180)):
            with k.place((0, 0, .13)): propeller(k, .78)
        k.motor((0, 0, -.06), Z, r=.115, length=.23, shaft=.10, drop=.148); k.box((.30, .026, .148), "paint", at=(0, -.160, -.136), bevel=.005)
        k.lathe([(.186, -.095), (.186, .020), (.216, .020), (.226, .010), (.226, -.085), (.216, -.095)], "paint", n=24, closed=True); k.lathe([(.798, .024), (.798, -.080), (.806, -.088), (.866, -.088), (.872, -.080), (.872, -.066), (.834, -.058), (.830, .024)], "paint", n=36, closed=True)
        for d in (30, 150, 270):
            o, q = way(d), way(d + 90); k.loft([[o * u + q * w * a + Z * (h * b - .035) for a, b in ((1, .6), (.6, 1), (-.6, 1), (-1, .6), (-1, -.6), (-.6, -1), (.6, -1), (1, -.6))] for u, w, h in ((.205, .040, .055), (.30, .026, .048), (.70, .020, .038), (.81, .034, .045))], "paint"); [k.bolt(o * .845 + q * e + Z * -.088, -Z, .013) for e in (-.035, .035)]
        # 5. the wire comes in at the upper left, its pipe is clipped to the angle iron on its way to the switch, and goes on behind the panel to the motor
        k.box((.13, .10, .130), "cast_iron", at=(-.795, .762, .246), bevel=.010); [k.bolt((-.795 + e * .045, .762, .375), Z, .010, "brass") for e in (-1, 1)]; k.wire_port("power", (-.795, .811, .328), Y)
        k.pipe([(-.735, .776, .305), (-.66, .776, .305), (-.60, .904, .281), (.690, .904, .281)], .012, "steel", n=8, bend=.05); [k.box((.030, .036, .042), "cast_iron", at=(x, .904, .255), bevel=.004) for x in (-.32, .32)]
        k.pipe([(.79, .70, .275), (.79, .70, -.03), (.74, .478, -.03), (.17, .152, -.035), (.03, .150, -.05)], .012, "steel", n=8, bend=.05); [k.box((.20, .032, .030), "paint", at=(.775, y, .246), bevel=0) for y in (.655, .845)]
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
        k.box((1.80, .055, .010), "paint", at=(0, -.915, -.2555), bevel=0); k.nameplate((.745, -.760, .2535), Z)
        k.hand("switch", (.79, .70, .42), "+z")
    k.switch_post((1.790, .228, 1.755), -Y, board=(.20, .28), post=False, wire=False, moves="switch", needle="load_needle", opens=30)
    # 7. cast feet in front and behind, for a fan that stands on a floor
    for x in (.27, 1.73):
        for s, y, h in ((-1, .244, .170), (1, .804, .098)):
            k.box((.15, .21, .022), "cast_iron", at=(x, y + s * .075, 0), bevel=.004); k.box((.13, .0255, h), "cast_iron", at=(x, y + s * .005, .002), bevel=0); k.extrude([(y + s * .014, .02), (y + s * .014, h - .012), (y + s * .165, .02)][::-s], (x - .009, 0, 0), (x + .009, 0, 0), "cast_iron", up=Z, edge=0)
            [k.bolt((x + e * .050, y + s * .130, .022), Z, .0124) for e in (-1, 1)]; [k.bolt((x + e * .042, y + s * .017, h - .030), Y * s, .012) for e in (-1, 1)]
    k.collide((0, .06, 0), (2, 1, 2))

# ---- on a roof ----
def roof_vent(k):
    c = Vector((1, 1, 0))
    # 1. flange on the roof; curb of sheet, straps riveted over its joints, angle iron at its corners and round the edge of the deck; a step on its side
    for e in (-1, 1):
        k.box((1.92, .12, .014), "paint", at=(1, 1 + e * .90, 0), bevel=.004); k.box((.12, 1.68, .014), "paint", at=(1 + e * .90, 1, 0), bevel=.004)
        for t in (-.80, -.27, .27, .80): k.bolt((1 + t, 1 + e * .915, .014), Z, .015); k.bolt((1 + e * .915, 1 + t, .014), Z, .015)
    with k.place(c):
        k.loft([sq(.860, .004), sq(.850, .445)], "paint"); k.loft([sq(.892, .440), sq(.892, .474)], "paint"); rim(k, [(.902, .418), (.902, .479), (.899, .482), (.856, .482), (.856, .472), (.891, .472), (.891, .418)]); rivets(k, .902, .446, -Y, [i * .20 - .80 for i in range(9)]); rivets(k, .880, .482, Z, (-.80, -.60, -.40, -.22, .22, .40, .60, .80))
        for i in range(4):
            with k.place((0, 0, 0), turn=90 * i):
                for t in (-.42, .42): k.box((.070, .014, .425), "paint", at=(t, -.858, .010), bevel=0)
                k.angle((.868, -.868, .012), (.859, -.859, .435), X, -Y, .060, edge=0)
        for z in (.08, .22, .36): rivets(k, .8655, z, -Y, (-.440, -.400, .400, .440)); rivets(k, .8675 - .021 * z, z, -Y, (-.832, .832))
    k.nameplate((1, 1 - .856, .22), wide=.28)
    k.box((.108, .38, .016), "steel", at=(1.907, 1, .236), bevel=.004); [k.box((.012, .35, .005), "steel", at=(x, 1, .251), bevel=0) for x in (1.885, 1.910, 1.935)]
    for y in (.85, 1.15): k.extrude([(1.852, .085), (1.862, .085), (1.950, .222), (1.950, .238), (1.852, .238)], (0, y + .006, 0), (0, y - .006, 0), "paint", up=Z, edge=0); k.box((.010, .062, .170), "paint", at=(1.861, y, .075), bevel=0); [k.lathe([(.0145, 0), (0, .0107)], "steel", at=(1.866, y + e * .019, z), rot=Matrix.Rotation(math.pi / 2, 3, "Y"), n=6, cap=False, back=False) for e in (-1, 1) for z in (.10, .20)]
    # 2. throat with its cream lip; below it is dark
    k.lathe([(.872, .468), (.872, .488), (.800, .494), (.766, .520), (.754, .560), (.754, .910), (.742, .910), (.742, .468)], "paint", at=c, n=48, closed=True); k.lathe([(.738, .905), (.756, .902), (.772, .906), (.788, .920), (.788, .934), (.770, .944), (.744, .938)], "trim", at=c, n=48, closed=True)
    k.lathe([(0, .479), (.742, .479)], "dark", at=c, n=32, cap=False); [k.bolt(c + way(30 * i + 15, .838, .490), Z, .013) for i in range(12)]
    # 3. six legs that stand on the flange of the throat, cast brackets, the mesh that keeps birds out
    for i in range(6):
        d = 60 * i; o, q = way(d), way(d + 90)
        with k.place(c, turn=d - 90):                                                                               # y now points outwards
            k.casting([(.742, .54), (.803, .605), (.803, .755), (.742, .775)], (-.032, 0, 0), (.032, 0, 0), up=Z, edge=.006); k.beam((0, .826, .492), (0, .826, 1.50), .050, "L", "paint", up=-Y); k.box((.120, .070, .012), "paint", at=(0, .830, .486), bevel=0); [k.bolt((x, .842, .498), Z, .012) for x in (-.042, .042)]; [k.bolt((.004, .851, z), Y, .012) for z in (.64, .71)]; k.box((.10, .09, .014), "paint", at=(0, .826, 1.492), rot=Matrix.Rotation(math.radians(-19), 3, "X"), bevel=.003)
            k.bar((0, .28, 1.660), (0, .92, 1.440), .010, .045, "paint", up=(0, .33, 1)); [k.rivet((x, y, 1.481 + (.948 - y) * .3404), (0, .33, 1), .012) for x in (-.03, .03) for y in (.80, .85)]
    n, z0, z1 = 32, .936, 1.495
    for i in range(n):
        for s in (-1, 1): k.pipe([c + way(360 / n * (i + s * 3.5 * j / 3), .772 + s * .004, z0 + (z1 - z0) * j / 3) for j in range(4)], .0056, "cast_iron", n=3, bend=0)
    torus(k, .772, z1, .009, at=c, n=48, m=4)
    # 4. hood: a wide low cone of sheet with standing seams, a riveted skirt with a rolled edge, a bolted lid on its crown with eyes for a crane
    k.lathe([(.975, 1.345), (.984, 1.336), (.980, 1.326), (.964, 1.326), (.960, 1.440), (.940, 1.468), (.29, 1.692), (.29, 1.706), (.948, 1.482), (.974, 1.448)], "paint", at=c, n=48, closed=True)
    for i in range(12): d = 15 + 30 * i; k.bar(c + way(d, .940, 1.490), c + way(d, .325, 1.702), .024, .024, "paint", up=way(d, .33, 1), edge=.004)
    for i in range(24): k.rivet(c + way(15 * i + 7.5, .973, 1.405), way(15 * i + 7.5), .012)
    k.lathe([(0, 1.660), (.335, 1.660), (.335, 1.678), (.300, 1.694), (.340, 1.694), (.340, 1.716), (.330, 1.722), (.292, 1.724), (.286, 1.775), (.262, 1.796), (0, 1.822)], "paint", at=c, n=32, cap=False); [k.bolt(c + way(45 * i + 22.5, .315, 1.721), Z, .013) for i in range(8)]
    for e in (-1, 1): k.rod(c + X * e * .17 + Z * 1.795, c + X * e * .17 + Z * 1.830, .022, "steel", n=10); k.lathe([(.034 + .011 * math.cos(j * tau / 6), .011 * math.sin(j * tau / 6)) for j in range(6)], "steel", at=c + X * e * .17 + Z * 1.868, rot=Matrix.Rotation(math.pi / 2, 3, "X"), n=16, closed=True)
    # 5. propeller, flat in the throat; the motor hangs from the crown with its feet on a plate
    with k.face((1, 1, .895), -Z):
        with k.moves("fan", (0, 0, 0), Z, motion.turn(160)): propeller(k, .70)
    with k.place(c, turn=-135):                                                                                     # y points to the corner in front on the right
        k.motor((0, 0, 1.25), -Z, r=.14, length=.34, shaft=.21, drop=.18); k.box((.29, .026, .62), "paint", at=(0, -.192, 1.06), bevel=.005); [k.casting([(0, 0), (.11, 0), (0, -.20)], (s * .13 - .006, -.203, 1.664), (s * .13 + .006, -.203, 1.664), up=Z, edge=.002) for s in (-1, 1)]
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
    k.pipe_port("-x", 1, "air", "out", deep=.236)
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

PIECES = {"wall_fan": dict(cells=(2, 1, 2), build=wall_fan, triangles=14000, floor=False), "roof_vent": dict(cells=(2, 2, 2), build=roof_vent, triangles=14000), "blower": dict(cells=(2, 2, 2), build=blower, triangles=22000)}
LAYOUT = [("wall_fan", (0, 0, 0), 0), ("blower", (3, 0, 0), 0), ("roof_vent", (6, 0, 0), 0)]            # the blower in the middle: the picture `near` looks there
