"""Steam engine, 3 x 5 x 3 m, its wheel 2.60 across. A horizontal mill engine with the alternator on the same shaft: it turns steam into electric power for the whole factory.
Steam comes in at the back through the pipe lagged in zinc, passes the stop valve with the cream handwheel and goes from below into the valve chest at the cylinder's side. In there a slide valve lets it into one end of the cylinder, then into the other;
spent steam leaves by the dark pipe beside it. The piston rod comes out in front through a brass gland and pushes the crosshead, which slides on brass shoes between two bright bars; the connecting rod turns the crank disc on the end of the shaft.
The wheel carries the crank through its dead points; it is cast in two halves, bolted together at two lugs inside the rim; the railing keeps people out of it. An eccentric behind the main bearing, a crank with a stroke of .09, moves the slide valve by a thin rod.
A narrow belt turns the governor on its pillar: when the engine runs too fast its two balls fly out and lift the sleeve, and a lever pulls the throttle on top of the chest a little further shut. Here they hang low, as at rest and at full load.
Beyond the wheel sits the alternator: sixteen poles wound with copper strip turn inside a ring of coils in an open cast frame; two copper slip rings with brushes bring the current that makes them magnets. A second bearing on a pillar carries the shaft's end.
A steel pipe takes the wires to the slate board in front: volts, amperes, the main switch, a handwheel that sets the voltage, and the insulator on top where the power leaves.
To start: open the drain cocks under the cylinder, open the stop valve slowly, watch the gauge on the chest, close the switch when the volts stand right. Whoever does that stands on the paved corner at the back, beside the tank with oil for all the brass cups."""
CELLS, FAMILY, TRIANGLES = (3, 5, 3), "power", 40000
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import cut, onto

X, Y, Z, tau = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau
def way(deg): return Vector((math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0))
def arc(r, a, b, n, y=0.0, z=0.0): return [(y + r * math.cos(math.radians(a + (b - a) * i / n)), z + r * math.sin(math.radians(a + (b - a) * i / n))) for i in range(n + 1)]
def rect(a, b, c, d, r=0.0): return cut([(a, b), (c, b), (c, d), (a, d)], r)

def nuts(k, places, axis, r=.014, mat="steel", **q):
    """Nuts for half the triangles of k.bolt, r as there."""
    r *= k.style.bolt; [k.lathe([(0, 0), (r, 0), (r, r * .75), (0, r)], mat, at=p, rot=onto(axis), n=6, cap=False, smooth=False, **q) for p in places]

def bearing(k, x, y, z, drop, half=.085, wide=.25):
    """A large bearing: block and cap on four studs, brass shells, an oil cup. It stands `drop` below the shaft."""
    with k.face((x, y, z), X):
        k.casting([(-wide, -drop), (wide, -drop), (wide, .042 - drop), (.165, .062 - drop), (.150, -.05), (.150, -.003), (-.150, -.003), (-.150, -.05), (-.165, .062 - drop), (-wide, .042 - drop)], (0, 0, -half), (0, 0, half), "cast_iron", up=Y, edge=.007)
        k.casting([(.150, .003), (.150, .046), (.118, .056)] + arc(.128, 26, 154, 8) + [(-.118, .056), (-.150, .046), (-.150, .003)], (0, 0, -half + .004), (0, 0, half - .004), "cast_iron", up=Y, edge=.007)
        k.lathe([(.0705, -half - .010), (.100, -half - .010), (.100, half + .010), (.0705, half + .010)], "brass", n=22, closed=True)
        for s in (-1, 1): [(k.rod((s * .134, .04, q), (s * .134, .088, q), .011, "steel", n=6, bevel=0), k.bolt((s * .134, .048, q), Y, .017)) for q in (-.045, .045)]
        nuts(k, [(s * (wide - .035), .041 - drop, 0) for s in (-1, 1)], Y, .019); k.lathe([(0, 0), (.012, 0), (.012, .022), (.036, .028), (.040, .040), (.040, .082), (.030, .094), (.010, .100), (.010, .112), (0, .112)], "brass", at=(0, .124, 0), rot=onto(Y), n=14, cap=False)

def great_wheel(k, at, r, w, rim, hub, joint=101.5):
    """The kit's flywheel with more sides, for a rim one sees from close by. It is cast in two halves: where they meet a fine groove runs round the rim, and inside it two lugs are bolted together. joint: where, in degrees; it lies between two spokes."""
    R = r - rim; h = w / 2; n = 36; g, c = .13, .15                                          # half the gap and the strip beside it where its shade ends, in degrees; 1 degree is 23 mm
    def cross(deg, d=0.0): return [way(deg) * q + Z * z for q, z in ((R + d * .5, d - h), (r - .012 - d * .4, d - h), (r - d, .012 - h + d * .4), (r - d, h - .012 - d * .4), (r - .012 - d * .4, h - d), (R + d * .5, h - d), (R - .015 + d, h - .02 - d * .3), (R - .015 + d, .02 - h + d * .3))]      # a cut through the rim, d smaller all round
    with k.face(at, X):
        k.lathe([(0, -h * 1.35), (hub - .045, -h * 1.35), (hub - .035, -h * 1.2), (hub - .008, -h * 1.15), (hub, -h * 1.05), (hub, h * 1.05), (hub - .008, h * 1.15), (hub - .035, h * 1.2), (hub - .045, h * 1.35), (0, h * 1.35)], "trim", n=24, cap=False)
        for i in range(6): o = way(joint + 30 + 60 * i); q = o.cross(Z); k.loft([[o * u + q * (.1105 * g_ * x) + Z * (w * .21 * f * z) for x, z in ((1, .5), (.62, 1), (-.62, 1), (-1, .5), (-1, -.5), (-.62, -1), (.62, -1), (1, -.5))] for u, g_, f in ((hub - .012, 1.25, 1.25), (hub + (R - hub) * .14, .95, 1), (hub + (R - hub) * .86, .70, .85), (R - .004, 1.05, 1.1))], "trim")
        for a in (joint, joint + 180):
            o = way(a); t = Z.cross(o); shade = lambda p, m=k.frame.inverted(), t=t: float(abs((m @ p).dot(t)) < .005)      # the faces inside the groove
            k.loft([cross(a + g), cross(a + g + c)] + [cross(a + 180 * i / n) for i in range(1, n)] + [cross(a + 180 - g - c), cross(a + 180 - g)], "trim", tone=.5, soot=shade); k.loft([cross(a - .3, .0030), cross(a + .3, .0030)], "trim", soot=1, tone=0)      # its floor, 3 mm deep
            for e in (-1, 1): k.box((.046, .124, .080), "trim", at=o * (R - .078) + t * e * .0255, rot=Matrix((t, Z, o)).transposed(), bevel=.006)
            for z in (-.034, .034): k.rod(o * (R - .042) - t * .068 + Z * z, o * (R - .042) + t * .068 + Z * z, .011, "steel", n=6, bevel=0); nuts(k, [o * (R - .042) + t * e * .048 + Z * z for e in (-1, 1)], t, .016)

