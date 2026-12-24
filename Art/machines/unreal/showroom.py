"""Builds /Game/Machines/Machines, the map that shows the machines. Runs inside Unreal (see in_unreal.py).

layout "rows"   for each machine a bay with five of it: at rest, frost 0.35, frost 0.65, frozen, running, each under its sign. Then all machines together, five times. A set, as the belts, stands together as its LAYOUT says.
layout "single" each machine by itself, 100 m from the next one, with no sign and nobody beside it, to be looked at from 2, 6 and 25 m: how does frost look? job["frost"] is its frost; without it there are four of each, at 0, 0.35, 0.65 and 1.
layout "field"  200 machines in view with belts between them, as instanced meshes, for the frame time.
layout "line"   one working line, put together port to port: LINE below. It fails if two ports do not meet.
In "rows" and "single" the floor is nearly as bright as the snow of the game's valley, so that the eye, and the pictures, take the machines for as dark or bright as they are there.
Everything stands on whole metres with its lowest corner on a grid point, as in the game; fronts face +y. Where to stand for a picture of
each is written to out/places.json as x,y,z,pitch,yaw for the game's -AAView."""
import json, math, os
import unreal

STATES = (("rest", "at rest", 0.0, 0.0), ("035", "frost 0.35", 0.0, 0.35), ("065", "frost 0.65", 0.0, 0.65), ("frozen", "frozen", 0.0, 1.0), ("running", "running", 1.0, 0.0))          # name, sign, heat, frost
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem); V = unreal.Vector
MAP = "Machines"
# What stands in the working line: a machine or piece, which of its ports joins, and what it joins: the number of an earlier one in this list and that one's port
LINE = [("drill",), ("belt_4", "in", 0, "ore"), ("crusher", "ore", 1, "out"), ("separator", "crushed ore", 2, "crushed ore"), ("belt_4", "in", 3, "rich ore"), ("blast_furnace", "ore", 4, "out")]
GOODS = {1: "item_hematite_ore", 4: "item_crushed_hematite"}          # what travels on the belts of that line, one a metre: the belt's number in LINE, the item

SIGN = .6          # how high a sign is, metres: its letters, 0.4 m, can be read from 15 m, where they are 26 pixels high in a picture 1920 wide
LAID = ("belts", "hot_belt", "pipes", "items")          # no machines: in the field of 200 the long pieces run along its rows, the others are left out

def cm(p): return V(p[0] * 100, p[1] * 100, p[2] * 100)

def shape(kind, at, size, material=None, label=None, hidden=False, rot=None):
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, cm(at), rot or unreal.Rotator()); c = a.static_mesh_component; c.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/" + kind)); a.set_actor_scale3d(V(*size))
    if material: c.set_material(0, material)
    if label: a.set_actor_label(label)
    if hidden: a.set_actor_hidden_in_game(True)
    return a

def person(at):
    """1.8 m tall, plain on purpose."""
    x, y, z = at; skin = unreal.load_asset("/Game/Machines/Look/M_Person")
    for s in (-1, 1): shape("Cylinder", (x + s * .10, y, z + .42), (.15, .15, .84), skin); shape("Cylinder", (x + s * .24, y, z + 1.13), (.10, .10, .56), skin)
    shape("Cylinder", (x, y, z + 1.13), (.34, .26, .62), skin); shape("Sphere", (x, y, z + 1.67), (.22, .22, .26), skin)

def sign(text, at, high):
    """A dark board with white words, `high` metres high, its lower edge on `at`, to be read from -y. Letters are half as wide as high and fill 0.7 of the board."""
    x, y, z = at; shape("Cube", (x, y + .06, z + high / 2), (len(text) * high * .46 + high * .5, .04, high), unreal.load_asset("/Game/Machines/Look/M_Board"), label="sign " + text)
    a = actors.spawn_actor_from_class(unreal.TextRenderActor, cm((x, y, z + high / 2)), unreal.Rotator(roll=0, pitch=0, yaw=-90)); t = a.text_render; t.set_text(text); t.set_world_size(high * 90); t.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER)
    t.set_vertical_alignment(unreal.VerticalTextAligment.EVRTA_TEXT_CENTER); t.set_text_render_color(unreal.Color(r=235, g=235, b=235, a=255))

