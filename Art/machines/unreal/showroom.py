"""Builds /Game/Machines/Machines, the map that shows the machines. Runs inside Unreal (see in_unreal.py).

layout "rows"   for each machine a bay with three of it: frozen, idle, hot. Then all machines in three lines: frozen, idle, hot.
layout "field"  200 machines in view, as instanced meshes, for the frame time.
Everything stands on whole metres with its lowest corner on a grid point, as in the game; fronts face +y. Where to stand for a picture of
each is written to out/places.json as x,y,z,pitch,yaw for the game's -AAView."""
import json, math, os
import unreal

STATES = (("frozen", 0.0, 1.0), ("idle", 0.0, 0.0), ("hot", 1.0, 0.0))          # name, heat, frost
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem); V = unreal.Vector
MAP = "Machines"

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

def words(text, at, size=22):
    a = actors.spawn_actor_from_class(unreal.TextRenderActor, cm(at), unreal.Rotator(roll=0, pitch=0, yaw=-90)); t = a.text_render; t.set_text(text); t.set_world_size(size); t.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER); t.set_text_render_color(unreal.Color(r=235, g=235, b=235, a=255))

def turning(actor, axis, per_minute):
    """Lets an actor turn about its own place, `axis` in its own space."""
    subs, lib = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary; root = subs.k2_gather_subobject_data_for_instance(actor)[0]
    handle, why = subs.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.RotatingMovementComponent)); c = lib.get_associated_object(lib.get_data(handle))
    if c is None: raise RuntimeError(f"no turning component: {why}")
    ax, ay, az = axis; c.set_editor_property("rotation_rate", unreal.Rotator(roll=-ax * per_minute * 6, pitch=-ay * per_minute * 6, yaw=az * per_minute * 6))      # a rotator turns the other way round about x and y

class Room:
    def __init__(self, root, infos): self.root, self.infos, self.places = root, infos, {}
    def mesh(self, machine, name): return unreal.load_asset(f"{self.root}/{machine}/{name}")

    def machine(self, name, at, heat=0.0, frost=0.0, material=None, turned=0.0, running=True, to_sun=True):
        """One machine with its moving parts, each a mesh of its own. at: its lowest corner, in metres. to_sun: turned half round inside its cells, so the front faces -y, where the sun is; the game turns pieces the same way.
        turned: how far its moving parts are along, in degrees."""
        info = self.infos[name]; W, D, H = info["cells"]; L = unreal.MathLibrary; whole = unreal.Transform(location=cm((at[0] + W, at[1] + D, at[2]) if to_sun else at), rotation=unreal.Rotator(yaw=180.0 if to_sun else 0.0))
        for mesh, pivot, part in [(info["body"], (0, 0, 0), None)] + [(m["mesh"], m["pivot"], m) for m in info["moving"]]:
            own = unreal.Transform(location=cm(pivot), rotation=L.rotator_from_axis_and_angle(V(*part["axis"]), turned) if part and turned else unreal.Rotator()); t = L.compose_transforms(own, whole)
            a = actors.spawn_actor_from_class(unreal.StaticMeshActor, t.translation, t.rotation.rotator()); c = a.static_mesh_component; c.set_static_mesh(self.mesh(name, mesh)); a.set_actor_label(f"{mesh}")
            if part: c.set_mobility(unreal.ComponentMobility.MOVABLE)
            if material: c.set_material(0, material)
            c.set_default_custom_primitive_data_float(0, heat); c.set_default_custom_primitive_data_float(1, frost)
            motion = part and part["motion"]
            if running and isinstance(motion, dict) and motion.get("kind") == "turn" and frost == 0: turning(a, part["axis"], motion["per_minute"])

    def many(self, name, places, data):
        """The same machine many times over, the way the game draws it: one instanced mesh for the body and one for each moving part."""
        info = self.infos[name]
        for mesh, pivot in [(info["body"], (0, 0, 0))] + [(m["mesh"], m["pivot"]) for m in info["moving"]]:
            a = actors.spawn_actor_from_class(unreal.StaticMeshActor, V(0, 0, 0), unreal.Rotator()); a.set_actor_label("many " + mesh); a.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
            subs, lib = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary; root = subs.k2_gather_subobject_data_for_instance(a)[0]
            handle, why = subs.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.InstancedStaticMeshComponent)); c = lib.get_associated_object(lib.get_data(handle))
            if c is None: raise RuntimeError(f"no instanced mesh: {why}")
            c.set_static_mesh(self.mesh(name, mesh)); c.set_num_custom_data_floats(2); c.add_instances([unreal.Transform(location=cm([p + q for p, q in zip(at, pivot)])) for at in places], False)
            for i, (heat, frost) in enumerate(data): c.set_custom_data_value(i, 0, heat, False); c.set_custom_data_value(i, 1, frost, i == len(data) - 1)

    def stand(self, name, at, look_at):
        """A place to take a picture from: the player's feet are 1.6 m under the eye. Above the floor it gets an unseen block to stand on."""
        x, y, z = at; feet = max(0.0, z - 1.6); d = [q - p for p, q in zip(at, look_at)]
        if feet > 0: shape("Cube", (x, y, feet / 2 - .01), (1, 1, feet - .02), hidden=True, label="stand " + name)
        self.places[name] = f"{x:.2f},{y:.2f},{feet:.2f},{math.degrees(math.atan2(d[2], math.hypot(d[0], d[1]))):.1f},{math.degrees(math.atan2(d[1], d[0])):.1f}"

