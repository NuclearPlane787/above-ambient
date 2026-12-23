"""Not a machine: the shared parts of kit/shared.py laid out on a floor, to look at. 9 x 7 x 3 m.
Front row, left to right: item port in, item port out, pipe port, wire port, nameplate, lamps, lever, gauge, door, feet. Behind: lift with its spout, motor, belt drive with bearings, flywheel, gears, screw,
spring, chain; at the back: a brick dome, a brick wall with an arch, a riveted drum, a hopper with a heap, a ladder, a deck with a railing, profiles."""
CELLS, FAMILY = (9, 7, 3), "break"
import math
from mathutils import Vector
from kit import motion

def build(k):
    X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)); k.box((9, 7, .004), "concrete", at=(4.5, 3.5, 0), bevel=0)
    k.item_port("-y", 0, "in", "in", deep=.40); k.item_port("-y", 1, "out", "out", deep=.40); k.pipe_port("-y", 2, "pipe", "in", deep=.4)
    k.box((.4, .3, .5), "paint", at=(3.5, .4, 0)); k.wire_port("power", (3.5, .4, .5)); k.nameplate((3.5, .25, .30))
    k.box((1.1, .12, 1.0), "slate", at=(4.6, .5, .3)); [k.beam((x, .5, 0), (x, .5, .32), .08, "O") for x in (4.15, 5.05)]; k.lamp((4.2, .44, 1.1), (0, -1, 0)); k.lamp((4.35, .44, 1.1), (0, -1, 0)); k.gauge((4.65, .40, 1.0), (0, -1, 0), .10); k.lever((4.95, .44, .8), (4.95, .20, .98))
    k.box((.8, .5, .9), "firebrick", at=(6.0, .7, 0)); k.door((6.0, .45, .45), (0, -1, 0), heat=1.0)
    for i, kind in enumerate("IULTO"): x = 6.9 + i * .28; k.foot((x, .4, 0)); k.beam((x, .4, .045), (x, .4, 1.0 + i * .1), .12, kind)
    with k.on("-x", 7 - 2.0, into=.3): k.lift(2.5, spout=(1.0, 2.0))
    k.box((1.0, .5, .3), "paint", at=(2.6, 2.0, 0)); tip = k.motor((2.5, 2.0, .3 + .19), X); m = Vector((3.0, 2.0, .49)); k.rod(tip - X * .02, (3.08, 2.0, .49), .025, "steel"); k.pulley((3.03, 2.0, .49), X, .10)
    k.box((.5, 1.0, .5), "paint", at=(3.55, 3.0, 0)); k.bearing((3.55, 3.0, .61), X); k.rod((2.8, 3.0, .61), (4.1, 3.0, .61), .04, "steel"); k.pulley((3.03, 3.0, .61), X, .28); k.belt_drive((3.03, 3.0, .61), .28, (3.03, 2.0, .49), .10, X, .07)
    with k.moves("flywheel", (3.95, 3.0, .61), (1, 0, 0), motion.turn(120)): k.flywheel((3.95, 3.0, .61), X, .5)
    k.box((.9, .3, .2), "paint", at=(5.0, 2.2, 0)); k.gear((4.8, 2.0, .55), Y, .20, .07); k.gear((5.12, 2.0, .55), Y, .12, .07); k.rod((4.8, 1.9, .55), (4.8, 2.3, .55), .03, "steel"); k.rod((5.12, 1.9, .55), (5.12, 2.3, .55), .03, "steel"); k.box((.6, .06, .5), "paint", at=(4.96, 2.27, .19))
    k.screw((5.7, 2.1, 0), (5.7, 2.1, 1.0), .06, .06); k.spring((6.1, 2.1, .008), (6.1, 2.1, .6), .08); k.rod((6.1, 2.1, 0), (6.1, 2.1, .7), .03, "steel"); k.beam((6.3, 2.2, 1.4), (7.3, 2.2, 1.4), .12); k.beam((6.4, 2.2, 0), (6.4, 2.2, 1.35), .10, "O"); k.beam((7.2, 2.2, 0), (7.2, 2.2, 1.35), .10, "O"); k.chain([(6.8, 2.2, 1.34), (6.8, 2.2, .5)]); k.lump((6.8, 2.2, .44), .22, "steel"); k.link((7.7, 2.1, .07), .07, (7.7, 2.1, .8), .05, Y)
    line = [(.95 * math.cos(a), 1.3 * math.sin(a)) for a in [i * math.radians(80) / 12 for i in range(13)]]; dome = lambda a, z: z < .62 and abs((a + math.pi / 2 + math.pi) % math.tau - math.pi) < .30
    k.brick_round((1.6, 5.4, 0), line, hole=dome, heat=.2); k.lathe([(.6, 0), (.5, .5), (0, .7)], "dark", at=(1.6, 5.4, 0), heat=.9, frost=0); k.arch((1.6, 4.42, 0), (0, -1, 0), .24, .36, heat=.2)
    k.brick_wall((3.0, 5.0, 0), (4.6, 5.0, 0), 1.3, hole=lambda x, z: abs(x - .8) < .24 and z < .8); k.arch((3.8, 4.98, 0), (0, -1, 0), .22, .5)
    k.drum((5.9, 5.4, .75), X, .5, 1.6); [k.box((.12, .8, .35), "paint", at=(x, 5.4, 0)) for x in (5.4, 6.4)]; k.nameplate((5.9, 4.891, .75))
    k.hopper((7.9, 4.0, .6), (.4, .4), (1.0, 1.0), .6); [k.beam((7.9 + a * .22, 4.0 + b * .22, 0), (7.9 + a * .22, 4.0 + b * .22, .64), .06, "L") for a in (-1, 1) for b in (-1, 1)]; k.heap((7.9, 4.0, 1.0), .40, .40, .16, "ore", 40, square=True)
    k.deck((7.2, 5.2), (8.8, 6.8), 1.2); [k.beam((x, y, 0), (x, y, 1.12), .08, "O") for x in (7.26, 8.74) for y in (5.26, 6.74)]; k.railing([(7.24, 6.76, 1.2), (7.24, 5.24, 1.2), (8.76, 5.24, 1.2)]); k.ladder((8.0, 6.80, 0), (0, 1, 0), 2.2, off=.1)
    # every kind of movement: a crank with its rod and piston, a slide, a swinging and a set lever, a load that rises
    c = Vector((8.45, 2.9, .5)); pin = c - Y * .12; end = pin - Y * .5; k.box((.10, .3, .56), "paint", at=(8.62, 2.9, 0))
    with k.moves("crank", c, (1, 0, 0), motion.turn(60)): k.lathe([(0, -.03), (.17, -.03), (.17, .03), (0, .03)], "trim", at=c, rot=X.to_track_quat("Z", "Y").to_matrix(), n=24, cap=False); k.rod(c, c + X * .15, .03, "steel"); k.rod(pin, pin - X * .10, .02, "steel")
    with k.moves("rod", pin - X * .07, (1, 0, 0), motion.crank_rod(.12, .5, 60, (0, -1, 0)), mates=("crank", "piston")): k.link(pin - X * .07, .04, end - X * .07, .03, X, .03)
    with k.moves("piston", end, (0, -1, 0), motion.crank_slide(.12, .5, 60), bearing=.12): k.rod(end + Y * .02, end - Y * .35, .035, "steel"); k.rod(end - X * .10, end, .014, "steel")
    k.lathe([(.036, -.05), (.09, -.05), (.09, .05), (.036, .05)], "cast_iron", at=end - Y * .25, rot=Y.to_track_quat("Z", "Y").to_matrix(), closed=True); k.box((.12, .08, .42), "paint", at=end - Y * .25 - Z * .5)
    with k.moves("slide", (7.5, 3.0, .4), (0, 0, 1), motion.slide(.3, 20)): k.box((.12, .12, .1), "steel", at=(7.5, 3.0, .35))
    k.rod((7.5, 3.0, 0), (7.5, 3.0, .9), .02, "steel"); k.rod((7.1, 3.0, 0), (7.1, 3.0, .5), .02, "steel"); k.rod((6.9, 3.4, 0), (6.9, 3.4, .5), .02, "steel")
    with k.moves("swing", (7.1, 3.0, .5), (0, 1, 0), motion.swing(20, 30)): k.lever((7.1, 3.0, .5), (7.1, 3.0, .9))
    with k.moves("set", (6.9, 3.4, .5), (0, 1, 0), motion.setting(-40, 60)): k.lever((6.9, 3.4, .5), (6.9, 3.4, .9))
    with k.moves("rock", (6.5, 3.3, .5), (0, 0, 1), motion.rock(100, 20)): k.lever((6.5, 3.3, .5), (6.7, 3.3, .5))
    with k.moves("screw", (6.1, 3.3, .1), (0, 0, 1), motion.screw(.3, 400, 20)): k.screw((6.1, 3.3, .1), (6.1, 3.3, .7), .035, .05); k.rod((6.1, 3.3, .65), (6.25, 3.3, .65), .015, "steel")
    k.rod((6.5, 3.3, 0), (6.5, 3.3, .5), .02, "steel"); k.lathe([(.037, 0), (.08, 0), (.08, .12), (.037, .12)], "cast_iron", at=(6.1, 3.3, 0), closed=True); k.rod((6.1, 3.3, 0), (6.1, 3.3, .11), .02, "steel")
    [k.box((.6, .02, .5), "timber", at=(8.4, y, 0), bevel=0) for y in (3.12, 3.40)]
    with k.moves("load", (8.4, 3.26, .4), (0, 0, 1), motion.level(.35)): k.heap((8.4, 3.26, .36), .27, .11, .06, "ore", 20, square=True)
    k.collide((0, 0, 0), (9, 7, 1.8))