def motion(part, t):
    """How far a moving part has gone (metres) and turned round its axis (degrees) at time t of its cycle, in its machine's space: kit/motion.py's pose(). This is what the game has to do."""
    m, a, w = part["motion"], V(*part["axis"]), math.tau * t; kind, up, L = m["kind"], (1 - math.cos(w)) / 2, unreal.MathLibrary; still = V(0, 0, 0)
    if kind == "turn": return still, 360 * t
    if kind == "swing": return still, m["degrees"] * math.sin(w)
    if kind == "rock": return still, m["degrees"] * up
    if kind == "slide": return a * (m["metres"] * up), 0
    if kind == "screw": return a * (m["metres"] * up), m["degrees"] * up
    if kind == "loop": return a * (m["metres"] * t), m.get("degrees", 0) * t                    # after one cycle it starts again
    if kind == "level": return a * (m["metres"] * (min(max(t, 0), 1) - 1)), 0
    if kind == "shift": return a * (m["low"] + (m["high"] - m["low"]) * t), 0
    if kind == "set": return still, m["low"] + (m["high"] - m["low"]) * t
    if kind in ("crank_slide", "crank_rod"):
        r, rod = m["radius"], m["rod"]
        if kind == "crank_slide": return a * (r * math.cos(w) + math.sqrt(rod * rod - (r * math.sin(w)) ** 2) - r - rod), 0
        s = V(*m["along"]); return s * (r * (math.cos(w) - 1)) + L.rotate_angle_axis(s, 90.0, a) * (r * math.sin(w)), -math.degrees(math.asin(r * math.sin(w) / rod))
    return still, 0

def moved(part, t):
    """Where a moving part stands at time t of its cycle, in its machine's space, with Unreal's own rotations."""
    go, angle = motion(part, t); return unreal.Transform(location=cm(part["pivot"]) + go * 100, rotation=unreal.MathLibrary.rotator_from_axis_and_angle(V(*part["axis"]), angle))

class Moves:
    """One level sequence that plays with the map and moves what slides, rocks, swings or turns a few degrees and starts again. Each part gets the keys of one cycle, which then repeats, so what belongs together stays in step."""
    def __init__(self, root):
        name = MAP + "Moves"
        if unreal.EditorAssetLibrary.does_asset_exist(f"{root}/{name}"): unreal.EditorAssetLibrary.delete_asset(f"{root}/{name}")
        self.path, self.count = f"{root}/{name}", 0; self.film = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, root, unreal.LevelSequence, unreal.LevelSequenceFactoryNew()); self.film.set_playback_end_seconds(3600.0); rate = self.film.get_tick_resolution(); self.ticks = rate.numerator / rate.denominator
    def add(self, actor, part, whole, quarters):
        """whole, quarters: where the machine stands, and by how many quarters it is turned. The axes of all that turns here lie along x, y or z, so one angle of the three runs evenly, however far."""
        section = self.film.add_possessable(actor).add_track(unreal.MovieScene3DTransformTrack).add_section(); section.set_range_seconds(0.0, 3600.0); channels = section.get_all_channels(); loop = part["motion"]["kind"] == "loop"; steps = 1 if loop else 24; ax, ay, az = part["axis"]
        for i in range(steps + 1):
            go, angle = motion(part, i / steps); p = unreal.MathLibrary.transform_location(whole, cm(part["pivot"]) + go * 100); at = unreal.FrameNumber(round(self.ticks * 60 / part["motion"]["per_minute"] * i / steps))
            for channel, value in zip(channels, (p.x, p.y, p.z, -ax * angle, -ay * angle, az * angle + 90.0 * quarters)): channel.add_key(at, value, 0.0, unreal.MovieSceneTimeUnit.TICK_RESOLUTION, unreal.MovieSceneKeyInterpolation.LINEAR)      # a rotator turns the other way round about x and y
        for channel in channels[:6]: channel.set_post_infinity_extrapolation(unreal.RichCurveExtrapolation.RCCE_CYCLE)
        self.count += 1
    def play(self):
        if not self.count: return
        a = actors.spawn_actor_from_class(unreal.LevelSequenceActor, V(0, 0, 0), unreal.Rotator()); a.set_actor_label(MAP + "Moves"); a.set_sequence(self.film); how = a.get_editor_property("playback_settings"); how.set_editor_property("auto_play", True); a.set_editor_property("playback_settings", how); unreal.EditorAssetLibrary.save_asset(self.path)

