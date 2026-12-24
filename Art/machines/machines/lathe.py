"""Engine lathe with cone pulleys, 2 x 4 x 2 m. It turns shafts, rollers and bolts from round steel bar.
Black bars come in at the back between two guides and lie against a stop. Hooks on two belts, driven by the small motor under the rollers, lift them one at a time; fixed fingers take each off the hooks and it rolls
into the trough behind the headstock. There a weight pushes it on by a rope, through the hollow spindle and into the chuck. It hangs on a loose wheel between two falls of the rope: so it sinks only half as far as the bar goes, and the floor is deep enough.
The three jaws of the chuck hold the bar, and its far end runs on the point of the tailstock. The tool on the carriage peels the black skin off: thick and black from the chuck to the tool, thin and bright behind it, wherever the carriage stands.
The long screw in front of the bed draws the carriage along; three gears at the end of the headstock turn it from the spindle. The rod under the screw carries two brass collars, where the carriage stops. The handwheels are for the person: along the bed, across it, and the slide of the tool.
Motor, countershaft and spindle are joined by flat belts. The two cones of steps stand opposite to each other: moved to a larger step, the spindle turns slower and stronger. The two gears behind the spindle, swung out of mesh here, make it slower still.
A finished part is cut off beside the carriage and falls between the ways, where nothing stands between carriage and tailstock, on a slide of bars. It rolls out through a window in the back of the bed on rollers that run downhill to the port in front. Curls of steel fall between the bars into the tray.
The countershaft's frame carries the switch, the lamp on its jointed arm, the wire, and on its outer side the spare gears, jaws and keys."""
CELLS, FAMILY = (2, 4, 2), "form"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import cut, onto

X, Y, Z, tau = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau
AX, AZ, RPM = 1.02, 1.10, 90                             # axis of the spindle, its turns a minute
CX, CZ = 1.50, 1.78                                      # countershaft
SX, SZ = .745, .70                                       # lead screw
RAW, FINE = .042, .034                                   # radius of a black bar, and of a turned one
STEPS, S0, SW = (.150, .125, .100, .075), 2.495, .062    # the cone pulley: its steps from the chuck backwards, where it begins, how wide a step is
BRACKET = [(1.435, 1.606), (1.60, 1.560), (1.705, 1.465), (1.748, 1.31)]
STROKE = .44                                             # metres the carriage goes

def axle(k, at, line, mat, n=22, **q): k.lathe(line, mat, at=(at[0], 0, at[1]), rot=onto(Y), n=n, cap=False, **q)          # round about an axis along y; line: (radius, y)

def cone(k, at, steps): axle(k, at, [(0, S0)] + [p for i, R in enumerate(steps) for a in [S0 + i * SW] for p in ((R - .004, a + .001), (R, a + .005), (R, a + SW))] + [(0, S0 + len(steps) * SW)], "trim", 26)

def belt(k, a, ra, b, rb, wide, turns, m=11):
    """The kit's flat belt in fewer pieces, for wheels that turn about -y; turns: of the wheel at a."""
    a, b = Vector(a), Vector(b); d = b - a; u = d.normalized(); w = (-Y).cross(u); q = math.asin((ra - rb) / d.length); vs, run, s, last = [], [], 0.0, None
    loop = [(c, u * math.cos(t) + w * math.sin(t), R) for c, R, p, e in ((a, ra, math.pi / 2 - q, 3 * math.pi / 2 + q), (b, rb, -math.pi / 2 + q, math.pi / 2 - q)) for t in [p + (e - p) * i / m for i in range(m + 1)]]
    for c, o, R in loop + loop[:1]:
        p = c + o * R; s += (p - last).length if last else 0; last = p
        for h, x in ((0, -1), (0, 1), (.009, 1), (.009, -1)): vs.append(p + o * h - Y * x * wide / 2); run.append((s, tau * ra * turns / 60))
    k.add(vs, [[i * 4 + e, i * 4 + 4 + e, i * 4 + 4 + (e + 1) % 4, i * 4 + (e + 1) % 4] for i in range(2 * m + 2) for e in range(4)], "belt", along=run, loose=True)

def curl(k, at, way, r, turns, pitch, wide=.012, n=11, **q):
    """A chip: a ribbon of steel wound like a spring, narrower towards its end."""
    m = round(turns * n); k.add([(r * (1 - .3 * i / m) * math.cos(i * tau / n), r * (1 - .3 * i / m) * math.sin(i * tau / n), pitch * i / n + e) for i in range(m + 1) for e in (0, wide)], [[2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2] for i in range(m)], "steel", m=Matrix.Translation(at) @ onto(way).to_4x4(), smooth=True, loose=True, **q)

def rail(k, points, line, mat="paint"):
    """k.band with any cut: line is (outwards, up), anticlockwise. The points go round what it holds with the clock, as seen from above; its corners are mitred."""
    P = [Vector(p) for p in points]; N = [Z.cross(q - p).normalized() for p, q in zip(P, P[1:])]; M = [N[0]] + [(p + q) / (1 + p.dot(q)) for p, q in zip(N, N[1:])] + [N[-1]]; line = cut(line, .004); m, n = len(line), len(P)
    k.add([p + o * x + Z * z for p, o in zip(P, M) for x, z in line], [[i * m + j, i * m + (j + 1) % m, (i + 1) * m + (j + 1) % m, (i + 1) * m + j] for i in range(n - 1) for j in range(m)] + [list(range(m))[::-1], [(n - 1) * m + j for j in range(m)]], mat)

def shaft(k, at, way):
    """A finished part, .40 long: a shaft with two journals, a collar and a groove."""
    with k.face(at, way): k.lathe([(0, -.20), (.020, -.20), (.024, -.196), (.024, -.125), (.034, -.125), (.034, .02), (.029, .026), (.034, .032), (.034, .110), (.026, .110), (.026, .196), (.022, .20), (0, .20)], "steel", n=12, cap=False, loose=True)

def hull(circles, m=16):
    """The line round some circles, anticlockwise: (x, z, radius) each."""
    P = sorted({(round(x + r * math.cos(i * tau / m), 5), round(z + r * math.sin(i * tau / m), 5)) for x, z, r in circles for i in range(m)}); line = []
    for way in (P, P[::-1]):
        half = []
        for p in way:
            while len(half) > 1 and (half[-1][0] - half[-2][0]) * (p[1] - half[-2][1]) - (half[-1][1] - half[-2][1]) * (p[0] - half[-2][0]) <= 1e-9: half.pop()
            half.append(p)
        line += half[:-1]
    return line

