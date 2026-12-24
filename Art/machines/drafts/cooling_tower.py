"""Cooling tower, 6 x 6 x 8 m, for 3.5 MW: what a steam turbine of 1.5 MW, or a row of furnaces with water jackets, has to get rid of.
Warm water, 300 m3 an hour of 40 C, comes in at the left and climbs the standpipe. On the roof the header splits it; at each end a valve lets it into a trough, front and back, so that both get the same.
The troughs have small holes in their floors. The water rains through them onto two packs of timber laths, one at the front and one at the back, and splashes from layer to layer, 4 m down. The packs reach into the water, so no air gets past them.
The fan on the roof pulls air in between the slanting louvres of both open sides, across the falling drops, into the empty middle and up through the stack. Each louvre slopes down towards the inside, so what splashes runs back.
About 1.5 % of the water becomes steam and takes the heat with it; the rest arrives in the basin with 30 C and leaves through a screen at the front. The white plume is that steam.
What became steam is replaced: when the water sinks, the copper ball sinks with it and opens the valve of the fresh water. So nobody has to look after it.
The motor stands outside the stack, in the dry; a long shaft brings its turning to the gearbox under the fan. By the door on the left one gets into the empty middle, to the laths and the gearbox from below, by the ladder on the right to motor and valves.
In hard frost the louvres ice up. Then the fan stands still, or turns backwards for some minutes: warm wet air comes out through the louvres and thaws them.
Why this size: 10 degrees less need about a kilogram of air for each kilogram of water, here 80 m3 a second. A fan of 3.6 m blows that out at 8 m/s, and the louvres, 2 x 18 m2, take it in at 2.2 m/s; faster, and it would carry drops along.
Depth: the fan needs 4 m, the laths 1 m before and 1 m behind it; and before the louvres nothing should stand for 2 m, or the air can't get in. Width: 4.4 m between the closed walls, and .8 m on each side for the standpipe and the steps, for the ladder and the motor above it.
Height: basin .8, laths 4.3, trough .6; the stack 2.3 m, so that the wet air leaves above the people on the roof and isn't drawn in again. Its wider top slows the air down, which saves the motor work.
Real towers with one such fan are about 6 m each way and 6 to 9 m high, so the size of the brief holds. A real fan of this size turns 250 times a minute; here 40, so that the eye can follow it. From the ground one sees by the falling water that it runs."""
CELLS, FAMILY = (6, 6, 8), "air"
import math
from mathutils import Matrix, Vector
from kit import motion

X, Y, Z, tau = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), math.tau
DECK, FAN, SHAFT = 5.70, 6.95, 6.10                                       # top of the roof, middle of the fan, the shaft from the motor
def face(z): return .85 - (z - .85) * .15                                  # the louvres lean out towards the top: the wind pulls the falling water inwards, so the slats stand further in at the foot