def build(root, job, infos, say):
    path = f"{root}/{MAP}"; levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.new_level(path): raise RuntimeError("could not create " + path)
    env = actors.spawn_actor_from_class(unreal.load_class(None, "/Script/AboveAmbient.AAEnvironment"), V(0, 0, 0), unreal.Rotator()); env.set_actor_label("Environment")
    shape("Cube", (0, 0, -5), (1200, 1200, 10), unreal.load_asset(root + "/Look/M_Grid"), "Floor"); room = Room(root, infos)
    (field if job["layout"] == "field" else rows)(room, job)
    start = actors.spawn_actor_from_class(unreal.PlayerStart, V(0, -1500, 100), unreal.Rotator(roll=0, pitch=0, yaw=90)); start.set_actor_label("PlayerStart")
    if not levels.save_current_level(): raise RuntimeError("could not save " + path)
    json.dump(room.places, open(os.path.join(job["out"], "places.json"), "w"), indent=1); say(f"map {path}, layout {job['layout']}, {len(actors.get_all_level_actors())} actors")

def rows(room, job):
    # a bay for each machine: frozen, idle, hot from left to right for somebody at -y, where the sun is
    for i, name in enumerate(job["names"]):
        W, D, H = room.infos[name]["cells"]; y = i * 16; gap = 1 if W < 3 else 2; x = 60
        for k, (state, heat, frost) in enumerate(STATES): at = x + (2 - k) * (W + gap); room.machine(name, (at, y, 0), heat, frost); words(state, (at + W / 2, y - .35, .12), 14)
        wide = 3 * W + 2 * gap; mid = x + wide / 2; person((x + wide + .6, y + .3, 0)); d = max(wide * .60, H * 1.35) + .5
        room.stand("bay-" + name, (mid - d * .28, y - d, 1.75), (mid, y + D / 2, H * .44)); room.stand("back-" + name, (mid + d * .28, y + D + d, 1.75), (mid, y + D / 2, H * .44))
        room.stand("close-" + name, (x + W / 2 + .5, y - 1.6, 1.6), (x + W / 2, y + D / 2, min(1.0, H / 2)))
    if "test_bars" in job["names"]:                                                                          # the test: vertex colours as a base colour, seen straight from the front (+y), not turned
        probe = unreal.load_asset(room.root + "/Look/M_MachineProbe"); room.machine("test_bars", (0, 40, 0), material=probe, to_sun=False); room.stand("probe", (.5, 42.2, 1.6), (.5, 40.9, .45))
    # all of them in three lines
    line = [n for n in job["names"] if n != "test_bars"]; wide = sum(room.infos[n]["cells"][0] + 1 for n in line) - 1
    for k, (state, heat, frost) in enumerate(STATES):
        x, y = -30 - wide, k * 40
        for n in reversed(line): room.machine(n, (x, y, 0), heat, frost); x += room.infos[n]["cells"][0] + 1        # from -y, x runs to the left
        person((-30, y + .5, 0)); mid = -30 - wide / 2; d = max(6, wide * .56); room.stand("line-" + state, (mid - d * .12, y - d, 2.6 + d * .10), (mid, y + 1, 1.1))

def field(room, job):
    """200 machines in rows on a street grid, each kind as often as the others, a third of them hot."""
    names = [n for n in job["names"] if n != "test_bars"]; many = {n: ([], []) for n in names}; count = job.get("count", 200); across = 20; i = 0
    while i < count:
        r, c = divmod(i, across); n = names[(c + r * 3) % len(names)]; W, D, H = room.infos[n]["cells"]; many[n][0].append(((c - across / 2) * 4 + (4 - W) // 2, r * 5, 0)); many[n][1].append((1.0 if i % 3 == 0 else 0.0, 0.0)); i += 1
    for n, (places, data) in many.items():
        if places: room.many(n, places, data)
    room.stand("field", (0, -26, 14), (0, 20, 0)); room.stand("field-low", (-6, -6, 1.6), (4, 30, 1.2))