def turning(actor, axis, per_minute):
    """Lets an actor turn about its own place, `axis` in its own space."""
    subs, lib = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary; root = subs.k2_gather_subobject_data_for_instance(actor)[0]
    handle, why = subs.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.RotatingMovementComponent)); c = lib.get_associated_object(lib.get_data(handle))
    if c is None: raise RuntimeError(f"no turning component: {why}")
    ax, ay, az = axis; c.set_editor_property("rotation_rate", unreal.Rotator(roll=-ax * per_minute * 6, pitch=-ay * per_minute * 6, yaw=az * per_minute * 6))      # a rotator turns the other way round about x and y

class Room:
    def __init__(self, root, infos, sets): self.root, self.infos, self.sets, self.places, self.moves = root, infos, sets, {}, Moves(root)
    def size(self, name): return self.sets[name]["size"] if name in self.sets else self.infos[name]["cells"]
    def groups(self, names):
        """The machines by themselves, and for the pieces of a set the set."""
        out = []
        for n in names:
            whole = next((g for g, q in self.sets.items() if n in q["pieces"] and all(p in names for p in q["pieces"])), n)
            if whole not in out: out.append(whole)
        return out
    def group(self, name, at, *state, **q):
        """A machine, or a set put together, its front to -y. The set's plan is in Blender's axes, with x to the right as seen from the front; here x runs to the left."""
        if name not in self.sets: return self.machine(name, at, *state, **q)
        far = self.sets[name]["size"]
        for piece, (x, y, z), turns in self.sets[name]["layout"]: W, D, H = self.infos[piece]["cells"]; w = D if turns % 2 else W; self.machine(piece, (at[0] + far[0] - x - w, at[1] + y, at[2] + z), *state, quarters=2 - turns, to_sun=False, **q)
    def mesh(self, machine, name): return unreal.load_asset(f"{self.root}/{machine}/{name}")

    def machine(self, name, at, heat=0.0, frost=0.0, material=None, t=0.0, running=True, to_sun=True, run=1.0, quarters=0):
        """One machine with its moving parts, each a mesh of its own. at: its lowest corner, in metres. to_sun: turned half round inside its cells, so the front faces -y, where the sun is; the game turns pieces the same way.
        t: how far its moving parts are through their cycle. running: they move, its belts run at `run` times their full speed, its lamps are lit. quarters: turned by so many quarters, seen from above, in place of to_sun."""
        info = self.infos[name]; W, D, H = info["cells"]; L = unreal.MathLibrary; q = quarters % 4 or (2 if to_sun else 0); shift = (W / 2, D / 2) if info.get("item") else {0: (0, 0), 1: (D, 0), 2: (W, D), 3: (0, W)}[q]; whole = unreal.Transform(location=cm((at[0] + shift[0], at[1] + shift[1], at[2])), rotation=unreal.Rotator(yaw=90.0 * q))
        for mesh, pivot, part in [(info["body"], (0, 0, 0), None)] + [(m["mesh"], m["pivot"], m) for m in info["moving"]] + (self.ice(name, frost) if not material else []):
            on = running and frost == 0
            if not part: own = unreal.Transform()
            elif part["motion"]["kind"] in ("set", "shift"): own = moved(part, part["motion"]["run"]) if on else unreal.Transform(location=cm(pivot))              # what the game sets stands as modelled while the machine is off
            else: own = moved(part, t)
            own = L.compose_transforms(own, whole)
            a = actors.spawn_actor_from_class(unreal.StaticMeshActor, own.translation, own.rotation.rotator()); c = a.static_mesh_component; c.set_static_mesh(self.mesh(name, mesh)); a.set_actor_label(f"{mesh}")
            if part: c.set_mobility(unreal.ComponentMobility.MOVABLE)
            if material: c.set_material(0, material)
            c.set_default_custom_primitive_data_float(0, heat); c.set_default_custom_primitive_data_float(1, frost)
            c.set_default_custom_primitive_data_float(2, run if on else 0.0)
            if not on or not part: continue
            m = part["motion"]
            if m["kind"] == "turn": turning(a, part["axis"], m["per_minute"])
            elif "per_minute" in m: self.moves.add(a, part, whole, q)

    def ice(self, name, frost): return [(self.infos[name]["ice"]["mesh"], (0, 0, 0), None)] if "ice" in self.infos[name] and frost > self.infos[name]["ice"]["from"] else []

    def many(self, name, places, data):
        """The same machine many times over, the way the game draws it: one instanced mesh for the body, one for each moving part, one for the icicles of those with enough frost. places: lowest corner and quarter turns seen from above. data: heat, frost, run, phase."""
        info = self.infos[name]; W, D, H = info["cells"]; L = unreal.MathLibrary; everyone = list(zip(places, data)); frozen = [p for p in everyone if self.ice(name, p[1][1])]
        for mesh, part, those in [(info["body"], None, everyone)] + [(m["mesh"], m, everyone) for m in info["moving"]] + ([(info["ice"]["mesh"], None, frozen)] if frozen else []):
            a = actors.spawn_actor_from_class(unreal.StaticMeshActor, V(0, 0, 0), unreal.Rotator()); a.set_actor_label("many " + mesh); a.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
            subs, lib = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary; root = subs.k2_gather_subobject_data_for_instance(a)[0]
            handle, why = subs.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.InstancedStaticMeshComponent)); c = lib.get_associated_object(lib.get_data(handle))
            if c is None: raise RuntimeError(f"no instanced mesh: {why}")
            c.set_static_mesh(self.mesh(name, mesh)); c.set_num_custom_data_floats(4); own = moved(part, 0) if part else unreal.Transform(); turned = {0: (0, 0), 1: (D, 0), 2: (W, D), 3: (0, W)}; c.add_instances([L.compose_transforms(own, unreal.Transform(location=cm((at[0] + turned[at[3]][0], at[1] + turned[at[3]][1], at[2])), rotation=unreal.Rotator(yaw=90.0 * at[3]))) for at, _ in those], False)
            for i, (_, numbers) in enumerate(those):
                for j, q in enumerate(numbers): c.set_custom_data_value(i, j, q, i == len(those) - 1 and j == 3)

    def stand(self, name, at, look_at):
        """A place to take a picture from: the player's feet are 1.6 m under the eye. Above the floor it gets an unseen block to stand on."""
        x, y, z = at; feet = max(0.0, z - 1.6); d = [q - p for p, q in zip(at, look_at)]
        if feet > 0: shape("Cube", (x, y, feet / 2 - .01), (1, 1, feet - .02), hidden=True, label="stand " + name)
        self.places[name] = f"{x:.2f},{y:.2f},{feet:.2f},{math.degrees(math.atan2(d[2], math.hypot(d[0], d[1]))):.1f},{math.degrees(math.atan2(d[1], d[0])):.1f}"

    def frame(self, name, lo, hi, way, z, fill=.90, ratio=9 / 16):
        """A place in direction `way` from the box lo..hi, eye at height z, from which the box fills the picture (the game sees 90 degrees wide)."""
        dot = lambda a, b: sum(p * q for p, q in zip(a, b)); unit = lambda a: [p / math.sqrt(dot(a, a)) for p in a]; way = unit((*way, 0)); mid = [(p + q) / 2 for p, q in zip(lo, hi)]; pts = [(x, y, h) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for h in (lo[2], hi[2])]; near, wide = .5, 400
        def look(t):
            eye, at = (mid[0] + way[0] * t, mid[1] + way[1] * t, z), mid
            for _ in range(4):
                f = unit([p - q for p, q in zip(at, eye)]); right = unit((-f[1], f[0], 0)); up = (-f[2] * right[1], f[2] * right[0], f[0] * right[1] - f[1] * right[0]); far = [dot([p - q for p, q in zip(c, eye)], f) for c in pts]
                if min(far) < .3: return eye, at, False
                u, v = ([dot([p - q for p, q in zip(c, eye)], axis) / d for c, d in zip(pts, far)] for axis in (right, up)); d = math.dist(eye, at); at = [p + (q * (max(u) + min(u)) + r * (max(v) + min(v))) * d / 2 for p, q, r in zip(at, right, up)]
            return eye, at, max(u) - min(u) < 2 * fill and max(v) - min(v) < 2 * fill * ratio
        for _ in range(40): t = (near + wide) / 2; near, wide = (near, t) if look(t)[2] else (t, wide)
        self.stand(name, *look(wide)[:2])

