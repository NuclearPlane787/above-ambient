"""Runs inside the game on /Game/Maps/World, without a window and without graphics, started by check-world.ps1.

It compares what the player really stands on, bumps into and walks over with the exported map:

  ground      a line straight down at 4,096 of height.png's own points, at every site, every deposit and the start
  formations  lines onto 60 triangles of each formation, from outside, where the .glb file and world.json put them;
              its foot on the ground, its open edges under the ground; the way The Anvil's long horn points
  walks       the game's own character, walkable ground set to 35 degrees, walks the trails by its own movement:
              nothing but the direction is given, once a frame. Where it stops is written down.

Nothing here reads what the build script did: places are worked out from the export alone (world_data.py).
The environment variable AA_WORLD holds JSON: export, out, trails ("asked" or "all"), and walk, a line on the map
to walk instead of everything else.
"""

import json
import math
import os
import sys
import time
import traceback

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import world_data as data

JOB = json.loads(os.environ["AA_WORLD"])
EXPORT, OUT = JOB["export"], JOB["out"]
WALKABLE_DEG = 35.0
MOST_FRAMES = 3000000            # a cap, next to the time cap of check-world.ps1

report = {"checks": [], "ground": {}, "formations": [], "walks": [], "problems": []}
clock = time.time()
world_map = data.load(EXPORT)
level = unreal.find_object(None, "/Game/Maps/World.World")
trace_line = unreal.SystemLibrary.line_trace_single
SEEN = unreal.TraceTypeQuery.ECC_VISIBILITY
NO_DRAWING = unreal.DrawDebugTrace.NONE


def say(text):
    unreal.log("world: %6.1f s  %s" % (time.time() - clock, text))


def check(name, passed, detail):
    report["checks"].append({"name": name, "passed": bool(passed), "detail": detail})
    say(("PASS  " if passed else "FAIL  ") + name + ": " + detail)


def vector(x, y, z):
    """A place on the map in metres as a vector of Unreal."""
    return unreal.Vector(*data.to_unreal(x, y, z))


def hit(start, end, ignored):
    """What a line from one place to another meets first: a dictionary, or None."""
    found = trace_line(level, start, end, SEEN, True, ignored, NO_DRAWING, True)
    if not found:
        return None
    values = found.to_tuple()
    return {"point": values[5], "normal": values[7], "actor": values[9], "component": values[10]} if values[0] else None


def slope(normal):
    return math.degrees(math.acos(max(-1.0, min(1.0, normal.z))))


class Scene:
    """The actors of the map, by what they are."""

    def __init__(self):
        self.pawn = unreal.GameplayStatics.get_player_pawn(level, 0)
        self.meshes = {}
        for actor in unreal.GameplayStatics.get_all_actors_of_class(level, unreal.StaticMeshActor):
            mesh = actor.static_mesh_component.get_editor_property("static_mesh")
            self.meshes[mesh.get_name()] = actor
        self.not_ground = list(self.meshes.values()) + [self.pawn]

    def ground(self, x, y):
        """The height of the bare land in metres and its normal, or None."""
        found = hit(vector(x, y, 1500.0), vector(x, y, -100.0), self.not_ground)
        return (found["point"].z / 100.0, found["normal"]) if found else None


# ---- ground ----