def build(k):
    # 1. ports at the back: steam in, spent steam out; the wire leaves from the board in front (13)
    k.pipe_port("+y", 1, "steam", "in", deep=.26); k.pipe_port("+y", 2, "spent steam", "out", deep=.26)
    # 2. plinth of dressed stones, with a pit the wheel dips into; on it a second course: one block under the engine, one under the alternator
    for y0, y1, cuts in ((.03, .42, (.03, .66, 1.24, 1.90, 2.44, 2.97)), (.42, .82, (.03, .40, 1.02, 1.62, 2.20, 2.97)), (.82, 1.27, (.03, .70, 1.53)), (1.27, 1.72, (.03, .45, 1.53)), (1.72, 2.18, (.03, .74, 1.53)), (.82, 1.27, (1.79, 2.42, 2.97)), (1.27, 1.72, (1.79, 2.20, 2.97)), (1.72, 2.18, (1.79, 2.50, 2.97)),
                         (2.18, 2.70, (.03, .60, 1.20, 1.78, 2.36, 2.97)), (2.70, 3.20, (.03, .42, 1.04, 1.66, 2.22, 2.97)), (3.20, 3.70, (.03, .62, 1.24, 1.90, 2.44, 2.97)), (3.70, 4.18, (.03, .44, 1.04, 1.70, 2.30, 2.97)), (4.18, 4.67, (.03, .66, 1.26, 1.86, 2.40, 2.97))):
        for a, b in zip(cuts, cuts[1:]): k.box((b - a - .010, y1 - y0 - .010, .25), "stone", at=((a + b) / 2, (y0 + y1) / 2, 0), bevel=.014)
    for a, b, c, d, h in ((.045, .045, 2.955, .800, .236), (.044, .79, 1.510, 2.20, .234), (1.810, .79, 2.956, 2.20, .235), (.043, 2.21, 2.957, 4.655, .236)): k.box((c - a, d - b, h), "mortar", at=((a + c) / 2, (b + d) / 2, 0), bevel=0, tone=.4)
    for y0, y1, cuts in ((.66, 1.24, (.28, .86, 1.46)), (1.24, 1.80, (.28, .62, 1.10, 1.46)), (1.80, 2.38, (.28, .92, 1.46)), (2.38, 2.86, (.28, .74, 1.12)), (2.86, 3.36, (.28, 1.12)), (3.36, 3.88, (.28, .66, 1.12)), (3.88, 4.40, (.28, 1.12)), (.66, 1.24, (1.86, 2.38, 2.92)), (1.24, 1.80, (1.86, 2.20, 2.92)), (1.80, 2.36, (1.86, 2.50, 2.92))):
        for a, b in zip(cuts, cuts[1:]): k.box((b - a - .008, y1 - y0 - .008, .355), "stone", at=((a + b) / 2, (y0 + y1) / 2, .245), bevel=.016)
    for a, b, c, d in ((.30, .68, 1.44, 2.36), (.30, 2.35, 1.10, 4.38), (1.88, .68, 2.90, 2.34)): k.box((c - a, d - b, .34 - a * .002), "mortar", at=((a + c) / 2, (b + d) / 2, .245), bevel=0, tone=.4)
    k.box((.84, .310, .125), "stone", at=(2.42, 4.820, 0), bevel=.014)                          # a step up to the paved corner
    with k.place((1.98, 5.12, 0), 180): engine(k)
    board(k)
    # 14. railing before crank and wheel: iron posts with a foot, two brass rails
    line = [Vector((x, y, .25)) for x, y in ((2.02, .115), (1.07, .115), (.115, .115), (.115, 1.42), (.115, 2.50))]
    for p in line: k.lathe([(0, -.004), (.050, -.004), (.050, .014), (.025, .022), (.018, .06), (.016, .96), (.028, .976), (.033, 1.0), (.028, 1.025), (0, 1.035)], "paint", at=p, n=10, cap=False); k.lathe([(0, -.030), (.024, -.020), (.030, 0), (.024, .020), (0, .030)], "paint", at=p + Z * .52, n=8, cap=False)
    for a, b in zip(line, line[1:]): [k.rod(a + Z * z, b + Z * z, q, "brass", n=12, bevel=0) for z, q in ((1.0, .018), (.52, .013))]
    # 15. oil for all the cups: a round tank of sheet with pressed beads and a lid, its gauge glass and its tap towards whoever walks by on the right, a can under the tap
    o = Vector((2.58, 2.98, .25)); k.lathe([(0, -.004), (.206, -.004), (.206, .018), (.190, .028), (.190, .148), (.201, .163), (.190, .178), (.190, .395), (.201, .410), (.190, .425), (.190, .556), (.208, .562), (.208, .588), (.150, .618), (.052, .642), (0, .642)], "paint", at=o, n=24, cap=False)
    k.lathe([(0, 0), (.046, 0), (.046, .020), (.036, .027), (.013, .029), (.013, .044), (0, .047)], "brass", at=o + Z * .638, n=12, cap=False); g, t = way(-32), way(14)
    for z in (.215, .520): k.rod(o + g * .180 + Z * z, o + g * .236 + Z * z, .013, "brass", n=8, bevel=0); k.lathe([(0, -.020), (.018, -.020), (.020, 0), (.018, .020), (0, .020)], "brass", at=o + g * .236 + Z * z, n=10, cap=False)
    k.rod(o + g * .236 + Z * .215, o + g * .236 + Z * .520, .010, "glass", n=8, bevel=0); k.rod(o + t * .180 + Z * .258, o + t * .290 + Z * .258, .014, "brass", n=8, bevel=0); k.rod(o + t * .276 + Z * .212, o + t * .276 + Z * .298, .016, "brass", n=8, bevel=0); u = Z.cross(t) * .045; k.bar(o + t * .276 - u + Z * .304, o + t * .276 + u + Z * .304, .018, .012, "brass", edge=0)
    p = o + t * .282; k.lathe([(0, 0), (.058, 0), (.062, .008), (.062, .066), (.026, .104), (.016, .112), (.016, .128), (0, .128)], "copper", at=p, n=14, cap=False); k.pipe([p + Z * .085 + way(100) * .035, p + Z * .150 + way(100) * .100, p + Z * .205 + way(100) * .190], .0065, "copper", n=5, bend=.03)
    # 16. the boxes one walks along; the paved corner at the back is open, so that one can step up to the stop valve, the gauge and the tank
    k.collide((0, 0, 0), (3, 3.25, 1.9)); k.collide((0, 3.25, 0), (1.75, 5, 1.9)); k.collide((1.75, 3.25, 0), (2.97, 4.67, .25)); k.collide((2.00, 4.67, 0), (2.84, 4.98, .125)); k.collide((1.53, .26, 1.9), (1.79, 2.74, 2.74)); k.collide((1.02, 2.88, 1.9), (1.54, 3.40, 2.48)); k.collide((2.07, .88, 1.9), (2.51, 2.12, 2.26)); k.collide((2.10, .28, 1.9), (2.90, .46, 2.11))
    return k

