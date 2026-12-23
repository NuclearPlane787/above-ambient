"""Not a machine: known values, to test the way into Unreal. 1 x 1 x 1 m.
Five posts in front (-y), from x 0 to 1, carry 0, 1/4, 1/2, 3/4 and 1 in heat, frost and tone; the block behind them is one step of the palette per brick.
In Unreal: is it 100 units wide, do the posts stand on the right side, and does each vertex colour arrive as the same number?"""
CELLS, FAMILY = (1, 1, 1), ""
from kit.parts import MATERIALS

def build(k):
    k.box((1, 1, .1), "stone", at=(.5, .5, 0), tone=0)
    for i in range(5): q = i / 4; k.box((.12, .12, .3 + .15 * i), "dark", at=(.1 + .2 * i, .1, .1), heat=q, frost=q, tone=q)
    for i, m in enumerate(MATERIALS): k.box((.118, .18, .20), m, at=(.0625 + .125 * (i % 8), .5, .098 + .198 * (i // 8)), heat=0, tone=.5)
    k.port("item", "front, in the middle", (.5, 0, .5), "-y", way="in"); k.port("item", "right-hand side", (1, .5, .5), "+x", way="out"); k.collide((0, 0, 0), (1, 1, 1))