def build(root, job, infos, sets, say):
    path = f"{root}/{MAP}"; levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.new_level(path): raise RuntimeError("could not create " + path)
    env = actors.spawn_actor_from_class(unreal.load_class(None, "/Script/AboveAmbient.AAEnvironment"), V(0, 0, 0), unreal.Rotator()); env.set_actor_label("Environment")
    shape("Cube", (0, 0, -5), (1200, 1200, 10), unreal.load_asset(root + "/Look/" + ("M_GridPale" if job["layout"] in ("rows", "single") else "M_Grid")), "Floor"); room = Room(root, infos, sets)
    dict(field=field, rows=rows, line=line, single=single)[job["layout"]](room, job); room.moves.play()
    start = actors.spawn_actor_from_class(unreal.PlayerStart, V(0, -1500, 100), unreal.Rotator(roll=0, pitch=0, yaw=90)); start.set_actor_label("PlayerStart")
    if not levels.save_current_level(): raise RuntimeError("could not save " + path)
    json.dump(room.places, open(os.path.join(job["out"], "places.json"), "w"), indent=1); say(f"map {path}, layout {job['layout']}, {len(actors.get_all_level_actors())} actors")

def rows(room, job):
    # a bay for each machine: its five states from left to right for somebody at -y, where the sun is; x runs to the left for him. The bays stand one behind the other, in as many columns as the floor needs
    names = room.groups(job["names"]); last = len(STATES) - 1; x, y, broad = 60, -540, 0
    for name in names:
        W, D, H = room.size(name); step = max(W + (1 if W < 3 else 2), 4); wide = last * step + W; d = max(wide * .60, H * 1.35) + .5
        if y + D + d > 560: x, y, broad = x + broad + 40, -540, 0
        for k, (state, text, heat, frost) in enumerate(STATES):
            at = x + (last - k) * step; room.group(name, (at, y, 0), heat, frost, running=heat > 0); sign(text, (at + W / 2, y, H + .35), SIGN * max(1, math.hypot(15, H) / 15))
            if state in ("frozen", "running"): room.stand(("close-" if state == "running" else "near-") + name, (at + W / 2 + .5, y - 1.6, 1.6), (at + W / 2, y + D / 2, min(1.0, H / 2)))
        person((x + wide + .6, y + .3, 0)); lo, hi = (x, y, 0), (x + wide + .9, y + D, H + .35 + SIGN); room.frame("bay-" + name, lo, hi, (-.28, -1), max(1.75, H * .42)); room.frame("back-" + name, lo, hi, (.28, 1), max(1.75, H * .42))
        room.stand("read-" + name, (x + wide / 2, y - 15, 1.6), (x + wide / 2, y, max(1.6, H / 2))); broad = max(broad, wide); y += D + round(d) + 6
    if "test_bars" in names:                                                                                 # the test: vertex colours as a base colour, seen straight from the front (+y), not turned
        probe = unreal.load_asset(room.root + "/Look/M_MachineProbe"); room.machine("test_bars", (0, 40, 0), material=probe, to_sun=False); room.stand("probe", (.5, 42.2, 1.6), (.5, 40.9, .45))
    # all of them together, once for each state: low ones in front, high ones behind
    order = sorted((n for n in names if n != "test_bars"), key=lambda n: (room.size(n)[2], room.size(n)[0])); total = sum(room.size(n)[0] + 1 for n in order); count = max(1, round((total / 14) ** .5 * .9)) if total > 14 else 1; lines, line, x = [], [], 0
    for n in order:
        w = room.size(n)[0]
        if line and x + w * .5 > total / count and len(lines) < count - 1: lines.append(line); line, x = [], 0
        line.append(n); x += w + 1
    lines.append(line); full = max(sum(room.size(n)[0] + 1 for n in l) - 1 for l in lines); high = max(room.size(n)[2] for n in order); deep = sum(max(room.size(n)[1] for n in l) + 1.5 for l in lines)
    for k, (state, text, heat, frost) in enumerate(STATES):
        y0 = y = -300 + round(k * (deep + full * 1.2 + 20))
        for l in lines:
            x = -30 - round((full - sum(room.size(n)[0] + 1 for n in l) + 1) / 2)
            for n in l: x -= room.size(n)[0]; room.group(n, (x, round(y), 0), heat, frost, running=heat > 0); x -= 1          # from -y, x runs to the left: the first one stands on the left
            y += max(room.size(n)[1] for n in l) + 1.5
        person((-30 - full - .6, y0 + .3, 0)); room.frame("line-" + state, (-31 - full, y0, 0), (-30, y0 + deep, high * .8), (.18, -1), 2.4 + full * .16)

