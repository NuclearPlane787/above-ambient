"""Clean room for microchips, 8 x 4 x 4 m. A grain of dust is as large as a house to what is made here, so the air is washed and nobody touches anything.
1. Three blowers on the roof press air into cross ducts and through 18 square filter boxes. It sinks straight down at .4 m a second, takes every grain along, leaves through the slots of the raised floor and out under its edge.
2. Wafers, discs of silicon, come in on the left through an air lock: the outer hatch shuts, a small table on a screw lifts the tray from the belt to the track, the inner side opens. From here on hands in long gloves push it along the track, from one glass cabinet through a gate into the next, and back. The gloves are stretched over rings in a plate below the window, so nothing gets past them.
3. Wet bench: acid and then pure water take off the last grain; the water runs off as waste water. 4. Furnace: a tube at 1000 degrees; the wafers stand in a boat that slides into its mouth, and the gas that enters at its far end grows a skin of glass on them. 5. Spinner: a drop of lacquer from the nozzle, spun out to a thin film.
6. Exposure tower: a lamp on top, a mask below it, a lens that draws its picture small on the wafer; the table moves on, picture beside picture. Then back to the bench, where the acid eats the glass away in the places the light has been.
A real wafer goes round through the four, bench, furnace, spinner, tower, five to ten times. Then it leaves by the lock on the right, full of chips.
Size: the long side is the front, because people work there, so 8 wide and 4 deep. Four cabinets of 1.17 m, as far as two arms reach, with gates between them, and two locks of .9 m with their ports make 8 m. Depth: 1.0 m for whoever stands at the gloves, 1.0 m for a cabinet, 1.4 m behind it for the furnace's body and for pipes, where nobody works, .5 m for the ports.
Height: .3 raised floor (the air runs off in it), 2.26 clear, .35 beam and filters. 25 m2 of sinking air are 10 m3 a second: each blower needs a wheel of .5 m in a casing of .85 on its duct. That makes 3.9 m, so 4 cells and not 3."""
CELLS, FAMILY = (8, 4, 4), "form"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import onto

