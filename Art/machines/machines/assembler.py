"""Assembler, 3 x 3 x 2 m, its jib crane 2.7 m high. Machines are put together here from plates, rods and coils; the coils are wound from copper wire. On the table: a dynamo in the making. No fire in it.

How the real one works (a fitter's station in a machine shop of about 1920): stock rolls in at the back as far as a stop plate; plates stand on edge in one rack, rods lie on the arms of another.
The jib crane carries an electric chain hoist: motor, gears in a case, and between two cheeks the wheel the chain runs over; two cords with wooden handles work its switch. A motor with a worm in a case, on a bracket at the pillar, swings the jib by a pinion and the toothed ring under its sleeve. So an end plate comes
over the turntable, held by a clamp whose cam grips the harder the more it carries. There the dynamo stands on two parallels, held by strap clamps and by an angle plate with jack screws: base plate, two end plates with four tie rods, a pole with
two of the wound coils on it, the armature in its bearings with commutator, brushes and pulley; the upper pole is still to come. A motor turns the table by worm and wheel, slowly, so that every side comes round to the fitter on the duckboard.
The finished machine goes out over the rollers in front. Wire comes in on a spool, too heavy to lift: it rolls over the rollers until its spindle climbs into two open bearings on their cheeks. A belt turns the winder's spindle; the former on it
pulls the wire off the spool, between three rollers that straighten it and over a grooved one. The counter at the spindle's end shows the turns; the lever presses a wooden shoe on the former's flange and stops it; finished coils lie taped on the shelf.
Vice, tools and lamp serve for all the rest. Current comes in on top of the pillar, goes down inside it to the switch and through the bed to the motors. Bearings within reach have oil cups; those of the crane are closed and greased."""
CELLS, FAMILY = (3, 3, 2), "form"
import math
from mathutils import Matrix, Vector
from mathutils.geometry import convex_hull_2d
from kit import motion

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); tau = math.tau
def way(a): return Vector((math.cos(a), math.sin(a), 0))

