"""How parts move. A motion is a small dict that goes into the .json as it is; pose() is what it means, and the game does the same sums.

A moving part is a mesh about its `pivot`, with an `axis`. t is time in cycles: `per_minute` cycles a minute. At t = 0 the part stands as it was modelled.
  turn         round the axis, for ever
  swing        round the axis, `degrees` to each side: sin(2 pi t)
  rock         round the axis, from 0 to `degrees` and back: (1 - cos(2 pi t)) / 2
  slide        along the axis, from 0 to `metres` and back, in step with rock
  screw        both at once: `metres` along the axis while it turns through `degrees`, and back
  loop         along the axis by `metres`, then again from the start: buckets on a chain, slats, links. With `degrees` it also turns about the axis: slats in a curve
  crank_slide  along the axis, as a piston does: the crank has `radius`, its rod has `rod` metres
  crank_rod    the rod between them: pivot is the crank pin, axis the crank's own axis, `along` points from the crank to the piston
  level        contents: t = 1 is full, as modelled; at t = 0 they stand `metres` lower along the axis. The game sets it
  set          a lever, valve, needle or damper the game sets: round the axis from `low` to `high` degrees. `run`, 0 to 1: where it stands while the machine runs; left out, a switch is at 1, a door at 0, the rest at .6
  shift        the same along a straight way: a gate, sluice or damper plate, from `low` to `high` metres along the axis. `run` as above
  run          a belt: it stands still, its surface runs. UV 1 holds metres along it and its speed at full run, metres a second"""
import math
from mathutils import Matrix, Vector

def turn(per_minute): return dict(kind="turn", per_minute=per_minute)
def swing(degrees, per_minute): return dict(kind="swing", degrees=degrees, per_minute=per_minute)
def slide(metres, per_minute): return dict(kind="slide", metres=metres, per_minute=per_minute)
def rock(degrees, per_minute): return dict(kind="rock", degrees=degrees, per_minute=per_minute)
def screw(metres, degrees, per_minute): return dict(kind="screw", metres=metres, degrees=degrees, per_minute=per_minute)
def loop(metres, per_minute, degrees=0): return dict(kind="loop", metres=metres, per_minute=per_minute, **(dict(degrees=degrees) if degrees else {}))
def crank_slide(radius, rod, per_minute): return dict(kind="crank_slide", radius=radius, rod=rod, per_minute=per_minute)
def crank_rod(radius, rod, per_minute, along): return dict(kind="crank_rod", radius=radius, rod=rod, per_minute=per_minute, along=list(along))
def level(metres): return dict(kind="level", metres=metres)
def setting(low, high, run=None): return dict(kind="set", low=low, high=high, **({} if run is None else dict(run=run)))
def shifting(low, high, run=None): return dict(kind="shift", low=low, high=high, **({} if run is None else dict(run=run)))
def run(): return dict(kind="run")
KINDS = ("turn", "swing", "rock", "slide", "screw", "loop", "crank_slide", "crank_rod", "level", "set", "shift", "run")
PUT = ("set", "shift")                          # what the game puts somewhere, instead of letting it go round

def at_work(part):
    """Where a part the game sets stands while the machine runs, 0 to 1."""
    n = part["name"].lower(); return part["motion"].get("run", 1.0 if any(w in n for w in ("switch", "contactor")) else 0.0 if any(w in n for w in ("door", "hatch", "lid")) else .6)

def pose(part, t):
    """The part's move at time t as a matrix, to be done about its pivot (that is: on the mesh as exported)."""
    m, a = part["motion"], Vector(part["axis"]).normalized(); kind, w = m["kind"], math.tau * t
    if kind == "turn": return Matrix.Rotation(w, 4, a)
    if kind == "swing": return Matrix.Rotation(math.radians(m["degrees"]) * math.sin(w), 4, a)
    if kind == "rock": return Matrix.Rotation(math.radians(m["degrees"]) * (1 - math.cos(w)) / 2, 4, a)
    if kind == "screw": s = (1 - math.cos(w)) / 2; return Matrix.Translation(a * m["metres"] * s) @ Matrix.Rotation(math.radians(m["degrees"]) * s, 4, a)
    if kind == "slide": return Matrix.Translation(a * m["metres"] * (1 - math.cos(w)) / 2)
    if kind == "loop": return Matrix.Translation(a * m["metres"] * (t % 1.0)) @ Matrix.Rotation(math.radians(m.get("degrees", 0)) * (t % 1.0), 4, a)
    if kind == "level": return Matrix.Translation(a * m["metres"] * (min(max(t, 0), 1) - 1))
    if kind == "shift": return Matrix.Translation(a * (m["low"] + (m["high"] - m["low"]) * t))
    if kind == "set": return Matrix.Rotation(math.radians(m["low"] + (m["high"] - m["low"]) * t), 4, a)
    if kind in ("crank_slide", "crank_rod"):
        r, L = m["radius"], m["rod"]
        if kind == "crank_slide": return Matrix.Translation(a * (r * math.cos(w) + math.sqrt(L * L - (r * math.sin(w)) ** 2) - r - L))
        s = Vector(m["along"]).normalized(); n = a.cross(s); return Matrix.Translation(s * r * (math.cos(w) - 1) + n * r * math.sin(w)) @ Matrix.Rotation(-math.asin(r * math.sin(w) / L), 4, a)
    return Matrix()