def build(k):
    rnd = k.dice("lathe").uniform; step = lambda i: S0 + (i + .5) * SW
    # 1. ports; the bars' way in: a lane between two guides, up to a stop
    k.item_port("+y", 1, "bars", "in", deep=.30); k.item_port("-y", 1, "parts", "out", deep=.30)
    for y in (3.675, 3.565, 3.46, 3.355, 3.255, 3.145, 3.06): k.rod((.182, y, .468), (.818, y, .468), .032, "steel", n=10, bevel=0); k.rod((.128, y, .468), (.872, y, .468), .011, "steel", n=6, bevel=0)
    for s in (-1, 1):
        x = .5 + s * .336; k.band([(x, 3.705, .475), (x, 3.020, .475)], .026, .20); k.band([(x, 3.705, .582), (x, 3.018, .582)], .050, .018, "trim"); k.beam((.5 + s * .35, 3.10, .045), (.5 + s * .35, 3.10, .40), .05, "L", up=Y); k.foot((.5 + s * .35, 3.10, 0), .11)
        x = .474 + s * .088; k.band([(.474 + s * .30, 3.93, .528), (x, 3.66, .528), (x, 3.03, .528)], .012, .046, "steel")
    k.beam((.826, 3.019, .485), (.174, 3.019, .485), .17, "U", wide=.040, up=Z); [k.bolts((x, 3.022, .445), (x, 3.022, .525), 2, -Y, .012) for x in (.205, .795)]; [k.box((.012, .020, .138), "paint", at=(x, 3.013, .416), bevel=0) for x in (.36, .64)]; k.box((.10, .012, .07), "cast_iron", at=(.474, 3.044, .505), bevel=.003)
    # 2. what lifts the bars: hooks on two belts between the rollers, fingers that take each bar off, the trough
    lift(k)
    # 3. the bed: two walls with flanges, cross ribs between them, two ways of bright steel; legs
    bed(k)
    # 4. headstock: open on top, two bearings with caps
    head(k)
    # 5. what turns
    train(k)
    # 6. carriage and tailstock
    with k.moves("carriage", (AX, 1.85, .9), -Y, motion.slide(STROKE, 2), mates=("spindle", "lead_screw")):
        with k.place((AX, 1.85, 0)): carriage(k)
        axle(k, (AX, AZ), [(FINE - .001, 1.930), (RAW, 1.938), (RAW, 2.64)], "cast_iron", 24, loose=True, back=False)                            # what is still black of the bar goes with the tool, and out of sight into the chuck and the hollow spindle
    tailstock(k)
    # 7. the way out and the tray
    out(k); tray(k)
    # 8. countershaft on its frame, motor, switch, lamp, tools
    frame(k)
    # 9. where the person stands
    for x in (.10, .30, .50): k.box((.045, 1.94, .030), "timber", at=(x, 1.70, 0), bevel=0)
    for i in range(11): k.extrude([(-.070, 0), (.070, 0), (.070, .019), (.065, .024), (-.065, .024), (-.070, .019)], (.05, .82 + i * .176, .029), (.55, .82 + i * .176, .029), "timber", up=Z, edge=0)
    k.hand("carriage", (.55, 1.92, .75), "-x"); k.hand("switch", (1.82, 2.10, 1.35), "-y")
    k.collide((0, 0, 0), (2, 4, 1.9))
    return k

def lift(k):
    A, B, R = Vector((.50, 0, .36)), Vector((.82, 0, 1.10)), .045; L = (B - A).length; d = (B - A) / L; n = Vector((-d.z, 0, d.x)); rest = R + .009 + RAW; first = (.5 + RAW - A.z - n.z * rest) / d.z; p = (L - first) / 3; ys = (3.20, 3.62); a_minute = 5; T = p * a_minute / (tau * R)
    for y in ys: belt(k, A + Y * y, R, B + Y * y, R, .044, -T)
    def hook(o, s): k.extrude([(0, -.020), (.086, -.020), (.106, .030), (.094, .034), (.080, -.002), (0, -.002)], o - Y * .0215, o + Y * .0215, "trim", up=d * s, edge=0)                  # a broad shelf out of the belt, its tip bent up round the bar
    bar = lambda x, z: axle(k, (x, z), [(0, 3.05), (RAW - .004, 3.05), (RAW, 3.054), (RAW, 3.946), (RAW - .004, 3.95), (0, 3.95)], "cast_iron", 14, loose=True)
    for tag, way, s0 in (("up", 1, first), ("down", -1, .10)):
        with k.moves("bars_" + tag, A + Y * 3.41, d * way, motion.loop(round(p, 4), a_minute)):
            for i in range(3):
                o = A + n * way * (R + .008) + d * (s0 + i * p) - d * RAW * way
                for y in ys: hook(o + Y * y, way)
                if way > 0: c = A + n * rest + d * (s0 + i * p); bar(c.x, c.z)
    for name, c, y0, y1 in (("low_shaft", A, 3.13, 3.665), ("top_shaft", B, 3.13, 3.79)):
        with k.moves(name, c + Y * 3.5, Y, motion.turn(round(T, 2))):
            k.rod(c + Y * y0, c + Y * y1, .016, "steel", n=10); [k.lathe([(0, -.026), (R - .002, -.026), (R, 0), (R - .002, .026), (0, .026)], "trim", at=c + Y * y, rot=onto(Y), n=18, cap=False) for y in ys]
            if c is A: k.pulley(c + Y * 3.42, Y, .062, .04)
            else: [k.lathe([(.0095, .0265), (0, .0265)], "dark", at=c + Y * y + Matrix.Rotation(a, 3, "Y") @ (X * .029), rot=onto(Y * e), n=8, cap=False, back=False) for y in ys for e in (-1, 1) for a in (.4, .4 + tau / 4, .4 + tau / 2, .4 + tau * .75)]
    for y in (3.30, 3.54): k.box((.13, .08, .030), "cast_iron", at=(A.x, y, 0), bevel=.005); k.box((.075, .055, .245), "paint", at=(A.x, y, .026), bevel=.006); k.bearing((A.x, y, A.z), Y, .016, .092, oiler=False)
    for y in (3.30, 3.72):
        # a post for each end: on its head sit the upper shaft's bearing and the trough
        k.foot((.93, y, 0), .14); k.beam((.93, y, .045), (.93, y, .965), .06, "O", up=X); k.casting([(.755, .985), (.90, .925), (.96, .925), (1.085, .985), (1.085, 1.018), (.755, 1.018)], (0, y + .032, 0), (0, y - .032, 0), edge=.006); k.bearing((B.x, y, B.z), Y, .016, .084, oiler=False)
        k.casting([(.978, 1.015), (1.062, 1.015), (1.062, 1.050), (1.045, 1.050), (1.02, 1.026), (.995, 1.050), (.978, 1.050)], (0, y + .025, 0), (0, y - .025, 0), "cast_iron", edge=.003)
    for z in (.20, .90): k.bar((.93, 3.30, z), (.93, 3.72, z), .045, .012, up=X)
    k.bar((.915, 3.25, .990), (.915, 3.77, .990), .05, .012, up=X)
    for y in (3.25, 3.40, 3.56, 3.68): k.casting([(.90, .975), (.93, .975), (.985, 1.066), (.985, 1.080), (.84, 1.151), (.80, 1.151), (.80, 1.143), (.888, 1.085)], (0, y + .006, 0), (0, y - .006, 0), "steel", edge=.002)            # fingers
    # the trough: an angle iron on its corner, with the bar that goes next; the pusher, its rope over a wheel, the weight
    k.beam((AX, 3.02, 1.0788), (AX, 3.975, 1.0788), .07, "L", "steel", up=(1, 0, 1)); bar(AX, AZ - .0005); w = AX + .115
    axle(k, (AX, AZ), [(0, 3.952), (.034, 3.952), (.036, 3.956), (.036, 3.980), (.030, 3.986), (0, 3.986)], "cast_iron", 16); k.bar((AX, 3.968, AZ), (w + .012, 3.968, AZ), .026, .014, "cast_iron", up=Y); k.rope([(w, 3.968, AZ), (w, 3.12, AZ)] + [(w, 3.12 - .045 * math.sin(a), AZ - .045 + .045 * math.cos(a)) for a in (.4, .8, 1.2, 1.57)] + [(w, 3.075, .905)], .006, "rope"); k.rope([(w + .08, 3.12, AZ - .045), (w + .08, 3.12, .905)], .006, "rope")
    k.lathe([(0, -.014), (.052, -.014), (.052, -.009), (.040, -.004), (.040, .004), (.052, .009), (.052, .014), (0, .014)], "trim", at=(w, 3.12, AZ - .045), rot=onto(X), n=16, cap=False); k.rod((AX + .018, 3.12, AZ - .045), (w + .098, 3.12, AZ - .045), .013, "steel", n=8); k.rod((w + .068, 3.12, AZ - .045), (w + .092, 3.12, AZ - .045), .021, "cast_iron", n=10, bevel=0)
    # the weight hangs on a loose wheel between two falls of the rope: it sinks half as far as the pusher goes, and there is room for that down to the floor
    c = Vector((w + .04, 3.0975, .905)); e = Vector((-.045, .080, 0)).normalized(); k.lathe([(0, -.011), (.053, -.011), (.053, -.008), (.0459, -.003), (.0459, .003), (.053, .008), (.053, .011), (0, .011)], "trim", at=c, rot=onto(e), n=16, cap=False); k.rod(c - e * .026, c + e * .026, .009, "steel", n=8, bevel=0)
    for s in (-1, 1): k.bar(c + e * s * .017 + Z * .014, c + e * s * .017 - Z * .085, .020, .006, "steel", up=e, edge=0)
    k.lathe([(0, .600), (.056, .600), (.056, .678), (.049, .681), (.056, .684), (.056, .762), (.020, .768), (.020, .826), (0, .826)], "cast_iron", at=(c.x, c.y, 0), n=16, cap=False)
    # its motor, with a worm in the case
    m = Vector((.70, 3.28, .125)); k.box((.20, .30, .022), "cast_iron", at=(.70, 3.32, 0), bevel=.004); k.motor(m, Y, .072, .19, .06, drop=.104); k.box((.10, .055, .13), "paint", at=(.70, 3.385, .020), bevel=.010); k.rod((.70, 3.37, .125), (.70, 3.445, .125), .012, "steel", n=8); k.pulley((.70, 3.42, .125), Y, .034, .04); belt(k, A + Y * 3.42, .062, (.70, 3.42, .125), .034, .030, -T)

