"""What every machine has to pass before anybody looks at it. problems(kit) returns a list of sentences; empty means it passes."""
from mathutils import Vector
from .parts import MATERIALS, tree

MAX_TRIS, MAX_BOXES, FLUE = 40000, 8, 1.0      # a flue or mast may stand up to FLUE metres above the cells

def problems(k):
    out, W = [], k.cells; pts = [o.location + v.co for o in k.objects for v in o.data.vertices]; lo = [min(p[i] for p in pts) for i in range(3)]; hi = [max(p[i] for p in pts) for i in range(3)]; e = .002
    if min(lo) < -e or hi[0] > W[0] + e or hi[1] > W[1] + e: out.append(f"sticks out of its cells: {[round(c, 3) for c in lo]} to {[round(c, 3) for c in hi]}, cells {W}")
    if hi[2] > W[2] + FLUE + e: out.append(f"too tall: {hi[2]:.2f} m")
    if hi[2] < W[2] - 1: out.append(f"looks too small for its cells: only {hi[2]:.2f} m tall")
    if lo[2] > .01: out.append(f"floats {lo[2]:.3f} m above the floor")
    if k.tris() > MAX_TRIS: out.append(f"{k.tris()} triangles, at most {MAX_TRIS}")
    if set(k.slots) - set(MATERIALS): out.append(f"unknown materials: {set(k.slots) - set(MATERIALS)}")
    if not 1 <= len(k.boxes) <= MAX_BOXES: out.append(f"{len(k.boxes)} collision boxes, 1 to {MAX_BOXES} wanted")
    for a, b in k.boxes:
        if min(a) < -e or any(b[i] > W[i] + e for i in range(3)) or any(b[i] <= a[i] for i in range(3)): out.append(f"bad collision box {a} {b}")
    if not k.ports: out.append("no ports")
    for p in k.ports:
        ax, s = "xyz".index(p["facing"][1]), p["facing"][0]; want = W[ax] if s == "+" else 0
        if abs(p["at"][ax] - want) > e: out.append(f"port {p['name']} is not on the {p['facing']} side of the cells")
    # two faces in the same place flicker
    bad = []
    for o in k.objects:
        t = tree(o.data)
        for q in o.data.polygons:
            if q.area < .0015: continue
            h = t.ray_cast(q.center + q.normal * .0012, -q.normal, .0024)
            if h[0] is not None and h[2] != q.index and h[1].dot(q.normal) > .999: bad.append((o.name, tuple(round(c, 2) for c in o.location + q.center)))
    if bad: out.append(f"{len(bad)} faces lie on top of others and will flicker, first at {bad[:3]}")
    heat = [c for o in k.objects for c in (d.color[1] for d in o.data.color_attributes["aa"].data)]
    if max(heat) == 0: out.append("nothing in it can glow: give the hot parts heat")
    return out
