"""Reads the exported map ("Three summits", world/export/ of the map's own repository) for the scripts beside this file.

Plain Python, no Unreal and no other packages, so that it runs inside Unreal and outside of it.

The export counts in metres: x east, y north, z up from the sea. Unreal here counts in centimetres with X east, Y SOUTH, Z up,
because the first row of height.png is the north edge. to_unreal() is the only place that knows this.
"""

import json
import math
import os
import struct
import zlib

# One flat colour for each kind of country, as sRGB. PLACEHOLDERS: the ground and snow colours of the map's own planner, mixed
# at the kind's mean temperature, less loud (this sun and exposure make them brighter), and pulled apart a little where two
# neighbours came out the same.
KINDS = {
    "blue_ice": "b5cad9", "fellfield": "b0b1b0", "pine_valley": "e4eaf2", "dwarf_pine": "c0c9c3", "tundra": "97998c",
    "russet": "776a62", "bleached": "99907b", "birch": "8c8861", "larch": "7e715d", "sage": "a1a397", "cold_desert": "afa290",
    "heather": "70636a", "green_cliffs": "607552", "meadow": "7e8a61", "steppe": "aba583", "gold_grass": "9f9074",
    "gallery": "73754d", "cinder": "453c37", "black_shore": "55524c", "dune_grass": "bab291", "cold_shore": "8e9293",
}
# Water, in the same way, with a roughness.
WATERS = {"sea": ("20394a", 0.12), "lake": ("2a464f", 0.10), "river": ("3b535a", 0.14), "ice": ("b9d3df", 0.18)}

SEA_REACH_M = 60000.0     # how far the sea goes on past the middle of the map: out to a horizon
LAKE_GROW_M = 3.0         # a lake's surface goes on this far into its shore, so that no gap shows
RIVER_GROW = 0.75         # half a river's surface, as a share of its width: 0.5 ends at the water's edge, the rest lies in the bank
RIVER_SINK_M = 0.05       # where a river runs level with the water it leaves or joins, it lies this much under it: no flicker


def linear(srgb):
    """'rrggbb' to three linear numbers from 0 to 1."""
    channels = [int(srgb[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in channels)


def to_unreal(x, y, z=0.0):
    """A place on the map in metres as Unreal's centimetres."""
    return x * 100.0, -y * 100.0, z * 100.0


def load(folder):
    with open(os.path.join(folder, "world.json"), encoding="utf-8") as file:
        return json.load(file)


def read_grey(path, samples, wide):
    """A grey PNG without any other package: its rows as bytes, `wide` bytes for each sample, the high one first."""
    with open(path, "rb") as file:
        png = file.read()
    name = os.path.basename(path)
    if png[:8] != b"\x89PNG\r\n\x1a\n":
        raise RuntimeError(name + " is no PNG")
    at, packed = 8, []
    while at < len(png):
        size, kind = struct.unpack_from(">I4s", png, at)
        body = png[at + 8:at + 8 + size]
        if kind == b"IHDR":
            columns, high, depth, colour, _, _, interlace = struct.unpack(">2I5B", body)
            if (columns, high) != (samples, samples) or (depth, colour, interlace) != (8 * wide, 0, 0):
                raise RuntimeError("%s: %d x %d, %d bits, colour type %d; %d x %d and %d bits grey expected" % (name, columns, high, depth, colour, samples, samples, 8 * wide))
        elif kind == b"IDAT":
            packed.append(body)
        at += 12 + size
    raw = zlib.decompress(b"".join(packed))
    row = samples * wide
    rows, above = [], bytearray(row)
    for r in range(samples):
        start = r * (row + 1)
        how, line = raw[start], bytearray(raw[start + 1:start + 1 + row])
        if how == 1:
            for i in range(wide, row):
                line[i] = (line[i] + line[i - wide]) & 255
        elif how == 2:
            line = bytearray((a + b) & 255 for a, b in zip(line, above))
        elif how == 3:
            for i in range(row):
                line[i] = (line[i] + (((line[i - wide] if i >= wide else 0) + above[i]) >> 1)) & 255
        elif how == 4:
            for i in range(row):
                a, b, c = (line[i - wide] if i >= wide else 0), above[i], (above[i - wide] if i >= wide else 0)
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(line)
        above = line
    return rows


def read_height(folder, world):
    """height.png: how many samples a side, and a function (row, column) -> metres above the sea."""
    height = world["height"]
    rows = read_grey(os.path.join(folder, height["file"]), height["samples"], 2)
    low, span = height["min_m"], height["max_m"] - height["min_m"]
    return height["samples"], lambda r, c: (rows[r][2 * c] * 256 + rows[r][2 * c + 1]) / 65535.0 * span + low


# ---- shapes of the water ----

def area(polygon):
    """Twice the signed area; positive when the corners run anticlockwise seen on the map (north up)."""
    return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(polygon, polygon[1:] + polygon[:1]))


def crosses_itself(polygon):
    count = len(polygon)

    def side(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])

    for i in range(count):
        a, b = polygon[i], polygon[(i + 1) % count]
        for j in range(i + 2, count):
            if i == 0 and j == count - 1:
                continue
            c, d = polygon[j], polygon[(j + 1) % count]
            if side(a, b, c) * side(a, b, d) < 0 and side(c, d, a) * side(c, d, b) < 0:
                return True
    return False