def build(k):
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); white, F, T, R = "porcelain", .30, 1.165, 1.265      # F: the floor one stands on, T: top of the track, R: middle of the glove rings
    X0, X1 = .42, 7.58
    def bx(lo, hi, mat, bevel=0, **q): k.box([b - a for a, b in zip(lo, hi)], mat, at=((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]), bevel=bevel, **q)
    turned = lambda: k.frame.determinant() < 0                       # inside a mirrored space
    def disc(at, r, h, mat, n=12, axis=Z, **q): k.lathe([(r, 0), (r, h), (0, h)], mat, at=at, rot=onto(axis), n=n, **{"cap": turned(), "back": turned(), **q})
    def way(points, b): P = [Vector(p) for p in points]; return [P[0]] + [q + (e - q).normalized() * b for a, q, c in zip(P, P[1:], P[2:]) for e in (a, c)] + [P[-1]]      # corners cut once: a bend in two steps
    def quads(rects, mat, z): k.add([(x, y, z) for x0, y0, x1, y1 in rects for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))], [[4 * i + j for j in range(4)] for i in range(len(rects))], mat, tone=.5, back=False)
    def wafer(x, y, z, r=.125, chips=False, **q):                   # a silver disc; with chips: the lines between them
        disc((x, y, z), r, .010, "zinc", 12, tone=.9, **q)
        if chips:
            for c in (-.6, -.2, .2, .6): h = r * math.sqrt(1 - c * c) * .94; k.add([(x + a, y + b, z + .0115) for p, s in (((c * r, 0), 0), ((0, c * r), 1)) for a, b in ([(p[0] - .004, -h), (p[0] + .004, -h), (p[0] + .004, h), (p[0] - .004, h)] if not s else [(-h, p[1] - .004), (h, p[1] - .004), (h, p[1] + .004), (-h, p[1] + .004)])], [[3, 2, 1, 0], [7, 6, 5, 4]] if turned() else [[0, 1, 2, 3], [4, 5, 6, 7]], "dark", tone=.5, back=False, **q)
    def seal(o, v, x0, y0, x1, y1, w=.022): o, v = Vector(o), Vector(v).normalized(); k.add([o + X * x + v * y for q in (0, w) for x, y in ((x0 + q, y0 + q), (x1 - q, y0 + q), (x1 - q, y1 - q), (x0 + q, y1 - q))], [[i, (i + 1) % 4, 4 + (i + 1) % 4, 4 + i] for i in range(4)], "dark", tone=.5, back=False)      # the black rubber round a pane; the pane itself is left out, for the kit's glass is not clear
    def lines(y, s, rects, mat="dark"): k.add([(x, y, z) for x0, z0, x1, z1 in rects for x, z in ((x0, z0), (x1, z0), (x1, z1), (x0, z1))][::s], [[4 * i + j for j in range(4)] for i in range(len(rects))], mat, tone=.5, back=False)      # seams and slots on a face that looks to the front (s 1) or to the back (-1)
    def tray(x, y, z, full=True, chips=False): disc((x, y, z), .155, .020, "slate", 10, loose=True, cap=True, back=True); full and wafer(x, y, z + .018, chips=chips, loose=True)

    # 1. frame, the only thing in paint: posts on feet, a ring of beams at the ceiling and one round the floor, open in front where the step is
    posts = (.47, 2.82, 5.18, 7.53)
    for x in posts:
        for y in (.125, 3.505): k.beam((x, y, .02), (x, y, 2.57), .09, "O", up=Y, edge=0); bx((x - .08, y - .08, 0), (x + .08, y + .08, .025), "cast_iron")
        k.beam((x, .17, 2.618), (x, 3.46, 2.618), .116, "O", wide=.10, edge=0)
    for y in (.125, 3.505): k.beam((X0, y, 2.62), (X1, y, 2.62), .12, "O", wide=.10, edge=0)
    for a, b, y in ((X0, 5.75, .125), (6.75, X1, .125), (X0, X1, 3.505)): k.beam((a, y, .25), (b, y, .25), .11, "O", wide=.10, edge=0)
    for x in (.47, 7.53): k.beam((x, .17, .248), (x, 3.46, .248), .106, "O", wide=.10, edge=0)
    # 2. raised floor: plates with slots on short pillars; the step
    bx((.51, .46, .262), (7.49, 3.46, F), "steel"); bx((.51, .17, .262), (5.75, .46, F), "steel"); bx((6.75, .17, .262), (7.49, .46, F), "steel"); k.box((.98, .36, .15), "zinc", at=(6.25, .275, 0), bevel=0)
    px, py = 6.98 / 12, 3.29 / 6; tiles = [(.51 + px * i, .17 + py * j) for j in (0, 1, 4, 5) for i in range(12)]
    quads([(x + .085 + q * .16, y + .06, x + .140 + q * .16, y + py - .06) for x, y in tiles for q in range(3 if y < 1 else 2) if not (y < .2 and 5.6 < x + q * .16 < 6.7)], "dark", F + .0015)
    for x in (1.65, 4.0, 6.78): [bx((x - .025, y - .025, 0), (x + .025, y + .025, .265), "steel") for y in (.32, 3.30)]
    # 3. ceiling: square filter boxes on a grid, lamps in the joints between their rows
    fx, fy, y0 = (X1 - X0) / 6, 1.103, .19
    for i in range(6):
        for j in range(3):                                           # a white box; on top its paper in pleats, in a frame
            u, v = X0 + fx * i, y0 + fy * j; bx((u + .035, v + .028, 2.665), (u + fx - .035, v + fy - .028, 2.88), white); p, q = (u + .10, u + fx - .36) if i % 2 == 0 else (u + .36, u + fx - .10); quads([(p, v + .10, q, v + fy - .10)], "cast_iron", 2.8815); quads([(p + .02, v + .12 + (fy - .24) * (m + .10) / 5, q - .02, v + .12 + (fy - .24) * (m + .90) / 5) for m in range(5)], "lime", 2.8835)
        for j in (1, 2) if i % 2 else (): bx((X0 + fx * (i - 1) + .16, y0 + fy * j - .04, 2.585), (X0 + fx * (i + 1) - .16, y0 + fy * j + .04, 2.645), "lamp")
    for j in (1, 2): bx((X0 + .05, y0 + fy * j - .06, 2.64), (X1 - .05, y0 + fy * j + .06, 2.670), "paint")
    for i in (1, 3, 5): bx((X0 + fx * i - .06, .15, 2.638), (X0 + fx * i + .06, 3.48, 2.668), "paint")
    k.add([(x, y0 + .0265, z) for i in range(6) for x, z in ((X0 + fx * i + .037, 2.735), (X0 + fx * (i + 1) - .037, 2.735), (X0 + fx * (i + 1) - .037, 2.755), (X0 + fx * i + .037, 2.755))], [[4 * i + j for j in range(4)] for i in range(6)], "steel", back=False)
    k.add([(x, y, 2.6635) for i in range(6) for j in range(3) for x, y in ((X0 + fx * i + .13, y0 + fy * j + .12), (X0 + fx * i + .13, y0 + fy * (j + 1) - .12), (X0 + fx * (i + 1) - .13, y0 + fy * (j + 1) - .12), (X0 + fx * (i + 1) - .13, y0 + fy * j + .12))], [[4 * i + j for j in range(4)] for i in range(18)], "zinc", tone=.5, back=False)
    # 4. three blowers, each with a duct across its six filters. Snail casing, the mouth looks down, the wheel turns in the eye in front, the motor sits behind
    out = [(.46, -.42)] + [(r * math.cos(a), r * math.sin(a)) for a, r in [(math.radians(q), .46 - .15 * q / 280) for q in range(0, 281, 28)]] + [(.13, -.33), (.13, -.42)]
    for n, i in enumerate((1, 3, 5)):
        x, y, z = X0 + fx * i, 1.80, 3.475; bx((x - .32, .36, 2.875), (x + .32, 3.32, 3.06), "zinc"); x -= .16      # the mouth lies to one side of the wheel: so the wheel stands left of the duct's middle
        k.extrude(out, (x, y + .17, z), (x, y - .17, z), "zinc", up=Z, edge=0); f = y - .17
        k.lathe([(.300, 0), (.278, .075), (.250, .002)], "steel", at=(x, f + .001, z), rot=onto(-Y), n=13, cap=False, back=False); k.add([(x + .252 * math.cos(q * math.tau / 13), f - .002, z + .252 * math.sin(q * math.tau / 13)) for q in range(13)], [list(range(13))], "dark", back=False)
        with k.moves(f"blower_{n + 1}", (x, f - .03, z), -Y, motion.turn(150), bearing=.07):
            k.lathe([(.150, .0065), (.060, .015), (.035, .055), (0, .058)], "cast_iron", at=(x, f + .002, z), rot=onto(-Y), n=9, cap=False, back=False)
            k.add([Vector((x, f - .036, z)) + Matrix.Rotation(q * math.tau / 15, 3, "Y") @ (Vector((0, 0, r)) + Matrix.Rotation(math.radians(40), 3, "Z") @ Vector((u, 0, 0))) for q in range(15) for u, r in ((-.024, .140), (.024, .140), (.032, .243), (-.032, .243))], [[4 * q + i for i in range(4)] for q in range(15)], "steel", smooth=False)      # many short blades round a hollow middle
        k.rod((x, y + .165, z), (x, y + .47, z), .13, "cast_iron", n=10, bevel=0); bx((x - .12, y + .22, 3.055), (x + .12, y + .42, z - .08), "steel")
    # 5. track: two rails from lift to lift, through everything; trays are pushed along it by hand
    for y in (1.405, 1.575): bx((.92, y, 1.115), (7.08, y + .02, T), white)
    # 6. four cabinets: white base, steel table, on it a closed box: white walls at the sides and behind, in front a plate with the glove rings and a slanting window over it; only the top is open, for the falling air
    def glove(x, y, z, s):
        ring = lambda c, v, a, b: [Vector(c) + X * a * math.cos(t * math.tau / 7) + Vector(v) * b * math.sin(t * math.tau / 7) for t in range(7)]
        k.lathe([(.126, 0), (.114, .034)], "steel", at=(x, y + .001, z), rot=onto(-Y), n=11, cap=False, back=False)      # the cuff is stretched over its edge
        k.loft([ring((x, y - .028, z), Z, .124, .124), ring((x, y - .090, z - .022), (0, -.707, .707), .084, .080), ring((x, y - .118, z - .13), -Y, .070, .062), ring((x, y - .112, z - .37), -Y, .038, .032), ring((x, y - .112, z - .50), -Y, .054, .021)], "slate", tone=.5)
        for i, h in enumerate((.075, .095, .10, .085)): k.box((.021, .024, h), "slate", at=(x + (i - 1.5) * .0265 * -s, y - .112, z - .492 - h), bevel=0, tone=.5)
        k.box((.023, .026, .10), "slate", at=(x + s * .085, y - .116, z - .515), rot=Matrix.Rotation(-s * .42, 3, "Y"), bevel=0, tone=.5)
    cab = [1.30 + 1.41 * i for i in range(4)]; low, high = Vector((0, 1.108, 1.40)), Vector((0, 1.355, 2.085)); up = (high - low).normalized()      # the window's plane
    bx((1.297, 1.085, 1.08), (6.703, 2.115, 1.12), "steel"); bx((1.36, 1.21, F - .003), (6.64, 2.03, .365), "dark"); bx((1.30, 2.07, 2.06), (6.70, 2.11, 2.10), "steel"); bx((1.30, 1.338, 2.06), (6.70, 1.378, 2.10), "steel")
    for n, a in enumerate(cab):
        b = a + 1.17; c = (a + b) / 2; bx((a + .02, 1.17, .36), (b - .02, 2.07, 1.085), white)
        bx((a + .003, 1.095, 1.115), (b - .003, 1.118, 1.405), white); bx((a + .003, 2.078, 1.115), (b - .003, 2.102, 2.065), white); bx((a, 1.086, 1.40), (b, 1.126, 1.42), "steel")
        for x in (a + .02, b - .02):
            k.extrude([(1.112, 1.115), (2.080, 1.115), (2.080, 2.075), (1.352, 2.075), (1.112, 1.408)], (x - .012, 0, 0), (x + .012, 0, 0), white, up=Z, edge=0); k.bar(low + X * x, high + X * x, .036, .036, "steel", up=(0, -1, .36), edge=0)
        seal((a, 1.107, 1.40), up, .036, .018, 1.134, .705); bx((a + .12, 1.370, 2.040), (b - .12, 1.430, 2.068), "lamp")
        if n == 1: bx((c - .27, 2.098, 1.35), (c + .27, 2.114, 1.89), "steel")                                                   # where the furnace goes through the wall
        else: lines(2.1035, -1, [(a + .10, 1.42, b - .10, 1.98)], "steel"); lines(2.1050, -1, [(a + .125, 1.445, b - .125, 1.955)], "glass")      # a window for whoever stands behind
        lines(1.1685, 1, ((c - .006, .40, c + .006, 1.02), (a + .06, 1.02, b - .06, 1.032), (c - .16, .955, c - .05, .980), (c + .05, .955, c + .16, .980))); lines(2.0715, -1, ((c - .006, .40, c + .006, 1.02), (a + .06, 1.02, b - .06, 1.032), (c - .16, .955, c - .05, .980), (c + .05, .955, c + .16, .980)))
        for s in (-1, 1): glove(c + s * .235, 1.095, R, -s)
        for x, s in ((a + .0065, -1), (a + .0335, 1), (b - .0335, -1), (b - .0065, 1)): (x < 1.33 or x > 6.67 or a + .01 < x < b - .01) and k.add([(x, 1.5 + s * p, q) for p, q in ((-.16, 1.125), (.16, 1.125), (.16, 1.43), (-.16, 1.43))], [[0, 1, 2, 3]], "dark", back=False)      # where the trays go through the walls
        if n < 3: g = b + .12; bx((b - .012, 1.27, 1.06), (b + .252, 1.73, 1.488), white); bx((g - .012, 1.34, 1.48), (g + .012, 1.66, 1.68), "steel")      # lock chamber to the next one, with its gate pulled up
    # 7. what is done in them, all of it high enough to be seen through the window. Furnace: the tube goes out through the back wall; its mouth glows, wafers stand before it in their boat
    c = cab[1] + .585; z = 1.62
    k.lathe([(0, 0), (.22, 0), (.22, 1.24), (.145, 1.24), (.145, .80), (0, .80)], "steel", at=(c, 3.02, z), rot=onto(-Y), n=14, cap=False, heat=lambda p: .80 if 2.1 < p.y < 2.5 and (p - Vector((c, p.y, z))).length < .16 else .12, frost=.3)
    k.lathe([(.205, 1.232), (.190, 1.275), (.138, 1.265), (.138, 1.20)], "firebrick", at=(c, 3.02, z), rot=onto(-Y), n=14, cap=False, back=False, heat=.25, frost=.2); bx((c - .13, 1.86, 1.115), (c + .13, 1.98, 1.48), "cast_iron"); bx((c - .22, 2.25, F - .003), (c + .22, 2.92, 1.46), white)
    lines(2.9215, -1, [(c - .18, .40, c - .172, 1.36), (c + .172, .40, c + .18, 1.36), (c - .172, 1.352, c + .172, 1.36), (c - .172, .40, c + .172, .408), (c + .12, .86, c + .145, .98)] + [(c - .10, .50 + .05 * i, c + .10, .52 + .05 * i) for i in range(4)])      # the door to its windings, with slots for the air
    bx((c - .045, 1.42, 1.515), (c + .045, 1.95, 1.532), white, heat=.2); bx((c - .03, 1.44, T - .05), (c + .03, 1.50, 1.52), "steel")
    for i in range(2): k.rod((c, 1.50 + i * .12, 1.605), (c, 1.510 + i * .12, 1.605), .078, "zinc", n=10, bevel=0, tone=.9)
    # Spinner: wafer on a turning head in a bowl, the nozzle above its middle, the bottle beside it
    c = cab[2] + .585; y = 1.86
    bx((c - .20, 1.67, 1.115), (c + .20, 2.05, 1.43), white); k.lathe([(0, 1.445), (.155, 1.445), (.195, 1.54), (.21, 1.54), (.175, 1.425), (0, 1.425)], "steel", at=(c, y, 0), n=13, cap=False)
    with k.moves("spinner", (c, y, 1.53), Z, motion.turn(200), bearing=.07): k.rod((c, y, 1.44), (c, y, 1.5675), .05, "steel", n=10, bevel=0); wafer(c, y, 1.56, .150); k.add([(c + a, y + b, 1.5720) for a, b in ((-.020, -.030), (.045, -.055), (.105, -.010), (.070, .050), (.010, .085), (-.045, .030))], [[*range(6)]], "timber", tone=.5, back=False)      # the lacquer runs outwards
    k.pipe(way([(c + .28, 1.98, 1.115), (c + .28, 1.98, 1.80), (c, y, 1.80), (c, y, 1.69)], .05), .014, "steel", n=5, bend=0); k.lathe([(.050, 1.36), (.050, 1.58), (.015, 1.63)], "glass", at=(c + .28, 1.98, 0), n=8, cap=False, back=False); k.rod((c, y, 1.71), (c, y, 1.635), .026, "brass", n=8, bevel=0)
    # Exposure: a column with lamp house, mask and lens over a table that moves on step by step
    c = cab[3] + .585; y = 1.80
    k.box((.20, .12, 1.42), white, at=(c, 2.015, 1.115), bevel=0); k.box((.21, .26, .13), white, at=(c, 1.87, 1.78), bevel=0); k.lathe([(0, 1.595), (.040, 1.595), (.050, 1.625), (.088, 1.685), (.088, 1.95), (0, 1.95)], "steel", at=(c, y, 0), n=11, cap=False); bx((c - .14, 1.66, 1.945), (c + .14, 1.95, 1.970), "glass")
    k.lathe([(0, 1.965), (.055, 1.965), (.115, 2.09), (.115, 2.49), (.085, 2.53), (0, 2.53)], "slate", at=(c, y, 0), n=11, cap=False); bx((c - .30, 1.65, 1.115), (c + .30, 2.0, 1.36), "cast_iron")
    with k.moves("table", (c, y, 1.42), X, motion.slide(.14, 10)): k.box((.34, .30, .115), "steel", at=(c - .07, y, 1.363), bevel=.008); wafer(c - .07, y, 1.476, .135, True)
    # Wet bench: two basins, wafers standing in the first, a tap above the second
    c = cab[0] + .585
    for lo, hi in (((-.46, 1.67), (.46, 1.70)), ((-.46, 2.02), (.46, 2.05)), ((-.46, 1.70), (-.43, 2.02)), ((-.02, 1.70), (.02, 2.02)), ((.43, 1.70), (.46, 2.02))): bx((c + lo[0], lo[1], 1.115), (c + hi[0], hi[1], 1.52 - .004 * (lo[1] == 1.70)), white)
    k.add([(c + u * .44, v, 1.485) for u, v in ((-1, 1.69), (1, 1.69), (1, 2.03), (-1, 2.03))], [[0, 1, 2, 3]], "water", back=False)
    for i in range(3): x = c - .32 + i * .08; k.rod((x, 1.86, 1.53), (x + .010, 1.86, 1.53), .100, "zinc", n=11, bevel=0, tone=.9)
    bx((c - .36, 1.85, 1.47), (c - .11, 1.87, 1.492), "steel")
    # 8. air locks: a glazed box in the end wall with a sliding hatch to the belt; inside, a table on a screw goes up from the belt to the track, or down
    def lock(up):
        for x in (.44, 1.28): bx((x - .02, 1.05, F - .003), (x + .02, 1.09, 1.75), "steel")
        bx((.418, 1.045, 1.745), (1.302, 1.955, 1.785), white); bx((.440, 1.92, F - .003), (1.295, 1.94, 1.75), white); bx((.455, 1.06, F - .003), (1.265, 1.08, .44), white)
        bx((.425, 1.085, F - .003), (.447, 1.16, 1.75), white); bx((.425, 1.84, F - .003), (.447, 1.915, 1.75), white); bx((.425, 1.155, .98), (.447, 1.845, 1.75), white)
        for y in (1.15, 1.85): bx((.385, y - .025, .43), (.428, y + .025, 1.40), "steel")
        bx((.392, 1.17, .82), (.418, 1.83, 1.30), "steel"); disc((.394, 1.5, 1.09), .13, .008, "glass", 12, -X); bx((.216, 1.19, .476), (.450, 1.81, .498), "steel"); bx((.360, 1.40, .86), (.394, 1.60, .89), "brass"); bx((.915, 1.36, 1.08), (1.31, 1.64, 1.12), "steel")
        k.rod((.68, 1.80, .38), (.68, 1.80, 1.40), .016, "steel", n=8, bevel=0); bx((.60, 1.72, F - .003), (.76, 1.88, .40), "cast_iron"); bx((.65, 1.775, 1.385), (.71, 1.925, 1.415), "steel")
        seal((0, 1.052, 0), Z, .458, .438, 1.262, 1.746); z = .497                  # both tables are drawn below, at the height of the belts
        with k.moves("lift_in" if up else "lift_out", (.68, 1.80, z), Z, motion.slide(T - .497, 5 if up else 4), bearing=.06): bx((.460, 1.30, z - .025), (.90, 1.70, z), "steel"); bx((.63, 1.69, z - .06), (.73, 1.85, z - .003), "steel"); tray(.68, 1.50, z, True, not up)
    lock(True); tray(.20, 1.50, .50)
    with k.place((8, 0, 0), mirror=True): lock(False); tray(.20, 1.50, .50, True, True)
    k.item_port("-x", 2, "wafers", "in", deep=.22, legs=False); k.item_port("+x", 1, "chips", "out", deep=.22, legs=False)
    for x in (.12, 7.88): [bx((x - .02, y - .02, 0), (x + .02, y + .02, .42), "paint") for y in (1.155, 1.845)]
    # 9. the room's own walls, all of clear foil and panes. In front curtains on a rail, drawn aside for the picture; behind a white wall with panes between bars above it; strips at the ends
    def strips(a, b, z0, n, wide=.115): a, b = Vector((*a, 0)), Vector((*b, 0)); d = (b - a).normalized() * wide / 2; P = [a.lerp(b, (i + .5) / n) for i in range(n)]; k.add([p + e * d * (1.12 if h == z0 else .94) + Z * h for p in P for e, h in ((-1, z0), (1, z0), (1, 2.565), (-1, 2.565))], [[4 * i + j for j in range(4)] for i in range(n)], "glass")
    for x in (.47, 7.53): strips((x, 2.035), (x, 3.435), .335, 8); strips((x, 1.05), (x, 1.95), 1.80, 5)
    bx((X0 + .05, .11, 2.535), (X1 - .05, .14, 2.565), "steel")
    for x in (.525, 4.985, 7.325): k.add([(x + .025 * i, .125 + (.045 if i % 2 else -.045), z) for i in range(7) for z in (.33, 2.55)], [[2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1] for i in range(6)], "glass", smooth=False)
    bx((X0 + .05, 3.495, .30), (X1 - .05, 3.515, .70), white); bx((X0 + .05, 3.485, .695), (X1 - .05, 3.525, .72), "steel")
    bx((X0 + .05, 3.488, 1.62), (X1 - .05, 3.522, 1.65), "steel")
    for x in posts[:3]: bx((x + 1.16, 3.490, .71), (x + 1.19, 3.520, 2.57), "steel")
    # 10. pipes: each from its flange, which stands on a post, through a collar in the back wall straight to its work
    for i, x, name, to in ((6, 1.5, "waste water", "out"), (5, 2.5, "pure water", "in"), (4, 3.5, "gas", "in")):
        k.pipe_port("+y", i, name, to, deep=.20, stand=False, plain=True); bx((x - .025, 3.835, .01), (x + .025, 3.885, .39), "paint"); bx((x - .07, 3.79, 0), (x + .07, 3.93, .02), "cast_iron"); bx((x - .08, 3.51, .42), (x + .08, 3.532, .58), "steel")
    c = cab[1] + .585; k.pipe(way([(3.5, 3.81, .5), (3.5, 3.22, .5), (3.5, 3.22, 1.62), (c, 3.22, 1.62), (c, 3.015, 1.62)], .07), .030, "copper", n=6, bend=0); k.rod((c, 3.015, 1.62), (c, 3.06, 1.62), .08, "steel", n=10, bevel=0)
    k.pipe(way([(2.5, 3.81, .5), (2.5, 2.30, .5), (2.5, 2.30, 1.86), (2.2, 1.87, 1.86), (2.2, 1.87, 1.66)], .06), .036, "steel", n=6, bend=0)
    k.pipe([(1.5, 3.81, .5), (1.5, 2.06, .5)], .050, "steel", n=8, bend=0); bx((1.41, 2.065, .41), (1.59, 2.085, .59), "steel")
    # 11. panel on a post in front: gauge for the pressure inside, lamps, switch; the wire comes in on top of the post
    k.box((.36, .055, .52), "slate", at=(5.18, .055, 1.20), bevel=.008); f = .0275
    disc((5.10, f + .002, 1.60), .070, .014, "brass", 14, -Y); disc((5.10, f - .011, 1.60), .056, .006, white, 14, -Y); bx((5.097, f - .021, 1.60), (5.103, f - .016, 1.648), "dark")
    for i in range(3): disc((5.205 + .058 * i, f + .002, 1.600), .023, .018, "signal" if i == 0 else "lamp", 9, -Y)
    for s in (-1, 1): bx((5.10 + s * .03 - .008, f - .014, 1.36), (5.10 + s * .03 + .008, f + .002, 1.50), "copper")
    bx((5.05, f - .024, 1.485), (5.15, f - .008, 1.505), "timber"); k.nameplate((5.265, f + .001, 1.42), wide=.13); k.pipe([(5.27, .056, 1.715), (5.27, .056, 2.60)], .013, "steel", n=6, bend=0); k.wire_port("power", (5.18, .125, 2.679)); k.hand("switch", (5.18, 0, 1.45))
    # 12. ladder to the blowers, at the back
    for x in (1.95, 2.33): bx((x - .012, 3.60, 0), (x + .012, 3.65, 3.55), "paint"); bx((x - .012, 3.55, 2.60), (x + .012, 3.605, 2.65), "paint")
    for i in range(1, 10): bx((1.95, 3.612, .28 * i), (2.33, 3.638, .28 * i + .024), "steel")
    k.collide((0, 0, 0), (8, 4, 2.9)); k.collide((.95, .3, 2.9), (6.75, 3.4, 3.95))
    return k
