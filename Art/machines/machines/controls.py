"""Slate switchboard, 1 x 1 x 2 m. The current for the machines behind it goes through it: a person throws the main switch, reads the load, and sets how warm it shall get before they switch off.
Two panels of slate, which doesn't conduct, stand in a frame of angle iron on cast feet; struts to the back keep it upright. The hood keeps dripping water off the copper.
The way of the current: in at the left insulator, down a copper bar and through the shunt, a piece of known resistance that the ammeter measures across; into the jaws of the main switch, down its two
blades, through a fuse for each, along the bus bar on porcelain posts to the right panel; through the contactor and up a bar to the right insulator. An arrow on the hood shows which insulator is which.
The contactor is the switch no hand works: a coil that pulls down an arm with a contact. The thermostat gives it current while its dark needle stands below the copper one, which a person sets with the knob;
the dark one obeys the copper bulb on the right post, whose liquid swells with the warmth of the room and presses through the thin tube into the dial.
Three porcelain cut-outs hold the small fuses for a lamp, the coil and the voltmeter; the ribbons on porcelain tubes at the foot take the volts down for them. What comes back goes by one thin wire along
the top into the frame, and from there by a copper strap into the ground. Four lamps show how far the current has got: line, main switch, small fuses, way out; a tube lamp under the hood lights the board.
In front lies a duckboard on porcelain feet, so that whoever works the switch stands insulated; behind, a rail between the struts keeps people off the bars."""
CELLS, FAMILY = (1, 1, 2), "control"
import math
from mathutils import Matrix, Vector
from kit import motion
from kit.shared import X, Y, Z, onto