def single(room, job):
    names = room.groups([n for n in job["names"] if n != "test_bars"]); levels = [job["frost"]] if job.get("frost") is not None else [0.0, .35, .65, 1.0]
    if len(names) > 11: raise RuntimeError("the floor has room for 11 machines, 100 m apart")
    for i, name in enumerate(names):
        W, D, H = room.size(name); x = round(100 * (i - (len(names) - 1) / 2))
        for k, frost in enumerate(levels):
            y = 0 if len(levels) == 1 else -500 + 320 * k; room.group(name, (x, y, 0), 0.0, frost, running=False)
            for far in (2, 6, 25):                                                                             # from the front, a little from the left, at a man's height; far: metres to the middle of its front
                up = [math.atan2(h - 1.6, far + D / 4) for h in (0, H)]; mid = (up[0] + up[1]) / 2 if far > 2 else math.radians(-12); turn = math.radians(24)
                room.stand(f"{far}m-{name}" + (f"-{frost:g}" if len(levels) > 1 else ""), (x + W / 2 + far * math.sin(turn), y - far * math.cos(turn), 1.6), (x + W / 2, y, 1.6 + far * math.tan(mid)))

def line(room, job):
    """A working line: each machine is turned and moved until its port meets the one before it. Every joint has to meet to 1 cm, face to face, at one height; no two may want the same cell."""
    side = {"+x": (1, 0), "-x": (-1, 0), "+y": (0, 1), "-y": (0, -1)}; port = lambda n, p: next(q for q in room.infos[n]["ports"] if q["name"] == p); stand, taken, worst = [], {}, 0.0
    def turned(p, q, W, D): x, y = p; return [(x, y), (D - y, x), (W - x, D - y), (y, W - x)][q]                                    # a point of a machine after q quarter turns, seen from above, its lowest corner back at 0, 0
    def spin(v, q): x, y = v; return [(x, y), (-y, x), (-x, -y), (y, -x)][q]
    for i, (name, *joint) in enumerate(LINE):
        W, D, H = room.infos[name]["cells"]
        if not joint: at, q = (0, 0, 0), 0
        else:
            mine, k, theirs = joint; other, oat, oq = stand[k]; a, b = port(name, mine), port(other, theirs); OW, OD, _ = room.infos[other]["cells"]; ox, oy = turned(b["at"][:2], oq, OW, OD); goal = (oat[0] + ox, oat[1] + oy, oat[2] + b["at"][2]); face = spin(side[b["facing"]], oq)
            q = next(q for q in range(4) if spin(side[a["facing"]], q) == (-face[0], -face[1])); x, y = turned(a["at"][:2], q, W, D); at = (goal[0] - x, goal[1] - y, goal[2] - a["at"][2]); grid = tuple(round(c) for c in at); off = max(abs(c - g) for c, g in zip(at, grid)); worst = max(worst, off); at = grid
            if off > .01: raise RuntimeError(f"{name}.{mine} does not meet {other}.{theirs}: {off * 100:.1f} cm off")
            if a["kind"] != b["kind"]: raise RuntimeError(f"{name}.{mine} is for {a['kind']}, {other}.{theirs} for {b['kind']}")
            if a["way"] == b["way"]: raise RuntimeError(f"{name}.{mine} and {other}.{theirs} both go {a['way']}")
        stand.append((name, at, q)); w, d = (D, W) if q % 2 else (W, D)
        for c in ((at[0] + x, at[1] + y, at[2] + z) for x in range(w) for y in range(d) for z in range(H)):
            if c in taken: raise RuntimeError(f"{name} ({i}) and {LINE[taken[c]][0]} ({taken[c]}) both want the cell {c}")
            taken[c] = i
        room.machine(name, at, 1.0 if room.infos[name]["family"] == "heat" else 0.0, 0.0, quarters=q, to_sun=False)
        if GOODS.get(i) in room.infos:
            for b in range(D): x, y = turned((W / 2, b + .5), q, W, D); room.machine(GOODS[i], (at[0] + x - .5, at[1] + y - .5, at[2] + port(name, "in")["at"][2]), quarters=q, to_sun=False)          # an item's cell is 1 x 1 x 1, it stands on its middle
    lo = [min(c[j] for c in taken) for j in range(3)]; hi = [max(c[j] for c in taken) + 1 for j in range(3)]; person((hi[0] + .6, lo[1] + .3, 0)); unreal.log(f"machines: a line of {len(LINE)}, {len([1 for l in LINE if len(l) > 1])} joints, at most {worst * 100:.2f} cm off")
    for name, way in (("line-front", (-.3, -1)), ("line-back", (.3, 1)), ("line-left", (-1, -.25)), ("line-right", (1, -.25))): room.frame(name, lo, hi, way, max(2.2, (hi[2] - lo[2]) * .8))