def engine(k):
    """Everything on the shaft and the cylinder, in a space turned half round: here the cylinder lies in front, the crank behind it, the wheel and the alternator to the left."""
    ax, C, r, L, N = 1.28, Vector((1.28, 3.62, 1.42)), .25, 1.25, 60                         # the engine's middle line, middle of the crank, crank, connecting rod, turns a minute
    vx, gx, tx, e, Le, wx, ox = .84, .70, .74, .045, 1.22, .32, -.74                         # line of the valve rod, of the governor, of the stop valve; the eccentric's throw and its rod; wheel, outer bearing
    pin, wrist, sheave = C - Y * r, C - Y * (r + L), Vector((vx, C.y - e, C.z)); A = Vector((-.31, C.y, C.z)); at_y = lambda x=ax: dict(at=(x, 0, C.z), rot=onto(Y))      # A: middle of the alternator
    # 3. bed: a long casting under cylinder and guides, from it a girder to the main bearing; under the crank a tray for the oil it throws
    k.casting(cut([(.840, .750), (1.675, .750), (1.675, 3.000), (1.140, 3.000), (1.140, 4.200), (.840, 4.200)], .045), (0, 0, .594), (0, 0, .645), "paint", up=Y, edge=.010)
    k.loft([k.oblong((ax, 1.87, z), .70 + w, 2.14 + w, .06) for z, w in ((.640, .050), (.662, .046), (.690, .006), (.980, .006), (1.004, .046), (1.012, .064), (1.050, .064), (1.058, .048))], "paint")
    for s in (-1, 1):
        for y in (.96, 1.60, 2.26, 2.70): k.box((.030, .070, .352), "paint", at=(ax + s * .358, y, .656), bevel=.008 if s > 0 else 0)
        nuts(k, [(ax + s * .372, y, .643) for y in (.80, 1.28, 1.93, 2.48)], Z, .020)
    nuts(k, [(x, y, .643) for x, y in ((.868, 3.10), (.868, 4.15), (1.112, 4.15), (1.40, 2.968), (1.645, 2.968))], Z, .018)
    k.casting([(2.80, .640), (4.170, .640), (4.160, .735), (4.130, .835), (4.080, .930), (4.020, 1.015), (3.968, 1.095), (3.938, 1.165), (3.928, 1.225), (3.312, 1.225), (3.302, 1.170), (3.272, 1.115), (3.220, 1.077), (3.150, 1.057), (3.060, 1.052), (2.80, 1.052)], (.895, 0, 0), (1.085, 0, 0), "paint", up=Z, flange=.036, web=.50)
    for y, h in ((3.105, .344), (3.385, .518), (3.855, .518)): [k.box((.040, .036, h), "paint", at=(x, y, .674), bevel=b) for x, b in ((.925, 0), (1.055, .004))]
    k.casting([(3.90, .642), (4.194, .642), (4.186, .735), (4.158, .842), (4.108, .943), (4.047, 1.030), (3.996, 1.108), (3.967, 1.172), (3.945, 1.205), (3.90, 1.215)], (.968, 0, 0), (1.012, 0, 0), "paint", up=Z, edge=.006)
    k.nameplate((1.265, 2.9415, .835), Y, wide=.32); k.casting(rect(-.19, -.115, .19, .115, .035), (ax, .800, .835), (ax, .772, .835), "cast_iron", up=Z, edge=.006, flange=.040, web=.40); nuts(k, [(ax + u, .773, .835 + v) for u in (-.168, 0, .168) for v in (-.094, .094)], -Y, .013)
    pan = lambda z, w: k.oblong((1.395, 3.62, z), .46 + w, .96 + w, .05); k.loft([pan(.596, -.04), pan(.612, -.03), pan(.700, .0), pan(.706, .0), pan(.706, -.03), pan(.640, -.045)], "cast_iron"); k.rod((1.50, 4.085, .635), (1.50, 4.135, .635), .013, "brass", n=8, bevel=0); k.rod((1.50, 4.125, .615), (1.50, 4.125, .668), .012, "brass", n=8, bevel=0)
    # 4. bearings: the main one on the girder, the outer one on a pillar
    bearing(k, .99, C.y, C.z, .197); bearing(k, ox, C.y, C.z, .197, .078, .20)
    k.casting([(3.30, .594), (3.94, .594), (3.94, .650), (3.84, .690), (3.78, .85), (3.80, 1.14), (3.83, 1.18), (3.83, 1.226), (3.41, 1.226), (3.41, 1.18), (3.44, 1.14), (3.46, .85), (3.40, .690), (3.30, .650)], (ox - .088, 0, 0), (ox + .088, 0, 0), "paint", up=Z, flange=.034, web=.45); nuts(k, [(ox, C.y + s * .275, .652) for s in (-1, 1)], Z, .020)
    # 5. cylinder: staves with brass bands round it, covers with their nuts, a saddle; lubricator on top, drain cocks below, worked by one handle
    n = 26; staves = [(q * math.cos(math.radians((i + f) * 360 / n)), q * math.sin(math.radians((i + f) * 360 / n))) for i in range(n) for q, f in ((.319, 0), (.333, .06), (.333, .94))]
    k.extrude(staves, (ax, .995, C.z), (ax, 1.695, C.z), "timber", up=Z, edge=0, heat=.20)
    for y in (1.055, 1.345, 1.635): k.lathe([(.329, y - .018), (.342, y - .018), (.342, y + .018), (.329, y + .018)], "brass", n=30, closed=True, **at_y())
    k.lathe([(0, .950), (.350, .950), (.354, .954), (.354, 1.000), (0, 1.000)], "paint", n=32, cap=False, heat=.22, **at_y()); k.lathe([(0, 1.690), (.354, 1.690), (.354, 1.736), (0, 1.736)], "paint", n=32, cap=False, heat=.22, **at_y())
    k.lathe([(0, .858), (.085, .858), (.100, .868), (.105, .880), (.215, .892), (.232, .906), (.340, .906), (.346, .912), (.346, .951), (0, .951)], "steel", n=32, cap=False, heat=.20, **at_y())
    k.lathe([(0, 1.735), (.346, 1.735), (.346, 1.772), (.340, 1.778), (.235, 1.778), (.215, 1.792), (.100, 1.800), (.078, 1.812), (.074, 1.860), (0, 1.860)], "steel", n=32, cap=False, heat=.20, **at_y())
    for y, s in ((.906, -1), (1.778, 1)): nuts(k, [Vector((ax, y, C.z)) + Vector((math.cos(a), 0, math.sin(a))) * .300 for a in [(i + .5) * tau / 12 for i in range(12)]], Y * s, .019)
    k.lathe([(0, 1.858), (.072, 1.858), (.072, 1.876), (.046, 1.880), (.046, 1.898), (0, 1.898)], "brass", n=18, cap=False, **at_y()); nuts(k, [(ax + s * .058, 1.875, C.z) for s in (-1, 1)], Y, .011)
    k.loft([k.oblong((ax, 1.345, z), w, d, .05) for z, w, d in ((1.052, .64, .64), (1.082, .64, .64), (1.092, .54, .56), (1.215, .50, .54))], "paint", heat=.18); nuts(k, [(ax + s * .292, 1.345 + q * .27, 1.081) for s in (-1, 1) for q in (-1, 1)], Z, .017)
    k.lathe([(0, 0), (.040, 0), (.040, .012), (.016, .020), (.016, .060), (.042, .068), (.046, .080), (.046, .165), (.040, .178), (.014, .186), (.014, .205), (.024, .210), (.024, .222), (0, .228)], "brass", at=(ax, 1.20, C.z + .328), n=16, cap=False)
    for y in (1.08, 1.61): p = Vector((ax + .245, y, C.z - .232)); k.rod(p - X * .03 + Z * .03, p + X * .055 - Z * .055, .013, "brass", n=8, bevel=0); k.lathe([(0, -.028), (.020, -.024), (.024, 0), (.020, .024), (0, .028)], "brass", at=p + X * .030 - Z * .030, n=10, cap=False); k.rod(p + X * .055 - Z * .040, p + X * .055 - Z * .105, .010, "brass", n=8, bevel=0); k.rod(p + X * .03 - Z * .03, p + X * .10 - Z * .03, .008, "steel", n=6, bevel=0)
    k.rod((ax + .340, 1.05, C.z - .262), (ax + .340, 1.98, C.z - .262), .009, "steel", n=6, bevel=0); k.lathe([(0, 0), (.014, .004), (.017, .03), (.014, .075), (0, .080)], "timber", at=(ax + .340, 1.97, C.z - .262), rot=onto(Y), n=10, cap=False); k.box((.05, .030, .105), "cast_iron", at=(ax + .345, 1.90, 1.052), bevel=.005)
    # 6. valve chest: cast on to the cylinder's side, its cover on studs; rod through a gland, pressure gauge towards whoever stands at the stop valve
    B = Vector((0, 1.345, C.z)); k.casting(rect(-.29, -.215, .29, .215, .03), B + X * 1.07, B + X * .725, "paint", up=Z, edge=.010, heat=.22)
    k.casting(rect(-.325, -.250, .325, .250, .03), B + X * .735, B + X * .705, "paint", up=Z, edge=.006, heat=.22); k.casting(rect(-.325, -.250, .325, .250, .03), B + X * .704, B + X * .668, "paint", up=Z, edge=.006, flange=.070, web=.40, heat=.20)
    nuts(k, [B + X * .668 + Y * y + Z * z for y, z in [(u, v) for u in (-.291, -.146, 0, .146, .291) for v in (-.216, .216)] + [(u, v) for u in (-.291, .291) for v in (-.072, .072)]], -X, .016)
    k.lathe([(0, 1.630), (.062, 1.630), (.062, 1.648), (.040, 1.654), (.040, 1.690), (0, 1.690)], "cast_iron", n=16, cap=False, heat=.2, **at_y(vx)); k.lathe([(0, 1.689), (.050, 1.689), (.050, 1.702), (.028, 1.706), (.028, 1.720), (0, 1.720)], "brass", n=16, cap=False, **at_y(vx))
    c = B + X * .6750; [k.bar(c + Y * y * .16 + Z * z * .12, c + Y * y + Z * z, .030, .012, "paint", up=-X, edge=0, heat=.2) for y in (-.257, .257) for z in (-.182, .182)]; k.lathe([(0, 0), (.062, 0), (.062, .012), (.050, .018), (0, .018)], "paint", at=B + X * .681, rot=onto(-X), n=18, cap=False, heat=.2)
    k.gauge((.875, 1.020, 1.545), -Y, .075, name="steam_pressure")
    # 7. pipes under the chest: steam, lagged in zinc, with the stop valve; spent steam
    sy, py = 1.52, 1.16; Q = Vector((.48, 0, .5))
    for x, mat in ((.48, "cast_iron"), (1.48, "cast_iron")): k.lathe([(0, .375), (.150, .375), (.150, .405), (.118, .410), (.090, .470), (.090, .485), (0, .485)], mat, n=20, cap=False, heat=.2, at=(x, 0, .5), rot=onto(Y)); nuts(k, [Vector((x, .404, .5)) + Vector((math.cos(a), 0, math.sin(a))) * .134 for a in [(i + .5) * tau / 6 for i in range(6)]], Y, .012)
    k.pipe([(.48, .475, .5), (.48, sy, .5), (tx, sy, .5), (tx, sy, .760)], .082, "zinc", n=16, bend=.13, heat=.2); [k.lathe([(.080, y - .014), (.089, y - .014), (.089, y + .014), (.080, y + .014)], "brass", n=16, closed=True, at=Q, rot=onto(Y)) for y in (.74, 1.20)]
    k.pipe([(1.48, .475, .5), (1.48, .62, .5), (tx, .62, .5), (tx, py, .5), (tx, py, 1.19)], .080, "cast_iron", n=16, bend=.13, heat=.18); k.flange((tx, py, .86), Z, .076, "cast_iron", heat=.18)
    for at, a in (((.48, .74, .5), Y), ((1.10, .62, .5), X)):                                 # cast saddles under both; a brass band holds the lagged one down
        with k.face(at, a): half = [(.080, -.254), (.080, -.234), (.030, -.218), (.025, -.128), (.068, -.066), (.068, -.040)]; k.casting(half + [(-x, y) for x, y in half[::-1]], (0, 0, -.034), (0, 0, .034), "cast_iron", up=Y, edge=.004); nuts(k, [(e * .056, -.232, 0) for e in (-1, 1)], Y, .012)
    v = k.valve((tx, sy, .925), Z, .074, up=-X, name="steam_valve", heat=.2); k.hand("steam valve", v, "-x"); [k.lathe([(0, 1.108), (.126, 1.108), (.126, 1.132), (.086, 1.138), (.086, 1.170), (.120, 1.180), (.120, 1.208), (0, 1.208)], "cast_iron", at=(tx, y, 0), n=18, cap=False, heat=.2) for y in (sy, py)]
    # 8. guides: two bright bars held by a yoke at each end; the crosshead slides between them
    for z in (1.250, 1.590): k.box((.150, 1.030, .050), "steel", at=(ax, 2.315, z - .025), bevel=.004)
    for y in (1.838, 2.800):
        for s in (-1, 1): k.box((.044, .068, .585), "paint", at=(ax + s * .104, y, 1.050), bevel=.008)
        k.box((.26, .078, .046), "paint", at=(ax, y, 1.613), bevel=.010); k.box((.19, .064, .176), "paint", at=(ax, y, 1.050), bevel=.006); nuts(k, [(ax + s * .095, y, 1.657) for s in (-1, 1)], Z, .015)
        k.box((.33, .112, .030), "paint", at=(ax, y, 1.052), bevel=.008); nuts(k, [(ax + s * .145, y, 1.080) for s in (-1, 1)], Z, .012)
    k.box((.12, .10, .176), "paint", at=(ax, 2.32, 1.050), bevel=.010, taper=(1, .6)); [k.oiler((ax, y, 1.612)) for y in (2.12, 2.54)]
    with k.moves("piston_rod", wrist, -Y, motion.crank_slide(r, L, N), bearing=.075, mates=("connecting_rod",)):
        k.rod((ax, 1.16, C.z), (ax, wrist.y - .11, C.z), .032, "steel", n=14, bevel=0); k.lathe([(0, -.185), (.044, -.185), (.052, -.176), (.058, -.120), (0, -.120)], "steel", at=wrist, rot=onto(Y), n=16, cap=False)
        k.box((.130, .060, .150), "steel", at=wrist + Vector((0, -.100, -.075)), bevel=.006)
        for s in (-1, 1):
            k.box((.036, .200, .212), "steel", at=wrist + Vector((s * .050, -.010, -.106)), bevel=.006); k.lathe([(0, 0), (.044, 0), (.044, .010), (.030, .016), (.030, .026), (0, .026)], "steel", at=wrist + X * s * .066, rot=onto(X * s), n=14, cap=False)
            k.box((.144, .250, .0375), "brass", at=wrist + Vector((0, 0, .1055 if s > 0 else -.143)), bevel=.003)
    # 9. crank disc, connecting rod, shaft with wheel, eccentric and the alternator's poles
    with k.moves("wheel", C, -X, motion.turn(N), bearing=.115):
        k.rod((-.862, C.y, C.z), (1.16, C.y, C.z), .070, "steel", n=20, bevel=0); k.lathe([(0, 0), (.120, 0), (.120, .030), (.335, .030), (.345, .040), (.345, .092), (.335, .100), (.312, .100), (.306, .090), (.110, .090), (.106, .106), (0, .106)], "steel", at=(1.105, C.y, C.z), rot=onto(X), n=36, cap=False)
        k.casting([(C.y + y, C.z + z) for y, z in arc(.304, -82, 82, 20) + arc(.150, 60, -60, 7)], (1.190, 0, 0), (1.212, 0, 0), "cast_iron", up=Z, edge=.004); k.rod(pin - X * .100, pin - X * .056, .082, "steel", n=20, bevel=0); k.rod(pin - X * .110, pin + X * .062, .046, "steel", n=16, bevel=0); k.lathe([(0, 0), (.053, 0), (.053, .010), (.044, .016), (0, .016)], "steel", at=pin + X * .058, rot=onto(X), n=18, cap=False); k.bolt(pin + X * .073, X, .018)
        great_wheel(k, (wx, C.y, C.z), 1.30, .18, .15, .20); k.rod((ox - .088 - .034, C.y, C.z), (ox - .088, C.y, C.z), .094, "steel", n=20)
        k.pulley((.56, C.y, C.z), X, .152, .050); k.rod(sheave - X * .024, sheave + X * .024, .1245, "cast_iron", n=26, bevel=0)
        k.flywheel(A, X, .415, .16, spokes=6, hub=.125, rim=.05)
        with k.face(A, X):
            for i in range(16):
                o = way(22.5 * i + 11.25); rot = Matrix((Z.cross(o), Z, o)).transposed(); k.box((.080, .150, .100), "cast_iron", at=o * .408, rot=rot, bevel=0); k.box((.128, .176, .026), "steel", at=o * .507, rot=rot, bevel=0)
                for j in range(4): k.box((.104, .174, .0165), "copper", at=o * (.418 + j * .0215), rot=rot, bevel=0, heat=.15)
        k.rod((-.010, C.y, C.z), (.140, C.y, C.z), .092, "slate", n=20, bevel=0); [k.lathe([(.090, -.016), (.112, -.016), (.112, .016), (.090, .016)], "copper", at=(x, C.y, C.z), rot=onto(X), n=24, closed=True) for x in (.028, .102)]
    with k.moves("connecting_rod", pin, -X, motion.crank_rod(r, L, N, -Y), mates=("wheel", "piston_rod")):
        for f in ([(-.134, -.052), (-.116, -.094), (-.070, -.094), (-.070, .094), (-.116, .094), (-.134, .052)], [(.070, -.094), (.106, -.094), (.122, -.064), (.122, .064), (.106, .094), (.070, .094)]): k.casting([(pin.y + y, pin.z + z) for y, z in f], (ax - .045, 0, 0), (ax + .045, 0, 0), "steel", up=Z, edge=.005)      # foot of the rod, and its cap
        for s in (-1, 1): k.box((.100, .069, .122), "brass", at=pin + Vector((0, s * .0375, -.061)), bevel=.003); k.rod(pin + Vector((0, -.134, s * .077)), pin + Vector((0, .150, s * .077)), .0115, "steel", n=8, bevel=0); nuts(k, [pin + Vector((0, .110, s * .077))], Y, .020); nuts(k, [pin + Vector((0, -.114, s * .077))], -Y, .018)      # two brasses round the pin, a gap between them to take up wear, two bolts
        k.lathe([(0, -1.215), (.030, -1.215), (.034, -1.12), (.038, -.62), (.040, -.16), (.050, -.112), (0, -.112)], "steel", at=pin, rot=onto(Y), n=14, cap=False)
        k.rod(wrist - X * .030, wrist + X * .030, .056, "steel", n=14, bevel=0); k.oiler(pin + Vector((0, -.036, .059)))
    # 10. valve gear: eccentric strap and rod, valve rod in its guide
    with k.moves("eccentric_rod", sheave, -X, motion.crank_rod(e, Le, N, -Y), mates=("wheel", "valve_rod")):
        k.lathe([(.1255, -.021), (.152, -.021), (.152, .021), (.1255, .021)], "brass", at=sheave, rot=onto(X), n=26, closed=True)
        for s in (-1, 1): k.box((.040, .064, .034), "brass", at=sheave + Vector((0, 0, s * .164 - .017)), bevel=.004); k.rod(sheave + Vector((0, -.045, s * .164)), sheave + Vector((0, .045, s * .164)), .008, "steel", n=6, bevel=0)
        k.bar(sheave - Y * .145, sheave - Y * (Le - .02), .046, .020, "steel", up=X); k.casting([(-.050, -.024), (.03, -.060), (.03, .060), (-.050, .024)], sheave - Y * .165 - X * .017, sheave - Y * .165 + X * .017, "steel", up=Z, edge=.004); k.rod(sheave - Y * Le - X * .012, sheave - Y * Le + X * .012, .034, "steel", n=14, bevel=0)
    knee = sheave - Y * Le
    with k.moves("valve_rod", knee, -Y, motion.crank_slide(e, Le, N), bearing=.055, mates=("eccentric_rod",)):
        for s in (-1, 1): k.box((.012, .110, .052), "steel", at=knee + Vector((s * .020, -.028, -.026)), bevel=.003)
        k.rod(knee - X * .034, knee + X * .034, .013, "steel", n=8, bevel=0); k.box((.050, .044, .052), "steel", at=knee + Vector((0, -.080, -.026)), bevel=.004); k.rod(knee - Y * .09, (vx, 1.42, C.z), .015, "steel", n=10, bevel=0)
    k.casting([(.075, 0), (.200, 0), (.200, .030), (.130, .055), (.042, .345)] + arc(.044, -20, 200, 6, z=.368) + [(-.030, .330), (.060, .060)], (vx, 2.055, 1.052), (vx, 1.995, 1.052), "cast_iron", up=Z, edge=.005); k.rod((vx, 1.985, C.z), (vx, 2.065, C.z), .026, "brass", n=14, bevel=0); k.oiler((vx, 2.025, 1.462)); k.bolt((vx + .17, 2.025, 1.081), Z, .012)
    # 11. governor: its pillar, the bevel gears in a round case, two balls on arms; the lever from its sleeve presses on the throttle's spindle
    G = Vector((gx, 1.98, 0)); gz, bx = 1.50, .56
    k.lathe([(0, .245), (.098, .245), (.098, .275), (.070, .285), (.052, .34), (.046, .42), (.036, 1.30), (.050, 1.33), (.050, 1.35), (.034, 1.37), (.034, 1.41), (0, 1.41)], "paint", at=G, n=18, cap=False); nuts(k, [G + way(90 * i + 45) * .082 + Z * .274 for i in range(4)], Z, .011)
    k.lathe([(0, -.095), (.040, -.090), (.064, -.055), (.070, 0), (.064, .055), (.036, .080), (.030, .110), (0, .110)], "cast_iron", at=G + Z * gz, n=18, cap=False); k.rod(G + Z * gz - X * .100, G + Z * gz, .030, "cast_iron", n=14, bevel=0); k.rod(G + Z * gz + X * .06, G + Z * gz + X * .078, .014, "brass", n=6, bevel=0)
    k.bar(G + Vector((.02, 0, .985)), G + Vector((.24, 0, .985)), .070, .034, "paint", up=Z)
    with k.moves("governor_shaft", (bx, G.y, gz), -X, motion.turn(2 * N), bearing=.05): k.rod((.525, G.y, gz), (gx - .05, G.y, gz), .014, "steel", n=10, bevel=0); k.pulley((bx, G.y, gz), X, .076, .050)
    k.belt_drive((bx, C.y, C.z), .154, (bx, G.y, gz), .078, -X, .042, turns=N)
    low = .045                                                                                # how far the sleeve lies below the middle of its way: the balls hang low, as at rest and at full load, and the throttle is wide open
    with k.moves("governor", G + Z * 2.0, Z, motion.turn(2 * N), bearing=.065):
        k.rod(G + Z * (gz + .10), G + Z * 2.445, .013, "steel", n=10, bevel=0); k.lathe([(0, 2.385), (.034, 2.385), (.040, 2.400), (.034, 2.425), (.016, 2.436), (.020, 2.452), (.014, 2.470), (0, 2.476)], "brass", at=G, n=14, cap=False)
        k.lathe([(0, 1.842), (.046, 1.842), (.046, 1.862), (.028, 1.868), (.028, 1.892), (.046, 1.898), (.046, 1.915), (0, 1.915)], "brass", at=G - Z * low, n=16, cap=False); k.lathe([(0, 1.914), (.060, 1.914), (.074, 1.94), (.074, 1.995), (.050, 2.040), (.022, 2.060), (0, 2.060)], "trim", at=G - Z * low, n=18, cap=False); k.lathe([(0, 1.764), (.022, 1.764), (.026, 1.772), (.026, 1.799), (0, 1.799)], "steel", at=G, n=12, cap=False)
        for s in (-1, 1):
            o = way(-31) * s; b = G + o * .180 + Z * 2.102; k.lathe([(.070 * math.sin(i * math.pi / 8), -.070 * math.cos(i * math.pi / 8)) for i in range(9)], "brass", at=b, n=16, cap=False)
            k.rod(G + o * .026 + Z * 2.405, b, .0085, "steel", n=6, bevel=0); k.rod(G + o * .060 + Z * (1.985 - low), b, .0065, "steel", n=6, bevel=0)
    fork, stem, end = Vector((gx, 1.945, 1.880 - low)), Vector((tx, 1.42, 1.880 - low * .186)), Vector((tx + .009, 1.29, 1.880 + low * .016)); k.lathe([(0, 1.625), (.060, 1.625), (.060, 1.650), (.040, 1.656), (.036, 1.720), (.046, 1.726), (.046, 1.742), (.020, 1.748), (.020, 1.764), (0, 1.764)], "cast_iron", at=(tx, 1.42, 0), n=16, cap=False, heat=.2); k.rod((tx, 1.42, 1.75), stem, .009, "steel", n=8, bevel=0)
    k.bar(fork, end, .024, .012, "steel", up=X); [k.bar((tx + .008 + s * .013, 1.30, 1.63), (tx + .008 + s * .013, 1.30, 1.895), .030, .010, "cast_iron", up=X) for s in (-1, 1)]; [k.rod((tx - .022, y, z), (tx + .036, y, z), .009, "steel", n=8, bevel=0) for y, z in ((1.30, 1.880), (1.42, stem.z))]
    # 12. alternator: its frame, two cast rings joined by bars, on two feet; through the openings between the bars one sees the back of the iron core with the coils in it; slip rings with brushes
    with k.face(A, X):
        for s in (-1, 1): k.lathe([(.650, s * .090), (.780, s * .090), (.790, s * .100), (.790, s * .138), (.776, s * .150), (.690, s * .150), (.650, s * .118)][::s], "paint", n=44, closed=True, heat=.12)
        k.lathe([(.558, -.112), (.668, -.112), (.668, .112), (.558, .112)], "cast_iron", n=44, closed=True, heat=.15); k.lathe([(.660, -.094), (.674, -.094), (.674, .094), (.660, .094)], "steel", n=40, closed=True, heat=.15, soot=.6)
        P = lambda q, a, z: way(a) * q + Z * z
        for i in range(36):
            a = 10 * i; [k.pipe([P(.586, a - 15, s * .100), P(.590, a - 2.2, s * .182), P(.620, a + 2.2, s * .182), P(.624, a + 15, s * .100)], .0175, "copper", n=4, bend=0, heat=.15) for s in (-1, 1)]          # a coil comes out of one slot in the inner layer, bends over and goes back into another in the outer one: a closed row of loops
        for s in (-1, 1): nuts(k, [way(36 * i + 18) * .735 + Z * s * .149 for i in range(10)], Z * s, .015); k.lathe([(.592, s * .197), (.620, s * .197), (.606, s * .217)][::s], "rope", n=30, closed=True)
        for i in range(18): o = way(20 * i + 10); k.loft([[o * q + Z.cross(o) * t + Z * z for t, q in ((.036, .655), (.028, .752), (.012, .764), (-.012, .764), (-.028, .752), (-.036, .655))] for z in (-.095, .095)], "paint", heat=.12)
        for s in (-1, 1): k.casting([(s * y, z) for y, z in ((.36, -.824), (.80, -.824), (.80, -.775), (.70, -.745), (.735, -.52), (.755, -.28), (.62, -.28), (.50, -.56), (.36, -.72))][::s], (0, 0, -.120), (0, 0, .120), "paint", up=Y, flange=.030, web=.55); nuts(k, [(s * .755, -.778, z) for z in (-.07, .07)], Y, .018)
        k.lathe([(.026, -.010), (.046, -.010), (.046, .010), (.026, .010)], "steel", at=(0, .806, 0), n=14, closed=True)
    q = Vector((.065, C.y - .20, 0)); k.foot(q + Z * .598, .12); k.rod(q + Z * .64, q + Z * 1.46, .014, "steel", n=8, bevel=0); [(k.box((.030, .075, .036), "brass", at=(x, C.y - .165, C.z - .018), bevel=.003), k.box((.022, .022, .026), "dark", at=(x, C.y - .118, C.z - .013), bevel=0)) for x in (.028, .102)]; k.box((.13, .030, .020), "slate", at=(q.x, q.y, C.z - .010), bevel=0)
    for x, u in ((.028, -.024), (.102, .024)): k.pipe([(x, C.y - .150, C.z - .010), (x, C.y - .150, C.z - .100), (q.x + u, q.y, C.z - .240), (q.x + u, q.y, .600)], .0085, "rope", n=5, bend=.04)
    k.box((.090, .034, .022), "cast_iron", at=(q.x, q.y, .900), bevel=0)