def grown(polygon, metres):
    """The polygon with every side moved outwards; less far if it would cross itself. Returns it and how far it went."""
    points = [tuple(p[:2]) for p in polygon]
    if points[0] == points[-1]:
        points.pop()
    if area(points) < 0:
        points.reverse()
    for attempt in range(6):
        out = []
        for i, (x, y) in enumerate(points):
            (px, py), (nx, ny) = points[i - 1], points[(i + 1) % len(points)]
            tx, ty = nx - px, ny - py
            size = math.hypot(tx, ty) or 1.0
            out.append((x + ty / size * metres, y - tx / size * metres))
        if not crosses_itself(out):
            return out, metres
        metres *= 0.5
    return points, 0.0


def triangulate(polygon):
    """Ear clipping of a simple anticlockwise polygon: triples of corner numbers. Enough for the few hundred corners of a lake."""
    left = list(range(len(polygon)))
    triangles = []

    def side(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])

    guard = len(left) * len(left)
    i = 0
    while len(left) > 3 and guard > 0:
        guard -= 1
        a, b, c = left[i - 1], left[i % len(left)], left[(i + 1) % len(left)]
        pa, pb, pc = polygon[a], polygon[b], polygon[c]
        ear = side(pa, pb, pc) > 0 and not any(
            side(pa, pb, polygon[k]) >= 0 and side(pb, pc, polygon[k]) >= 0 and side(pc, pa, polygon[k]) >= 0
            for k in left if k not in (a, b, c))
        if ear:
            triangles.append((a, b, c))
            left.pop(i % len(left))
            i = max(0, i - 1)
        else:
            i = (i + 1) % len(left)
    if len(left) != 3:
        raise RuntimeError("could not cut a polygon of %d corners into triangles" % len(polygon))
    triangles.append(tuple(left))
    return triangles


def ribbon(line, half_width):
    """A river: two corners for each point of its line, at the height of its surface. line: [x, y, surface, width]."""
    corners = []
    for i, (x, y, surface, width) in enumerate(line):
        (px, py), (nx, ny) = line[max(0, i - 1)][:2], line[min(len(line) - 1, i + 1)][:2]
        tx, ty = nx - px, ny - py
        size = math.hypot(tx, ty) or 1.0
        reach = width * half_width
        corners.append((x - ty / size * reach, y + tx / size * reach, surface))     # its left bank, looking downstream
        corners.append((x + ty / size * reach, y - tx / size * reach, surface))
    triangles = []
    for i in range(len(line) - 1):
        a, b, c, d = 2 * i, 2 * i + 1, 2 * i + 2, 2 * i + 3
        triangles += [(a, b, c), (b, d, c)]
    return corners, triangles


def sea(half_map_m):
    """A flat sheet at height 0: a grid over the map and wide strips out to the horizon."""
    lines = [-SEA_REACH_M, -SEA_REACH_M / 4] + [half_map_m * 1.25 * (i / 8.0 - 1.0) for i in range(17)] + [SEA_REACH_M / 4, SEA_REACH_M]
    count = len(lines)
    corners = [(x, y, 0.0) for y in lines for x in lines]
    triangles = []
    for r in range(count - 1):
        for c in range(count - 1):
            a, b, d, e = r * count + c, r * count + c + 1, (r + 1) * count + c, (r + 1) * count + c + 1
            triangles += [(a, b, d), (b, e, d)]
    return corners, triangles