def build(k):
    def plain(size, mat, at, **q): k.box(size, mat, at=at, bevel=0, **q)
    def bar(a, b, wide, thick, mat="paint", up=None, **q): k.bar(a, b, wide, thick, mat, up=up, edge=0, **q)
    def rod(a, b, r, mat="paint", n=6, **q): k.rod(a, b, r, mat, n=n, bevel=0, **q)
    def block(low, high, mat, **q): k.add([*low, *high], [[3, 2, 1, 0], [4, 5, 6, 7], [0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7]], mat, **q)      # four corners below and above, anticlockwise from above
    def tank(lo, hi, foot, floor, top, wall, mat, lip=0, **q):            # an open box with walls; lip: how far its rim stands out
        c = (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2; ring = lambda g, z: k.oblong((*c, z), hi[0] - lo[0] + 2 * g, hi[1] - lo[1] + 2 * g, .04, 1)
        k.loft([ring(0, foot)] + ([ring(0, top - .12), ring(lip, top - .10)] if lip else []) + [ring(lip, top), ring(-wall, top), ring(-wall, floor)], mat, smooth=False, **q)
    both = lambda: [k.place(), k.place((6, 6, 0), 180)]                   # the same thing on two opposite sides

    # 1. slab and basin of concrete, the cold water in it
    k.box((5.9, 5.9, .12), "concrete", at=(3, 3, 0), bevel=.02, soot=.15); tank((.72, .28), (5.28, 5.72), .10, .16, .80, .20, "concrete", .03, soot=lambda p: max(0, .6 - p.z) * .5)
    k.add([(.90, 1.70, .68), (5.10, 1.70, .68), (5.10, 4.30, .68), (.90, 4.30, .68)], [[0, 1, 2, 3]], "water", back=False, frost=.1)
    for n, side in enumerate(both()):                                    # where the drops fall in it is never smooth; what lies before the slats can be seen, finer at the front
        with side:
            m, ys, r = (20 - 10 * n, ((.46, .64, .86, 1.15, 1.70), (.46, .80, 1.70))[n], k.dice("waves", (n,)).uniform); c = len(ys)
            k.add([(.90 + 4.2 * i / m, y, .68 + (r(-.02, .02) if 0 < i < m and 0 < j < c - 1 else 0)) for i in range(m + 1) for j, y in enumerate(ys)], [[i * c + j, (i + 1) * c + j, (i + 1) * c + j + 1, i * c + j + 1] for i in range(m) for j in range(c - 1)], "water", back=False, frost=.1, smooth=True)
    # 2. front and back: posts that stand in the basin, slanting louvres between them, behind them the pack of slats: three-sided laths, edge up, so close that nothing falls or blows past them, from under the trough down into the water
    GAP, FALL = .13, Vector((0, .15, -1))                                 # from layer to layer; the way the drops fall, along the face of the pack
    for n, side in enumerate(both()):
        with side:
            for x in (.895, 2.30, 3.70, 5.105): bar((x, face(.14) + .16, .14), (x, face(5.14) + .16, 5.14), .10, .38, up=Y); bar((x, face(.62) + .60, .62), (x, face(5.14) + .60, 5.14), .04, .48, "timber", up=Y)
            for i in range(8):
                z = .98 + i * .53; y, d, h, t = face(z + .16), .28, .16, .028
                k.extrude([(y, z + h), (y + d, z), (y + d + t * .50, z + t * .87), (y + t, z + h + t * .59), (y + t, z + h + .06), (y, z + h + .06)], (.86, 0, 0), (5.14, 0, 0), "paint", up=Z, edge=0)
            for i in range(34):
                for j in range(2): z = .67 + (i + j / 2) * GAP; y = face(z) + .40 + j * .13; k.extrude([(y - .042, z), (y + .042, z), (y, z + .066)], (.86, 0, 0), (5.14, 0, 0), "timber", up=Z, edge=0)       # the second row fills the gaps of the first
            bar((3, face(.60) + .80, .60), (3, face(5.12) + .80, 5.12), 4.30, .03, "timber", up=Y, soot=.6)          # what lies deeper in the pack, and the boards that catch the drops before the empty middle
            r = k.dice("rain", (n,)).uniform; v = []
            for x0 in (.97, 2.37, 3.77):
                for j in range(9 - 4 * n):
                    x, z = x0 + (j + r(.1, .9)) * 1.26 / (9 - 4 * n), .67 + GAP * int(r(0, 4))
                    while z < 5.5: q, w = z - r(.10, .34), r(.005, .0075); v += [(x, face(q) + .352, q), (x + w, face(z) + .352, z + .004), (x - w, face(z) + .352, z + .004)]; z += 4 * GAP
            with k.moves(("rain_front", "rain_back")[n], (3, face(3) + .352, 3), FALL, motion.loop(4 * GAP * FALL.length, 180)): k.add(v, [[i, i + 1, i + 2] for i in range(0, len(v), 3)], "porcelain", back=False, loose=True, tone=.5)      # water that runs from lath to lath in threads, four layers in each cycle; when the tower stands, they hang under the laths, and in the frost they are icicles
    # 3. left and right: closed walls of overlapping boards in a frame
    for side in both():
        with side:
            for i in range(14):
                a, b = .80 + min(i, 12) * .36 + max(0, i - 12) * .27, .012 + .80 + min(i + 1, 12) * .36 + max(0, i - 11) * .27; ya, yb = (face(a), face(b)) if i < 12 else (.98, .98)
                block([(.768, ya, a), (.845, ya, a), (.845, 6 - ya, a), (.768, 6 - ya, a)], [(.795, yb, b), (.845, yb, b), (.845, 6 - yb, b), (.795, 6 - yb, b)], "timber")
            for s in (0, 1): f = lambda z: face(z) + .06 if not s else 5.94 - face(z); bar((.735, f(.80), .80), (.735, f(5.12), 5.12), .12, .08, up=X)
            for y in (2.08, 3.04, 4.4): bar((.735, y, .80), (.735, y, 5.52), .11, .08, up=X)
            for z in (2.85, 4.25): bar((.742, face(z), z), (.742, 6 - face(z), z), .07, .11, up=Z)
            bar((.755, 3.08, .90), (.755, 4.36, 2.80), .09, .03, up=X); bar((.755, 4.36, 2.90), (.755, 3.08, 4.20), .09, .03, up=X)
            for y in (2.08, 3.04, 4.4): bar((.10, y, 5.575), (.80, y, 5.575), .08, .15, up=Z); bar((.12, y, 5.50), (.74, y, 4.75), .07, .06, up=Y)
    # 4. roof: a trough of warm water over each stack of slats, boards between them, half of each trough covered to walk on
    for lo, hi in ((.06, 1.02), (4.98, 5.94)):
        tank((.06, lo), (5.25, hi), 5.10, 5.32, DECK, .05, "paint", heat=.1, frost=.5); k.add([(.10, lo + .04, 5.52), (5.21, lo + .04, 5.52), (5.21, hi - .04, 5.52), (.10, hi - .04, 5.52)], [[0, 1, 2, 3]], "water", back=False, heat=.15, frost=0)
        y = .83 if lo < 1 else 5.17; plain((4.50, .46, .035), "timber", (2.98, y, DECK - .003))
    [bar((x, y, 5.11), (x, y, 5.69), .06, .05, up=Y) for y in (.045, 5.955) for x in (.40, 1.60, 3.0, 4.40)]                      # stays against the push of the water
    [bar((.12, y, 5.13), (.78, y, 4.42), .07, .06, up=Y) for y in (.375, 5.625)]
    for y in (.33, 5.67): bar((5.24, y, 5.575), (5.90, y, 5.575), .08, .15, up=Z); bar((5.88, y, 5.50), (5.26, y, 4.80), .07, .06, up=Y)      # the corners of the roof beside the troughs stand on the leaning posts
    R = 1.90; inner = lambda d: 3 - math.sqrt(max(0, R * R - d * d)); cuts = (-1.98, -1.44, -.98, -.50, 0, .50, .98, 1.44, 1.98)
    for p, q in zip(cuts, cuts[1:]):
        g = .004; y0, y1, e = 3 + p + g, 3 + q - g, 5.95 if p > -1.9 else 5.30; a, b = inner(p + g), inner(q - g)
        for corners in ([(.06, y0), (a, y0), (b, y1), (.06, y1)], [(6 - a, y0), (e, y0), (e, y1), (6 - b, y1)]): block([(*c, DECK - .045) for c in corners], [(*c, DECK) for c in corners], "timber")
    for y0, y1 in ((.06, .40), (.408, .772), (4.984, 5.46), (5.468, 5.94)): plain((.70, y1 - y0, .045), "timber", (5.60, (y0 + y1) / 2, DECK - .045))
    bar((.085, 1.0, 5.575), (.085, 5.0, 5.575), .05, .155, up=Z); bar((5.915, .06, 5.575), (5.915, 5.94, 5.575), .05, .155, up=Z)
    # 5. the stack: narrow where the fan turns, wider at its top
    k.lathe([(1.86, 5.70), (1.99, 5.70), (1.99, 5.76), (1.895, 5.80), (1.885, 6.85), (1.95, 7.35), (2.12, 7.93), (2.19, 7.93), (2.19, 8.0), (2.09, 8.0), (1.915, 7.35), (1.85, 6.85)], "paint", at=(3, 3, 0), n=28, closed=True)
    for i in range(8):
        with k.place((3, 3, 0), 22.5 + i * 45): k.extrude([(1.87, 5.75), (1.97, 5.75), (1.945, 6.85), (2.01, 7.35), (2.17, 7.95), (2.10, 7.95), (1.93, 7.35), (1.87, 6.85)], (0, .02, 0), (0, -.02, 0), "paint", up=Z, edge=0)
    # 6. fan, gearbox on two beams, the long shaft and its motor
    for y in (2.78, 3.22): bar((.82, y, 5.595), (5.18, y, 5.595), .10, .20, up=Z)
    plain((.74, .60, .05), "cast_iron", (3, 3, 5.69)); plain((.50, .42, .56), "cast_iron", (3, 3, 5.73)); rod((3, 3, 6.27), (3, 3, FAN - .08), .10, "cast_iron", 10); rod((3.2, 3, SHAFT), (3.37, 3, SHAFT), .10, "cast_iron", 10)
    with k.moves("fan", (3, 3, FAN), Z, motion.turn(40), bearing=.16):
        k.lathe([(0, -.10), (.34, -.10), (.37, -.06), (.37, .05), (.28, .10), (.10, .14), (0, .14)], "cast_iron", at=(3, 3, FAN), n=10, cap=False)
        for i in range(6):
            a = i * tau / 6 + .25; o = Vector((math.cos(a), math.sin(a), 0)); t = Z.cross(o); c = Vector((3, 3, FAN))
            def section(r, chord, deg, thick): b = math.radians(deg); return [c + o * r + t * (s * chord * math.cos(b) + h * thick * math.sin(b)) + Z * (h * thick * math.cos(b) - s * chord * math.sin(b)) for s, h in ((.5, 0), (.05, 1), (-.5, 0), (.05, -.2))]      # the front edge is the lower one: it lifts the air
            k.loft([section(*q) for q in ((.34, .15, 34, .06), (.72, .60, 28, .05), (1.30, .68, 20, .035), (1.80, .52, 15, .02))], "trim")
    with k.moves("drive_shaft", (4.2, 3, SHAFT), X, motion.turn(240)):
        rod((3.35, 3, SHAFT), (5.15, 3, SHAFT), .05, "steel", 8); rod((5.03, 3, SHAFT), (5.12, 3, SHAFT), .11, "trim", 10)
    plain((.024, .30, .30), "cast_iron", (4.90, 3, SHAFT - .15)); rod((4.87, 3, SHAFT), (4.955, 3, SHAFT), .095, "cast_iron", 10)                      # where the shaft goes through the wall of the stack: a plate with a stuffing box
    k.motor((5.48, 3, SHAFT), -X, .17, .50, .10, drop=.30); [plain((.44, .07, .105), "cast_iron", (5.48, 3 + s * .11, DECK - .003)) for s in (-1, 1)]
    # 7. warm water: port, standpipe on a pier, header over the roof, at each end a valve above its trough
    warm = dict(heat=.2, frost=.3); r, F = .13, .22
    k.pipe_port("-x", 2, "warm water", "in", deep=.32, stand=False, plain=True); plain((.50, .50, .10), "concrete", (.40, 3.5, .115))
    k.lathe([(0, .21), (F, .21), (F, .25), (r, .25), (r, 1.10), (F, 1.10), (F, 1.16), (r, 1.16), (r, 4.40), (F, 4.40), (F, 4.46), (r, 4.46), (r, 6.22), (F, 6.22), (F, 6.27), (0, 6.27)], "paint", at=(.40, 3.5, 0), n=12, cap=False, **warm)
    rod((.40, .50, 6.05), (.40, 5.50, 6.05), .10, "paint", 10, **warm)
    for y in (.55, 5.45):                                                # angle valves: in from the side, out below; a bolted cover, the stem, the wheel
        rod((.40, y, 5.48), (.40, y, 5.80), .10, "paint", 10, **warm); rod((.40, y, 6.38), (.40, y, 6.66), .014, "steel")
        k.lathe([(0, 5.77), (.165, 5.77), (.165, 5.81), (.148, 5.83), (.148, 6.17), (.17, 6.19), (.17, 6.25), (.06, 6.28), (.045, 6.41), (0, 6.41)], "cast_iron", at=(.40, y, 0), n=10, cap=False)
        k.lathe([(.17, 0), (.19, -.018), (.21, 0), (.19, .018)], "trim", at=(.40, y, 6.62), n=8, closed=True); [plain((.38, .03, .018), "trim", (.40, y, 6.609 + q * .002), rot=Matrix.Rotation(q, 3, "Z")) for q in (.4, 1.97)]
    for y in (1.6, 4.6): plain((.10, .08, .28), "paint", (.40, y, DECK - .003))
    plain((.34, .10, .08), "paint", (.60, 3.5, 4.32)); plain((.50, .34, .05), "cast_iron", (.48, 3.5, 2.82))
    # 8. cold water leaves the basin through a screen; fresh water replaces what became steam: a ball on the water works its valve
    k.pipe_port("-y", 4, "cold water", "out", deep=.32, stand=False, plain=True); k.pipe_port("-y", 2, "fresh water", "in", deep=.32, stand=False, plain=True)
    for side, along, way in (("-y", 2.5, "in"), ("-y", 4.5, "out"), ("-x", 2.5, "in")):                # the kit's arrow lies hidden behind the flange: one more, that leans, over its edge
        with k.on(side, along):
            plain((.045, .03, .145), "paint", (0, .15, .615))
            with k.place((0, .045, .724), rot=Matrix.Rotation(math.radians(28), 3, "X")): plain((.23, .22, .012), "cast_iron", (0, .11, -.012), frost=.2); k.arrow((0, .11, 0), way, .20)
    for x in (2.5, 4.5): rod((x, .285, .5), (x, .245, .5), .19, "cast_iron", 12)
    for i in range(6): plain((.024, .03, .80), "steel", (4.26 + i * .096, .56, .15))
    plain((.58, .05, .05), "steel", (4.5, .56, .93)); plain((.05, .09, .03), "steel", (4.24, .52, .90)); plain((.05, .09, .03), "steel", (4.76, .52, .90))
    rod((2.5, .45, .5), (2.5, .64, .5), .045, "copper", 8); rod((2.5, .64, .15), (2.5, .64, .98), .045, "copper", 10); rod((2.42, .64, .98), (2.62, .64, .98), .06, "brass", 10); rod((2.43, .64, .98), (2.43, .64, .83), .03, "brass", 8); rod((2.60, .64, .98), (3.02, .64, .78), .012, "steel")
    k.lathe([(0, -.11), (.078, -.078), (.11, 0), (.078, .078), (0, .11)], "copper", at=(3.06, .64, .73), n=12, cap=False)
    # 9. inspection door with steps
    with k.place((0, .81, 0)):                                            # it leads into the empty middle, between the two packs
        plain((.05, .72, 1.62), "paint", (.745, 1.75, 1.0)); [plain((.05, .06, 1.74), "cast_iron", (.735, 1.75 + s * .40, .94)) for s in (-1, 1)]; plain((.05, .86, .06), "cast_iron", (.735, 1.75, 2.64)); [plain((.02, .46, .06), "cast_iron", (.715, 1.90, z)) for z in (1.25, 2.30)]; rod((.72, 1.47, 1.75), (.64, 1.47, 1.75), .02, "steel"); rod((.65, 1.47, 1.66), (.65, 1.47, 1.86), .016, "steel")
        plain((.635, .86, .04), "steel", (.3975, 1.75, .88)); [plain((.05, .05, .78), "paint", (x, y, .11)) for x in (.12,) for y in (1.38, 2.12)]
        for i in range(3): plain((.56, .25, .03), "steel", (.38, .58 + i * .25, .30 + i * .20))
        for x in (.09, .67): bar((x, .46, .20), (x, 1.36, .90), .14, .03, up=X)
        for a, b in (((.09, .50, .22), (.09, .50, 1.24)), ((.09, 1.36, .88), (.09, 1.36, 1.92)), ((.09, 2.14, .88), (.09, 2.14, 1.92)), ((.09, .50, 1.24), (.09, 1.36, 1.92)), ((.09, 1.36, 1.92), (.09, 2.14, 1.92)), ((.09, 2.14, 1.92), (.70, 2.14, 1.92))): rod(a, b, .018, n=5)
    # 10. ladder in its cage, railing round the roof. The ladder stands across the narrow strip: whoever climbs looks to the front, has .7 m behind him, and steps off between its rails onto the corner of the roof
    for x in (5.40, 5.80): plain((.02, .06, 6.62), "paint", (x, .80, .11))
    [plain((.19, .03, .05), "paint", (5.305, .80, z)) for z in (2.0, 3.6, 5.0)]
    for i in range(20): plain((.40, .026, .026), "steel", (5.60, .80, .40 + i * .28))
    loop = [(5.80, .80), (5.925, .95), (5.925, 1.38), (5.80, 1.53), (5.26, 1.53)]
    for z in (2.4, 3.8, 5.2): k.band([(*p, z) for p in loop], .012, .06, edge=0)
    for p, u in (((5.915, .95), X), ((5.915, 1.38), X), ((5.80, 1.52), Y), ((5.54, 1.52), Y)): bar((*p, 2.38), (*p, 5.22), .04, .012, up=u)
    q = [(.075, .075), (5.925, .075), (5.925, 5.925), (.075, 5.925)]
    for a, b in zip(q, q[1:] + q[:1]):
        a, b = Vector((*a, DECK)), Vector((*b, DECK)); [rod(a.lerp(b, i / 3) - Z * .02, a.lerp(b, i / 3) + Z * 1.05, .02, n=5) for i in range(3)]
        for z in (1.05, .55): rod(a + Z * z, b + Z * z, .02 if z > 1 else .015, n=5)
    for x, y in ((5.275, .86), (5.275, 1.565)): bar((x, y, DECK - .02), (x, y, DECK + 1.05), .032, .032, up=X)                # nobody falls into the ladder's opening
    for z in (1.03, .55): bar((5.275, .86, DECK + z), (5.275, 1.565, DECK + z), .028, .028); bar((5.275, 1.565, DECK + z), (5.925, 1.565, DECK + z), .028, .028)
    # 11. switch, wire, the pipe with the wire up to the motor, the maker's plate
    plain((.16, .16, .025), "cast_iron", (5.62, .32, .115)); plain((.065, .065, 2.0), "paint", (5.62, .32, .13)); plain((.10, .10, .014), "paint", (5.62, .32, 2.125)); k.wire_port("power", (5.62, .32, 2.138))
    plain((.28, .06, .38), "paint", (5.62, .27, 1.16)); plain((.24, .02, .34), "slate", (5.62, .235, 1.18)); [plain((.018, .05, .15), "copper", (5.62 + s * .045, .205, 1.24)) for s in (-1, 1)]; plain((.13, .022, .022), "timber", (5.62, .175, 1.37)); k.hand("switch", (5.62, .05, 1.35)); k.hand("inspection door", (.05, 2.56, 1.75), "-x")
    k.pipe([(5.62, .362, 1.20), (5.62, .362, .75), (5.323, .362, .75), (5.323, 1.80, .75), (5.323, 1.80, 5.635), (5.48, 2.72, 5.635), (5.48, 2.72, 6.315), (5.48, 2.96, 6.315)], .014, "steel", n=6, bend=0); [plain((.036, .07, .035), "steel", (5.312, 1.80, z)) for z in (2.83, 4.23)]
    k.nameplate((2.30, face(1.5) - .031, 1.5), axis=(0, -1, -.15))
    k.collide((0, 0, 0), (6, 6, 1.9)); k.collide((.68, .15, 1.9), (5.32, 5.85, 5.1)); k.collide((0, 0, 5.1), (6, 6, 6.8)); k.collide((.8, .8, 6.8), (5.2, 5.2, 8)); k.collide((5.3, .7, 1.9), (6, 1.6, 5.1)); k.collide((.15, 3.25, 1.9), (.7, 3.75, 5.1))
    return k