def bed(k):
    top = [(-.012, .735), (.012, .735), (.045, .756), (.045, .80), (-.045, .80), (-.045, .756)]; low = [(-.045, .53), (.045, .53), (.045, .562), (.012, .580), (-.012, .580), (-.045, .562)]
    for x in (AX - .18, AX + .18):
        for line in (top, low): k.casting(line, (x, 2.895, 0), (x, .50, 0), edge=.007)
        k.extrude([(-.026, 0), (.026, 0), (.010, .031), (-.010, .031)], (x, 2.33, .7995), (x, .50, .7995), "steel", up=Z)
    for x, y0, y1 in ((AX - .18, .50, 2.88), (AX + .18, .50, 1.20), (AX + .18, 1.66, 2.88)): k.box((.028, y1 - y0, .180), "paint", at=(x, (y0 + y1) / 2, .568), bevel=0)
    for y in (.93, 1.182, 1.678, 2.02, 2.36): k.box((.35, .030, .165), "paint", at=(AX, y, .590), bevel=0)
    for y in (.86, 1.14, 1.42, 1.70, 1.98, 2.26): k.box((.034, .034, .180), "paint", at=(AX - .200, y, .568), bevel=.008)
    for y in (.86, 1.13, 1.73, 2.00, 2.27): k.box((.034, .034, .180), "paint", at=(AX + .200, y, .568), bevel=0)
    k.casting([(-.225, .53), (.225, .53), (.225, .80), (-.225, .80)], (AX, .52, 0), (AX, .472, 0), flange=.034, web=.55); k.nameplate((AX, .4835, .665), wide=.27); k.box((.45, .03, .27), "paint", at=(AX, 2.887, .53), bevel=.006)
    # the leg in front, splayed, with an arch; the one under the headstock is a cupboard
    leg = [(-.25, 0), (-.13, 0), (-.105, .12), (-.045, .19), (.045, .19), (.105, .12), (.13, 0), (.25, 0), (.25, .045), (.205, .10), (.175, .36), (.200, .50), (.200, .53), (-.200, .53), (-.200, .50), (-.175, .36), (-.205, .10), (-.25, .045)]
    k.casting(leg, (AX, .765, 0), (AX, .585, 0), flange=.026, web=.6)
    for s in (-1, 1): k.box((.13, .215, .030), "paint", at=(AX + s * .19, .675, 0), bevel=.008); [k.bolt((AX + s * .225, y, .030), Z, .014) for y in (.582, .768)]; k.bolts((AX + s * .150, .62, .567), (AX + s * .150, .73, .567), 2, Z, .013)
    k.loft([k.oblong((AX, 2.655, z), w, l, .03) for z, w, l in ((0, .54, .62), (.060, .54, .62), (.080, .47, .55), (.480, .43, .52), (.505, .46, .57), (.540, .46, .57))], "paint", smooth=False)
    with k.face((AX - .228, 2.655, .285), -X, up=(.07, 0, 1)):
        k.box((.40, .33, .014), "paint", bevel=.005); k.box((.35, .28, .010), "paint", at=(0, 0, .013), bevel=.006); [k.box((.20, .013, .003), "dark", at=(-.02, y, .0225), bevel=0) for y in (.045, .075, .105)]
        for y in (-.10, .10): k.rod((-.187, y - .03, .016), (-.187, y + .03, .016), .011, "steel", n=8)
        k.lathe([(0, 0), (.010, .002), (.010, .018), (.019, .026), (.017, .040), (0, .045)], "brass", at=(.135, 0, .022), n=12, cap=False)