def check_ground(scene):
    samples, heights = data.read_height(EXPORT, world_map)
    half = world_map["size_m"] / 2.0
    step = world_map["size_m"] / (samples - 1)
    worst, total, count, holes = (0.0, None), 0.0, 0, 0
    for r in range(16, samples - 1, 31):
        for c in range(16, samples - 1, 31):
            x, y = -half + c * step, half - r * step
            found = scene.ground(x, y)
            if found is None:
                holes += 1
                continue
            off = abs(found[0] - heights(r, c))
            total += off
            count += 1
            if off > worst[0]:
                worst = (off, (x, y))
    report["ground"]["points"] = {"count": count, "holes": holes, "mean_m": round(total / max(1, count), 4), "worst_m": round(worst[0], 4), "worst_at": worst[1]}
    check("the land has the heights of height.png", holes == 0 and worst[0] < 0.05,
          "%d points, off by %.1f cm at most, %.1f cm on average, %d holes" % (count, worst[0] * 100, total / max(1, count) * 100, holes))
    for what in ("sites", "deposits"):
        rows = []
        for one in world_map[what]:
            found = scene.ground(one["x"], one["y"])
            rows.append({"id": one["id"], "x": one["x"], "y": one["y"], "given_m": one["z"], "ground_m": round(found[0], 3) if found else None,
                         "off_m": round(found[0] - one["z"], 3) if found else None})
        report["ground"][what] = rows
        off = sorted(((abs(row["off_m"]) if row["off_m"] is not None else 999.0, row["id"]) for row in rows), reverse=True)
        beyond = [one for one in off if one[0] > 0.5]
        check("the ground is within 0.5 m of the given height at all %s" % what, not beyond, "%d of %d %s; worst: %s" % (
            len(rows) - len(beyond), len(rows), what, ", ".join("%s %.2f m" % (name, metres) for metres, name in off[:3])))
        # Whose fault: the given height against height.png's own sample next to the place. No Unreal in this one.
        nearest = max(abs(heights(math.floor((half - one["y"]) / step + 0.5), math.floor((one["x"] + half) / step + 0.5)) - one["z"]) for one in world_map[what])
        report["ground"][what + "_from_nearest_sample_m"] = round(nearest, 3)
        say("note  the given heights of the %s are those of the sample next to them, off by %.2f m at most" % (what, nearest))
    flats = []
    for one in world_map["sites"]:
        # A site's whole flat, not only its middle: nine points, a tenth inside its edge. Its long side lies along its heading.
        turn = math.radians(one["heading_deg"])
        along, across = one["flat_m"][0] * 0.45, one["flat_m"][1] * 0.45
        most = 0.0
        for i in (-1, 0, 1):
            for j in (-1, 0, 1):
                x = one["x"] + i * along * math.sin(turn) + j * across * math.cos(turn)
                y = one["y"] + i * along * math.cos(turn) - j * across * math.sin(turn)
                found = scene.ground(x, y)
                most = max(most, abs(found[0] - one["z"]) if found else 999.0)
        flats.append({"id": one["id"], "worst_m": round(most, 2)})
    report["ground"]["flats"] = flats
    worst_flat = max(flats, key=lambda flat: flat["worst_m"])
    say("note  the sites' whole flats: worst corner %.2f m off, at %s" % (worst_flat["worst_m"], worst_flat["id"]))


# ---- formations ----

def turned(one, corner):
    """A corner of a formation's file (east, north, up from its foot, not turned) as a place on the map: clockwise by its bearing."""
    a = math.radians(one["yaw_deg"])
    east, north, up = corner
    return (one["x"] + east * math.cos(a) + north * math.sin(a), one["y"] - east * math.sin(a) + north * math.cos(a), one["z"] + up)


