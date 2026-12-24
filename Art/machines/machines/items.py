"""Items of Era 1, as they lie on a belt: eighteen small models, at most 500 triangles each.
Their volume is the one the simulation counts with (Data/items.json). A piece of a part is one model: one brick is 1.5 l, one bar 1.3 l. Loose goods come as one heap for each metre of belt: 20 l, what a full belt carries.
Each lies along the belt, the middle of its foot at the origin. Heat 1 on an instance means as hot as the thing ever gets: a bloom white-hot, a brick dark red; frost works as on machines."""
FAMILY = ""
import math
import bmesh
from mathutils import Matrix, Vector
tau, C = math.tau, Vector((.5, .5, 0))

def stones(k, mat, places, size, heat=0.0, round_=False, mats=None):
    """Single stones, none like the other. places: (x, y, z) of their middles; size: three numbers, or a function that gives them for the i-th. 12 flat faces each, 20 rounded ones."""
    for i, p in enumerate(places):
        r = k.dice("stone", i, p).uniform; s = size(i) if callable(size) else size; M = Matrix.Translation(C + Vector(p)) @ Matrix.Rotation(r(0, tau), 4, "Z") @ Matrix.Rotation(r(-.5, .5), 4, "X") @ Matrix.Rotation(r(-.4, .4), 4, "Y"); m = mats(i) if mats else mat
        c = [Vector((x * s[0] / 2 * r(.72, 1.12), y * s[1] / 2 * r(.72, 1.12), z * s[2] / 2 * r(.70, 1.10))) for z in (-1, 1) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        if round_:
            a0 = r(0, tau); c = [Vector((math.cos(a0 + j * tau / 10) * s[0] / 2 * q * r(.90, 1.08), math.sin(a0 + j * tau / 10) * s[1] / 2 * q * r(.90, 1.08), h * s[2] * r(.94, 1.04))) for h, q in ((-.46, .52), (-.22, .96), (.14, 1.0), (.42, .62)) for j in range(10)]
        else:
            for j in (int(r(0, 7.99)), int(r(0, 7.99))): c[j] *= r(.58, .84)                        # a corner or two broken off
        V = [M @ v for v in c]; low = min(v.z for v in V); V = [v + Vector((0, 0, max(0, .001 - low))) for v in V]                      # none reaches into the belt
        if round_: k.add(V, [[q * 10 + j, q * 10 + (j + 1) % 10, q * 10 + 10 + (j + 1) % 10, q * 10 + 10 + j] for q in range(3) for j in range(10)] + [list(range(10))[::-1], list(range(30, 40))], m, heat=heat, tone=r(-1, 1), smooth=True, loose=True, back=False); continue
        b = bmesh.new(); [b.verts.new(v) for v in V]; bmesh.ops.convex_hull(b, input=b.verts[:]); bmesh.ops.delete(b, geom=[v for v in b.verts if not v.link_faces], context="VERTS"); b.verts.index_update(); W, F = [v.co.copy() for v in b.verts], [[v.index for v in f.verts] for f in b.faces]; b.free()          # always closed and round about, however the corners fell
        k.add(W, F, m, heat=heat, tone=r(-1, 1), loose=True, back=False)

def pile(k, mat, n, size, wide=.42, long=.74, high=.12, heat=0.0, spread=.35, **more):
    """A long heap of n stones: rings from the foot upwards, larger ones below, on a dark core that shows between them."""
    r = k.dice("pile", mat, n).uniform; places = []; rings = [(1.0, .50, .06), (.62, .32, .52), (.25, .18, .95)]
    for q, share, z in rings:
        m = max(1, round(n * share))
        for i in range(m): a = (i + r(-spread, spread)) / m * tau; e = q * r(.86, 1.02); places.append((math.cos(a) * e * (wide - size) / 2, math.sin(a) * e * (long - size) / 2, size * .36 + z * (high - size * .55)))
    k.loft([[C + Vector((math.cos(a) * w * q, math.sin(a) * w2 * q, z)) for a in [i * tau / 10 for i in range(10)]] for q, z in ((1, .001), (.80, high * .42), (.30, high * .80), (.02, high * .84)) for w, w2 in [((wide - size * .9) / 2, (long - size * .9) / 2)]], mat, soot=.8, heat=heat, loose=True)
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
    ring = [(math.cos(q) * r * (e := d(.90, 1.08)), math.sin(q) * r * e) for q in a] + ([(0, r * .35)] if kind == 3 else []); n = len(ring); t1, t2, t3, t4 = (d(-.30, .30) for _ in range(4)); small = d(.82, .98)
    M = Matrix.Translation(C + Vector(p)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(pitch, 4, "X") @ Matrix.Rotation(d(-.6, .6) if kind < 6 else 0, 4, "Y")
    V = [M @ Vector((x, -long / 2 + x * t1 + z * t2, z)) for x, z in ring] + [M @ Vector((x * small, long / 2 + x * t3 + z * t4, z * small)) for x, z in ring]
    push = Vector([max(0, -f - min(v[i] - C[i] for v in V)) - max(0, max(v[i] - C[i] for v in V) - f) for i, f in enumerate(far)] + [max(0, .001 - min(v.z for v in V))]); V = [v + push for v in V]
    side = [[i, n + i, n + (i + 1) % n, (i + 1) % n] for i in range(n)]; bark = side if kind == 6 else side[:-1] if kind == 4 else side[:2]; pale = "slate" if d(0, 1) < .45 else "dark"
    skin(k, V, bark, "dark", heat=heat, tone=d(0, .7)); skin(k, V, [f for f in side if f not in bark] + [list(range(n)), list(range(n, 2 * n))[::-1]], pale, heat=heat, tone=d(.2, 1))

def cake(k, p, yaw, tilt, wide, long, thick, n, seed, heat, cut=None):
    """A flat piece of slag, its upper side frozen round. cut: how far from the middle it broke off: a straight face like black glass."""
    d = k.dice("cake", seed).uniform; M = Matrix.Translation(C + Vector(p)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(tilt[0], 4, "X") @ Matrix.Rotation(tilt[1], 4, "Y"); O = []
    for i in range(n): a = (i + d(-.28, .28)) * tau / n; q = d(.84, 1.10); x, y = math.cos(a) * wide / 2 * q, math.sin(a) * long / 2 * q; e = cut * wide / 2 + y * .18 if cut else 9; O.append((min(x, e), y, x > e))
    V = [M @ Vector((x * (1 if hit else q), y * q, z * thick * (d(.88, 1.12) if z else 1))) for q, z in ((.90, 0), (1, .55), (.80, 1)) for x, y, hit in O]; low = min(v.z for v in V); V = [v + Vector((0, 0, max(0, .001 - low))) for v in V]
    band = lambda r, broken: [[r * n + j, r * n + (j + 1) % n, (r + 1) * n + (j + 1) % n, (r + 1) * n + j] for j in range(n) if (O[j][2] and O[(j + 1) % n][2]) == broken]
    skin(k, V, band(0, True) + band(1, True), "glass", heat=heat, tone=0); skin(k, V, band(0, False) + [list(range(n))[::-1]], "scale", heat=heat, tone=d(0, .5)); skin(k, V, band(1, False) + [list(range(2 * n, 3 * n))], ("mortar", "rust", "mortar", "scale")[seed % 4], soot=[.85] * len(V), heat=heat, tone=0)

def tongue(k, p, yaw, tilt, wide, long, thick, seed, heat, mat="mortar", m=7):
    """Slag as it ran and froze: its skin was pushed into ropes that lie in bows across the flow, the steep side of each a little darker."""
    d = k.dice("tongue", seed).uniform; M = Matrix.Translation(C + Vector(p)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(tilt[0], 4, "X") @ Matrix.Rotation(tilt[1], 4, "Y"); c, V = 4, []
    for i in range(m):
        s = 2 * i / (m - 1) - 1; w = wide / 2 * math.sqrt(1 - .62 * s * s) * d(.95, 1.05)
        for u in (-1, -.45, .45, 1): V.append(Vector((u * w, s * long / 2 + .10 * long * (.5 - u * u) + (.012 if i % 2 else 0), thick * (.80 - .30 * u * u - .10 * s * s + (.34 if i % 2 else 0) * (1 - .45 * u * u)))))
    rim = list(range(c)) + [i * c + c - 1 for i in range(1, m)] + [(m - 1) * c + j for j in range(c - 2, -1, -1)] + [i * c for i in range(m - 2, 0, -1)]; e, n = len(rim), len(V); V += [Vector((V[q].x * .92, V[q].y * .94, 0)) for q in rim]; V = [M @ v for v in V]; low = min(v.z for v in V); V = [v + Vector((0, 0, max(0, .001 - low))) for v in V]
    row = lambda i: [[i * c + j, i * c + j + 1, i * c + c + j + 1, i * c + c + j] for j in range(c - 1)]
    for odd, soot in ((0, .7), (1, 1)): skin(k, V, [f for i in range(odd, m - 1, 2) for f in row(i)], mat, soot=[soot if mat == "mortar" else soot - .7] * len(V), heat=heat, tone=.3 if odd == 0 else 0)
    skin(k, V, [[n + q, n + (q + 1) % e, rim[(q + 1) % e], rim[q]] for q in range(e)] + [list(range(n, n + e))[::-1]], "scale", heat=heat, tone=d(0, .6))

def clod(k, p, size, yaw, tilt, seed, c=.015):
    """A block of clay as the spade cuts it: flat sides, soft edges, not quite square."""
    d = k.dice("clod", seed).uniform; w, l, h = size; M = Matrix.Translation(C + Vector(p)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(tilt[0], 4, "X") @ Matrix.Rotation(tilt[1], 4, "Y"); V = []
    P = {q: Vector((q[0] * w / 2 * d(.70, 1.14), q[1] * l / 2 * d(.72, 1.12), q[2] * h / 2 * d(.72, 1.10))) for q in [(x, y, z) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]}
    for q, v in P.items(): e = [(P[tuple(-o if i == j else o for i, o in enumerate(q))] - v).normalized() * c for j in range(3)]; V += [v + e[1] + e[2], v + e[0] + e[2], v + e[0] + e[1]]
    V = [M @ v for v in V]; low = min(v.z for v in V); hull(k, [v + Vector((0, 0, max(0, .001 - low))) for v in V], "clay", tone=d(0, 1))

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
    """Blocks as the spade cuts them out of the bank; they stick to each other. A few crumbs beside them."""
    for i, (p, size, yaw, tilt) in enumerate((((-.095, -.215, .058), (.175, .19, .12), .20, (0, .05)), ((.092, -.205, .054), (.16, .18, .11), -.35, (.05, 0)), ((-.092, .0, .060), (.17, .18, .125), -.15, (0, -.04)), ((.100, .010, .056), (.155, .21, .115), .25, (0, 0)),
            ((-.080, .222, .054), (.19, .17, .11), .30, (-.05, 0)), ((.105, .232, .048), (.14, .16, .10), -.25, (0, .06)), ((-.005, -.115, .150), (.17, .20, .095), .55, (.22, .16)), ((.012, .115, .146), (.15, .17, .090), -.45, (-.24, -.12)))): clod(k, p, size, yaw, tilt, i)
    stones(k, "clay", [(.185, -.10, .012), (-.190, -.10, .014), (-.185, .115, .010), (.015, .33, .013), (.010, -.325, .012)], (.040, .036, .028)); k.collide((.30, .15, 0), (.70, .85, .20))
def charcoal(k):
    """Charred wood, in the shape the wood had: branches and split pieces, lying across each other."""
    mound(k, "dark", .31, .63, .092, 9, (1, .62), heat=.60, soot=.6, tone=0, smooth=True); d = k.dice("coal heap").uniform; i = 0
    for m, q, z in ((13, .84, .020), (11, .52, .061), (6, .22, .096), (2, .05, .114)):
        for j in range(m): a = (j + d(-.25, .25)) / m * tau; kind = (4, 6, 3, 4, 3, 6)[i % 6]; stick(k, (math.cos(a) * q * .185, math.sin(a) * q * .345, z + d(-.004, .008)), a + d(-1.0, 1.0) if z < .05 else d(0, tau), d(-.12, .12) if z < .05 else d(-.38, .38), d(.105, .170), d(.021, .031), i, kind, .60); i += 1
    k.collide((.29, .12, 0), (.71, .88, .15))
def limestone(k): pile(k, "limestone", 24, .105, .42, .74, .13, heat=.46)
def quicklime(k):
    """Burnt stone falls apart as it draws damp: lumps in their own white powder."""
    mound(k, "lime", .41, .73, .072, 16, (1, .92, .70, .38), rough=.006, heat=.46, tone=1, smooth=True, lobes=.05); strewn(k, "lime", 26, .068, .37, .67, .072, .46); stones(k, "lime", [(.205, -.20, .008), (-.200, .225, .008), (-.150, -.325, .009), (.160, .325, .007)], (.028, .024, .018), .46); k.collide((.29, .125, 0), (.71, .875, .12))
def hematite_ore(k): pile(k, "ore", 20, .120, .42, .74, .13, heat=.46, mats=lambda i: "scale" if i % 6 == 2 else "ore")
def crushed_hematite(k):
    """The same ore out of the crusher: small stones on finer ones."""
    mats = lambda i: "scale" if i % 7 == 3 else "ore"; mound(k, mats, .385, .70, .085, 16, (1, .84, .62, .36), rough=.010, heat=.46, ragged=.13); strewn(k, "ore", 31, .054, .42, .74, .088, .46, mats=mats, shares=((.97, .40), (.74, .26), (.50, .18), (.26, .11), (.04, .05))); k.collide((.30, .14, 0), (.70, .86, .12))
def native_copper(k): pile(k, "ore", 24, .085, .38, .66, .11, heat=.46, mats=lambda i: "copper" if i % 5 != 1 else "limestone")
def slag(k):
    """What ran out of the notch, froze on the runner and broke: ropy tongues, brown above, and flat cakes that broke like glass."""
    mound(k, "scale", .26, .54, .060, 8, (1, .60), heat=.72, soot=.6, tone=0, smooth=True)
    for i, (p, yaw, tilt, w, l, t) in enumerate((((-.085, -.215, .010), .30, (.05, -.12), .18, .22, .036), ((.095, .085, .012), -.45, (.04, .16), .18, .22, .036), ((-.015, -.045, .062), 1.35, (.12, .10), .17, .22, .036))): tongue(k, p, yaw, tilt, w, l, t, i, .72, *(("rust", 6) if i == 1 else ()))
    for i, (p, yaw, tilt, w, l, t, cut) in enumerate((((.090, -.200, .008), -1.4, (.12, .06), .20, .20, .046, .30), ((-.115, .050, .010), 3.6, (.04, .16), .19, .21, .046, .40), ((-.060, .250, .010), -1.9, (-.10, .10), .23, .20, .044, .35), ((.115, .275, .008), -.9, (-.10, .10), .16, .18, .038, .45), ((-.005, .150, .062), -1.3, (-.10, .20), .20, .20, .046, .25), ((.010, -.325, .008), -1.6, (.05, .12), .14, .14, .038, .30))): cake(k, p, yaw, tilt, w, l, t, 7, i, .72, cut)
    k.collide((.29, .14, 0), (.71, .86, .15))

# ---- parts, one model a piece ----
def brick(k):
    """1.5 l: .12 x .25 x .05, with a hollow in its upper face, as a mould leaves it."""
    w, d, h, c = .06, .125, .050, .006; ring = lambda a, z, b=0: [C + Vector((x * (w - a), y * (d - a - b), z)) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    k.loft([ring(c, 0), ring(0, c), ring(0, h - c), ring(c, h), ring(.034, h, .020), ring(.040, h - .006, .020)], "firebrick", heat=.52); k.collide((.44, .375, 0), (.56, .625, .05))

def iron_bloom(k):
    """5 l: a torn, spongy cake, .28 long: grains of iron grown together, hotter hollows between them, slag and rust on the skin."""
    r = k.dice("bloom 3").uniform; blobs = [(Vector((r(-1, 1), r(-1, 1), r(-.7, .7))).normalized() * r(.050, .080), r(.030, .056)) for _ in range(26)] + [(Vector((0, 0, 0)), .074)]; b = bmesh.new(); bmesh.ops.create_icosphere(b, subdivisions=3, radius=1); hollow = {}
    for v in b.verts:
        n = v.co.normalized(); far = max(n.dot(c) + math.sqrt(R * R - c.length_squared + n.dot(c) ** 2) if R * R - c.length_squared + n.dot(c) ** 2 > 0 else 0 for c, R in blobs); hollow[v] = max(0, 1 - (far - .072) / .036); v.co = Vector((n.x * 1.08, n.y * 1.31, n.z * .87)) * far * r(.85, 1.13)
    low = min(v.co.z for v in b.verts); lift = C - Vector((0, 0, low)); skin = {}
    for f in b.faces: q = f.calc_center_median(); deep = sum(hollow[v] for v in f.verts) / 3; m = "scale" if deep > .62 else "rust" if math.sin(q.x * 47 + 1) + math.sin(q.y * 39) + math.sin(q.z * 53 + 2) + r(-.7, .7) > .25 else "cast_iron"; skin.setdefault(m, []).append(f)
    for m, faces in skin.items():
        used = list({v: 0 for f in faces for v in f.verts}); at = {v: i for i, v in enumerate(used)}; heat, soot = (iter([a + c * min(1, hollow[v]) for v in used]) for a, c in ((.72, .20), (0, .70))); k.add([v.co + lift for v in used], [[at[v] for v in f.verts] for f in faces], m, heat=lambda p, h=heat: next(h), soot=lambda p, h=soot: next(h), tone=.8, back=False)
    out = sorted((v for v in b.verts if v.co.z > low + .050), key=lambda v: hollow[v] + r(0, .9))[:9]                  # crumbs of slag and iron that stuck to it
    for i, v in enumerate(out): w = [r(.030, .052) for _ in range(3)]; q = Matrix.Rotation(r(0, tau), 3, v.co.normalized()); P = [lift + v.co * .97 + q @ Vector((x * w[0] / 2 * r(.6, 1.2), y * w[1] / 2 * r(.6, 1.2), z * w[2] / 2 * r(.6, 1.2))) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]; up = Vector((0, 0, max(0, .001 - min(o.z for o in P)))); hull(k, [o + up for o in P], ("rust", "scale", "rust")[i % 3], heat=.80, tone=r(0, 1))
    b.free(); k.collide((.375, .34, 0), (.625, .66, .19))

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
            x, y = .5 + sx * .108, .5 + sy * .172; k.rod((x, y, .010), (x, y, .292), .0085, "steel", n=6, bevel=0, heat=.3); [k.rod((x, y, a), (x, y, b), .017, "steel", n=6, bevel=0, heat=.3) for a, b in ((.279, .290), (.257, .269), (.011, .022))]
    k.collide((.365, .30, 0), (.635, .70, .292))

def coil(k):
    """8 kg, 2 l: a core of iron plates and round it copper wire between two cheeks. .22 long."""
    for i, x in enumerate((-.021, -.0105, 0, .0105, .021)): k.box((.0098, .220, .042 + .004 * (i % 2)), "steel", at=(.5 + x, .5, .030 - .002 * (i % 2)), bevel=0)
    for s in (-1, 1): k.box((.104, .010, .104), "slate", at=(.5, .5 + s * .080, 0), bevel=0)
    turns, V, F, m = 9, [], [], 8
    for i in range(turns * 2 + 1):
        y = -.075 + .150 * i / (turns * 2); q = .046 if i % 2 else .040; V += [C + Vector((x * q, y, .052 + z * q)) for x, z in ((-1, -.55), (-.55, -1), (.55, -1), (1, -.55), (1, .55), (.55, 1), (-.55, 1), (-1, .55))]
    k.add(V, [[i * m + j, i * m + (j + 1) % m, (i + 1) * m + (j + 1) % m, (i + 1) * m + j][::-1] for i in range(turns * 2) for j in range(m)], "copper", back=False); k.collide((.448, .39, 0), (.552, .61, .104))

ALL = dict(timber=timber, clay=clay, limestone=limestone, hematite_ore=hematite_ore, crushed_hematite=crushed_hematite, native_copper=native_copper, charcoal=charcoal, quicklime=quicklime, slag=slag, brick=brick, iron_bloom=iron_bloom, wrought_iron_bar=wrought_iron_bar, iron_plate=iron_plate, iron_rod=iron_rod, soft_copper=soft_copper, copper_wire=copper_wire, frame=frame, coil=coil)
PIECES = {"item_" + n: dict(cells=(1, 1, 1), build=f, triangles=500, item=True) for n, f in ALL.items()}
LAYOUT = [("item_" + n, ((i % 6) * .62, (i // 6) * .92, 0), 0) for i, n in enumerate(ALL)]