def head(k):
    k.casting([(-.215, .795), (.215, .795), (.215, .845), (.185, .872), (.185, .920), (-.185, .920), (-.185, .872), (-.215, .845)], (AX, 2.90, 0), (AX, 2.32, 0), edge=.010)
    for s in (-1, 1): k.bolts((AX + s * .200, 2.38, .858), (AX + s * .200, 2.85, .858), 3, Z + X * s * .9, .013)
    for y0, y1 in ((2.322, 2.418), (2.812, 2.902)):
        m = (y0 + y1) / 2; k.casting([(-.185, .90), (.185, .90), (.180, .95), (.142, 1.03), (.142, AZ - .002), (-.142, AZ - .002), (-.142, 1.03), (-.180, .95)], (AX, y1, 0), (AX, y0, 0), edge=.010)
        k.casting([(-.142, AZ + .002), (.142, AZ + .002), (.142, AZ + .034), (.106, AZ + .034)] + [(.106 * math.cos(a), AZ + .012 + .106 * math.sin(a)) for a in [math.pi * i / 10 for i in range(2, 9)]] + [(-.106, AZ + .034), (-.142, AZ + .034)], (AX, y1 - .006, 0), (AX, y0 + .006, 0), edge=.007)
        for s in (-1, 1): k.bolt((AX + s * .124, m, AZ + .034), Z, .016)
        k.oiler((AX, m, AZ + .112), back=False); [axle(k, (AX, AZ), [(.058, y), (.080, y), (.080, y + .012), (.058, y + .012)], "brass", 20, closed=True) for y in (y0 - .007, y1 - .005) if y0 > 2.5]
    k.box((.030, .42, .12), "paint", at=(AX - .165, 2.62, .905), bevel=.008); k.box((.024, .42, .05), "paint", at=(AX + .165, 2.62, .905), bevel=.008)
    # back gears, swung out of mesh: their shaft in two arms behind the spindle
    b = Vector((AX + .245, 0, AZ)); k.gear(b + Y * 2.768, Y, .150, .034, 27); k.gear(b + Y * 2.455, Y, .056, .045, 10); k.rod(b + Y * 2.36, b + Y * 2.90, .017, "steel", n=12); k.rod(b + Y * 2.48, b + Y * 2.752, .030, "cast_iron", n=14)
    for y in (2.385, 2.858): k.casting([(.10, 1.02), (.235, AZ - .042), (.275, AZ - .030), (.290, AZ), (.275, AZ + .030), (.245, AZ + .042), (.10, AZ + .045)], (AX, y + .020, 0), (AX, y - .020, 0), edge=.007)
    # feed box in front, with two levers and a plate for the speeds
    k.casting([(.690, .600), (.800, .585), (.800, .795), (.720, .795), (.690, .755)], (0, 2.86, 0), (0, 2.42, 0), edge=.010); [k.bolt((.691, y, z), -X, .012) for y in (2.455, 2.60) for z in (.635, .735)]
    for y, t in ((2.69, -.5), (2.79, .35)): k.lathe([(0, 0), (.026, 0), (.026, .012), (.016, .020), (0, .022)], "cast_iron", at=(.691, y, .69), rot=onto(-X), n=14, cap=False); k.lever((.672, y, .69), (.640, y + math.sin(t) * .10, .69 + math.cos(t) * .10), .009)

def train(k):
    C1, C4 = Vector((AX, AZ)), Vector((SX, SZ)); u = .0065; N = (12, 11, 11, 22); r = [n * u for n in N]; y = 2.955                                                  # four gears from the spindle down to the screw
    g = math.atan2(C4.y - C1.y, C4.x - C1.x) - .30; C2 = C1 + Vector((math.cos(g), math.sin(g))) * (r[0] + r[1]); q = C4 - C2; D, a, b = q.length, r[1] + r[2], r[2] + r[3]; e = (a * a - b * b + D * D) / (2 * D); f = q / D; C3 = C2 + f * e + Vector((-f.y, f.x)) * math.sqrt(a * a - e * e) * (1 if (Vector((-f.y, f.x)).dot(C1 - C2) > 0) else -1)
    C, turned = [C1, C2, C3, C4], [0.0]; local = lambda v: math.atan2(v.y, -v.x)                                                                                         # an angle as gear() counts it, seen from behind
    for i in range(3): w = local(C[i + 1] - C[i]); s = ((w - turned[i]) / (tau / N[i])) % 1; turned.append(w + math.pi + (s - .5) * tau / N[i + 1])
    wheel = lambda i, mat, **q: k.gear((C[i].x, y, C[i].y), Y, r[i], .032, N[i], mat, turned=turned[i], **q); speed = [RPM * N[0] / n for n in N]
    # spindle: hollow, with chuck, bar, gears and cone
    with k.moves("spindle", (AX, 2.25, AZ), -Y, motion.turn(RPM), mates=("gear_1",)):
        axle(k, (AX, AZ), [(0, 2.30), (.060, 2.30), (.060, 3.006), (.056, 3.010), (.047, 3.010), (.047, 2.93), (0, 2.93)], "steel"); axle(k, (AX, AZ), [(.0475, 2.984), (0, 2.984)], "dark", back=False); wheel(0, "cast_iron", hub=.010)
        cone(k, (AX, AZ), STEPS); k.gear((AX, 2.455, AZ), Y, .150, .045, 28, hub=.09); k.gear((AX, 2.768, AZ), Y, .056, .034, 10)
        axle(k, (AX, AZ), [(0, 2.18), (.148, 2.18), (.165, 2.194), (.165, 2.224), (.158, 2.229), (.158, 2.238), (.165, 2.243), (.165, 2.278), (.155, 2.288), (.112, 2.290), (.112, 2.312), (0, 2.312)], "steel", 32); axle(k, (AX, AZ), [(0, 2.1785), (.054, 2.1785)], "dark", back=False)
        for i in range(3):
            with k.place((AX, 2.18, AZ), rot=Matrix.Rotation(i * tau / 3 + .35, 3, "Y")):
                k.box((.046, .004, .110), "dark", at=(0, 0, .050), bevel=0); k.extrude([(.01, .150), (-.020, .150), (-.020, .110), (-.038, .110), (-.038, .076), (-.056, .076), (-.056, RAW), (.01, RAW)], (-.016, 0, 0), (.016, 0, 0), "steel", up=Z, edge=.002)
                for z in (.128, .092): k.bolt((0, -.020 if z > .11 else -.038, z), -Y, .010, "cast_iron")
                k.rod((0, .080, .150), (0, .080, .167), .017, "cast_iron", n=12, bevel=0); k.box((.014, .014, .003), "dark", at=(0, .080, .1665), bevel=0)
        axle(k, (AX, AZ), [(0, 2.20), (FINE, 2.20), (FINE, 1.386), (FINE - .004, 1.382), (0, 1.382)], "steel", 24)
    for i, name in ((1, "gear_1"), (2, "gear_2")):
        with k.moves(name, (C[i].x, y, C[i].y), Y if i == 1 else -Y, motion.turn(round(speed[i], 2)), mates=("spindle", "gear_1", "gear_2", "lead_screw")): wheel(i, "cast_iron")
        k.rod((C[i].x, 2.91, C[i].y), (C[i].x, 2.992, C[i].y), .013, "steel", n=10); k.bolt((C[i].x, 2.985, C[i].y), Y, .018)
    with k.moves("lead_screw", (SX, 1.6, SZ), Y, motion.turn(round(speed[3], 2)), mates=("gear_2",)):
        wheel(3, "cast_iron"); k.rod((SX, 2.38, SZ), (SX, 2.985, SZ), .015, "steel", n=12); p, c = .058, 10; m = round((2.40 - .565) / p * c); k.rod((SX, .545, SZ), (SX, 2.41, SZ), .0125, "steel", n=8)
        k.add([(SX + q * math.cos(i * tau / c), .565 + p * (i / c + e), SZ - q * math.sin(i * tau / c)) for i in range(m + 1) for q, e in ((.012, 0), (.0195, .25), (.012, .50))], [[3 * i - 3 + q, 3 * i + q, 3 * i + q + 1, 3 * i - 2 + q] for i in range(1, m + 1) for q in range(2)], "steel", smooth=True, back=False)
    line = hull([(*c, q + .022) for c, q in zip(C, r)]); P = [Vector(p) for p in line]; n = len(P)                                                                              # the guard: a dish of cast iron round the gears, open to whoever oils them
    k.casting([(-x, z) for x, z in line][::-1], (0, 2.905, 0), (0, 2.925, 0), edge=.004); E = [(P[(i + 1) % n] - P[i]).normalized() for i in range(n)]; O = [Vector((E[i - 1].y + E[i].y, -E[i - 1].x - E[i].x)) / (1 + E[i - 1].dot(E[i])) for i in range(n)]
    k.loft([[Vector((p.x + o.x * a, h, p.y + o.y * a)) for a, h in ((-.006, 2.915), (.010, 2.915), (.010, 2.990), (.006, 2.994), (-.022, 2.994), (-.022, 2.986), (-.002, 2.986))] for p, o in zip(P, O)], "paint", closed=True, smooth=False)
    # what carries screw and stop rod in front
    k.casting([(.705, .585), (.735, .570), (.80, .570), (.80, .745), (.735, .745), (.705, .725)], (0, .600, 0), (0, .545, 0), "cast_iron", edge=.007); k.oiler((SX, .572, .742), back=False); k.rod((SX, .535, .615), (SX, 2.44, .615), .012, "steel", n=10, loose=True)
    for y0 in (1.02, 2.26): k.lathe([(0, -.018), (.024, -.018), (.026, -.015), (.026, .015), (.024, .018), (0, .018)], "brass", at=(SX, y0, .615), rot=onto(Y), n=14, cap=False); k.bolt((SX - .025, y0, .615), -X, .010)