def build(k):
    rnd = k.rng.uniform; zb = .15; rot = lambda deg, axis: Matrix.Rotation(math.radians(deg), 3, axis)       # zb: top of the bed
    T, P, R = Vector((1.5, 1.20, .53)), Vector((.36, 1.795, 0)), 1.286                       # middle of the table's top; foot of the crane; how far its hook is from it: table and plate rack are equally far
    D, C, wire = Vector((2.5, 2.22, .76)), Vector((2.48, .50, 1.13)), .008                    # middle of the wire spool, middle of the coil; the wire's radius
    def turned(profile, at, axis, mat, n=20, **q):
        with k.face(at, axis): k.lathe(profile, mat, n=n, cap=False, **q)
    def nut(at, axis, r=.018, mat="steel"): k.extrude([(p.x * r * 1.25, p.y * r * 1.25) for p in (way(i * tau / 6) for i in range(6))], at, Vector(at) + Vector(axis) * r * 1.15, mat, edge=0)      # half the triangles of k.bolt
    def turns(a, b, n, out):
        """The cut of a winding from a to b, (radius, height) each: n turns of wire side by side that bulge by `out`."""
        a, b, out = Vector(a), Vector(b), Vector(out); return [tuple(a.lerp(b, (i + q) / n) + out * q * 2) for i in range(n) for q in (0, .5)] + [tuple(b)]
    def chain(top, n, half=.036, wide=.019, r=.0082):
        """n links with round ends that hang from `top`, each a quarter turn from the last."""
        vs, fs = [], []
        for i in range(n):
            o, q, c = Vector(top) - Z * (half + i * 2 * (half - r)), rot(90 * (i % 2), "Z"), len(vs)
            for j in range(12): a = (j // 6 + j % 6 / 5) * math.pi; d = Vector((math.cos(a), 0, math.sin(a))); vs += [o + q @ (d * (wide + r * math.cos(e * tau / 5)) + Y * r * math.sin(e * tau / 5) + Z * (half - wide) * (1 if j < 6 else -1)) for e in range(5)]
            fs += [[c + j * 5 + e, c + (j + 1) % 12 * 5 + e, c + (j + 1) % 12 * 5 + (e + 1) % 5, c + j * 5 + (e + 1) % 5] for j in range(12) for e in range(5)]
        k.add(vs, fs, "steel", smooth=True, loose=True)
    def strut(a, b, h, w, t, mat):
        """An I-bar from a to b in the plane of x and z, its ends cut: upright against a wall at a, level under a beam at b."""
        a, b = Vector(a), Vector(b); d = (b - a).normalized(); up = Vector((-d.z, 0, d.x)); half = [(w, -h), (w, t - h), (t / 2, t - h), (t / 2, h - t), (w, h - t), (w, h)]; q = [a + Y * x + up * z for x, z in half + [(-x, z) for x, z in reversed(half)]]; n = len(q)
        k.add([c + d * ((a.x - c.x) / d.x) for c in q] + [c + d * ((b.z - c.z) / d.z) for c in q], [[i, (i + 1) % n, n + (i + 1) % n, n + i] for i in range(n)] + [list(range(n))[::-1], list(range(n, 2 * n))], mat)
    # 1. bed: a frame of channels, planed planks in it; the slots between them hold the bolts
    for a, b in (((2.90, .21), (.10, .21)), ((.10, 2.79), (2.90, 2.79)), ((.13, .236), (.13, 2.764)), ((2.87, 2.764), (2.87, .236))): k.beam((*a, zb / 2), (*b, zb / 2), zb, "U", "paint", wide=.06)
    for i in range(6): k.box((.4267, 2.524, .045), "steel", at=(.16 + (i + .5) * .44667, 1.5, zb - .045), bevel=0)
    k.box((2.70, 2.54, .02), "dark", at=(1.5, 1.5, .088), bevel=0)
    for x, s in ((.06, -1), (2.94, 1)):
        for y in (.62, 2.38): k.box((.10, .16, .034), "cast_iron", at=(x, y, 0), bevel=.008); nut((x + s * .012, y, .033), Z, .018)
    # 2. ports: stock at the back, wire beside it, finished parts in front; the bed carries them. Both ways in end at a stop plate, that for wire behind its spool
    for side, cell, name, w, deep, arrow, leg in (("+y", 1, "plates and rods", "in", .30, -1, .25), ("+y", 0, "wire", "in", .92, -1, 3 - D.y), ("-y", 1, "finished parts", "out", .68, 1, .63)):
        k.item_port(side, cell, name, w, deep=deep, legs=False, arrow=arrow)
        with k.on(side, cell + .5):
            for s in (-1, 1): k.beam((s * .336, leg, zb), (s * .336, leg, .385), .05, "L", "paint", up=Y, edge=0); k.bar((s * .338, .225, zb - .01), (s * .338, .06, .385), .05, .016, "paint", up=X, edge=0)
    for x, y, h in ((1.5, 2.686, .11), (D.x, 2.066, .078)): k.box((.66, .030, h), "cast_iron", at=(x, y, .462), bevel=0)
    # 3. crane: a cast pillar, bolted down; a sleeve turns round its upper part and carries beam and strut. The wire comes in on top and goes down inside
    with k.place(P):
        k.lathe([(0, zb - .002), (.235, zb - .002), (.235, .178), (.226, .186), (.125, .192), (.106, .24), (.092, 1.60), (.118, 1.625), (.118, 1.666), (0, 1.667)], "paint", n=20, cap=False); k.lathe([(0, 2.60), (.032, 2.60), (.032, 2.690), (.050, 2.692), (.050, 2.702), (0, 2.702)], "steel", n=10, cap=False)
        for i in range(6):
            nut(way(i * tau / 6) * .190 + Z * .187, Z, .017)
            with k.place((0, 0, 0), (i + .5) * 60): k.extrude([(.09, 0), (.215, 0), (.215, .015), (.100, .26)], (0, .011, .186), (0, -.011, .186), "paint", up=Z)
    k.wire_port("power", P + Z * 2.70)
    # what turns it: a motor and a worm in a case, on a bracket clamped round the pillar; the pinion on the case drives the toothed ring under the sleeve. The wire comes out of the pillar
    way_out, n1, n2, r1 = -12, 28, 8, .160; r2 = r1 * n2 / n1; far = r1 + r2                    # where it stands, teeth of ring and pinion, radius of the ring, from axis to axis
    with k.place(P, way_out):
        k.lathe([(.088, 1.385), (.114, 1.385), (.114, 1.465), (.088, 1.465)], "cast_iron", n=16, closed=True); k.box((.185, .285, .020), "paint", at=(.176, -.0875, 1.478), bevel=.006)
        for y in (-.055, .035): k.extrude([(.09, 1.388), (.112, 1.388), (.262, 1.464), (.262, 1.480), (.09, 1.480)], (0, y + .007, 0), (0, y - .007, 0), "paint", up=Z, edge=0)
        k.motor((far, -.1575, 1.566), Y, .055, .165, .03, .068); turned([(0, 0), (.040, 0), (.034, .030), (0, .030)], (far, -.048, 1.566), -Y, "cast_iron", 12)
        k.box((.092, .100, .118), "paint", at=(far, 0, 1.496), bevel=.010); k.box((.108, .116, .014), "cast_iron", at=(far, 0, 1.612), bevel=0); [nut((far + s * .043, -.047, 1.625), Z, .009) for s in (-1, 1)]; k.lathe([(0, 1.62), (.032, 1.62), (.026, 1.652), (0, 1.652)], "cast_iron", at=(far, 0, 0), n=10, cap=False)
        a, b = Vector((far - .016, -.1575, 1.627)), Vector((.062, -.086, 1.645)); k.rod(a, b, .011, "steel", n=8, bevel=0); k.rod(a.lerp(b, .76), b, .019, "cast_iron", n=8, bevel=0)
        with k.moves("pinion", (far, 0, 1.70), Z, motion.swing(30 * n1 / n2, 4), mates=("jib",)): k.gear((far, 0, 1.70), Z, r2, .046, n2, "steel", hub=.024, turned=math.pi / n2); k.rod((far, 0, 1.64), (far, 0, 1.744), .013, "steel", n=8, bevel=0)
    wall = [(-.21, 0), (-.085, 0), (-.075, .055), (-.045, .090), (0, .102), (.045, .090), (.075, .055), (.085, 0), (.21, 0), (.21, .38), (.16, .44), (-.16, .44), (-.21, .38)]       # an end plate, the seat of its bearing below
    with k.moves("jib", P, -Z, motion.swing(30, 4), bearing=.13), k.place(P):
        k.lathe([(0, 1.72), (.100, 1.72), (.100, 2.602), (0, 2.602)], "paint", n=20, cap=False); k.gear((0, 0, 1.70), Z, r1, .040, n1, hub=.126, turned=math.radians(way_out)); k.lathe([(0, 2.594), (.126, 2.594), (.126, 2.636), (.075, 2.672), (0, 2.676)], "cast_iron", n=18, cap=False)
        k.beam((.095, 0, 2.52), (1.60, 0, 2.52), .15, "I", "paint", wide=.11, edge=0); k.box((.026, .17, .24), "paint", at=(.110, 0, 2.40), bevel=0); k.box((.020, .13, .20), "paint", at=(1.600, 0, 2.42), bevel=0); [nut((.121, s * .070, z), X, .015) for s in (-1, 1) for z in (2.425, 2.615)]
        strut((.105, 0, 1.81), (.88, 0, 2.440), .045, .036, .011, "paint"); k.box((.034, .13, .17), "cast_iron", at=(.112, 0, 1.727), bevel=.008); k.box((.23, .10, .014), "cast_iron", at=(.88, 0, 2.433), bevel=0)
        # trolley and electric hoist: between two cheeks the wheel for the chain, on their left an arm with motor and switch, on their right gears in a case with a bolted cover; a cross-piece with two cords turns the switch. A pipe along the beam, then a slack cable bring its wires
        for s in (-1, 1):
            k.box((.22, .012, .15), "cast_iron", at=(R, s * .074, 2.375), bevel=0)
            for e in (-1, 1): k.rod((R + e * .065, s * .012, 2.493), (R + e * .065, s * .070, 2.493), .034, "steel", n=8, bevel=0); nut((R + e * .065, s * .079, 2.493), Y * s, .014)
        h = 2.262; k.rod((R, -.085, 2.405), (R, .085, 2.405), .014, "steel", n=8, bevel=0); k.box((.080, .050, .098), "cast_iron", at=(R, 0, h + .075), bevel=.008)
        with k.face((R, 0, h), X):                                                           # x to the back, y up, z along the beam
            for a, b, w, low in ((-.045, -.026, .062, .114), (.026, .045, .050, .085)): k.extrude([(-w, -low), (w, -low), (.078, -.055), (.078, .055), (.050, .085), (-.050, .085), (-.078, .055), (-.078, -.055)], (0, 0, a), (0, 0, b), "cast_iron", up=Y, edge=.004)
            k.box((.100, .026, .080), "cast_iron", at=(0, .071, -.040), bevel=0); [k.rod((x, y, -.040), (x, y, .040), .009, "steel", n=8, bevel=0) for x, y in ((-.056, .040), (-.050, -.062))]
            W = Vector((.033, -.024, 0)); k.lathe([(0, -.022), (.043, -.022), (.043, -.013), (.030, -.004), (.030, .004), (.043, .013), (.043, .022), (0, .022)], "steel", at=W, n=16, cap=False)          # the chain runs over it: its foot hangs right under the trolley
            def case(grow): q = [(c + (r + grow) * math.cos(i * tau / 16), d + (r + grow) * math.sin(i * tau / 16)) for c, d, r in ((W.x, W.y, .056), (-.020, .008, .040)) for i in range(16)]; return [q[i] for i in convex_hull_2d([Vector(p) for p in q])]
            for grow, a, b, mat in ((0, .043, .090, "paint"), (.012, .084, .097, "paint"), (.012, .097, .107, "cast_iron")): k.extrude(case(grow), (0, 0, a), (0, 0, b), mat, up=Y, edge=.002, heat=.15)
            k.lathe([(0, .106), (.030, .106), (.027, .120), (0, .122)], "cast_iron", at=W, n=12, cap=False); k.lathe([(0, .106), (.017, .106), (.015, .115), (0, .116)], "cast_iron", at=(-.020, .008, 0), n=10, cap=False)
            [nut(W + way(math.radians(a)) * .058 + Z * .107, Z, .008) for a in (-130, -80, -30, 20, 70)]; [nut(Vector((-.020, .008, 0)) + way(math.radians(a)) * .042 + Z * .107, Z, .008) for a in (120, 200)]
        k.extrude([(R - .385, -.034), (R - .250, -.034), (R - .212, -.064), (R - .040, -.064), (R - .040, .064), (R - .212, .064), (R - .250, .034), (R - .385, .034)], (0, 0, h - .092), (0, 0, h - .078), "cast_iron", up=Y, edge=.002); k.extrude([(R - .042, h - .112), (R - .042, h - .088), (R - .360, h - .088), (R - .360, h - .098)][::-1], (0, .007, 0), (0, -.007, 0), "cast_iron", up=Z, edge=0)
        k.motor((R - .150, 0, h), X, .070, .190, .020, .078)
        x = R - .345; turned([(0, -.044), (.046, -.044), (.046, .038), (.040, .044), (.016, .044), (.016, .050), (0, .050)], (x, 0, h), -Y, "cast_iron", 14); k.bar((x - .080, -.053, h), (x + .080, -.053, h), .028, .010, "steel", up=Y, edge=0); k.box((.044, .056, .044), "cast_iron", at=(x, 0, h - .080), bevel=0); k.pipe([(R - .174, 0, h + .076), (x, 0, h + .076), (x, 0, h + .038)], .008, "steel", n=6, bend=.025)
        for s, z in ((-1, 1.50), (1, 1.43)): k.rod((x + s * .067, -.055, z + .08), (x + s * .067, -.055, h + .004), .005, "rope", n=6, bevel=0); k.lathe([(0, 0), (.015, .004), (.018, .028), (.013, .070), (.008, .086), (0, .088)], "timber", at=(x + s * .067, -.055, z), n=8, cap=False)
        k.rod((.11, -.020, 2.472), (R - .23, -.020, 2.472), .011, "steel", n=6, bevel=0); k.box((.060, .044, .054), "cast_iron", at=(R - .225, -.032, 2.458), bevel=0)
        k.pipe([(R - .225, -.045, 2.465), (R - .225, -.052, 2.430), (R - .214, -.064, 2.398), (R - .190, -.060, 2.382), (R - .165, -.035, 2.377), (R - .150, -.008, 2.350)], .008, "dark", n=6, bend=0)
        # its chain, hook and ring; the clamp: a jaw behind the plate, a cam with its lever before it; the plate it brings
        chain((R, 0, 2.2556), 5); k.box((.070, .044, .020), "cast_iron", at=(R, 0, h - .102), bevel=0); k.rod((R, 0, 1.932), (R, 0, 1.988), .031, "cast_iron", n=12, bevel=.006)
        k.pipe([(R, 0, 1.945), (R, 0, 1.915)] + [(R + .036 * math.cos(math.radians(a)), 0, 1.86 + .036 * math.sin(math.radians(a))) for a in range(96, 408, 26)], .013, "steel", n=6, bend=0)
        turned([(.040 + .009 * math.cos(i * tau / 6), .009 * math.sin(i * tau / 6)) for i in range(6)], (R, 0, 1.804), X, "steel", 10, closed=True); k.box((.046, .018, .054), "cast_iron", at=(R, 0, 1.738), bevel=0)
        along = lambda outline, x0, x1, mat, edge=0: k.extrude(outline, (R + x0, 0, 0), (R + x1, 0, 0), mat, up=Z, edge=edge)
        along([(.0095, 1.632), (.030, 1.632), (.042, 1.646), (.042, 1.724), (.026, 1.744), (-.044, 1.744), (-.060, 1.730), (-.060, 1.715), (.0095, 1.715)], -.045, .045, "cast_iron", .003)
        for s in (-1, 1): along([(-.064, 1.700), (-.056, 1.655), (-.038, 1.642), (-.020, 1.650), (-.0115, 1.690), (-.0115, 1.722), (-.057, 1.722)], s * .035 - .005, s * .035 + .005, "cast_iron")
        along([(-.036 + r * math.cos(math.radians(a)), 1.672 + r * math.sin(math.radians(a))) for a, r in ((-90, .021), (-60, .024), (-30, .0262), (0, .0265), (30, .025), (60, .022), (110, .018), (180, .016), (230, .018))], -.028, .028, "steel")
        k.rod((R - .062, -.036, 1.672), (R + .046, -.036, 1.672), .009, "steel", n=8, bevel=0); nut((R + .040, -.036, 1.672), X, .013); k.rod((R - .054, -.030, 1.667), (R - .054, -.125, 1.752), .008, "steel", n=6, bevel=0); k.lathe([(0, -.018), (.013, -.012), (.017, 0), (.013, .012), (0, .018)], "timber", at=(R - .054, -.125, 1.752), n=8, cap=False)
        k.casting(wall, (R, .0088, 1.27), (R, -.0088, 1.27), "steel", up=Z, flange=.016, web=.5, edge=.002); k.extrude([(x * 1.27, z * 1.27) for x, z in wall[1:8]] + wall[7:0:-1], (R, .017, 1.27), (R, -.017, 1.27), "steel", up=Z, edge=.002); [turned([(0, 0), (.013, 0)], (R + x, s * .0050, 1.27 + z), Y * s, "dark", 8) for x in (-.165, .165) for z in (.06, .33) for s in (-1, 1)]
    # 4. turntable: eight planed segments, slots between them; under it the worm wheel on a cast foot
    k.lathe([(0, zb - .002), (.36, zb - .002), (.36, .178), (.35, .186), (.25, .20), (.215, .25), (.215, .30), (.27, .35), (.34, .358), (.34, .378), (0, .378)], "paint", at=(T.x, T.y, 0), n=18, cap=False)
    for i in range(4): nut(Vector((T.x, T.y, .185)) + way((i + .5) * tau / 4) * .310, Z, .018)
    with k.moves("table", T, Z, motion.turn(4), bearing=.21), k.place(T):
        for i in range(8):
            a, b = (i + .5) * tau / 8, (i + 1.5) * tau / 8; s = .012; p = [way(a) * r + way(a + tau / 4) * s for r in (.095, .464)] + [way(a + (b - a) * j / 4) * .464 for j in (1, 2, 3)] + [way(b) * r - way(b + tau / 4) * s for r in (.464, .095)]
            k.extrude([(q.x, q.y) for q in p], (0, 0, -.030), (0, 0, 0), "steel", edge=0)
        k.lathe([(0, -.002), (.086, -.002), (.090, -.006), (.090, -.030), (0, -.030)], "cast_iron", n=12, cap=False)
        k.lathe([(.500, -.058), (.500, -.010), (.490, -.002), (.463, -.003)], "trim", n=36, cap=False, back=False); k.lathe([(0, -.026), (.468, -.026), (.468, -.056), (.30, -.066), (.20, -.101), (0, -.101)], "cast_iron", n=18, cap=False)
        teeth, q = 36, math.pi * .43 / 36; k.extrude([((.43 + u) * math.cos(i * tau / teeth + e), (.43 + u) * math.sin(i * tau / teeth + e)) for i in range(teeth) for u, e in ((q * .55, -tau / teeth * .15), (q * .55, tau / teeth * .15), (-q * .62, tau / teeth * .5))], (0, 0, -.150), (0, 0, -.100), "cast_iron", up=Y, edge=0)
        k.lathe([(0, -.154), (.20, -.154), (.20, -.148), (0, -.148)], "cast_iron", n=8, cap=False)
        # a dynamo in the making, on two parallels: base plate, two end plates bolted to it, four rods that tie them together, the bearings under their caps
        z0, za, xm = .056, .484, -.045                                                       # foot of the plates, height of the shaft, middle of armature and pole
        for y in (-.17, .17): k.box((.44, .045, .04), "steel", at=(-.02, y, 0), bevel=0)
        k.box((.42, .46, .018), "steel", at=(-.035, 0, .039), bevel=.004)
        for x, s in ((-.19, -1), (.13, 1)):
            k.casting([(-y, .44 - z) for y, z in wall], (x - .009, 0, z0), (x + .009, 0, z0), "steel", up=Z, edge=.003); k.beam((x + s * .031, s * .17, .078), (x + s * .031, -s * .17, .078), .045, "L", "steel", edge=0); [nut((x + s * .015, y, .085), X * s, .014) for y in (-.05, .05)]
            turned([(0, -.030), (.044, -.030), (.0835, -.016), (.0835, .016), (.044, .030), (0, .030)], (x, 0, za), X, "cast_iron", 16); turned([(0, -.036), (.032, -.036), (.032, .036), (0, .036)], (x, 0, za), X, "brass", 10)
            k.extrude([(-.137, .0125), (.137, .0125), (.137, .029), (.094, .029), (.082, .054), (.050, .084), (0, .097), (-.050, .084), (-.082, .054), (-.094, .029), (-.137, .029)], (x - .013, 0, za), (x + .013, 0, za), "cast_iron", up=Z, edge=0); [nut((x, y, za + .028), Z, .013) for y in (-.116, .116)]
            k.lathe([(0, .09), (.007, .09), (.007, .110), (.020, .116), (.020, .138), (0, .148)], "brass", at=(x, 0, za), n=10, cap=False)
        for y in (-.165, .165):
            for z in (.11, .38): k.rod((-.242, y, z0 + z), (.182, y, z0 + z), .015, "steel", n=10, bevel=0); [nut((x, y, z0 + z), X * s, .021) for x, s in ((-.199, -1), (.139, 1))]
        # its lower pole with two coils from the bench, the armature with a coil at each end, commutator and brushes, the pulley
        k.box((.17, .26, .042), "cast_iron", at=(xm, 0, z0), bevel=.008); k.lathe([(0, 0)] + turns((.111, 0), (.111, .064), 4, (.007, 0)) + turns((.111, .064), (.111, .128), 4, (.007, 0))[1:] + [(0, .128)], "copper", at=(xm, 0, z0 + .041), n=12, cap=False)
        for i in range(4): k.lathe([(.100, -.002), (.1215, -.002), (.1215, .131), (.100, .131)], "rope", at=(xm, 0, z0 + .041), n=1, a0=(i + .5) * tau / 4 - .07, a1=(i + .5) * tau / 4 + .07, closed=True)
        k.rod((xm, 0, z0 + .16), (xm, 0, z0 + .205), .058, "cast_iron", n=14, bevel=0); arc = [(.120 * math.cos(math.radians(a)), .428 + .120 * math.sin(math.radians(a))) for a in (-32, -52, -72, -90, -108, -128, -148)]
        k.extrude([(-.062, .196), (.062, .196), (.104, .258), (.126, .345)] + arc + [(-.126, .345), (-.104, .258)], (xm - .058, 0, z0), (xm + .058, 0, z0), "cast_iron", up=Z, edge=0)
        k.rod((-.318, 0, za), (.205, 0, za), .023, "steel", n=10, bevel=.004); s = tau / 14; k.extrude([(q * math.cos(i * s + u), q * math.sin(i * s + u)) for i in range(14) for q, u in ((.103, -s * .37), (.115, -s * .35), (.115, s * .35), (.103, s * .37))], (xm - .060, 0, za), (xm + .060, 0, za), "cast_iron", up=Z, edge=0)
        turned([(0, -.106), (.062, -.106)] + turns((.099, -.104), (.099, -.061), 3, (.007, 0)) + [(.109, -.059), (.109, .059)] + turns((.099, .061), (.099, .104), 3, (.007, 0)) + [(.062, .106), (0, .106)], (xm, 0, za), X, "copper", 12)
        turned([(0, .105), (.052, .105), (.052, .142), (0, .142)], (xm, 0, za), X, "copper", 14, smooth=False); turned([(0, -.026), (.062, -.026), (.067, 0), (.062, .026), (0, .026)], (-.272, 0, za), X, "trim", 18)
        for s in (-1, 1): k.box((.024, .034, .028), "brass", at=(.080, s * .068, za - .014), bevel=0); k.rod((.080, s * .077, za), (.120, s * .077, za), .008, "steel", n=6, bevel=0)
        # what holds it: an angle plate with two jack screws behind it, two strap clamps in front
        k.box((.15, .32, .026), "cast_iron", at=(.285, 0, -.001), bevel=0); [nut((.300, y, .024), Z, .018) for y in (-.124, .124)]; k.box((.026, .28, .27), "cast_iron", at=(.235, 0, .02), bevel=0); [k.rod((.137, y, .23), (.235, y, .23), .014, "steel", n=8, bevel=0) for y in (-.07, .07)]
        for y in (-.07, .07): k.extrude([(0, 0), (.10, 0), (.10, .02), (.012, .22), (0, .22)], (.246, y + .009, .024), (.246, y - .009, .024), "cast_iron", up=Z, edge=0)
        for y in (-.111, .111): k.bar((-.375, y, .0715), (-.218, y, .0715), .040, .016, "cast_iron", up=Z); k.box((.03, .036, .066), "cast_iron", at=(-.355, y, -.001), bevel=0); k.rod((-.288, y, -.01), (-.288, y, .104), .010, "steel", n=8, bevel=0); nut((-.288, y, .079), Z, .019)
    # 5. what turns it: a worm between two bearings on a cast bed, a motor
    xw, zw = T.x - .4841, T.z - .125
    k.casting([(-.48, 0), (.48, 0), (.48, .105), (.455, .13), (0, .13), (-.03, .08), (-.32, .08), (-.35, .13), (-.455, .13), (-.48, .105)], (xw - .09, 1.38, zb - .001), (xw + .09, 1.38, zb - .001), "paint", up=Z, flange=.02)
    for y in (.965, 1.435): k.bearing((xw, y, zw), Y, .018, .126)
    k.motor((xw, 1.70, zw), -Y, .10, .26, .05, .126); k.pipe([(xw, 1.70, .525), (xw, 1.70, .555), (xw, 1.72, .575), (xw, 1.865, .575), (xw, 1.885, .555), (xw, 1.885, zb - .01)], .012, "steel", n=8, bend=0); k.rod((xw, 1.885, zb - .002), (xw, 1.885, zb + .016), .024, "cast_iron", n=8, bevel=0)
    with k.moves("worm", (xw, T.y, zw), Y, motion.turn(144), mates=("table",)):
        k.screw((xw, 1.075, zw), (xw, 1.325, zw), .045, .075, n=11); k.rod((xw, .925, zw), (xw, 1.50, zw), .018, "steel", n=10, bevel=0); turned([(0, -.025), (.042, -.025), (.042, .025), (0, .025)], (xw, 1.50, zw), Y, "cast_iron", 14)
    # 6. racks: plates on edge between pins, rods on arms
    for x in (1.215, 1.785):
        for y in (2.16, 2.58): k.beam((x, y, zb - .001), (x, y, .74), .045, "L", "paint", up=Y, edge=0)
        k.bar((x, 2.14, .72), (x, 2.60, .72), .04, .012, "paint", up=X, edge=0)
    for y in (2.16, 2.58): k.beam((1.20, y, .34), (1.80, y, .34), .04, "O", "paint", edge=0); [k.box((.016, .016, .35), "steel", at=(1.5 + (i - 2) * .092, y, .35), bevel=0) for i in range(5)]
    for i in range(6):                                                                      # each the shape of those on the crane and in the dynamo, its seat down; that shows only on the outer two
        with k.place((1.5 + (i - 2.5) * .092, 2.37 + rnd(-.02, .02), .357), rot=rot(rnd(-4.5, -3), "Y")):
            k.extrude(wall if i in (0, 5) else wall[:1] + wall[8:], (-.007, 0, 0), (.007, 0, 0), "steel", up=Z, edge=0); [turned([(0, 0), (.013, 0)], (s * .0075, y, z), X * s, "dark", 8) for s in {0: (-1,), 5: (1,)}.get(i, ()) for y in (-.165, .165) for z in (.06, .33)]
    for y in (2.26, 2.70):
        k.box((.50, .09, .03), "cast_iron", at=(.57, y, zb - .001), bevel=.006); [nut((x, y, zb + .027), Z, .017) for x in (.37, .77)]; k.beam((.57, y, zb + .02), (.57, y, 1.26), .06, "O", "paint", edge=0)
        for z in (.46, .78, 1.10): k.bar((.20, y, z), (.94, y, z), .045, .024, "paint", up=Z, edge=0); [k.box((.014, .045, .065), "paint", at=(x, y, z), bevel=0) for x in (.206, .934)]
    k.bar((.57, 2.26, .24), (.57, 2.70, .72), .035, .010, "paint", up=X, edge=0)
    for z, x0, n, r, mat in ((.46, .25, 4, .027, "steel"), (.46, .64, 4, .023, "steel"), (.78, .25, 4, .019, "steel"), (.78, .64, 4, .021, "steel"), (1.10, .25, 4, .014, "copper"), (1.10, .64, 4, .017, "steel")):
        for i in range(n):                                                                  # round bars, as they were laid down: no two gaps alike, not quite straight; those in the middle on the right have six sides, for nuts
            m = 6 if r == .021 else 12; x = x0 + i * (2 * r + .008); e, own = rnd(-.03, .03), k.dice("bar", x0, z, i).uniform; h = z + .010 + r * (.866 if m == 6 else 1); k.rod((x + own(-.004, .004), 2.10 + e + own(-.03, .03), h), (x + own(-.004, .004), 2.87 + e, h), r, mat, n=m, bevel=0)
    # 7. wire spool: it rolls in over the port's rollers until its spindle climbs into two open bearings on their cheeks; there it hangs free and turns
    for s in (-1, 1):
        x = D.x + s * .360; k.casting([(-.065, 0), (.065, 0), (.065, .060), (.042, .085), (.050, .247), (.022, .262), (0, .2555), (-.014, .261), (-.020, .277), (-.022, .318), (-.050, .305), (-.042, .085), (-.065, .060)], (x - .013, D.y, .487), (x + .013, D.y, .487), "cast_iron", up=Z, edge=.004); [nut((x + s * .012, D.y + y, .518), X * s, .013) for y in (-.045, .045)]
    with k.moves("drum", D, X, motion.turn(59)):
        for s in (-1, 1): turned([(0, .122), (.250, .122), (.250, .146), (.240, .154), (0, .154)], D, X * s, "timber", 20); turned([(0, .152), (.065, .152), (.060, .166), (0, .166)], D, X * s, "cast_iron", 12); [turned([(0, .1565), (.022, .1565)], D + Matrix.Rotation(i * tau / 3, 3, "X") @ Vector((0, .15, 0)), X * s, "dark", 8) for i in range(3)]
        turned([(0, -.124)] + turns((.178, -.124), (.178, .124), 14, (.008, 0)) + [(0, .124)], D, X, "copper", 12)
        k.rod(D - X * .392, D + X * .392, .016, "steel", n=10, bevel=0)
    # 8. bench: steel top on cast legs, finished coils on the shelf under it
    k.box((.64, 1.70, .04), "steel", at=(2.62, 1.07, .86), bevel=.006); [k.box((.60, .022, .097), "paint", at=(2.62, y, .765), bevel=b) for y, b in ((.25, .006), (1.89, 0))]; [k.box((.022, 1.62, .097), "paint", at=(x, 1.07, .765), bevel=0) for x in (2.335, 2.905)]
    arch, side = [(0, .12), (.09, .09), (.15, 0)], [(.27, 0), (.27, .035), (.205, .14), (.175, .32), (.205, .50), (.27, .575), (.27, .625)]; leg = arch + side + [(-x, z) for x, z in reversed(arch[1:] + side)]
    for y, f in ((.33, .022), (1.80, 0)): k.casting(leg, (2.62, y + .025, zb - .001), (2.62, y - .025, zb - .001), "paint", up=Z, flange=f, edge=.008)
    k.box((.40, 1.47, .014), "steel", at=(2.62, 1.065, .40), bevel=0)
    for x, y, z, a in ((2.56, .66, 0, 200), (2.57, .67, .066, 90)):
        with k.place((x, y, .413 + z), a):
            k.lathe([(.058, 0)] + turns((.113, 0), (.113, .062), 4, (.007, 0)) + turns((.113, .062), (.058, .062), 2, (0, .006))[1:], "copper", n=12, closed=True); [k.lathe([(.054, -.002), (.1235, -.002), (.1235, .071), (.054, .071)], "rope", n=1, a0=i * tau / 3 - .11, a1=i * tau / 3 + .11, closed=True) for i in range(3)]
            for line in ([(.100, .045, .031), (.092, .095, .033), (.098, .130, .040)], [(.040, .062, .058), (.050, .085, .074), (.072, .118, .078), (.078, .140, .070)]): k.pipe(line, wire, "copper", n=5, bend=0)
    # 9. coil winder: headstock, spindle with the former, its motor behind it, a counter and the lever that stops it
    k.casting([(-.285, 0), (.285, 0), (.285, .03), (.262, .045), (-.262, .045), (-.285, .03)], (2.645, .585, .899), (2.645, .415, .899), "paint", up=Z, edge=.006)
    for x in (2.625, 2.865): k.bearing((x, C.y, C.z), X, .018, C.z - .943)
    with k.moves("coil", C, X, motion.turn(75)):
        k.rod((2.36, C.y, C.z), (2.905, C.y, C.z), .017, "steel", n=10, bevel=.004); k.pulley((2.745, C.y, C.z), X, .095, .05)
        with k.face(C, -X):
            k.lathe([(0, -.080), (.168, -.080), (.168, -.062), (0, -.062)], "trim", n=24, cap=False); k.lathe([(0, .050), (.056, .050), (.056, .072), (0, .072)], "timber", n=14, cap=False)
            k.lathe([(0, -.062)] + turns((.140, -.062), (.140, .060), 8, (.007, 0)) + turns((.140, .060), (.054, .060), 5, (0, .006))[1:] + [(0, .060)], "copper", n=18, cap=False)
            for i in range(4): o = way(i * tau / 4 + .4); k.box((.034, .165, .012), "trim", at=o * .084 + Z * .0655, rot=Matrix((o.cross(Z) * -1, o, Z)).transposed(), bevel=0, taper=(.65, 1))
            k.bolt((0, 0, .074), Z, .026, "brass")
    k.motor((2.58, .98, 1.0), X, .08, .22, .05, .101); k.pipe([(2.58, 1.005, 1.10), (2.58, 1.10, 1.10), (2.58, 1.12, 1.08), (2.58, 1.12, zb - .01)], .012, "steel", n=8, bend=0); [k.rod((2.58, 1.12, z), (2.58, 1.12, z + .018), .024, "cast_iron", n=8, bevel=0) for z in (.898, .412, zb - .002)]
    with k.moves("winder_pulley", (2.745, .98, 1.0), X, motion.turn(158)): turned([(0, -.025), (.042, -.025), (.045, 0), (.042, .025), (0, .025)], (2.745, .98, 1.0), X, "trim", 18); [turned([(0, 0), (.009, 0)], (2.7708, .98 + .027 * math.cos(a), 1.0 + .027 * math.sin(a)), X, "dark", 8) for a in (0, tau / 3, 2 * tau / 3)]
    k.belt_drive((2.745, C.y, C.z), .096, (2.745, .98, 1.0), .046, X, .040, turns=75)
    k.box((.040, .056, .17), "cast_iron", at=(2.917, .50, .940), bevel=.005); k.extrude([(-.042, 0), (.036, 0), (.036, .074), (.004, .074), (-.042, .028)], (2.893, .50, 1.098), (2.941, .50, 1.098), "brass", up=Z)      # the spindle ends in the counter
    with k.face((2.917, .481, 1.149), (0, -1, 1)): k.box((.036, .028, .003), "porcelain", at=(0, 0, -.001), bevel=0); [k.box((.003, .028, .003), "dark", at=(x, 0, 0), bevel=0) for x in (-.009, 0, .009)]
    x = 2.551; k.box((.066, .056, .014), "cast_iron", at=(x, .318, .899), bevel=0); [k.box((.012, .034, .050), "cast_iron", at=(x + s * .018, .318, .910), bevel=0) for s in (-1, 1)]; k.rod((x - .030, .318, .940), (x + .030, .318, .940), .007, "steel", n=6, bevel=0); k.lever((x, .318, .940), (x, .262, 1.19), .011)
    k.extrude([(-.018, 1.010), (.0485, 1.020), (.0255, 1.060), (-.027, 1.068)], (x - .013, .318, 0), (x + .013, .318, 0), "timber", up=Z, edge=0)                                    # its shoe stops the former
    # 10. the wire's way: from the drum under the tool board, between straightening rollers, over a guide roller, onto the coil
    k.rope([D + Vector((0, math.sin(a), math.cos(a))) * r for a, r in ((1.3, .172), (.9, .180), (.5, .188), (.1, .193))] + [(2.48, 1.715, .991), (2.48, 1.605, 1.001), (2.48, .80, 1.277)] + [C + Vector((0, -math.sin(a), math.cos(a))) * r for a, r in ((0, .153), (.4, .150), (.8, .142), (1.2, .134))], wire, "copper")
    k.box((.080, .20, .018), "cast_iron", at=(2.525, 1.66, .899), bevel=0); k.casting([(-.085, 0), (.085, 0), (.085, .105), (.050, .160), (-.050, .160), (-.085, .105)], (2.504, 1.66, .915), (2.526, 1.66, .915), "cast_iron", up=Z, edge=.006); [k.rod((2.462, y, z), (2.506, y, z), .021, "brass", n=12, bevel=0) for y, z in ((1.715, .963), (1.605, .972), (1.66, 1.022))]
    k.box((.28, .056, .014), "cast_iron", at=(2.50, .80, .899), bevel=0); [nut((x, .80, .912), Z, .014) for x in (2.455, 2.545)]
    for x in (2.40, 2.60): k.rod((x, .80, .910), (x, .80, .938), .021, "cast_iron", n=8, bevel=0); k.rod((x, .80, .93), (x, .80, 1.29), .012, "steel", n=8, bevel=0)
    k.rod((2.39, .80, 1.24), (2.61, .80, 1.24), .010, "steel", n=8, bevel=0); turned([(0, -.015), (.038, -.015), (.029, 0), (.038, .015), (0, .015)], (2.48, .80, 1.24), X, "brass", 16)
    # 11. vice: fixed jaw and slide, moving jaw, screw with its bar; a bracket in it
    with k.place((2.755, 1.38, .899)):
        k.lathe([(0, 0), (.095, 0), (.095, .014), (.070, .024), (.060, .046), (0, .046)], "cast_iron", n=16, cap=False)
        k.casting([(-.150, .058), (-.130, .042), (.014, .042), (.014, .180), (-.028, .180), (-.046, .138), (-.122, .130), (-.150, .112)], (0, .060, 0), (0, -.060, 0), "cast_iron", up=Z, edge=.007); k.casting([(.056, .042), (.124, .042), (.142, .070), (.130, .112), (.098, .180), (.056, .180)], (0, .060, 0), (0, -.060, 0), "cast_iron", up=Z, edge=.007)
        k.box((.11, .066, .044), "steel", at=(.03, 0, .056), bevel=0); [k.box((.010, .130, .042), "steel", at=(x, 0, .1405), bevel=0) for x in (.018, .052)]; k.box((.0245, .07, .17), "steel", at=(.035, .008, .108), bevel=.004)
        k.rod((.12, 0, .082), (.206, 0, .082), .020, "steel", n=10, bevel=.004); k.rod((.188, -.065, -.020), (.188, .065, .184), .009, "steel", n=8, bevel=0)
    # 12. tool board: spanners, hammer, saw, calipers, files; an enamelled lamp on an arm lights winder and table
    for x in (2.35, 2.89): k.bar((x, 1.905, .89), (x, 1.905, 1.74), .04, .016, "paint", up=Y); k.box((.105, .044, .010), "paint", at=(x, 1.905, .892), bevel=0); [nut((x + e * .037, 1.905, .902), Z, .010) for e in (-1, 1)]
    k.box((.60, .022, .60), "timber", at=(2.62, 1.885, 1.12), bevel=.005); [k.box((.50, .016, .07), "timber", at=(2.62, 1.902, z), bevel=0) for z in (1.19, 1.58)]
    with k.face((2.62, 1.874, 1.42), -Y):
        for x, y, L, s in ((-.235, .230, .275, .034), (-.155, .226, .235, .029), (-.085, .222, .195, .024)):
            head = lambda r, c: [(.71 * r, c - .71 * r), (r, c), (.80 * r, c + .60 * r), (.42 * r, c + .90 * r), (.42 * r, c + .05 * r)]; up, dn = head(s, y), [(a, 2 * (y - L) - b) for a, b in head(s * .85, y - L)]
            k.extrude([(.30 * s, y - L + s)] + up + [(-a, b) for a, b in reversed(up)] + [(-.30 * s, y - L + s)] + [(-a, b) for a, b in dn] + list(reversed(dn)), (x, 0, -.002), (x, 0, .010), "steel", up=Y, edge=0)
        k.box((.20, .022, .026), "timber", at=(-.16, .186, -.002), bevel=0); k.box((.024, .29, .020), "timber", at=(.03, .10, -.002), bevel=0); k.box((.115, .036, .036), "steel", at=(.03, .235, -.002), bevel=.006)
        k.pipe([(-.03, -.215, .010), (-.03, -.135, .010), (.20, -.135, .010), (.20, -.215, .010)], .007, "steel", n=6, bend=0); k.box((.25, .016, .008), "steel", at=(.085, -.215, .004), bevel=0); k.box((.030, .100, .024), "timber", at=(.225, -.20, -.002), bevel=0); [k.rod((x, y, -.002), (x, y, .042), .006, "steel", n=6, bevel=0) for x, y in ((-.002, .2115), (.062, .2115), (.02, -.1475), (.15, -.1475))]
        for s in (-1, 1): k.pipe([(.18, .23, .008), (.18 + s * .055, .16, .008), (.18 + s * .062, .09, .008), (.18 + s * .035, .025, .008), (.18 + s * .006, .005, .008)], .007, "steel", n=6, bend=0)
        k.bolt((.18, .23, .008), Z, .014, "brass"); k.box((.20, .022, .030), "timber", at=(-.17, -.170, -.002), bevel=0)
        for i in range(3): x = -.235 + i * .062; k.box((.018, .11, .010), "steel", at=(x, -.232, .010), bevel=0); k.rod((x, -.178, .015), (x, -.095, .015), .012, "timber", n=8, bevel=0)
    x, y, z = 2.319, 1.06, 1.70; k.pipe([(x, 1.905, .89), (x, 1.905, 1.83), (x, 1.875, 1.86), (x, y + .03, 1.86), (x, y, 1.83), (x, y, z + .13)], .012, "steel", n=8, bend=0); k.rod((x, 1.905, 1.60), (x, 1.62, 1.86), .008, "steel", n=6, bevel=0); k.rod((x, 1.905, .898), (x, 1.905, .914), .018, "cast_iron", n=8, bevel=0)
    k.lathe([(0, .135), (.028, .135), (.036, .095), (.142, .022), (.146, 0), (0, 0)], "trim", at=(x, y, z), n=18, cap=False); k.lathe([(0, .002), (.120, .002), (.088, -.026), (0, -.040)], "lamp", at=(x, y, z), n=14, cap=False)
    # 13. switch on the pillar, a duckboard where the fitter stands, nameplate, what the game needs to know
    a = Vector((-.6, -.8, 0)); k.pipe([P + a * .108 + Z * 1.08, P + a * .121 + Z * .185], .012, "steel", n=8, bend=0); [k.box((.052, .034, .022), "cast_iron", at=P + a * (.121 - .0145 * z) + Z * z, bevel=0, rot=Matrix((a.cross(Z), a, Z)).transposed()) for z in (.42, .86)]; k.box((.10, .10, .52), "cast_iron", at=P + a * .06 + Z * 1.07, bevel=.008, rot=Matrix((a.cross(Z), a, Z)).transposed()); k.nameplate(P + a * .108 + Z * 1.525, a, wide=.20)
    k.switch_post(P + a * .105 + Z * 1.25, a, post=False, wire=False, moves="main_switch", needle="load_needle")
    for x in (.34, .74): k.box((.07, 1.06, .024), "timber", at=(x, .87, zb - .001), bevel=0)
    for i in range(7): k.box((.62, .125, .022), "timber", at=(.54, .39 + i * .16, zb + .022), bevel=0)
    k.hand("bench", (2.97, 1.38, 1.0), "+x"); k.hand("switch", (.03, 1.55, 1.25), "-x"); k.hand("winder", (2.551, .262, 1.18))
    k.collide((0, 0, 0), (3, 3, 1.9)); k.collide((.10, .80, 1.9), (2.0, 2.75, 2.9))
    return k