def board(k):
    # 13. the board: slate on angle irons, gauges, switch, the wheel that sets the voltage; behind it copper bars and the resistance; the pipe with the wires from the alternator
    bx, by = 2.50, .36
    k.box((.76, .030, .950), "slate", at=(bx, by, .960), bevel=.004)
    for s in (-1, 1): k.beam((bx + s * .36, by + .040, .285), (bx + s * .36, by + .040, 1.930), .050, "L", "paint", up=Y); k.foot((bx + s * .36, by + .045, .248), .12); k.bar((bx + s * .36, by + .045, 1.10), (bx + s * .36, by + .245, .258), .036, .010, "paint", up=X); k.box((.08, .08, .020), "cast_iron", at=(bx + s * .36, by + .245, .248), bevel=.004); nuts(k, [(bx + s * .35, by - .014, z) for z in (.995, 1.42, 1.845)], -Y, .010, "brass")
    k.box((.80, .070, .040), "paint", at=(bx, by + .020, 1.900), bevel=.008); k.wire_port("power", (bx, by + .020, 1.938), Z, "out")
    k.switch_post((bx - .06, by - .014, 1.235), -Y, post=False, wire=False, moves="main_switch", needle="load_needle", opens=30); k.hand("main switch", (bx - .06, .06, 1.15))
    for x, name in ((bx - .19, "voltage"), (bx + .19, "current")): k.gauge((x, by - .036, 1.665), -Y, .092, name=name)
    k.rod((bx + .26, by - .075, 1.20), (bx + .26, by + .05, 1.20), .012, "steel", n=8, bevel=0); k.wheel((bx + .26, by - .080, 1.20), -Y, .070); k.lathe([(0, 0), (.036, 0), (.036, .010), (0, .014)], "brass", at=(bx + .26, by - .014, 1.20), rot=onto(-Y), n=14, cap=False)
    k.lathe([(0, .012), (.105, .012), (.110, .020), (.110, .070), (.095, .085), (0, .085)], "cast_iron", at=(bx + .22, by, 1.20), rot=onto(Y), n=18, cap=False)
    for s in (-1, 1): k.box((.030, .008, .884 if s > 0 else .70), "copper", at=(bx - .06 + s * .06, by + .045, 1.02), bevel=0); [k.box((.028, .030, .028), "porcelain", at=(bx - .06 + s * .06, by + .030, z), bevel=0) for z in (1.08, 1.62)]
    for x, legs in ((bx - .19, ((-.030, 1.50, -.12), (.030, 1.56, 0))), (bx + .19, ((-.030, 1.44, 0), (.030, 1.38, 0)))):      # both instruments from behind: their backs, two studs each, copper wire bent square to the bars
        k.lathe([(0, .012), (.066, .012), (.066, .030), (.054, .038), (0, .038)], "brass", at=(x, by, 1.665), rot=onto(Y), n=16, cap=False)
        for u, z, to in legs: nuts(k, [(x + u, by + .036, 1.650)], Y, .012, "copper"); k.pipe([(x + u, by + .046, 1.655), (x + u, by + .046, z), (bx + to, by + .046, z)], .005, "copper", n=5, bend=0)
    k.box((.16, .180, .17), "paint", at=(2.29, .730, 1.335), bevel=.010); k.box((.13, .012, .14), "cast_iron", at=(2.29, .638, 1.350), bevel=.003); nuts(k, [(2.29 + s * .05, .632, z) for s in (-1, 1) for z in (1.370, 1.470)], -Y, .010)
    k.pipe([(2.29, .675, 1.345), (2.29, .675, 1.15), (2.29, .60, 1.02), (2.29, .60, .275), (2.44, .60, .275), (2.44, .46, .275), (2.44, .46, .98)], .018, "steel", n=8, bend=.06); k.box((.036, .10, .05), "cast_iron", at=(2.29, .628, .62), bevel=.004); k.box((.10, .060, .10), "cast_iron", at=(2.44, .455, .955), bevel=.006); k.box((.05, .10, .03), "cast_iron", at=(2.44, .42, .99), bevel=.004)