def carriage(k):
    f = SX - AX                                          # the screw, seen from the axis of the spindle
    # saddle on the two ways, with wipers at its ends; the apron hangs in front of the screw
    k.box((.200, .42, .050), "paint", at=(-.225, 0, .8315), bevel=.010); k.box((.105, .42, .050), "paint", at=(.18, 0, .8315), bevel=.010); k.box((.50, .23, .058), "paint", at=(-.03, 0, .8335), bevel=.012)
    for x in (-.18, .18): [k.box((.066, .012, .030), "cast_iron", at=(x, s * .214, .8335), bevel=.002) for s in (-1, 1)]
    k.casting([(-.165, .572), (.150, .572), (.190, .612), (.190, .850), (-.190, .850), (-.190, .597)], (-.300, 0, 0), (-.326, 0, 0), edge=.008)
    k.lathe([(0, 0), (.066, 0), (.066, .012), (.040, .022), (.036, .050), (0, .050)], "paint", at=(-.324, .075, .700), rot=onto(-X), n=22, cap=False); k.rod((-.36, .075, .700), (-.425, .075, .700), .015, "steel", n=10); k.wheel((-.410, .075, .700), -X, .105); k.rod((-.405, .145, .778), (-.478, .145, .778), .013, "timber", n=10)
    k.lathe([(0, 0), (.040, 0), (.040, .010), (.022, .018), (0, .020)], "cast_iron", at=(-.325, -.075, .755), rot=onto(-X), n=18, cap=False); k.lever((-.342, -.075, .755), (-.385, -.020, .835), .010)
    k.lathe([(0, 0), (.034, 0), (.034, .010), (.018, .018), (0, .020)], "cast_iron", at=(-.325, -.110, .650), rot=onto(-X), n=18, cap=False); k.lever((-.342, -.110, .650), (-.380, -.165, .570), .010); k.box((.050, .090, .085), "cast_iron", at=(f, -.10, .655), bevel=.006)
    k.oiler((-.24, .165, .880), back=False)
    # cross slide: dovetail, screw, handwheel with its ring of marks
    k.box((.47, .145, .034), "paint", at=(-.025, 0, .8895), bevel=.006); k.extrude([(-.050, 0), (.050, 0), (.062, .016), (-.062, .016)], (-.262, 0, .9225), (.205, 0, .9225), "steel", up=Z, edge=0); k.box((.300, .165, .042), "paint", at=(-.135, 0, .937), bevel=.008)
    k.box((.030, .090, .056), "cast_iron", at=(-.272, 0, .882), bevel=.006); k.lathe([(0, 0), (.030, 0), (.030, .020), (.026, .024), (0, .024)], "steel", at=(-.286, 0, .910), rot=onto(-X), n=20, cap=False); k.rod((-.30, 0, .910), (-.395, 0, .910), .010, "steel", n=8); k.wheel((-.385, 0, .910), -X, .060); k.rod((-.380, -.036, .950), (-.430, -.036, .950), .009, "timber", n=8)
    # the tool's own slide on a turntable, the tool post with its tool, the lever that clamps it
    k.lathe([(0, .977), (.078, .977), (.078, .990), (.074, .994), (0, .994)], "steel", at=(-.135, .040, 0), n=26, cap=False)
    with k.place((-.135, .040, 0), turn=22):
        k.box((.245, .100, .028), "paint", at=(-.015, 0, .992), bevel=.006); k.box((.225, .084, .032), "steel", at=(-.010, 0, 1.018), bevel=.005); k.rod((-.12, 0, 1.030), (-.185, 0, 1.030), .010, "steel", n=8); k.lathe([(0, 0), (.022, 0), (.022, .016), (0, .016)], "steel", at=(-.122, 0, 1.030), rot=onto(-X), n=16, cap=False); k.wheel((-.180, 0, 1.030), -X, .046, spokes=4); k.rod((-.176, .026, 1.058), (-.215, .026, 1.058), .008, "timber", n=8)
    c = Vector((-.155, .042, 0)); [k.box((q, q, h), "cast_iron", at=c + Z * z, bevel=.005) for q, h, z in ((.100, .026, 1.046), (.066, .032, 1.070), (.100, .026, 1.100))]; [k.bolt(c + Vector((x * .036, y * .036, 1.126)), Z, .010) for x in (-1, 1) for y in (-1, 1)]; k.rod(c + Z * 1.12, c + Z * 1.152, .014, "steel", n=10); k.lever(c + Z * 1.144, c + Vector((-.095, -.075, 1.190)), .009)
    k.box((.160, .024, .024), "steel", at=(-.146, .076, 1.075), bevel=.002); k.add([(-.068, .064, 1.075), (-.068, .088, 1.075), (-FINE - .003, .084, 1.082), (-FINE - .003, .074, 1.082), (-.068, .064, 1.099), (-.068, .088, 1.099), (-FINE + .001, .084, 1.1005), (-FINE + .001, .074, 1.1005)], [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], "steel")
    curl(k, (-FINE - .010, .070, 1.108), (-.42, -.50, .62), .015, 6, .017, .011); curl(k, (-.052, .098, 1.06), (-.20, .10, -1), .013, 6, .018, .010)

