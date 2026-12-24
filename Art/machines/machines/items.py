"""Items of Era 1, as they lie on a belt: eighteen small models, at most 500 triangles each.
Their volume is the one the simulation counts with (Data/items.json). A piece of a part is one model: one brick is 1.5 l, one bar 1.3 l. Loose goods come as one heap for each metre of belt: 20 l, what a full belt carries.
Each lies along the belt, the middle of its foot at the origin. Heat 1 on an instance means as hot as the thing ever gets: a bloom yellow, a brick orange; frost works as on machines."""
FAMILY = ""
import math
import bmesh
from mathutils import Matrix, Vector
tau, C = math.tau, Vector((.5, .5, 0))

def stones(k, mat, places, size, heat=0.0, faces=None, band=None):
    """Single stones, none like the other, about 12 flat faces each. places: (x, y, z) of their middles; size: three numbers, or a function that gives them for the i-th. faces(i, normal): another material for some faces, or None. band(i): the material of a layer that runs through the i-th, or None."""
    for i, p in enumerate(places):
        r = k.dice("stone", i, p).uniform; s = size(i) if callable(size) else size; M = Matrix.Translation(C + Vector(p)) @ Matrix.Rotation(r(0, tau), 4, "Z") @ Matrix.Rotation(r(-.5, .5), 4, "X") @ Matrix.Rotation(r(-.4, .4), 4, "Y"); tone = r(-1, 1)
        c = [Vector((x * s[0] / 2 * r(.72, 1.12), y * s[1] / 2 * r(.72, 1.12), z * s[2] / 2 * r(.70, 1.10))) for z in (-1, 1) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        for j in (int(r(0, 7.99)), int(r(0, 7.99))): c[j] *= r(.58, .84)                        # a corner or two broken off
        V = [M @ v for v in c]; low = min(v.z for v in V); V = [v + Vector((0, 0, max(0, .001 - low))) for v in V]                      # none reaches into the belt
        b = bmesh.new(); [b.verts.new(v) for v in V]; bmesh.ops.convex_hull(b, input=b.verts[:]); bmesh.ops.delete(b, geom=[v for v in b.verts if not v.link_faces], context="VERTS"); mid = sum((v.co for v in b.verts), Vector()) / len(b.verts)          # always closed and round about, however the corners fell
        layer = band(i) if band else None; up = (M.to_3x3() @ Vector((r(-.3, .3), .25, 1))).normalized(); wide = min(s) * .13; off = r(-.1, .1) * min(s)
        if layer:
            for d in (off - wide, off + wide): bmesh.ops.bisect_plane(b, geom=b.verts[:] + b.edges[:] + b.faces[:], plane_co=mid + up * d, plane_no=up)
        kinds = {}; b.normal_update()
        for f in b.faces: h = (f.calc_center_median() - mid).dot(up) - off; kinds.setdefault(layer if layer and abs(h) < wide else (faces(i, f.normal) if faces else None) or mat, []).append(f)
        b.verts.index_update(); W = [v.co.copy() for v in b.verts]
        for m, q in kinds.items(): skin(k, W, [[v.index for v in f.verts] for f in q], m, heat=heat, tone=tone if m == mat else r(-.5, .5))
        b.free()

def pile(k, mat, n, size, wide=.42, long=.74, high=.12, heat=0.0, spread=.35, core=None, **more):
    """A long heap of n stones: rings from the foot upwards, larger ones below, on a dark core that shows between them."""
    r = k.dice("pile", mat, n).uniform; places = []; rings = [(1.0, .50, .06), (.62, .32, .52), (.25, .18, .95)]
    for q, share, z in rings:
        m = max(1, round(n * share))
        for i in range(m): a = (i + r(-spread, spread)) / m * tau; e = q * r(.86, 1.02); places.append((math.cos(a) * e * (wide - size) / 2, math.sin(a) * e * (long - size) / 2, size * .36 + z * (high - size * .55)))
    k.loft([[C + Vector((math.cos(a) * w * q, math.sin(a) * w2 * q, z)) for a in [i * tau / 10 for i in range(10)]] for q, z in ((1, .001), (.80, high * .42), (.30, high * .80), (.02, high * .84)) for w, w2 in [((wide - size * .9) / 2, (long - size * .9) / 2)]], core or mat, soot=.8, heat=heat, loose=True)
    stones(k, mat, places, lambda i: [size * k.dice("size", i, mat).uniform(.75, 1.30) for _ in range(3)], heat, **more)
    k.collide((.5 - wide / 2, .5 - long / 2, 0), (.5 + wide / 2, .5 + long / 2, high + size * .3))

def hull(k, V, mat, **q):
    """The skin round points, always closed and looking outwards."""
    b = bmesh.new(); [b.verts.new(v) for v in V]; bmesh.ops.convex_hull(b, input=b.verts[:]); bmesh.ops.delete(b, geom=[v for v in b.verts if not v.link_faces], context="VERTS"); b.verts.index_update(); W, F = [v.co.copy() for v in b.verts], [[v.index for v in f.verts] for f in b.faces]; b.free(); k.add(W, F, mat, loose=True, back=False, **q)

def skin(k, V, F, mat, soot=None, **q):
    """Those faces of a body that are of one material. soot: one number for each corner of the body."""
    if not F: return
    used = sorted({i for f in F for i in f}); at = {v: i for i, v in enumerate(used)}; dirt = iter([soot[i] for i in used] if soot else [0] * len(used)); k.add([V[i] for i in used], [[at[i] for i in f] for f in F], mat, soot=lambda p: next(dirt), loose=True, back=False, **q)

def mound(k, mat, wide, long, high, n=14, rings=(1, .82, .60, .34), rough=0.0, heat=0.0, soot=0.0, tone=None, smooth=False, lobes=0.0, ragged=0.0):
    """A low heap of something fine. rough: how far its skin goes up and down; then every facet has a shade of its own. lobes: how far the outline swings in and out; ragged: how far every other point of the foot stays back. mat: a material, or a function that gives one for the i-th facet."""
    d = k.dice("mound", wide, high, n).uniform; f0 = d(0, tau); out = [1 + lobes * (math.sin(2 * j * tau / n + f0) + .7 * math.sin(5 * j * tau / n + 2 * f0)) for j in range(n)]
    P = [C + Vector((math.cos(j * tau / n) * wide / 2 * q * (w := d(1 - 2 * rough / wide, 1 + rough / wide) * out[j] * (1 - ragged * (j % 2) * (q == 1))), math.sin(j * tau / n) * long / 2 * q * w, .001 if q == 1 else high * (1 - q ** 1.7) + d(-rough, rough))) for q in rings for j in range(n)] + [C + Vector((0, 0, high))]; F = []
    for i in range(len(rings) - 1):
        for j in range(n): a, b, c, e = i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j; F += [[a, b, c], [a, c, e]] if d(0, 1) < .5 else [[a, b, e], [b, c, e]]
    F += [[(len(rings) - 1) * n + j, (len(rings) - 1) * n + (j + 1) % n, len(P) - 1] for j in range(n)]
    if smooth: k.add(P, F, mat, heat=heat, soot=soot, tone=tone, smooth=True, loose=True, back=False); return
    for i, f in enumerate(F): k.add([P[q] for q in f], [[0, 1, 2]], mat(i) if callable(mat) else mat, heat=heat, soot=soot, tone=d(0, 1), loose=True, back=False)

def strewn(k, mat, n, size, wide, long, high, heat, shares=((.95, .34), (.74, .28), (.50, .20), (.26, .12), (.04, .06)), **more):
    """Single stones, spread evenly over a mound of that size."""
    r = k.dice("strewn", mat, n).uniform; places = []
    for q, share in shares:
        m = max(1, round(n * share)); a0 = r(0, tau)
        for i in range(m): a = a0 + (i + r(-.3, .3)) / m * tau; e = q * r(.94, 1.03); places.append((math.cos(a) * e * (wide - size) / 2, math.sin(a) * e * (long - size) / 2, max(size * .34, high * (1 - e ** 1.7) + size * .16)))
    stones(k, mat, places, lambda i: [size * k.dice("size", i, mat).uniform(.72, 1.25) for _ in range(3)], heat, **more)

def stick(k, p, yaw, pitch, long, r, seed, kind, heat, far=(.205, .375)):
    """A piece of charred wood, broken off across the grain: a round branch (kind 6), one split in half (4) or in quarters (3). No part of it lies further out than `far`."""
    d = k.dice("stick", seed).uniform; a0 = d(0, tau); a = [a0 + i * tau / 6 for i in range(6)] if kind == 6 else [math.pi + i * math.pi / 3 for i in range(4)] if kind == 4 else [math.radians(q) for q in (222, 270, 318)]
    ring = [(math.cos(q) * r * (e := d(.78, 1.12)), math.sin(q) * r * e) for q in a] + ([(0, r * .35)] if kind == 3 else []); n = len(ring); t1, t2, t3, t4 = (d(-.30, .30) for _ in range(4)); small = d(.66, .98)
    M = Matrix.Translation(C + Vector(p)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(pitch, 4, "X") @ Matrix.Rotation(d(-.6, .6) if kind < 6 else 0, 4, "Y")
    V = [M @ Vector((x, -long / 2 + x * t1 + z * t2, z)) for x, z in ring] + [M @ Vector((x * small, long / 2 + x * t3 + z * t4, z * small)) for x, z in ring]
    push = Vector([max(0, -f - min(v[i] - C[i] for v in V)) - max(0, max(v[i] - C[i] for v in V) - f) for i, f in enumerate(far)] + [max(0, .001 - min(v.z for v in V))]); V = [v + push for v in V]
    side = [[i, n + i, n + (i + 1) % n, (i + 1) % n] for i in range(n)]; bark = side if kind == 6 else side[:-1] if kind == 4 else side[:2]; pale = "scale" if d(0, 1) < .30 else "dark"
    skin(k, V, bark, "dark", heat=heat, tone=d(0, .7)); skin(k, V, [f for f in side if f not in bark] + [list(range(n)), list(range(n, 2 * n))[::-1]], pale, heat=heat, tone=d(-.4, .6))

def cake(k, p, yaw, tilt, wide, long, thick, n, seed, heat, cut=None, holes=0):
    """A flat piece of slag, its upper side frozen smooth. cut: how far from the middle it broke off: a straight face like black glass. holes: gas bubbles that burst at the surface."""
    d = k.dice("cake", seed).uniform; M = Matrix.Translation(C + Vector(p)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(tilt[0], 4, "X") @ Matrix.Rotation(tilt[1], 4, "Y"); O = []
    for i in range(n): a = (i + d(-.28, .28)) * tau / n; q = d(.80, 1.12); x, y = math.cos(a) * wide / 2 * q, math.sin(a) * long / 2 * q; e = cut * wide / 2 + y * .18 if cut else 9; O.append((min(x, e), y, x > e))
    V = [Vector((x * (1 if hit else q), y * q, z * thick * (d(.90, 1.08) if 0 < z < 1 else 1))) for q, z in ((.90, 0), (1, .55), (.86, 1)) for x, y, hit in O]; W = [M @ v for v in V]; low = min(v.z for v in W); up = Vector((0, 0, max(0, .001 - low))); W = [v + up for v in W]
    band = lambda r, broken: [[r * n + j, r * n + (j + 1) % n, (r + 1) * n + (j + 1) % n, (r + 1) * n + j] for j in range(n) if (O[j][2] and O[(j + 1) % n][2]) == broken]
    skin(k, W, band(0, True) + band(1, True), "glass", heat=heat, tone=-1); skin(k, W, band(0, False) + [list(range(n))[::-1]], "scale", heat=heat, tone=0); W.append(M @ Vector((0 if not cut else cut * wide * .10 - wide * .05, 0, thick * 1.16)) + up); k.add(W, band(1, False) + [[2 * n + j, 2 * n + (j + 1) % n, 3 * n] for j in range(n)], "slate", heat=heat, tone=d(-.3, .5), smooth=True, loose=True, back=False); a0, q0 = d(0, tau), d(.25, .50)
    for h in range(holes):
        a, q, r = a0 + d(-.9, .9), q0 + d(-.20, .22), (.0125, .0055, .0080, .0045, .0065)[h % 5] * d(.85, 1.2); x, y = math.cos(a) * wide / 2 * q, math.sin(a) * long / 2 * q
        if cut: x = min(x, cut * wide / 2 - r * 2)
        skin(k, [M @ Vector((x + math.cos(j * tau / 5 + a) * r * d(.70, 1.25), y + math.sin(j * tau / 5 + a) * r * d(.70, 1.25), thick * (1.16 - .16 * min(1, q / .80)) + .0022)) + up for j in range(5)], [list(range(5))], "dark", heat=min(1, heat + .15), tone=0)

def lump(k, p, size, yaw, tilt, seed, cut=None, n=8):
    """Wet clay sags under its own weight: broad below, a soft back, leaning. cut: how far from the middle the spade went through, one flat side."""
    d = k.dice("lump", seed).uniform; w, l, h = size; M = Matrix.Translation(C + Vector(p)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(tilt[0], 4, "X") @ Matrix.Rotation(tilt[1], 4, "Y"); a0 = d(0, tau); lean = (d(-.10, .10) * w, d(-.10, .10) * l)
    q0 = [d(.86, 1.12) for _ in range(n)]; V, O = [], []
    for q, z in ((.90, 0), (1.04, .30), (.80, .78)):
        for i in range(n): a = a0 + i * tau / n; x, y = math.cos(a) * w / 2 * q * q0[i] * d(.95, 1.05) + lean[0] * z, math.sin(a) * l / 2 * q * q0[i] * d(.95, 1.05) + lean[1] * z; hit = cut is not None and x > cut * w / 2; V.append(Vector((min(x, cut * w / 2 + z * h * .10) if hit else x, y, z * h * (d(.88, 1.12) if z else 1)))); O.append(hit)
    V.append(Vector((lean[0] * 1.1, lean[1] * 1.1, h))); V = [M @ v for v in V]; low = min(v.z for v in V); V = [v + Vector((0, 0, max(0, .001 - low))) for v in V]; m = len(V) - 1
    F = [[r * n + i, r * n + (i + 1) % n, (r + 1) * n + (i + 1) % n, (r + 1) * n + i] for r in range(2) for i in range(n)]; flat = [f for f in F if all(O[v] for v in f)]; t = d(-.4, .9)
    k.add(V, [f for f in F if f not in flat] + [[2 * n + i, 2 * n + (i + 1) % n, m] for i in range(n)] + [list(range(n))[::-1]], "clay", smooth=True, loose=True, back=False, tone=t, soot=lambda p: .32 if p[2] < .02 else 0)
    if flat: skin(k, V, flat, "clay", tone=1)

def bar(k, wide, high, long, mat, heat, rings=7, rough=.05, corner=.18, at=(0, 0, 0)):
    """A forged bar along the belt: flats a little uneven, corners broken."""
    out = []
    for i in range(rings):
        y = -long / 2 + long * i / (rings - 1); r = k.dice("bar", i, wide, at).uniform; w, h = wide / 2 * r(1 - rough, 1 + rough), high / 2 * r(1 - rough, 1 + rough); c = min(w, h) * 2 * corner; e = .86 if i in (0, rings - 1) else 1
        out.append([C + Vector(at) + Vector((x * e, y, high / 2 + z * e)) for x, z in ((-w + c, -h), (w - c, -h), (w, -h + c), (w, h - c), (w - c, h), (-w + c, h), (-w, h - c), (-w, -h + c))])
    k.loft([q[::-1] for q in out], mat, heat=heat)

# ---- loose goods: 20 l a heap ----
def timber(k):
    def log(x, z, r, seed, half=0.0):
        d = k.dice("log", seed).uniform; n = 9; a0 = half; ring = lambda y, q: [C + Vector((x + math.cos(a) * r * q * w, y, z + math.sin(a) * r * q * w)) for a, w in shape]; shape = [(i * tau / n + a0, d(.93, 1.06)) for i in range(n)]
        A, B = ring(-.40, 1), ring(.40, d(.90, .98)); k.add(A + B, [[i, (i + 1) % n, n + (i + 1) % n, n + i][::-1] for i in range(n)], "bark", tone=d(-1, 1), back=False)
        for q, y, f in ((1, -.40, 1), (.95, .40, -1)): R = ring(y, q); R2 = [p.lerp(sum(R, Vector()) / n, .16) + Vector((0, -f * .004, 0)) for p in R]; o = [[i, (i + 1) % n, n + (i + 1) % n, n + i] for i in range(n)]; k.add(R + R2, [s if f > 0 else s[::-1] for s in o], "bark", back=False); k.add(R2, [list(range(n)) if f > 0 else list(range(n))[::-1]], "wood", tone=d(-.6, .6), back=False)
    log(-.056, .050, .050, 1); log(.050, .046, .047, 2, .3)
    # a split one on top: bark below, the pale split face up and to one side
    x, z, r = -.004, .118, .050; a = [math.radians(q) for q in (150, 190, 230, 270, 310, 350)]; P = [(x + math.cos(q) * r, z + math.sin(q) * r) for q in a]; n = len(P)
    V = [C + Vector((px, y, pz)) for y in (-.37, .41) for px, pz in P]; k.add(V, [[i, i + 1, n + i + 1, n + i][::-1] for i in range(n - 1)], "bark", back=False); k.add(V, [[n - 1, 0, n, 2 * n - 1][::-1], list(range(n)), list(range(n, 2 * n))[::-1]], "wood", back=False)
    k.collide((.39, .09, 0), (.61, .92, .17))

def clay(k):
    """Lumps as they come out of a wet bank: they sag, lean on each other and stick together; some show the flat side the spade left."""
    for i, (p, size, yaw, tilt, cut) in enumerate((((-.085, -.235, 0), (.25, .23, .120), -1.9, (0, -.25), .10), ((.105, -.200, 0), (.20, .25, .105), -.4, (0, 0), None), ((-.100, .030, 0), (.20, .27, .125), 2.8, (0, -.20), .30), ((.095, .070, 0), (.24, .25, .115), .3, (0, -.30), .15), ((-.055, .260, 0), (.24, .20, .105), 1.2, (0, -.15), .35), ((.125, .275, 0), (.15, .19, .080), .5, (0, 0), None),
            ((-.005, -.090, .070), (.24, .24, .100), -1.0, (.05, -.55), .05), ((-.015, .150, .078), (.18, .21, .085), 2.2, (-.10, -.35), .25))): lump(k, p, size, yaw, tilt, i, cut)
    k.collide((.30, .15, 0), (.70, .85, .17))

def charcoal(k):
    """Charred wood, in the shape the wood had: branches, twigs and split pieces, lying across each other."""
    mound(k, "dark", .31, .63, .092, 9, (1, .62), heat=.60, soot=.6, tone=0, smooth=True); d = k.dice("coal heap").uniform; i = 0
    for m, q, z in ((12, .82, .020), (10, .50, .061), (6, .22, .096), (2, .05, .114)):
        for j in range(m): a = (j + d(-.25, .25)) / m * tau; kind = (4, 6, 3, 6, 4, 3)[i % 6]; thick = (.040, .015, .030, .022, .034, .018, .026)[i % 7]; stick(k, (math.cos(a) * q * .185, math.sin(a) * q * .345, z + d(-.004, .008)), a + d(-1.0, 1.0) if z < .05 else d(0, tau), d(-.12, .12) if z < .05 else d(-.38, .38), d(.085, .15) if thick > .028 else d(.13, .20), thick, i, kind, .60); i += 1
    k.collide((.29, .12, 0), (.71, .88, .15))

def limestone(k): pile(k, "limestone", 24, .105, .42, .74, .13, heat=.46)
def quicklime(k):
    """Burnt stone falls apart as it draws damp: lumps in their own white powder, which runs out thin on all sides."""
    d = k.dice("lime dust").uniform; n = 20; out = [1 + .05 * math.sin(3 * j * tau / n + 1) + .06 * math.sin(7 * j * tau / n + 2) + d(-.13, .08) for j in range(n)]
    P = [C + Vector((math.cos(j * tau / n) * .205 * q * (1 + (out[j] - 1) * e), math.sin(j * tau / n) * .365 * q * (1 + (out[j] - 1) * e), z + (d(-.003, .003) if z > .003 else 0))) for q, z, e in ((.96, .0008, 1), (.80, .012, .6), (.46, .044, .3)) for j in range(n)] + [C + Vector((0, 0, .062))]
    k.add(P, [[r * n + j, r * n + (j + 1) % n, (r + 1) * n + (j + 1) % n, (r + 1) * n + j] for r in range(2) for j in range(n)] + [[2 * n + j, 2 * n + (j + 1) % n, 3 * n] for j in range(n)], "lime", heat=.46, tone=.6, smooth=True, loose=True, back=False)
    strewn(k, "lime", 25, .070, .40, .70, .060, .46)
    for j in range(16):          # crumbs
        a = (j + d(-.4, .4)) / 16 * tau; q = d(.86, 1.02); c = C + Vector((math.cos(a) * .200 * q, math.sin(a) * .355 * q, .001)); w = d(.012, .022); V = [c + Vector((math.cos(a * 5 + i * tau / 3) * w * d(.7, 1.1), math.sin(a * 5 + i * tau / 3) * w * d(.7, 1.1), 0)) for i in range(3)] + [c + Vector((d(-.004, .004), d(-.004, .004), w * d(.8, 1.2)))]; k.add(V, [[0, 1, 3], [1, 2, 3], [2, 0, 3], [2, 1, 0]], "lime", heat=.46, tone=d(-.6, 1), loose=True, back=False)
    k.collide((.29, .125, 0), (.71, .875, .12))

def hematite_ore(k):
    """As the drill and the pick bring it: few big lumps, red, with darker layers through some of them."""
    pile(k, "ore", 15, .150, .44, .76, .135, heat=.46, spread=.22, band=lambda i: "rust" if i in (1, 4, 6, 9, 11, 13) else None)

def crushed_hematite(k):
    """The same ore out of the crusher: a long flat heap of small blocks, all about one size."""
    d = k.dice("grains 2").uniform; mound(k, "ore", .39, .71, .062, 13, (1, .86, .62, .34), rough=.007, heat=.46, ragged=.08)
    for ring, share in ((.93, 13), (.69, 11), (.45, 8), (.21, 4), (0, 1)):
        for j in range(share):
            a = (j + d(-.22, .22)) / share * tau + ring * 9; q = ring * d(.95, 1.04); w = .052 * d(.86, 1.16); M = Matrix.Translation(C + Vector((math.cos(a) * q * .185, math.sin(a) * q * .345, max(w * .20, .062 * (1 - min(1, q) ** 1.7) + w * .10)))) @ Matrix.Rotation(d(0, tau), 4, "Z") @ Matrix.Rotation(d(-.45, .45), 4, "X") @ Matrix.Rotation(d(-.35, .35), 4, "Y")
            V = [M @ Vector((x * w / 2 * d(.72, 1.15) * (.84 if z else 1), y * w / 2 * d(.80, 1.30) * (.84 if z else 1), w * (d(.26, .46) if z else -.36))) for z in (0, 1) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; low = min(v.z for v in V); V = [v + Vector((0, 0, max(0, .001 - low))) for v in V]
            k.add(V, [[0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7], [4, 5, 6, 7], [3, 2, 1, 0]], "ore", heat=.46, tone=d(-1, 1), loose=True, back=False)
    k.collide((.30, .14, 0), (.70, .86, .09))

def native_copper(k):
    """Lumps of the metal itself, tarnished brown, with the white rock it grew in still on some of them."""
    side = lambda i, a: Vector((math.cos(i * 2.4 + a), math.sin(i * 2.4 + a), .2 if a else .9)).normalized()
    pile(k, "copper", 24, .088, .38, .66, .11, heat=.46, core="ore", faces=lambda i, n: "limestone" if i % 5 in (1, 3) and n.dot(side(i, 0)) > .60 else "rust" if i % 4 == 2 and n.dot(side(i, 2.6)) > .55 else None)

def slag(k):
    """What ran out of the notch and froze on the ground, broken up: flat dark cakes, smooth above and full of burst bubbles, their broken sides like glass."""
    mound(k, "scale", .24, .52, .056, 8, (1, .60), heat=.72, soot=.6, tone=0, smooth=True)
    for i, (p, yaw, tilt, w, l, t, cut, holes) in enumerate((((-.095, -.215, .010), .30, (.06, -.14), .21, .24, .040, .62, 4), ((.100, -.165, .008), -1.2, (.12, .06), .21, .19, .042, .45, 0), ((-.110, .035, .010), 3.6, (.04, .16), .19, .23, .040, .50, 2), ((.105, .095, .010), .5, (.05, .15), .20, .24, .042, .35, 5), ((-.075, .265, .008), -1.9, (-.10, .10), .23, .21, .040, .30, 3), ((.105, .290, .008), -.9, (-.10, .08), .16, .18, .036, .55, 1),
            ((.000, -.070, .064), 1.1, (.10, .14), .21, .25, .038, .40, 5), ((-.010, .165, .064), -1.3, (-.12, .16), .20, .21, .038, .30, 2), ((.010, -.330, .006), -1.6, (.05, .10), .14, .14, .034, .45, 1))): cake(k, p, yaw, tilt, w, l, t, 7, i, .72, cut, holes)
    k.collide((.29, .14, 0), (.71, .86, .13))

# ---- parts, one model a piece ----
def brick(k):
    """1.5 l: .12 x .25 x .05, with a hollow in its upper face, as a mould leaves it."""
    w, d, h, c = .06, .125, .050, .006; ring = lambda a, z, b=0: [C + Vector((x * (w - a), y * (d - a - b), z)) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    k.loft([ring(c, 0), ring(0, c), ring(0, h - c), ring(c, h), ring(.034, h, .020), ring(.040, h - .006, .020)], "firebrick", heat=.52); k.collide((.44, .375, 0), (.56, .625, .05))

def iron_bloom(k):
    """5 l: one body of sintered iron, flat below, .33 long. Its skin is torn: deep pits and a crack or two, slag gone to rust in them."""
    r = k.dice("bloom 5").uniform; b = bmesh.new(); bmesh.ops.create_icosphere(b, subdivisions=3, radius=1); b.verts.ensure_lookup_table(); waves = [(Vector((r(-1, 1), r(-1, 1), r(-1, 1))).normalized() * r(2.2, 5.2), r(0, tau), r(.050, .085)) for _ in range(8)]; dirs = [v.co.copy() for v in b.verts]
    pits, order = [], sorted(range(len(dirs)), key=lambda i: r(0, 1))
    for i in order:
        if dirs[i].z > -.05 and all(dirs[i].dot(dirs[j]) < .72 for j in pits): pits.append(i)
        if len(pits) == 6: break
    near = {i: [e.other_vert(b.verts[i]).index for e in b.verts[i].link_edges] for i in pits}; pits += [n for q, i in enumerate(near) for n in near[i][:(2, 0, 3, 1, 0, 1)[q % 6]]]          # some hollows are long, some only a hole
    crack = [i for i, n in enumerate(dirs) if n.z > .10 and abs(n.dot(Vector((.86, .30, -.42)).normalized()) - .02 + .16 * math.sin(n.y * 5)) < .10 and i not in pits]; deep = {i: r(.24, .44) for i in pits}; deep.update({i: r(.13, .22) for i in crack}); rim = {e.other_vert(b.verts[i]).index for i in pits for e in b.verts[i].link_edges}
    for i, v in enumerate(b.verts):
        n = dirs[i]; far = 1 + sum(a * math.sin(n.dot(w) + f) for w, f, a in waves) + r(-.022, .022) + (.035 if i in rim else 0) - deep.get(i, 0); v.co = Vector((math.copysign(abs(n.x) ** .86, n.x) * .108, math.copysign(abs(n.y) ** .80, n.y) * .180, math.copysign(abs(n.z) ** .90, n.z) * .080)) * far
        v.co.z = max(v.co.z, -.050)
    grow = (.00501 / b.calc_volume(signed=False)) ** (1 / 3); low = min(v.co.z for v in b.verts); lift = C - Vector((0, 0, low * grow)); P = [v.co * grow + lift for v in b.verts]; holes = [[v.index for v in f.verts] for f in b.faces if any(v.index in pits for v in f.verts)]; torn = [[v.index for v in f.verts] for f in b.faces if not any(v.index in pits for v in f.verts) and sum(v.index in crack for v in f.verts) >= 2]; rest = [[v.index for v in f.verts] for f in b.faces]; rest = [f for f in rest if f not in holes and f not in torn]
    inside = {tuple(round(c, 5) for c in P[i]) for i in list(pits) + crack}; hot = lambda p: tuple(round(c, 5) for c in p) in inside
    k.add(P, rest, "cast_iron", heat=.74, soot=0, tone=.7, smooth=True, loose=True, back=False)
    for F in (holes, torn): used = sorted({i for f in F for i in f}); at = {v: i for i, v in enumerate(used)}; h = iter([.94 if i in pits or i in crack else .80 for i in used]); q = iter([.55 if i in pits or i in crack else 0 for i in used]); k.add([P[i] for i in used], [[at[i] for i in f] for f in F], "rust", heat=lambda p: next(h), soot=lambda p: next(q), tone=.2, loose=True, back=False)
    b.free(); k.collide((.38, .32, 0), (.62, .68, .13))

def wrought_iron_bar(k): bar(k, .040, .040, .81, "steel", .80, 8); k.collide((.48, .095, 0), (.52, .905, .04))

def iron_plate(k):
    """.65 l: .27 x .40 x .006, edges as the press left them, one corner a little up."""
    r = k.dice("plate").uniform; nx, ny = 4, 6; top, low = [], []
    for j in range(ny + 1):
        for i in range(nx + 1): x, y = (i / nx - .5) * .27, (j / ny - .5) * .40; ex = r(-.003, .003) if i in (0, nx) else 0; ey = r(-.003, .003) if j in (0, ny) else 0; up = max(0, i / nx + j / ny - 1.55) * .018 + max(0, .35 - i / nx - j / ny) * .010; top.append(C + Vector((x + ex, y + ey, .006 + up))); low.append(C + Vector((x + ex, y + ey, up + .0002)))
    q = lambda i, j: j * (nx + 1) + i; n = len(top); F = [[q(i, j), q(i + 1, j), q(i + 1, j + 1), q(i, j + 1)] for i in range(nx) for j in range(ny)]; rim = [q(i, 0) for i in range(nx)] + [q(nx, j) for j in range(ny)] + [q(i, ny) for i in range(nx, 0, -1)] + [q(0, j) for j in range(ny, 0, -1)]
    k.add(top + low, F + [[n + c for c in f[::-1]] for f in F] + [[n + a, n + b, b, a] for a, b in zip(rim, rim[1:] + rim[:1])], "steel", heat=.74, back=False); k.collide((.365, .30, 0), (.635, .70, .02))

def iron_rod(k): k.rod((.5, .10, .0072), (.5, .90, .0072), .0072, "steel", n=10, bevel=.002, heat=.74); k.collide((.49, .10, 0), (.51, .90, .015))
def soft_copper(k):
    """.56 l: a bar cast with notches, where pieces are broken off. Its slopes catch the light as the turns of the coil do."""
    d = k.dice("copper bar").uniform; out = []; parts, long, w, h = 4, .40, .0355, .0265
    def ring(y, w, side, top, high): out.append([C + Vector((x * d(.98, 1.02), y, z)) for x, z in ((-w + .003, 0), (w - .003, 0), (w, side), (top, high), (-top, high), (-w, side))])
    for i in range(parts):
        y = -long / 2 + long * i / parts; a = long / parts; ring(y, w * .93, .006, w * .74, .010); q = h * d(.95, 1.05); ring(y + .020, w, .009, w * .56, q); ring(y + a - .020, w, .009, w * .56, q * d(.97, 1.03))
    ring(long / 2, w * .93, .006, w * .74, .010); k.loft([q[::-1] for q in out], "copper", heat=.66, smooth=False, tone=1); k.collide((.462, .30, 0), (.538, .70, .029))

def copper_wire(k):
    """1 kg of wire 3 mm thick, .25 l: a ring of 15 m, tied in three places. A few thick turns stand for the 20 thin ones."""
    n, R, V = 18, .118, []; lay = [(-.015, 0), (.015, 0), (.0190, .0055), (.0135, .0100), (.0175, .0150), (.0110, .0205), (.0055, .0145), (0, .0225), (-.0055, .0145), (-.0110, .0205), (-.0175, .0150), (-.0135, .0100), (-.0190, .0055)]; lay = [(x * .76, z * .76) for x, z in lay]; m = len(lay)
    for i in range(n): a = i * tau / n; d = k.dice("turn", i).uniform; o, u = d(-.0016, .0016), d(-.0010, .0014); V += [C + Vector((math.cos(a) * (R + x + (o if z > .009 else 0)), math.sin(a) * (R + x + (o if z > .009 else 0)), z + (u if z > .009 else 0))) for x, z in lay]
    k.add(V, [[i * m + j, ((i + 1) % n) * m + j, ((i + 1) % n) * m + (j + 1) % m, i * m + (j + 1) % m] for i in range(n) for j in range(m)], "copper", heat=.5, back=False, smooth=True, tone=1)
    for q in range(3): a = q * tau / 3 + .4; k.box((.0356, .010, .0205), "rope", at=(.5 + math.cos(a) * R, .5 + math.sin(a) * R, 0), rot=Matrix.Rotation(a, 3, "Z"), bevel=0)
    k.collide((.365, .365, 0), (.635, .635, .02))

def frame(k):
    """14 kg, as the assembler puts it together: two plates with a hole for the shaft, held apart by four rods with nuts. .27 x .40 x .28."""
    n, r = 12, .052; hole = [(math.cos(i * tau / n) * r, math.sin(i * tau / n) * r) for i in range(n)]; rim = [(x * .135, y * .20) for x, y in ((1, 1), (-1, 1), (-1, -1), (1, -1))]; top = [[n + q, (j + 1) % n, j] for q in range(4) for j in range(3 * q, 3 * q + 3)] + [[n + q, n + (q + 1) % 4, (3 * q + 3) % n] for q in range(4)]; m = n + 4
    for z in (0, .268): k.add([C + Vector((x, y, z + t)) for t in (.012, 0) for x, y in hole + rim], top + [[m + i for i in f[::-1]] for f in top] + [[m + j, j, (j + 1) % n, m + (j + 1) % n] for j in range(n)] + [[m + n + q, m + n + (q + 1) % 4, n + (q + 1) % 4, n + q] for q in range(4)], "steel", heat=.3, back=False)
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = .5 + sx * .108, .5 + sy * .172; k.rod((x, y, .010), (x, y, .292), .0085, "steel", n=5, bevel=0, heat=.3); [k.rod((x, y, a), (x, y, b), .017, "steel", n=6, bevel=0, heat=.3) for a, b in ((.279, .290), (.257, .269), (.011, .022))]
    for z, t, n in ((.280, .010, 10), (.012, .010, 8)):          # a bush of brass in each hole, for the shaft to run in
        R = [C + Vector((math.cos(i * tau / n + .3) * q, math.sin(i * tau / n + .3) * q, z + u)) for q, u in ((.068, -.0004), (.066, t), (.045, t), (.045, -.006)) for i in range(n)]; k.add(R, [[a * n + i, a * n + (i + 1) % n, a * n + n + (i + 1) % n, a * n + n + i] for a in range(3) for i in range(n)], "brass", heat=.3, smooth=False, back=False)
    k.collide((.365, .30, 0), (.635, .70, .292))

def coil(k):
    """8 kg, 2 l: a core of iron plates and round it copper wire between two cheeks. .22 long."""
    for i, x in enumerate((-.021, -.0105, 0, .0105, .021)): k.box((.0098, .220, .042 + .004 * (i % 2)), "steel", at=(.5 + x, .5, .030 - .002 * (i % 2)), bevel=0)
    for s in (-1, 1): k.box((.104, .010, .104), "slate", at=(.5, .5 + s * .080, 0), bevel=0)
    for s, x in ((-1, .020), (1, -.024)): k.pipe([(.5 + x, .5 + s * .074, .092), (.5 + x, .5 + s * .100, .112), (.5 + x * 1.6, .5 + s * .128, .098)], .0042, "copper", n=5, bend=.012, heat=0)          # the two ends of the wire
    turns, V, F, m = 9, [], [], 8
    for i in range(turns * 2 + 1):
        y = -.075 + .150 * i / (turns * 2); q = .046 if i % 2 else .040; V += [C + Vector((x * q, y, .052 + z * q)) for x, z in ((-1, -.55), (-.55, -1), (.55, -1), (1, -.55), (1, .55), (.55, 1), (-.55, 1), (-1, .55))]
    k.add(V, [[i * m + j, i * m + (j + 1) % m, (i + 1) * m + (j + 1) % m, (i + 1) * m + j][::-1] for i in range(turns * 2) for j in range(m)], "copper", smooth=True, back=False); k.collide((.448, .365, 0), (.552, .635, .116))

ALL = dict(timber=timber, clay=clay, limestone=limestone, hematite_ore=hematite_ore, crushed_hematite=crushed_hematite, native_copper=native_copper, charcoal=charcoal, quicklime=quicklime, slag=slag, brick=brick, iron_bloom=iron_bloom, wrought_iron_bar=wrought_iron_bar, iron_plate=iron_plate, iron_rod=iron_rod, soft_copper=soft_copper, copper_wire=copper_wire, frame=frame, coil=coil)
PIECES = {"item_" + n: dict(cells=(1, 1, 1), build=f, triangles=500, item=True) for n, f in ALL.items()}
LAYOUT = [("item_" + n, ((i % 6) * .62, (i // 6) * .92, 0), 0) for i, n in enumerate(ALL)]
