"""Not a machine: the parts of kit/heavy.py, so that one picture shows what there is and the check tries them all."""
CELLS, FAMILY = (9, 6, 5), "move"
import math
from kit import motion

def build(k):
    k.box((9, 6, .03), "concrete", at=(4.5, 3, 0), bevel=0)
    with k.place((0, 0, .03)):
        k.chute((1, 1.2, 1.0), (1, .4, .45), .4, .14, end=.3); [k.beam((x, y, 0), (x, y, z), .05, "L", "paint", edge=0) for x in (.815, 1.185) for y, z in ((1.15, .97), (.5, .52))]
        k.rollers((2, 2.0, .5), (2, .2, .5), .6, drive=True)
        k.flue((3.6, .7, .3), .10, 1.8); k.box((.5, .5, .31), "cast_iron", at=(3.6, .7, 0))
        k.rod((4.4, .7, .5), (4.95, .7, .5), .06, "copper", n=16, bevel=0); k.valve((5.1, .7, .5), (1, 0, 0), .06); k.valve((5.7, .7, .5), (1, 0, 0), .06, (0, -.5, 1), name="valve"); k.rod((5.25, .7, .5), (5.55, .7, .5), .06, "copper", n=16, bevel=0); [k.beam((x, .7, 0), (x, .7, .46), .05, "O", "paint") for x in (4.6, 5.4)]
        k.switch_post((6.8, .6, 0)); k.box((.4, .2, 1.3), "paint", at=(7.8, .6, 0)); k.glass_gauge((7.8, .5, 1.0), (0, -1, 0)); k.safety_valve((7.75, .6, 1.3))
        # pump and blower
        for x, w, up in ((1.0, .16, 90), (2.6, .30, 90)): m, e = k.snail((x, 2.6, .62), (0, -1, 0), .20 if w < .2 else .32, w, up, round_=w < .2); k.box((.3, .2, .45), "cast_iron", at=(x, 2.6, 0)); k.flange(m, (0, 0, 1), w * .5) if w < .2 else None
        k.flange((1.0, 2.6 - .16 * .675 - .022, .62), (0, -1, 0), .07)
        # mast, wheel, rope, winch
        k.lattice((4.2, 3.0, 0), (4.2, 3.0, 4.4), .7, .5); k.sheave((4.2, 3.0, 4.62), (1, 0, 0), .22); k.box((.6, .1, .16), "paint", at=(4.2, 3.0, 4.38)); k.box((.4, .04, .26), "cast_iron", at=(4.2, 3.14, 4.4)) if 0 else None; [k.bearing((4.2 + s * .15, 3.0, 4.62), (1, 0, 0), .022, .08) for s in (-1, 1)]; k.rod((4.0, 3.0, 4.62), (4.4, 3.0, 4.62), .022, "steel")
        k.winch((5.9, 3.0, .48), (1, 0, 0), name="winch"); k.rope([(4.2, 3.22, 4.62), (4.2, 3.22, .3)])
        # stairs to a floor under a roof
        k.deck((6.9, 4.2), (8.9, 5.8), 1.26); [k.beam((x, y, 0), (x, y, 1.18), .07, "O", "paint") for x in (6.96, 8.84) for y in (4.3, 5.7)]; k.stairs((6.9 - 1.5 + .001, 5.0, 0), (1, 0, 0), 1.26); [k.beam((x, y, 1.26), (x, y, 2.95 + (.549 if y > 5 else 0)), .07, "O", "paint") for x in (6.95, 8.85) for y in (4.3, 5.7)]; k.roof((6.85, 4.05, 3.0), (8.95, 4.05, 3.0), (0, 1.9, .745))
    # a lift that finds its own height, boards from the port, spout to one side, into a bed of stones; a casting with a flange
    k.item_port("+y", 7, "ore", "in", deep=.55, legs=2)
    with k.on("+y", 7.5, into=.55): k.lift(spout=(-.35, 1.0, 1.75), port=0)
    k.hopper((1.85, 4.45, 1.32), (.5, .5), (.9, .9), .40, "steel"); [k.beam((x, y, 0), (x, y, 1.36), .05, "L", "paint") for x in (1.58, 2.12) for y in (4.18, 4.72)]; k.rubble(lambda u, v, h: (1.85 + (u - .5) * (.775 + h), 4.45 + (v - .5) * (.775 + h), 1.58 + h), lambda u, v: .03 + .05 * math.sin(math.pi * u) * math.sin(math.pi * v), (12, 12), (.05, .10), 26)
    k.casting([(-.5, 0), (.5, 0), (.5, .2), (.25, .75), (-.25, .75), (-.5, .2)], (3.0, 5.2, 0), (3.0, 5.06, 0), "paint", up=(0, 0, 1), flange=.06)
    with k.place((0, 0, .03)):
        k.balk((.3, 3.0, .10), (1.9, 3.0, .10), .22, .20); k.balk((.45, 3.4, .13), (.45, 4.2, .13), .20, .26); k.planks((.8, 3.6, 0), (1.8, 3.6, 0), (1.8, 3.7, .8), (.8, 3.7, .8), 4, gap=.03); k.angle((.797, 3.552, 0), (.797, 3.652, .8), (-1, 0, 0), (0, -1, 0), .07)
        k.loft([k.oblong((1.3, 4.4, z), w, d, r) for z, w, d, r in ((0, .9, .6, .05), (.06, .9, .6, .05), (.10, .8, .5, .08), (.40, .4, .3, .10), (.55, .3, .3, .149))], "paint")
    k.box((.8, .6, .10), "firebrick", at=(2.6, 3.3, .03)); k.embers(lambda u, v, h: (2.25 + .7 * u, 3.05 + .5 * v, .13 + h), lambda u, v: .10 * (1 - (2 * u - 1) ** 2) + .02, (7, 5))
    k.collide((0, 0, 0), (9, 6, 1.9)); k.collide((3.7, 2.5, 1.9), (4.7, 3.5, 5)); k.collide((6.8, 4, 1.9), (9, 6, 4)); k.collide((3.4, .5, 1.9), (3.8, .9, 2.5))