def tailstock(k):
    k.casting([(-.215, .8315), (.215, .8315), (.215, .866), (.180, .892), (-.180, .892), (-.215, .866)], (AX, 1.170, 0), (AX, .800, 0), edge=.008); k.loft([k.oblong((AX, .985, z), w, l, .03) for z, w, l in ((.888, .27, .33), (.915, .255, .32), (.960, .165, .29), (1.03, .118, .28), (1.08, .110, .28))], "paint")
    axle(k, (AX, AZ), [(0, .802), (.050, .802), (.066, .814), (.066, 1.168), (.072, 1.172), (.072, 1.196), (.066, 1.202), (0, 1.202)], "paint", 28); axle(k, (AX, AZ), [(0, 1.19), (.046, 1.19), (.046, 1.214), (.042, 1.218), (0, 1.218)], "brass"); axle(k, (AX, AZ), [(0, 1.20), (.035, 1.20), (.035, 1.318), (.030, 1.324), (.025, 1.324), (.025, 1.338), (0, 1.398)], "steel")
    k.rod((AX, .690, AZ), (AX, .81, AZ), .016, "steel", n=10); axle(k, (AX, AZ), [(0, .784), (.034, .784), (.034, .804), (0, .804)], "cast_iron", 16); k.wheel((AX, .720, AZ), -Y, .110); k.rod((AX - .078, .725, AZ + .078), (AX - .078, .652, AZ + .078), .013, "timber", n=10)
    k.lathe([(0, 1.150), (.022, 1.150), (.022, 1.182), (.016, 1.188), (0, 1.188)], "cast_iron", at=(AX, 1.120, 0), n=14, cap=False); k.lever((AX, 1.120, 1.182), (AX - .085, 1.095, 1.255), .010); k.oiler((AX, .900, 1.160), back=False)
    for s in (-1, 1): k.box((.040, .055, .020), "cast_iron", at=(AX + s * .160, .985, .888), bevel=.003); k.bolt((AX + s * .160, .985, .907), Z, .019)
    k.box((.012, .09, .05), "cast_iron", at=(AX - .217, .985, .838), bevel=.002)

def out(k):
    M, top = 1.5, lambda y: .50 + max(0, y - .30) * .075; y0, y1, g0, g1, m = .455, 1.72, 1.195, 1.665, 1.43
    # the slide under the work, between carriage and tailstock: bars, so that chips fall through, out through the window in the back of the bed
    u = lambda x: .742 - (x - .885) * .277; up = Vector((.277, 0, 1)); [k.bar((.885, y, u(.885)), (1.318, y, u(1.318)), .020, .012, "steel", up=up, edge=0) for y in [m + (i - 3) * .0665 for i in range(7)]]; [k.bar((.850, m + s * .224, u(.850) + .024), (1.318, m + s * .224, u(1.318) + .024), .075, .008, "steel", up=Y, edge=0) for s in (-1, 1)]
    k.box((.050, .47, .016), "steel", at=(AX - .148, m, .7185), bevel=0); k.box((.030, .49, .026), "steel", at=(AX + .18, m, .6247), bevel=.003); k.bar((1.303, g0 + .011, u(1.303) - .011), (1.303, g1 - .011, u(1.303) - .011), .028, .010, "steel", up=up, edge=0); [k.box((.020, .034, .066), "paint", at=(1.295, m + s * .20, .548), bevel=0) for s in (-1, 1)]
    # the rollers run downhill to the port; where it widens to the belt, its sides are bent outwards in one piece, and a plate lies under it as under the port
    for y, h, e in [(.385, .218, .092)] + [(.53 + i * .18, .182, .056) for i in range(7)]: k.rod((M - h, y, top(y) - .030), (M + h, y, top(y) - .030), .030, "steel", n=10, bevel=0); k.rod((M - h - e, y, top(y) - .030), (M + h + e, y, top(y) - .030), .011, "steel", n=6, bevel=0)
    at = lambda x, y: Vector((M + x, y, top(y))); side = lambda s: [at(s * .336, .2995), at(s * .336, .315), at(s * .205, y0)]; high = [(-.013, -.125), (.036, -.125), (.036, -.112), (.013, -.112), (.013, .075), (-.013, .075)]
    for line in (side(-1) + [at(-.205, g0)], [at(-.205, g1), at(-.205, y1), at(.205, y1)] + side(1)[::-1]): rail(k, line, high); k.band([p + Z * .082 for p in line], .050, .018, "trim", edge=.005)
    rail(k, [at(-.205, g0), at(-.205, g1)], high[:4] + [(.013, -.020), (-.013, -.020)])
    k.extrude([(x, y) for x, y in ((-.325, .2885), (.325, .2885), (.325, .315), (.194, y0), (.194, .505), (-.194, .505), (-.194, y0), (-.325, .315))], (M, 0, .385), (M, 0, .397), "paint", up=Y, edge=0); k.box((.40, .014, .050), "paint", at=(M, .500, .376), bevel=0)
    for s in (-1, 1): k.beam((M + s * .205, 1.60, .045), (M + s * .205, 1.60, top(1.60) - .10), .06, "L", up=Y * s); k.foot((M + s * .205, 1.60, 0), .13)
    k.bar((M - .205, 1.60, .16), (M + .205, 1.60, .16), .04, .010, up=Y)
    for x, y in ((1.47, .27), (1.53, .98)): shaft(k, (x, y, top(y) + FINE + .0005), (0, 1, .075 if y > .5 else 0))
    for x in (1.030, 1.264): shaft(k, (x, m, u(x) + (FINE + .0063) * up.length), Y)