def water_surfaces(world):
    """Every sea, lake and river as a flat sheet: { id, name, look, solid, origin (map, metres), corners (from the origin), triangles }.

    A glacier has none: its ice is part of the ground.
    """
    sheets, notes = [], []
    level = {w["id"]: w["surface_m"] for w in world["water"] if w["kind"] in ("lake", "sea")}
    for water in world["water"]:
        kind = water["kind"]
        if kind == "sea":
            corners, triangles = sea(world["size_m"] / 2.0)
            look = "sea"
        elif kind == "lake":
            outline, far = grown(water["polygon"], LAKE_GROW_M)
            if far < LAKE_GROW_M:
                notes.append("%s: its outline could only be widened by %.1f m" % (water["name"], far))
            corners = [(x, y, float(water["surface_m"])) for x, y in outline]
            triangles = triangulate(outline)
            look = "ice" if water["frozen"] else "lake"
        elif kind == "river":
            corners, triangles = ribbon(water["line"], RIVER_GROW)
            corners = [(x, y, z - RIVER_SINK_M if any(abs(z - s) < 0.02 for s in level.values()) else z) for x, y, z in corners]
            look = "ice" if water["frozen"] else "river"
        else:
            continue
        if kind == "sea":
            origin = (0.0, 0.0, 0.0)
        else:
            origin = (round(sum(c[0] for c in corners) / len(corners)), round(sum(c[1] for c in corners) / len(corners)), 0.0)
        sheets.append({
            "id": water["id"], "name": water["name"], "look": look, "solid": bool(water["frozen"]), "origin": origin, "triangles": triangles,
            "corners": [(x - origin[0], y - origin[1], z - origin[2]) for x, y, z in corners],
        })
    return sheets, notes


def write_glb(path, name, corners, triangles):
    """One flat sheet as a glTF 2.0 file in metres, y up, like the formations: x east, y up, z south. All its normals look up."""
    positions = b"".join(struct.pack("<3f", x, z, -y) for x, y, z in corners)
    normals = struct.pack("<3f", 0.0, 1.0, 0.0) * len(corners)
    order = b"".join(struct.pack("<3I", *t) for t in triangles)
    places = [(x, z, -y) for x, y, z in corners]
    views = [(positions, 34962), (normals, 34962), (order, 34963)]
    offset, buffer_views = 0, []
    for data, target in views:
        buffer_views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(data), "target": target})
        offset += len(data)
    document = {
        "asset": {"version": "2.0", "generator": "Above Ambient, Tools/world"}, "scene": 0, "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0, "name": name}],
        "meshes": [{"name": name, "primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1}, "indices": 2, "material": 0, "mode": 4}]}],
        "materials": [{"name": "water", "pbrMetallicRoughness": {"metallicFactor": 0, "roughnessFactor": 0.1}}],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": len(corners), "type": "VEC3",
             "min": [min(p[i] for p in places) for i in range(3)], "max": [max(p[i] for p in places) for i in range(3)]},
            {"bufferView": 1, "componentType": 5126, "count": len(corners), "type": "VEC3"},
            {"bufferView": 2, "componentType": 5125, "count": 3 * len(triangles), "type": "SCALAR"}],
        "bufferViews": buffer_views, "buffers": [{"byteLength": offset}],
    }
    text = json.dumps(document).encode("utf-8")
    text += b" " * (-len(text) % 4)
    body = b"".join(data for data, _ in views)
    with open(path, "wb") as file:
        file.write(struct.pack("<3I", 0x46546C67, 2, 28 + len(text) + len(body)))
        file.write(struct.pack("<2I", len(text), 0x4E4F534A) + text)
        file.write(struct.pack("<2I", len(body), 0x004E4942) + body)


def read_glb(path):
    """The corners (x east, y north, z up, metres from the foot, not turned), colours and triangles of a formation's file."""
    with open(path, "rb") as file:
        data = file.read()
    size = struct.unpack_from("<I", data, 12)[0]
    document = json.loads(data[20:20 + size])
    start = 28 + size
    primitive = document["meshes"][0]["primitives"][0]

    def read(number):
        accessor = document["accessors"][number]
        view = document["bufferViews"][accessor["bufferView"]]
        letter = {5126: "f", 5125: "I", 5123: "H", 5121: "B"}[accessor["componentType"]]
        wide = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[accessor["type"]]
        flat = struct.unpack_from("<%d%s" % (accessor["count"] * wide, letter), data, start + view.get("byteOffset", 0) + accessor.get("byteOffset", 0))
        return flat if wide == 1 else [flat[i:i + wide] for i in range(0, len(flat), wide)]

    corners = [(x, -z, y) for x, y, z in read(primitive["attributes"]["POSITION"])]
    colours = [tuple(c / 65535.0 for c in rgba[:3]) for rgba in read(primitive["attributes"]["COLOR_0"])] if "COLOR_0" in primitive["attributes"] else []
    order = read(primitive["indices"])
    return corners, colours, [order[i:i + 3] for i in range(0, len(order), 3)]