def build(k):
    F, B, P = .50, .534, (.20, .38); L = [.18 + i * .64 / 3 for i in range(4)]; lean = lambda z: .93 - .23 * (z - .05) / 1.75        # y of the slate's face, of its back, of the struts at height z; P: where the two blades stand; L: where the lamps are
    front, back = (lambda: k.face((0, F, 0), -Y)), (lambda y: k.face((0, y, 0), Y))                      # the space of the board: x, height, out. Seen from behind, x counts to the left: there it is -x
    turned = lambda deg, axis="Z": Matrix.Rotation(math.radians(deg), 3, axis)
    # 1. feet: a cast bar in front and a cast foot to the back on each side, bolted down
    k.casting([(-.068, 0), (.068, 0), (.068, .046), (.046, .066), (.046, .112), (.030, .136), (-.030, .136), (-.046, .112), (-.046, .066), (-.068, .046)], (.02, .518, 0), (.98, .518, 0), "cast_iron", up=Z, edge=.006)
    for x in (.0625, .9375):
        k.casting([(.50, 0), (.970, 0), (.970, .105), (.898, .105), (.862, .050), (.735, .050), (.672, .078), (.620, .165), (.50, .165)], (x - .038, 0, 0), (x + .038, 0, 0), "cast_iron", up=Z, edge=.008); [k.bolt((x, y, .049), Z, .015) for y in (.765, .825)]; q = 1 if x > .5 else -1; [k.bolt((x + q * .037, y, z), q * X, .013) for y, z in ((.562, .125), (.935, .074))]
    # 2. frame: posts and struts of angle iron, ties between them (the lowest ends in the casting in front), rails round the slate and behind it
    for s, post, strut in ((-1, Y, X), (1, -X, -Y)):
        x, i = .5 + s * .4375, .5 + s * .453
        k.beam((x, .5208, .07), (x, .5208, 1.802), .055, "L", up=post); k.beam((x, lean(.06), .06), (x, lean(1.80), 1.80), .050, "L", up=strut)
        for z in (.145, .455, 1.16, 1.775): k.bar((i, .515, z), (i, lean(z) + .02, z), .045, .010, "paint", up=X, edge=0); [k.rivet((x + s * (.0275 if y < .54 else .025), y, z), s * X, .012) for y in (.527, lean(z)) if z < 1.7 and (z > .2 or y > .6)]
    [k.beam((.088, .5222, z), (.912, .5222, z), .055, "L", up=u) for z, u in ((.5335, Z), (1.7735, Y))]; [k.rivet((.5 + s * (.4375 - e * .013), .4935, .5335 + e * .013), -Y, .010) for s in (-1, 1) for e in (-1, 1)]; k.beam((.045, .70, 1.779), (.955, .70, 1.779), .045, "L", up=-Z, edge=0)
    for z in (.605, 1.705): k.beam((.041, .5565, z), (.959, .5565, z), .045, "L", up=Y, edge=0)
    k.beam((.5, .5525, .62), (.5, .5525, 1.69), .035, "T", up=-Y, edge=0); k.rod((.040, lean(1.0), 1.0), (.960, lean(1.0), 1.0), .013, "paint", n=8)
    # 3. slate: two panels, a bolt in each corner
    with front():
        k.box((.011, 1.26, .018), "dark", at=(.5, 1.148, -.027), bevel=0)
        for x in (.2855, .7145): k.box((.421, 1.272, .034), "slate", at=(x, 1.150, -.034), bevel=.007); [k.bolt((x + a * .172, h, 0), Z, .012) for a in (-1, 1) for h in (.605, 1.712)]
    # 4. hood: bent sheet with a rolled lip, brackets at its ends; on top the two insulators, each on a bearer
    arc = lambda q: [(.485 - (.115 - q) * math.sin(a), 1.737 + (.074 - q) * math.cos(a)) for a in [i * math.pi / 14 for i in range(8)]]
    k.extrude([(.765, 1.772), (.765, 1.811)] + arc(0) + arc(.010)[::-1] + [(.755, 1.801), (.755, 1.772)], (.030, 0, 0), (.970, 0, 0), "paint", up=Z, edge=0, smooth=True); k.rod((.030, .375, 1.736), (.970, .375, 1.736), .010, "paint", n=8)
    for x in (.345, .655): k.extrude([(.771, 1.774), (.771, 1.817)] + arc(-.006) + arc(.003)[::-1] + [(.762, 1.808), (.762, 1.774)], (x - .022, 0, 0), (x + .022, 0, 0), "paint", up=Z, edge=0, smooth=True); [k.rivet((x, y, 1.8165), Z, .011) for y in (.47, .73)]
    def lay(x, a, b, wa, wb, q, mat):
        """A flat piece on the curve of the hood, q above the sheet, from a to b, places on the curve in its corners counted from the top; wa, wb: half its width there."""
        on = lambda i: Vector(arc(-q)[int(i)]).lerp(Vector(arc(-q)[int(i) + 1]), i % 1); at = [a] + [i for i in range(8) if a < i < b] + [b]
        k.add([(x + e * (wa + (wb - wa) * (i - a) / (b - a)), *on(i)) for i in at for e in (-1, 1)], [[2 * j, 2 * j + 1, 2 * j + 3, 2 * j + 2] for j in range(len(at) - 1)], mat, smooth=True, tone=.5)
    for x in (.14, .86): lay(x, 1.4, 6.5, .046, .046, .0015, "slate")                                    # under each insulator an arrow, turned to the front: down for the line that comes in, up for the one that goes out
    lay(.14, 1.9, 4.1, .013, .013, .0035, "trim"); lay(.14, 4.1, 6.1, .035, .002, .0035, "trim"); lay(.86, 2.2, 4.3, .002, .035, .0035, "trim"); lay(.86, 4.3, 6.1, .013, .013, .0035, "trim")
    for x in (.037, .953): k.extrude([(.494, 1.650), (.494, 1.804)] + arc(.004), (x, 0, 0), (x + .010, 0, 0), "paint", up=Z, edge=0)
    for x, name, way in ((.14, "line in", "in"), (.86, "line out", "out")):
        k.bar((x, .50, 1.794), (x, .72, 1.794), .075, .013, "paint", up=Z); k.wire_port(name, (x, .62, 1.810), way=way)
        k.lathe([(0, 0), (.026, 0), (.028, .012), (.017, .024), (.021, .046), (0, .046)], "porcelain", at=(x, .62, 1.790), rot=onto(-Z), n=10, cap=False); k.rod((x, .62, 1.75), (x, .62, 1.70), .011, "copper", n=8); k.box((.040, .034, .036), "copper", at=(x, .62, 1.694), bevel=0)
    k.rod((.17, .412, 1.762), (.83, .412, 1.762), .015, "lamp", n=10, bevel=0)                           # a tube lamp that lights the board
    for x in (.165, .835): k.box((.024, .036, .036), "porcelain", at=(x, .412, 1.744), bevel=0); k.bar((x, .410, 1.783), (x, .500, 1.783), .026, .008, "paint", up=Z, edge=0)

    def dial(x, h, r, sweep, n, c=28):
        """A round instrument: an iron case on three lugs, a brass ring, a white face with n steps on its scale, every fifth a thick one, from -sweep to sweep degrees."""
        with k.place((x, h, 0)):
            k.lathe([(r, 0), (r, .012), (r * .95, .018), (r * .95, .042)], "cast_iron", n=c, cap=False); k.lathe([(r * .84, .040), (r * .98, .040), (r * 1.01, .048), (r * .96, .059), (r * .86, .056)], "brass", n=c, closed=True); k.lathe([(0, .047), (r * .87, .047)], "porcelain", n=c, cap=False)
            for a in (30, 150, 270): o = turned(a) @ X; e = .017 + r * .13; k.box((e, e, .012), "cast_iron", at=o * (r + .008), rot=turned(a - 90), bevel=.004 if r > .1 else 0); k.bolt(o * (r + .011) + Z * .012, Z, .010) if r > .1 else k.rivet(o * (r + .009) + Z * .012, Z, .008, "steel")
            q, f = [], []
            for i in range(n + 1): m = turned(sweep - 2 * sweep * i / n); w, l = (.028 * r, .66) if i % 5 == 0 else (.016 * r, .72); f.append([len(q) + j for j in range(4)]); q += [m @ Vector((a * w, r * b, .0485)) for a, b in ((-1, l), (1, l), (1, .79), (-1, .79))]
            k.add(q, f, "dark", tone=.5); a = math.radians(sweep); k.lathe([(r * .79, .0485), (r * .805, .0485)], "dark", n=c - 2, a0=math.pi / 2 - a, a1=math.pi / 2 + a, cap=False)
    def needle(l, w, z, mat): k.extrude([(-w * .5, -l * .30), (w * .5, -l * .30), (w, 0), (w * .3, l), (-w * .3, l), (-w, 0)], (0, 0, z), (0, 0, z + .004), mat, up=Y, edge=0)
    def reading(name, x, h, r, sweep, run):
        """The hand of a dial, on its hub. It rests at the lower end of the scale; run: where it stands at work, 0 to 1."""
        with k.moves(name, (x, h, .052), Z, motion.setting(0, -2 * sweep, run=run), bearing=.13), k.place((x, h, 0), turn=sweep): needle(r * .68, r * .058, .050, "dark"); k.lathe([(0, .051), (.004 + r * .07, .051), (.003 + r * .06, .062), (0, .065)], "brass", n=10, cap=False)
    def jaw(x, h, lips=.003, bevel=.003):
        """A contact: two springy leaves on a block, a little less apart than a blade is thick, so they grip it; only their lips are bent apart, and the blade stands out between them."""
        k.box((.046, .058, .024), "copper", at=(x, h, 0), bevel=bevel)
        for e in (-1, 1): k.extrude([(e * q, z) for q, z in ((.0055, .018), (.0150, .018), (.0150, .055), (.0150 + lips, .065), (.0055 + lips, .065), (.0055, .055))], (x, h - .025, 0), (x, h + .025, 0), "copper", up=Z, edge=0, loose=True)
    def winding(at, r, wide, high, turns, mat, first=0, n=12, up=Z, **q):
        """Flat wire wound at the distance r from an axis, which goes up from `at`. Less than 1 mm above its core it costs 2 triangles a step, free in the air 4. first: the step it begins at, chosen so that no look slips under it and keeps a piece of its inner side."""
        m = n * turns; o = onto(up); k.add([Vector(at) + o @ Vector((r * math.cos((i + first) * math.tau / n), r * math.sin((i + first) * math.tau / n), high * i / m + d * wide / 2)) for i in range(m + 1) for d in (-1, 1)], [[2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1] for i in range(m)], mat, smooth=True, **q)

    with front():
        # 5. to read: four lamps under the hood, each with its plate, the maker's plate, the ammeter, the voltmeter. A dark groove runs round in each lens: a whole one turns into a white disc. The last, for the way out, is green
        for i, (x, w) in enumerate(zip(L, (.030, .020, .034, .026))):
            r = .030; [k.lathe([(q * r, z) for q, z in cut], mat, at=(x, 1.655, 0), n=14, cap=False) for mat, cut in (("brass", ((1.3, 0), (1.3, .012), (1.12, .026), (.98, .026), (.98, .010))), ("glass", ((1, .010), (.88, .020), (.76, .025))), ("signal" if i == 3 else "lamp", ((.76, .025), (.56, .0285))), ("glass", ((.56, .0285), (.42, .0300))), ("signal" if i == 3 else "lamp", ((.42, .0300), (0, .032))))]
            k.box((.046, .013, .007), "brass", at=(x, 1.603, 0), bevel=0); k.add([(x + a * w / 2, 1.603 + b * .002, .0082) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))], [[0, 1, 2, 3]], "dark", tone=.5)
        k.nameplate((.612, 1.530, 0), Z, .19)
        for name, x, h, r, n, c, run in (("load_needle", .29, 1.465, .130, 20, 28, .55), ("volt_needle", .815, 1.518, .062, 10, 18, .8)): dial(x, h, r, 115, n, c); reading(name, x, h, r, 115, run)
        # 6. the main switch: hinges below, jaws above, two blades with a cross-bar and a handle. Modelled open; at work it is closed
        h0, h1, out, open_ = .915, 1.215, .050, 68
        for x in P: jaw(x, h1); jaw(x, h0, 0); k.rod((x - .031, h0, out), (x + .031, h0, out), .011, "steel", n=8, bevel=0)
        with k.moves("main_switch", (.29, h0, out), -X, motion.setting(0, open_, run=1), bearing=.05), k.place((0, h0, out), rot=turned(open_, "X")):
            [k.bar((x, -.023, 0), (x, .350, 0), .044, .012, "copper", up=X) for x in P]; k.box((.256, .046, .050), "timber", at=(.29, .357, -.025), bevel=.008)
            k.rod((.29, .357, .020), (.29, .357, .038), .016, "brass", n=10, bevel=0); k.lathe([(0, 0), (.012, 0), (.020, .040), (.021, .075), (.015, .100), (0, .106)], "timber", at=(.29, .357, .036), n=12, cap=False)
        # 7. the thermostat: how warm it is and, by hand, how warm it shall be. At work the dark needle stands below the copper one, so the contactor is closed
        T = (.71, 1.325); dial(*T, .118, 130, 25)
        with k.place((*T, 0)):                                                                              # on its face a dark field for cold and a copper one for warm; each grows wider away from the middle
            for s, mat in ((1, "water"), (-1, "copper")): k.add([turned(s * (8 + 15 * i)) @ Vector((0, r, .0485)) for i in range(9) for r in (.0725, .069 - .0026 * i)], [[2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2] for i in range(8)], mat, tone=.5)
        # what it obeys: the liquid in the bulb on the right post swells with the warmth of the room and presses through the thin tube into the dial
        b, o = .932, .028; k.rod((.818, T[1], o), (.846, T[1], o), .010, "brass", n=8, bevel=0); k.pipe([(.84, T[1], o), (b, T[1], o), (b, 1.0, o)], .005, "copper", n=6, bend=.035); k.box((.022, .022, o), "brass", at=(b, 1.19, .006), bevel=0)
        k.lathe([(0, 0), (.010, .003), (.016, .014), (.016, .172), (.007, .186), (0, .186)], "copper", at=(b, .83, o), rot=onto(Y), n=12, cap=False); [(k.rod((b, h, o), (b, h + .012, o), .0185, "brass", n=12, bevel=0), k.box((.032, .012, .012), "brass", at=(b, h + .006, .006), bevel=0)) for h in (.868, .962)]
        with k.moves("thermostat_needle", (*T, .050), Z, motion.setting(72, -188, run=.5), bearing=.12), k.place((*T, 0), turn=58): needle(.080, .0065, .050, "dark")
        with k.moves("thermostat_set", (*T, .060), Z, motion.setting(125, -105, run=.62), bearing=.12), k.place((*T, 0), turn=-25):
            needle(.083, .0085, .057, "copper"); k.lathe([(0, .055), (.012, .055), (.026, .063), (.027, .080), (.022, .088), (0, .090)], "trim", n=10, cap=False, smooth=False); k.box((.012, .050, .014), "trim", at=(0, 0, .084), bevel=.003)
        # 8. the contactor: a coil in an iron yoke pulls the arm down until its tip meets the contact on the right; the spring on its tail lifts it off again
        with k.place((T[0], .945, 0)):
            k.box((.078, .140, .012), "cast_iron", at=(0, .063, 0), bevel=.004); k.box((.078, .014, .078), "cast_iron", at=(0, 0, .004), bevel=.004)
            k.rod((0, .012, .044), (0, .085, .044), .0310, "cast_iron", n=12, bevel=0); winding((0, .0175, .044), .0318, .0066, .062, 7, "copper", 9, up=Y); [k.rod((0, y, .044), (0, y + .007, .044), .038, "cast_iron", n=12, bevel=0) for y in (.006, .084)]; k.rod((0, .088, .044), (0, .102, .044), .014, "steel")
            k.rod((-.100, .126, 0), (-.100, .126, .064), .011, "steel", n=10); k.bolt((-.100, .126, .062), Z, .014); k.box((.030, .020, .062), "copper", at=(.082, .0916, 0), bevel=.004, loose=True); k.box((.034, .034, .014), "copper", at=(-.100, .126, 0), bevel=.003)
            k.rod((-.140, .060, 0), (-.140, .060, .056), .008, "steel", n=8); k.rod((-.140, .062, .044), (-.140, .125, .044), .005, "cast_iron", n=6, bevel=0, loose=True); winding((-.140, .066, .044), .0125, .0052, .042, 5, "steel", n=8, up=Y, loose=True)
            with k.moves("contactor", (-.100, .126, .044), Z, motion.setting(0, -11, run=1), bearing=.03), k.place((-.100, .126, .044), turn=11):
                k.bar((-.050, 0, 0), (.198, 0, 0), .020, .014, "copper", up=Z); k.rod((0, 0, -.011), (0, 0, .011), .018, "copper", n=14); k.box((.042, .013, .038), "steel", at=(.100, -.0145, -.019), bevel=.003); k.box((.026, .016, .032), "copper", at=(.182, -.017, -.016), bevel=.003)
        # 9. cut-outs: a porcelain bridge with the fuse wire in it, to pull out by its rib
        for x in (.60, .71, .82):
            k.box((.062, .124, .020), "porcelain", at=(x, .735, 0), bevel=.005); [k.box((.028, .020, .030), "copper", at=(x, .735 + e * .046, .012), bevel=0) for e in (-1, 1)]; k.box((.038, .112, .018), "porcelain", at=(x, .735, .036), bevel=.005); k.box((.020, .056, .024), "porcelain", at=(x, .735, .050), bevel=.004, taper=(.7, .9))

    # 10. behind the board: bolts through the slate, copper bars on porcelain posts, the shunt, a fuse for each blade
    def bar(a, b, w=.036): k.bar(a, b, w, .010, "copper", up=Y)
    def nut(x, y, z, r): k.lathe([(r, 0), (r, r * .9), (0, r * .9)], "brass", at=(x, y, z), rot=onto(Y), n=6, cap=False, smooth=False)
    def stud(x, z, y=.648): k.rod((x, B - .004, z), (x, y, z), .011, "copper", n=8, bevel=0); nut(x, B - .001, z, .021); nut(x, y - .021, z, .018)
    def pin(x, z, y=.576): k.rod((x, B - .004, z), (x, y, z), .007, "copper", n=6, bevel=0); y < .59 and nut(x, y - .016, z, .013)
    def post(x, z): k.lathe([(0, 0), (.025, 0), (.027, .012), (.015, .030), (.024, .048), (.017, .077), (0, .077)], "porcelain", at=(x, B, z), rot=onto(Y), n=9, cap=False); nut(x, .619, z, .015)
    def lead(*path, c=.014):
        q = [Vector(v) for v in path]; k.pipe(q[:1] + [v + (w - v).normalized() * c for u, v, x in zip(q, q[1:], q[2:]) for w in (u, x)] + q[-1:], .005, "copper", n=5, bend=0)
    bar((.14, .615, 1.738), (.14, .615, 1.520)); bar((.14, .615, 1.400), (.14, .615, 1.195)); [k.box((.048, .034, .028), "copper", at=(.14, .618, z), bevel=.003) for z in (1.505, 1.387)]; [k.box((.038, .008, .098), "steel", at=(.14, .605 + i * .013, 1.411), bevel=0) for i in range(3)]
    bar((.120, .625, h1), (.402, .625, h1)); nut(.14, .629, h1, .017); [stud(x, h1, .654) for x in P]; bar((.172, .615, .640), (.652, .615, .640))
    for x in P:
        bar((x, .615, .940), (x, .615, .812)); stud(x, h0)
        with back(.620): jaw(-x, .845, bevel=0); jaw(-x, .640, bevel=0)
        for a, b in ((.616, .690), (.795, .869)): k.bar((x, .670, a), (x, .670, b), .040, .012, "copper", up=X)
        k.rod((x, .670, .690), (x, .670, .795), .022, "porcelain", n=10, bevel=0); [k.rod((x, .670, a), (x, .670, a + .022), .027, "copper", n=10, bevel=0) for a in (.680, .783)]
    bar((.610, .625, .620), (.610, .625, 1.098)); nut(.610, .629, .640, .017); stud(.610, 1.071, .654); stud(.792, 1.034, .654); bar((.772, .625, 1.034), (.880, .625, 1.034)); bar((.86, .615, 1.014), (.86, .615, 1.738)); nut(.86, .629, 1.034, .017)
    for x, z in ((.14, 1.32), (.14, 1.59), (.86, 1.40), (.29, .64), (.52, .64)): post(x, z)
    # 11. thin wires. Each lamp gets its current from what it reports on: the bar that comes in, the hinge of the main switch, the small fuses, the bar that goes out
    for x, z, y in [(x, 1.668, .594) for x in L] + [(x, .689, .594) for x in (.60, .71, .82)]: pin(x, z, y)
    for x, z in (*[(x, 1.642) for x in L], (.25, 1.465), (.33, 1.465), (.793, 1.518), (.837, 1.518), (.745, 1.255), (.675, 1.255), (.710, .960), (.745, .960), (.60, .781), (.71, .781), (.82, .781)): pin(x, z)
    [k.rod((a, .588, h), (b, .588, h), .006, "copper", n=6, bevel=0) for a, b, h in ((L[0] - .008, L[3] + .008, 1.668), (.59, .83, .689))]        # along the top the one wire that collects what comes back; a clamp joins it to the frame, a strap the frame to the ground
    k.box((.026, .036, .016), "copper", at=(.5, .580, 1.660), bevel=0); nut(.5, .597, 1.668, .012); k.bar((.9375, .925, .32), (.9375, .977, .108), .026, .008, "copper", up=Y, edge=0); k.bar((.9375, .977, .114), (.9375, .977, .030), .026, .008, "copper", up=Y, edge=0); k.rod((.9375, .977, 0), (.9375, .977, .072), .009, "copper", n=8); k.box((.046, .034, .026), "brass", at=(.9375, .977, .030), bevel=.004); k.rivet((.9235, .994, .043), Y, .006); k.rivet((.9515, .994, .043), Y, .006); nut(.9375, .930, .30, .015)
    lead((.25, .566, 1.465), (.25, .566, 1.519), (.155, .566, 1.519), (.155, .606, 1.519)); lead((.33, .566, 1.465), (.33, .566, 1.401), (.155, .566, 1.401), (.155, .606, 1.401)); [lead((x, .566, z), (x, .566, 1.668), (x, .588, 1.668)) for x, z in ((.793, 1.518), (.675, 1.255))]; lead((.745, .566, 1.255), (.745, .566, .960))
    [lead((x, .566, 1.642), (y, .566, 1.642), (y, .606, 1.642)) for x, y in ((L[0], .152), (L[3], .848))]; lead((L[1], .566, 1.642), (.43, .566, 1.60), (.43, .566, h0), (.385, .566, h0)); lead((.60, .566, .781), (.60, .566, .85), (.555, .566, .85), (.555, .566, 1.60), (L[2], .566, 1.642)); lead((.71, .566, .781), (.71, .566, .960)); lead((.82, .566, .781), (.82, .566, 1.465), (.837, .566, 1.518))
    # 12. resistances: ribbon wound on porcelain tubes, one after the other, between two rails on the ties. The ribbon lies .8 mm above its tube, less than the check allows between large faces: that is why the sides of the tubes are cut into triangles
    for z, u in ((.145, Z), (.455, -Z)): k.beam((.051, .745, z), (.949, .745, z), .045, "U", wide=.044, up=u, edge=0)
    for i in range(6):
        x = .20 + i * .12; c = [(x + .0212 * math.cos(j * math.tau / 12), .745 + .0212 * math.sin(j * math.tau / 12), z) for z in (.167, .433) for j in range(12)]; k.add(c, [f for j in range(12) for f in ((j, (j + 1) % 12, 12 + j), ((j + 1) % 12, 12 + (j + 1) % 12, 12 + j))] + [list(range(12))[::-1], list(range(12, 24))], "porcelain", smooth=True, heat=.2)
        winding((x, .745, .202), .0220, .0100, .198, 10, "steel", 9, heat=.2)
        for z in (.186, .402): k.box((.050, .050, .014), "copper", at=(x, .745, z), bevel=0)
        if i < 5: z = .192 if i % 2 == 0 else .410; k.bar((x + .02, .745, z), (x + .10, .745, z), .018, .008, "copper", up=Y, edge=0)
    lead((.20, .615, .626), (.20, .615, .410), (.20, .725, .410)); lead((.80, .725, .410), (.80, .602, .410), (.80, .602, .689), (.80, .590, .689))
    # 13. duckboard in front, on porcelain feet
    for i in range(6): k.box((.92, .058, .024), "timber", at=(.5, .050 + i * .0685, .088), bevel=.006)
    for x in (.12, .5, .88): k.box((.055, .392, .044), "timber", at=(x, .2215, .046), bevel=0); [k.lathe([(0, 0), (.030, 0), (.037, .010), (.022, .024), (.027, .047), (0, .047)], "porcelain", at=(x, y, 0), n=10, cap=False) for y in (.066, .377)]
    # 14. what the game needs: a low box to step on, one to walk along, one for the insulators
    k.hand("main switch", (.29, .085, .96)); k.hand("thermostat", (.71, .41, 1.325))
    k.collide((0, 0, 0), (1, .43, .112)); k.collide((0, .25, 0), (1, 1, 1.9)); k.collide((.05, .29, 1.9), (.95, .77, 2.0))
    return k