def tray(k):
    x0, x1, y0, y1, z, h = .66, 1.205, .83, 2.32, .075, .135; r = k.dice("chips").uniform
    for y in (.95, 1.57, 2.20): k.box((x1 - x0 - .06, .05, z - .004), "cast_iron", at=((x0 + x1) / 2, y, 0), bevel=.004)
    k.box((x1 - x0, y1 - y0, .010), "steel", at=((x0 + x1) / 2, (y0 + y1) / 2, z - .006), bevel=0, soot=.3)
    for a, b in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))): p, q = Vector((*a, z + h / 2)), Vector((*b, z + h / 2)); k.bar(p, q, h, .010, "steel", up=(q - p).cross(Z), edge=0, soot=.15); k.rod(p + Z * h / 2, q + Z * h / 2, .011, "steel", n=8); k.lathe([(0, -.011), (.008, -.008), (.011, 0), (.008, .008), (0, .011)], "steel", at=p + Z * h / 2, n=8, cap=False)
    # the heap: a dark mass, and in it dark coils, sunk to a third: only the upper part of each turn is made. Bright ones look like rows of tiles in the sun
    high = lambda u, v: .055 + .15 * (4 * u * (1 - u)) ** .6 * (.45 + .55 * math.sin(v * 8.5 + 1.2) ** 2) * min(1, 6 * v, 6 * (1 - v)); m, n, ox, oy = 7, 18, x0 + .008, y0 + .008; sx, sy = (x1 - ox - .008) / m, (y1 - oy - .008) / n; H = [[high(i / m, j / n) + r(-.010, .010) for j in range(n + 1)] for i in range(m + 1)]
    def level(x, y): u, v = (x - ox) / sx, (y - oy) / sy; i, j = min(m - 1, max(0, int(u))), min(n - 1, max(0, int(v))); u, v = u - i, v - j; return z + (H[i][j] * (1 - u) + H[i + 1][j] * u) * (1 - v) + (H[i][j + 1] * (1 - u) + H[i + 1][j + 1] * u) * v
    k.add([(ox + i * sx, oy + j * sy, z + H[i][j]) for i in range(m + 1) for j in range(n + 1)], [[i * (n + 1) + j, (i + 1) * (n + 1) + j, (i + 1) * (n + 1) + j + 1, i * (n + 1) + j + 1] for i in range(m) for j in range(n)], "cast_iron", soot=lambda p: r(.1, .85), smooth=True, loose=True, back=False)
    N = 31
    for i in range(N):
        T, q, g, b = round(r(2.6, 6.4)), r(.013, .033), r(0, tau), r(-.22, .22); p = q * r(.75, 1.05) + .004; w, c, vs, fs = p * r(.50, .62), Vector((x0 + .05 + (x1 - x0 - .10) * ((i * .618 + .3) % 1), y0 + .05 + (y1 - y0 - .10) * (i + .5) / N, 0)), [], []; c -= Vector((math.cos(g), math.sin(g), 0)) * p * T / 2
        for t in range(T):
            d = Vector((math.cos(g + b * (t - T / 2)), math.sin(g + b * (t - T / 2)), 0)); o = Vector((d.y, -d.x, 0)); c += d * p; e = q * (1 - .3 * t / T)
            if not (x0 + e + .016 < c.x < x1 - e - .016 and y0 + e + .016 < c.y < y1 - e - .016): continue
            f = len(vs); C = Vector((c.x, c.y, level(c.x, c.y) - e * .32)); vs += [C + o * e * math.cos(a) + Z * e * math.sin(a) + d * (p * a / tau + h * w) for a in [math.radians(18 + 36 * j) for j in range(5)] for h in (-.5, .5)]; fs += [[f + 2 * j, f + 2 * j + 1, f + 2 * j + 3, f + 2 * j + 2] for j in range(4)]
        if fs: k.add(vs, fs, "cast_iron", smooth=True, loose=True, back=False, tone=r(.1, .9), soot=r(0, .3))
    for i in range(11):                                                                                                    # whole ones on top, as they come off the tool
        q, T, p, g = r(.023, .032), r(3.4, 4.6), r(.024, .030), r(0, tau); w = p * r(.55, .66); L = (T * p + w) / 2; e = Vector((math.cos(g), math.sin(g), 0)); x, y = x0 + .11 + (x1 - x0 - .24) * ((i * .618 + .15) % 1), y0 + .11 + (y1 - y0 - .22) * (i + .5) / 11
        curl(k, Vector((x, y, level(x, y) + q * .80)) - e * L, (e.x, e.y, r(-.12, .12)), q, T, p, w, 10, tone=r(.2, .8), soot=r(.1, .35))