def field(room, job):
    """200 machines in rows, each kind as often as the others, a third of them hot, a belt, a hot belt or a pipe in front of every row, in turn. All of them are in the picture from `field`. With a number for frost they all have that much of it and none is hot."""
    flat = {p for g, q in room.sets.items() if g in LAID for p in q["pieces"]}; laid = [n for n in job["names"] if n in flat and room.infos[n]["cells"] == [1, 4, 1]]; names = [n for n in job["names"] if n != "test_bars" and n not in flat]
    many = {n: ([], []) for n in names + laid}; count = job.get("count", 200); frost = job.get("frost"); state = lambda hot: (1.0 if hot and frost is None else 0.0, frost or 0.0, 1.0, 0.0); cells = lambda i: room.infos[names[i % len(names)]]["cells"]
    area = sum((cells(i)[0] + 1.5) * (cells(i)[1] + 2) for i in range(count)); wide = max(24, (area * 2.2) ** .5); i, y, belts, rows = 0, 0, 0, 0
    while i < count:
        row, x = [], 0
        while i < count and (not row or x + cells(i)[0] <= wide): row.append((i, x)); x += cells(i)[0] + 1; i += 1
        for j, at in row: n = names[j % len(names)]; many[n][0].append((round(at - x / 2), y + 2, 0, 2)); many[n][1].append(state(j % 3 == 0))
        if laid:
            belt = laid[rows % len(laid)]; rows += 1
            for b in range(int(x // 4)): many[belt][0].append((round(b * 4 - x / 2), y, 0, 1)); many[belt][1].append(state(False)); belts += 4
        y += max(cells(j)[1] for j, _ in row) + 3; names = names[1:] + names[:1]                            # so that no kind stands behind itself
    for n, (places, data) in many.items():
        if places: room.many(n, places, data)
    room.frame("field", (-wide / 2, 0, 0), (wide / 2, y, 2), (0, -1), wide * .26, .97); room.stand("field-low", (-3, -5, 1.6), (3, y * .6, 1.0)); unreal.log(f"machines: {count} machines of {len(names)} kinds and {belts} m of {', '.join(laid)} on {wide:.0f} x {y:.0f} m")