def pieces_and_rim(corners, triangles):
    """The separate pieces of a mesh, each a list of corners, and the corners along its open edges: edges that only one triangle has."""
    same, name = {}, []
    for corner in corners:
        name.append(same.setdefault(tuple(round(v, 3) for v in corner), len(same)))
    place = {name[i]: corner for i, corner in enumerate(corners)}
    seen, parent = {}, list(range(len(same)))

    def top(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for a, b, c in triangles:
        for p, q in ((a, b), (b, c), (c, a)):
            edge = (min(name[p], name[q]), max(name[p], name[q]))
            seen[edge] = seen.get(edge, 0) + 1
            parent[top(name[p])] = top(name[q])
    pieces = {}
    for i in place:
        pieces.setdefault(top(i), []).append(place[i])
    return list(pieces.values()), [place[i] for i in {i for edge, count in seen.items() if count == 1 for i in edge}]


def over_ground(scene, one, corner):
    """How far a corner of a formation is over the ground there, in metres, and where it is on the map."""
    x, y, z = turned(one, corner)
    found = scene.ground(x, y)
    return z - found[0] if found else -999.0, x, y, z


def check_formations(scene):
    known = {"trunk", "causeway"}      # their rock ends under water, above the sea bed: known since the export was made
    placed, feet, gaping = 0, [], []
    wanted = [one for one in world_map["formations"] if "file" in one]
    for one in wanted:
        corners, _, triangles = data.read_glb(os.path.join(EXPORT, one["file"]))
        actor = scene.meshes.get(one["id"])
        row = {"id": one["id"], "name": one["name"], "there": actor is not None}
        report["formations"].append(row)
        if actor is None:
            continue
        component = actor.static_mesh_component
        met = 0
        sample = [triangles[int(i * len(triangles) / 60.0)] for i in range(60)]
        for triangle in sample:
            a, b, c = (turned(one, corners[i]) for i in triangle)
            u, v = [q - p for p, q in zip(a, b)], [q - p for p, q in zip(a, c)]
            normal = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
            size = math.sqrt(sum(n * n for n in normal)) or 1.0
            normal = [n / size for n in normal]
            middle = [(p + q + r) / 3.0 for p, q, r in zip(a, b, c)]
            start, end = (vector(*[m + n * reach for m, n in zip(middle, normal)]) for reach in (0.3, -0.3))
            found = component.line_trace_component(start, end, True, False, False)
            met += bool(found) and (found[0] - vector(*middle)).length() < 5.0
        row.update(lines=len(sample), met=met)
        placed += met >= len(sample) * 0.9
        row["foot_over_ground_m"] = round(one["z"] - scene.ground(one["x"], one["y"])[0], 2)
        feet.append((abs(row["foot_over_ground_m"]), one["name"], one["id"]))
        pieces, edge = pieces_and_rim(corners, triangles)
        gaps = [(min(over_ground(scene, one, corner)[0] for corner in piece), len(piece)) for piece in pieces]
        row["pieces"] = len(pieces)
        row["pieces_in_the_air"] = [{"corners": count, "over_ground_m": round(gap, 1)} for gap, count in gaps if gap > 0.0]
        high = sorted((over_ground(scene, one, corner) for corner in edge), reverse=True)
        row["open_edge_corners"] = len(high)
        row["open_edge_in_the_air"] = sum(1 for corner in high if corner[0] > 0.0)
        if row["open_edge_in_the_air"]:
            row["open_edge_highest"] = {"over_ground_m": round(high[0][0], 2), "at": [round(v, 1) for v in high[0][1:]]}
            gaping.append((high[0][0], one["name"], one["id"]))
    check("every formation is where the export puts it, turned the right way and solid", placed == len(wanted),
          "%d of %d; %d of %d lines from outside met the rock within 5 cm of where the file has it" % (
              placed, len(wanted), sum(r.get("met", 0) for r in report["formations"]), sum(r.get("lines", 0) for r in report["formations"])))
    far = [one for one in sorted(feet, reverse=True) if one[0] > 0.5]
    check("every formation's foot is within 0.5 m of the ground (The Trunk is known)", not [one for one in far if one[2] not in known],
          "%d of %d; the others: %s" % (len(feet) - len(far), len(feet), ", ".join("%s %.2f m" % (name, metres) for metres, name, _ in far) or "none"))
    gaping.sort(reverse=True)
    check("no formation has an open edge above the ground (The Causeway is known)", not [one for one in gaping if one[2] not in known],
          "%d of %d have none; the others: %s" % (len(wanted) - len(gaping), len(wanted), ", ".join("%s %.1f m" % (name, metres) for metres, name, _ in gaping) or "none"))
    loose = ["%s %d" % (row["name"], len(row["pieces_in_the_air"])) for row in report["formations"] if row.get("pieces_in_the_air")]
    say("note  pieces of rock or ice that touch neither the ground nor the rest: " + (", ".join(loose) or "none"))
    check_anvil(scene)


def check_anvil(scene):
    one = next(f for f in world_map["formations"] if f["id"] == "anvil")
    corners, _, _ = data.read_glb(os.path.join(EXPORT, one["file"]))
    high = [turned(one, corner) for corner in corners if corner[2] > 0.6 * one["height_m"]]
    tip = max(high, key=lambda p: math.hypot(p[0] - one["x"], p[1] - one["y"]))
    given = math.degrees(math.atan2(tip[0] - one["x"], tip[1] - one["y"])) % 360.0
    others = [actor for name, actor in scene.meshes.items() if name != "anvil"] + [scene.pawn]
    far = (0.0, 0.0, 0.0)
    for bearing in range(0, 360, 1):
        a = math.radians(bearing)
        for height in range(int(0.6 * one["height_m"]), int(one["height_m"]) + 1):
            z = one["z"] + height
            found = hit(vector(one["x"] + 60 * math.sin(a), one["y"] + 60 * math.cos(a), z), vector(one["x"], one["y"], z), others)
            if found and found["actor"] == scene.meshes.get("anvil"):
                reach = math.hypot(found["point"].x / 100.0 - one["x"], -found["point"].y / 100.0 - one["y"])
                far = max(far, (reach, float(bearing), height))
    off = abs((far[1] - given + 180.0) % 360.0 - 180.0)
    report["anvil"] = {"given_deg": round(given, 1), "found_deg": far[1], "reach_m": round(far[0], 1), "height_m": far[2]}
    check("The Anvil's long horn points the right way", far[0] > 0 and off <= 2.0,
          "to %.0f degrees, %.1f m from its foot, felt out from all sides; %.1f degrees by the file" % (far[1], far[0], given))


# ---- walks ----

class Path:
    """A line on the map in metres, measured along."""

    def __init__(self, points):
        self.points = [(float(p[0]), float(p[1])) for p in points]
        self.far = [0.0]
        for a, b in zip(self.points, self.points[1:]):
            self.far.append(self.far[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
        self.length = self.far[-1]
        self.piece = 0

    def at(self, s):
        s = max(0.0, min(self.length, s))
        i = 0
        while i < len(self.far) - 2 and self.far[i + 1] < s:
            i += 1
        a, b = self.points[i], self.points[i + 1]
        t = (s - self.far[i]) / ((self.far[i + 1] - self.far[i]) or 1.0)
        return a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t

    def nearest(self, x, y, start, reach):
        """How far along the path its nearest point is, among those from start to start + reach, and how far off it."""
        best = (1e9, start)
        for i, (a, b) in enumerate(zip(self.points, self.points[1:])):
            if self.far[i + 1] < start or self.far[i] > start + reach:
                continue
            size = (self.far[i + 1] - self.far[i]) or 1.0
            t = max(0.0, min(1.0, ((x - a[0]) * (b[0] - a[0]) + (y - a[1]) * (b[1] - a[1])) / (size * size)))
            px, py = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
            s = max(start, min(start + reach, self.far[i] + t * size))
            best = min(best, (math.hypot(x - px, y - py), s))
        return best[1], best[0]


class Waters:
    """How deep the water is at a place, by the lines and outlines in world.json."""

    def __init__(self):
        self.rivers = [(w["name"], w["line"], Path([p[:2] for p in w["line"]])) for w in world_map["water"] if w["kind"] == "river"]
        self.lakes = [(w["name"], w["polygon"], w["surface_m"]) for w in world_map["water"] if w["kind"] == "lake" and not w["frozen"]]

    @staticmethod
    def inside(x, y, polygon):
        odd = False
        for (ax, ay), (bx, by) in zip(polygon, polygon[1:] + polygon[:1]):
            if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax:
                odd = not odd
        return odd

    def depth(self, x, y, ground):
        if ground < 0.0:
            return -ground, "the sea"
        for name, polygon, surface in self.lakes:
            if surface > ground and self.inside(x, y, polygon):
                return surface - ground, name
        for name, line, path in self.rivers:
            s, off = path.nearest(x, y, 0.0, path.length)
            i = max(0, min(len(line) - 2, next((k for k in range(len(line) - 1) if path.far[k + 1] >= s), 0)))
            t = (s - path.far[i]) / ((path.far[i + 1] - path.far[i]) or 1.0)
            if off <= (line[i][3] + (line[i + 1][3] - line[i][3]) * t) * 0.5:
                surface = line[i][2] + (line[i + 1][2] - line[i][2]) * t
                if surface > ground:
                    return surface - ground, name
        return 0.0, ""


class Walk:
    """The character walks along a path. It stops where it gets no metre further in 3 seconds; then it tries the ground
    beside the trail, and if that fails too it is carried 5 m on, so that the walk finds the next stop as well."""
    AHEAD_M, PATIENCE_S, CARRY_M, MOST_STOPS = 3.0, 3.0, 5.0, 40
    BESIDE_M = (4.0, -4.0, 9.0, -9.0)

    def __init__(self, scene, waters, name, points):
        self.scene, self.waters, self.path = scene, waters, Path(points)
        self.s = 0.0                    # how far along the path the character has come
        self.best = (0.0, 0.0)          # the furthest it was, and when
        self.time = self.since_look = 0.0
        self.detour = None
        self.row = {"name": name, "length_m": round(self.path.length), "stops": [], "steepest_deg": 0.0, "steepest_at": None, "wade_m": 0.0, "wade_at": None,
                    "wades": {}, "off_trail_m": 0.0, "falling_s": 0.0, "arrived": False, "feet_m": None}

    def put(self, s):
        x, y = self.path.at(s)
        z = self.scene.ground(x, y)[0]
        self.scene.pawn.set_actor_location(vector(x, y, z + 0.95), False, True)
        self.scene.move.stop_movement_immediately()

    def begin(self):
        self.put(0.0)

    def place(self):
        here = self.scene.pawn.get_actor_location()
        return here.x / 100.0, -here.y / 100.0, here.z / 100.0 - 0.9

    def tick(self, seconds):
        """One frame. Returns False at the end of the walk."""
        self.time += seconds
        x, y, z = self.place()
        self.s, off = self.path.nearest(x, y, self.s, 12.0)
        if self.s > self.best[0] + 1.0:
            self.best = (self.s, self.time)
        falling = self.scene.move.get_editor_property("movement_mode") == unreal.MovementMode.MOVE_FALLING
        self.row["falling_s"] += seconds if falling else 0.0
        self.since_look += seconds
        if self.since_look >= 0.2:
            self.look(x, y, z, off)
        if self.s >= self.path.length - 1.0:
            self.row["arrived"] = True
            return False
        if self.detour:
            if self.s > self.detour["from"] + 6.0 and off < 2.0:
                self.row["stops"][-1]["way_round_m"] = self.detour["beside"]
                self.detour = None
            elif self.time > self.detour["until"]:
                return self.next_detour()
        elif self.time - self.best[1] > self.PATIENCE_S:
            self.stopped(x, y, z)
            if len(self.row["stops"]) >= self.MOST_STOPS:
                return False
        self.steer(x, y)
        return True

    def look(self, x, y, z, off):
        self.since_look = 0.0
        low, high = self.row["feet_m"] or (z, z)
        self.row["feet_m"] = [round(min(low, z), 1), round(max(high, z), 1)]
        self.row["off_trail_m"] = max(self.row["off_trail_m"], round(off, 2)) if not self.detour else self.row["off_trail_m"]
        found = self.scene.ground(x, y)
        if not found:
            return
        steep = slope(found[1])
        if steep > self.row["steepest_deg"]:
            self.row.update(steepest_deg=round(steep, 1), steepest_at=[round(x), round(y)])
        depth, name = self.waters.depth(x, y, found[0])
        if depth > 0.05:
            self.row["wades"][name] = round(max(depth, self.row["wades"].get(name, 0.0)), 2)
        if depth > self.row["wade_m"]:
            self.row.update(wade_m=round(depth, 2), wade_at=[round(x), round(y)])

    def steer(self, x, y):
        tx, ty = self.path.at(self.s + self.AHEAD_M)
        if self.detour:
            ax, ay = self.path.at(self.s)
            size = math.hypot(tx - ax, ty - ay) or 1.0
            beside = self.detour["beside"] if self.s < self.detour["from"] + 5.0 else 0.0
            tx, ty = tx + (ty - ay) / size * beside, ty - (tx - ax) / size * beside
        dx, dy = tx - x, ty - y
        size = math.hypot(dx, dy) or 1.0
        self.scene.pawn.add_movement_input(unreal.Vector(dx / size, -dy / size, 0.0), 1.0)

    def stopped(self, x, y, z):
        tx, ty = self.path.at(self.s + self.AHEAD_M)
        size = math.hypot(tx - x, ty - y) or 1.0
        dx, dy = (tx - x) / size, (ty - y) / size
        here, ahead = self.scene.ground(x, y), self.scene.ground(x + dx, y + dy)
        stop = {"at": [round(x, 1), round(y, 1), round(z, 1)], "after_m": round(self.s, 1), "bearing_deg": round(math.degrees(math.atan2(dx, dy)) % 360),
                "slope_here_deg": round(slope(here[1]), 1) if here else None, "slope_1m_ahead_deg": round(slope(ahead[1]), 1) if ahead else None,
                "rise_1m_ahead_m": round(ahead[0] - here[0], 2) if here and ahead else None, "against": "the land"}
        for height in (0.3, 0.9, 1.6):
            found = hit(vector(x, y, z + height), vector(x + dx * 1.5, y + dy * 1.5, z + height), [self.scene.pawn])
            if found:
                mesh = next((name for name, actor in self.scene.meshes.items() if actor == found["actor"]), None)
                stop.update(against=mesh or "the land", wall_deg=round(slope(found["normal"]), 1), wall_height_m=height)
                break
        self.row["stops"].append(stop)
        self.left = list(self.BESIDE_M)
        self.stop_at = self.s
        self.next_detour()

    def next_detour(self):
        if self.left:
            beside = self.left.pop(0)
            self.detour = {"from": self.stop_at, "beside": beside, "until": self.time + 8.0}
            self.s = self.stop_at
        else:
            self.detour = None
            self.row["stops"][-1]["carried_m"] = self.CARRY_M
            self.s = self.stop_at + self.CARRY_M
            self.put(self.s)
        self.best = (self.s, self.time)
        return True

    def end(self):
        self.row.update(seconds=round(self.time), walked_m=round(self.s), falling_s=round(self.row["falling_s"], 1))
        report["walks"].append(self.row)
        low, high = self.row["feet_m"] or (0.0, 0.0)
        say("walk  %s: %s, %d of %d m in %d s of the game, %d stops, steepest ground %.0f degrees, deepest wade %.1f m, feet %.0f to %.0f m over the sea" % (
            self.row["name"], "arrived" if self.row["arrived"] else "did NOT arrive", self.s, self.path.length, self.time, len(self.row["stops"]),
            self.row["steepest_deg"], self.row["wade_m"], low, high))
        for stop in self.row["stops"]:
            say("        stop %s" % json.dumps(stop))


def plan_walks():
    """The two walks of the spec: from the station, and over the last metres to the middle of the flat. With "all", every other trail too."""
    if JOB.get("walk"):
        return [("the line asked for", JOB["walk"], True)]
    trails = {trail["id"]: trail["line"] for trail in world_map["trails"]}
    site = {one["id"]: (one["x"], one["y"]) for one in world_map["sites"]}
    start = (world_map["start"]["x"], world_map["start"]["y"])
    first = trails["to_west_flat"]
    branch = trails["to_steelworks"]
    fork = min(range(len(first)), key=lambda i: math.hypot(first[i][0] - branch[0][0], first[i][1] - branch[0][1]))
    walks = [("station to the West valley flat", [start] + first + [site["west_flat"]], True),
             ("station to the Steelworks flat", [start] + first[:fork + 1] + branch + [site["steelworks"]], True)]
    if JOB.get("trails") == "all":
        walks += [(trail["name"] + " (" + trail["id"] + ")", trail["line"], False) for trail in world_map["trails"] if trail["id"] not in ("to_west_flat", "to_steelworks")]
        walks += [(trail["name"] + " back", list(reversed(trail["line"])), False) for trail in world_map["trails"]]
    return walks


class Runner:
    def __init__(self):
        self.handle = None
        self.frames = 0
        self.last = None
        self.work = self.run()

    def start(self):
        unreal.EditorPythonScripting.set_keep_python_script_alive(True)
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def tick(self, _):
        try:
            self.frames += 1
            if self.frames > MOST_FRAMES:
                raise RuntimeError("over the cap of %d frames" % MOST_FRAMES)
            next(self.work)
        except StopIteration:
            self.finish()
        except Exception:
            report["problems"].append(traceback.format_exc())
            unreal.log_error("world: " + traceback.format_exc())
            self.finish()

    def run(self):
        """All the work; each yield lets the game go on by one frame."""
        for _ in range(20):
            yield
        scene = Scene()
        if scene.pawn is None:
            raise RuntimeError("the game has no player")
        scene.move = scene.pawn.get_editor_property("character_movement")
        start = scene.pawn.get_actor_location()
        ground = scene.ground(start.x / 100.0, -start.y / 100.0)[0]
        check("the player stands at the field station", math.hypot(start.x / 100.0 - world_map["start"]["x"], -start.y / 100.0 - world_map["start"]["y"]) < 1.0
              and abs(start.z / 100.0 - 0.9 - ground) < 0.1, "at (%.0f, %.0f), feet %.2f m over the ground" % (start.x / 100.0, -start.y / 100.0, start.z / 100.0 - 0.9 - ground))
        if not JOB.get("walk"):
            check_ground(scene)
            yield
            check_formations(scene)
            yield
        scene.move.set_walkable_floor_angle(WALKABLE_DEG)
        report["walker"] = {"walkable_deg": round(scene.move.get_walkable_floor_angle(), 1), "speed_cm_s": scene.move.get_editor_property("max_walk_speed"),
                            "step_cm": scene.move.get_editor_property("max_step_height")}
        waters = Waters()
        for name, points, asked in plan_walks():
            walk = Walk(scene, waters, name, points)
            walk.begin()
            before = unreal.GameplayStatics.get_time_seconds(level)
            yield
            while True:
                now = unreal.GameplayStatics.get_time_seconds(level)
                if not walk.tick(now - before):
                    break
                before = now
                yield
            walk.end()
            if asked:
                check("walk: " + name, walk.row["arrived"] and not walk.row["stops"],
                      "%d m, %d stops, steepest ground %.0f degrees, deepest wade %.1f m" % (walk.s, len(walk.row["stops"]), walk.row["steepest_deg"], walk.row["wade_m"]))

    def finish(self):
        unreal.unregister_slate_post_tick_callback(self.handle)
        report["seconds"] = round(time.time() - clock, 1)
        report["frames"] = self.frames
        with open(os.path.join(OUT, "checks.json"), "w", encoding="utf-8") as file:
            json.dump(report, file, indent=1)
        say("done")
        unreal.EditorPythonScripting.set_keep_python_script_alive(False)


Runner().start()