def frame(k):
    F, y0, y1 = 1.82, 2.36, 3.00
    for y in (y0, y1):
        k.foot((F, y, 0), .20); k.beam((F, y, .045), (F, y, 1.80), .09, "I", up=X, wide=.08); k.casting(BRACKET + [(1.80, 1.31), (1.80, 1.655), (1.435, 1.655)], (0, y + .011, 0), (0, y - .011, 0), edge=.004)
        L = [Vector(q) for q in BRACKET]; D = [(b - a).normalized() for a, b in zip(L, L[1:])]; M = [Vector((u.y + v.y, -u.x - v.x)) / (1 + u.dot(v)) for u, v in zip(D[:1] + D, D + D[-1:])]; k.loft([[Vector((q.x + o.x * h, y + e, q.y + o.y * h)) for h, e in ((-.010, -.032), (.007, -.032), (.007, .032), (-.010, .032))] for q, o in zip(L, M)], "paint", smooth=False); k.box((.35, .085, .014), "paint", at=(1.60, y, 1.652), bevel=.003); k.bearing((CX, y, CZ), Y, .022, .1145, oiler=False)
        k.bar((F - .03, y, .84), (AX + .19, y - (.02 if y > 2.5 else 0), .84), .050, .012, up=Z); k.bolts((F - .049, y - .022, 1.40), (F - .049, y - .022, 1.60), 2, -X, .011); k.bolts((F - .049, y + .022, 1.40), (F - .049, y + .022, 1.60), 2, -X, .011)
    k.beam((F, y0 - .05, 1.785), (F, y1 + .05, 1.785), .09, "U", up=Z, wide=.07); k.wire_port("power", (F, 2.68, 1.829))
    # countershaft with its cone, the big pulley, the belts, the motor on its rails
    with k.moves("countershaft", (CX, 2.7, CZ), -Y, motion.turn(RPM * STEPS[2] / STEPS[1])):
        k.rod((CX, 2.29, CZ), (CX, 3.155, CZ), .022, "steel", n=14); k.pulley((CX, 3.10, CZ), Y, .17, .07)
        cone(k, (CX, CZ), STEPS[::-1]); [axle(k, (CX, CZ), [(0, y - .012), (.036, y - .012), (.036, y + .012), (0, y + .012)], "steel", 16) for y in (2.415, 2.948)]
    belt(k, (AX, S0 + 2.5 * SW, AZ), STEPS[2] + .001, (CX, S0 + 2.5 * SW, CZ), STEPS[1] + .001, .046, RPM); M = Vector((1.50, 3.46, .325)); belt(k, (CX, 3.10, CZ), .171, (M.x, 3.10, M.z), .0655, .055, RPM * .8, 14)
    k.casting([(-.23, 0), (.23, 0), (.23, .05), (.20, .10), (-.20, .10), (-.23, .05)], (M.x, 3.76, 0), (M.x, 3.17, 0), edge=.010); [k.box((.052, .50, .032), "cast_iron", at=(M.x + s * .10, 3.46, .098), bevel=.005) for s in (-1, 1)]; [k.bolt((M.x + s * .175, y, .100), Z, .014) for s in (-1, 1) for y in (3.23, 3.70)]
    k.motor(M, -Y, .145, .36, .22, drop=.197); k.box((.20, .030, .050), "cast_iron", at=(M.x, 3.700, .127), bevel=.005); k.rod((M.x, 3.61, .152), (M.x, 3.765, .152), .011, "steel", n=8); [k.bolt((M.x, y, .152), e, .017) for y, e in ((3.716, Y), (3.684, -Y))]
    with k.moves("motor_pulley", (M.x, 3.10, M.z), -Y, motion.turn(round(RPM * .8 * .17 / .065, 1))): k.pulley((M.x, 3.10, M.z), Y, .065, .07)
    # switch on the front post; its wire comes from the top and goes on in pipes to both motors
    k.switch_post((F, y0 - .046, 1.36), -Y, board=(.20, .28), post=False, wire=False, moves="main_switch", needle="load_needle", opens=30)
    k.pipe([(F + .075, y0 - .030, 1.49), (F + .075, y0 - .030, 1.765), (F + .075, 2.62, 1.765)], .012, "steel", n=8, bend=.04); k.box((.054, .038, .30), "cast_iron", at=(F + .075, y0 - .029, 1.21), bevel=0); k.box((.066, .11, .074), "cast_iron", at=(F + .064, 2.665, 1.728), bevel=.006)
    k.pipe([(F + .075, y0 - .030, 1.23), (F + .075, y0 - .030, .62), (F + .075, y1 + .060, .62), (F + .075, y1 + .060, M.z + .185), (F + .01, 3.46, M.z + .185), (M.x + .05, 3.46, M.z + .185)], .012, "steel", n=8, bend=.05)
    for z in (.62, .90): k.bar((F, y0, z), (F, y1, z), .045, .012, up=X)
    for at, size in (((F + .066, y0 - .030, .92), (.052, .034, .024)), ((F + .066, y0 - .030, 1.62), (.052, .034, .024)), ((F + .042, 2.68, .608), (.092, .024, .034)), ((F + .066, y1 + .056, .54), (.052, .034, .024))): k.box(size, "cast_iron", at=at, bevel=0)
    k.pipe([(M.x - .05, 3.44, M.z + .185), (.980, 3.44, M.z + .185), (.980, 3.44, .236), (.90, 3.44, .236), (.730, 3.285, .218)], .012, "steel", n=8, bend=.05); k.box((.034, .034, .060), "cast_iron", at=(.948, 3.44, .19), bevel=0)
    # the lamp: two arms with joints, an enamelled shade
    J = [Vector(p) for p in ((F - .020, y0 - .075, 1.570), (1.60, 2.16, 1.70), (1.20, 1.84, 1.70))]; k.box((.10, .018, .070), "cast_iron", at=(F - .003, y0 - .0485, 1.535), bevel=.004)
    for p, q in zip(J, J[1:]): k.rod(p, q, .011, "steel", n=8)
    for p in J: k.lathe([(0, -.022), (.020, -.022), (.024, -.018), (.024, .018), (.020, .022), (0, .022)], "brass", at=p, rot=onto((.62, -.78, 0)), n=12, cap=False)
    k.lathe([(0, .125), (.024, .125), (.032, .088), (.120, .020), (.124, 0), (0, 0)], "trim", at=J[2] - Z * .140, n=20, cap=False); k.lathe([(0, .002), (.100, .002), (.074, -.022), (0, -.034)], "lamp", at=J[2] - Z * .140, n=16, cap=False)
    # tools on the outer side: spare gears on pegs, jaws on the shelf, chuck key and spanners
    for z in (1.00, 1.31): k.bar((F - .016, y0, z), (F - .016, y1, z), .040, .012, up=X)
    k.box((.022, .56, .45), "timber", at=(F, 2.68, .915), bevel=.004); k.box((.12, .56, .018), "timber", at=(F + .062, 2.68, .905), bevel=.003); s = F + .011
    for y, z, r, n in ((2.505, 1.235, .083, 13), (2.655, 1.120, .062, 10)): k.gear((s + .026, y, z), X, r, .024, n, "cast_iron", hub=r * .36); k.rod((s - .004, y, z), (s + .058, y, z), .011, "steel", n=8)
    for i in range(3):
        with k.place((s + .058, 2.62 + i * .075, .923)): k.extrude([(-.045, 0), (.045, 0), (.045, .020), (.012, .020), (.012, .038), (-.016, .038), (-.016, .056), (-.045, .056)], (0, .015, 0), (0, -.015, 0), "steel", up=Z)
    k.rod((s + .020, 2.80, 1.10), (s + .020, 2.80, 1.285), .011, "steel", n=8); k.rod((s + .020, 2.755, 1.275), (s + .020, 2.845, 1.275), .010, "steel", n=8); k.box((.018, .018, .035), "steel", at=(s + .020, 2.80, 1.075), bevel=0); [k.rod((s - .004, y, 1.262), (s + .034, y, 1.262), .007, "brass", n=6, bevel=0) for y in (2.78, 2.82)]
    for y, h in ((2.885, .21), (2.930, .17)):
        k.bar((s + .012, y, 1.30 - h), (s + .012, y, 1.30), .020, .009, "steel", up=X); k.rod((s - .004, y, 1.285), (s + .032, y, 1.285), .007, "brass", n=6, bevel=0)
        for z, q in ((1.30 - h, -1), (1.30, 1)): k.extrude([(-.012, -.02), (.012, -.02), (.022, .002), (.022, .026), (.010, .030), (.010, .010), (-.010, .010), (-.010, .030), (-.022, .026), (-.022, .002)], (s + .006, y, z), (s + .018, y, z), "steel", up=Z * q, edge=0)
