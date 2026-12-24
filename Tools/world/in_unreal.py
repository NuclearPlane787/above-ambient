"""Runs inside Unreal's editor without a window, started by build-world.ps1. Builds /Game/Maps/World from the exported map.

  1. materials   the ground (21 weight-blended layers, one flat colour each), the rock (its vertex colours), four waters
  2. landscape   height.png and the 21 masks, through the engine's own LandscapeEditorSubsystem
  3. water       the sea, lakes and rivers as flat sheets, made here from the outlines in world.json
  4. formations  47 .glb files, each put where world.json says, solid as it looks
  5. the rest    the sky and clock of spec 003b, the player at the field station; then the map is saved

It can run again at any time: assets are replaced in place, and build-world.ps1 has removed the old map before.
The paths come in the environment variable AA_WORLD, as JSON: export (the folder with world.json), out (for results).
"""

import array
import json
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
MAP, FOLDER = "/Game/Maps/World", "/Game/Maps/World"

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
nodes = unreal.MaterialEditingLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
lands = unreal.get_editor_subsystem(unreal.LandscapeEditorSubsystem)

report = {"seconds": {}, "problems": [], "notes": [], "counts": {}}
clock = time.time()


def say(text):
    unreal.log("world: %6.1f s  %s" % (time.time() - clock, text))


def wrong(text):
    report["problems"].append(text)
    unreal.log_warning("world: PROBLEM " + text)


def save(asset):
    if not assets.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError("could not save " + asset.get_path_name())


def fresh(name, folder, kind, factory):
    """The asset of this name, made or emptied: references to it stay good when the map is built again."""
    path = "%s/%s" % (folder, name)
    if assets.does_asset_exist(path):
        asset = unreal.load_asset(path)
        if isinstance(asset, unreal.Material):
            nodes.delete_all_material_expressions(asset)
        return asset
    asset = tools.create_asset(name, folder, kind, factory)
    if asset is None:
        raise RuntimeError("could not create " + path)
    return asset


# ---- 1. materials ----

def number(material, value, x, y):
    node = nodes.create_material_expression(material, unreal.MaterialExpressionConstant, x, y)
    node.set_editor_property("r", value)
    return node


def ground_material(kinds):
    material = fresh("M_World_Ground", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    blend = nodes.create_material_expression(material, unreal.MaterialExpressionLandscapeLayerBlend, -500, 0)
    layers = []
    for kind in kinds:
        layer = unreal.LayerBlendInput()
        layer.set_editor_property("layer_name", kind)
        layer.set_editor_property("blend_type", unreal.LandscapeLayerBlendType.LB_WEIGHT_BLEND)
        layer.set_editor_property("const_layer_input", unreal.Vector(*data.linear(data.KINDS[kind])))
        layer.set_editor_property("preview_weight", 1.0 if kind == kinds[0] else 0.0)
        layers.append(layer)
    blend.set_editor_property("layers", layers)
    nodes.connect_material_property(blend, "", unreal.MaterialProperty.MP_BASE_COLOR)
    nodes.connect_material_property(number(material, 0.95, -500, 400), "", unreal.MaterialProperty.MP_ROUGHNESS)
    nodes.connect_material_property(number(material, 0.2, -500, 500), "", unreal.MaterialProperty.MP_SPECULAR)
    nodes.recompile_material(material)
    save(material)
    return material


def rock_material():
    """The formations' own colours: linear numbers in the vertices, straight into the base colour."""
    material = fresh("M_World_Rock", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("used_with_nanite", True)
    colour = nodes.create_material_expression(material, unreal.MaterialExpressionVertexColor, -500, 0)
    nodes.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
    nodes.connect_material_property(number(material, 0.95, -500, 300), "", unreal.MaterialProperty.MP_ROUGHNESS)
    nodes.connect_material_property(number(material, 0.2, -500, 400), "", unreal.MaterialProperty.MP_SPECULAR)
    nodes.recompile_material(material)
    save(material)
    return material


def water_materials():
    parent = unreal.load_asset("/Game/Materials/M_AA_Flat")
    if parent is None:
        raise RuntimeError("no /Game/Materials/M_AA_Flat (Tools/harness/make-valley-map.ps1 -MaterialsOnly makes it)")
    made = {}
    for look, (colour, roughness) in data.WATERS.items():
        one = fresh("MI_World_" + look.capitalize(), FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        nodes.set_material_instance_parent(one, parent)
        nodes.set_material_instance_vector_parameter_value(one, "Color", unreal.LinearColor(*data.linear(colour), 1.0))
        nodes.set_material_instance_scalar_parameter_value(one, "Roughness", roughness)
        nodes.update_material_instance(one)
        save(one)
        made[look] = one
    return made


# ---- 2. landscape ----

def merged(name, export):
    """What the engine has made of all edit layers, by way of a file."""
    path = os.path.join(OUT, name)
    export(path)
    with open(path, "rb") as file:
        content = file.read()
    os.remove(path)
    return content


def landscape(world, material, kinds):
    height = world["height"]
    samples, quads = height["samples"], 63
    count = (samples - 1) // quads
    if count * quads + 1 != samples:
        raise RuntimeError("%d samples do not fit components of %d quads" % (samples, quads))
    scale = height["unreal_scale"]
    land = lands.create_landscape(
        unreal.Vector(0.0, 0.0, height["unreal_location_z_cm"]), unreal.Rotator(0.0, 0.0, 0.0),
        unreal.Vector(scale["x"], scale["y"], scale["z"]), unreal.IntPoint(count, count), 1, quads, material)
    land.set_actor_label("Landscape")
    land.set_folder_path("World")
    layer = str(land.get_edit_layers()[0].get_layer_name()) if hasattr(land.get_edit_layers()[0], "get_layer_name") else "Layer"
    say("landscape of %d x %d components" % (count, count))
    lands.import_heightmap_from_file(land, layer, os.path.join(EXPORT, height["file"]))
    say("heights are in")
    for kind in kinds:
        path = "%s/Layers/%s_LayerInfo" % (FOLDER, kind)
        info = unreal.load_asset(path) if assets.does_asset_exist(path) else lands.create_target_layer_info(kind, FOLDER + "/Layers")
        # The masks add up to 255 at every point already, so nothing may be weighed again.
        info.set_blend_method(unreal.LandscapeTargetLayerBlendMethod.NONE)
        save(info)
        land.set_target_layer_info(kind, info)
        lands.import_weightmap_from_file(land, layer, kind, os.path.join(EXPORT, "layers", kind + ".png"))
    say("%d masks are in" % len(kinds))
    # A read of the merged result makes the engine merge now. Every height and every colour has to be the export's.
    wanted = array.array("H", b"".join(data.read_grey(os.path.join(EXPORT, height["file"]), samples, 2)))
    wanted.byteswap()
    wrong = [] if merged("merged.r16", lambda path: lands.export_heightmap_to_file(land, "", path)) == wanted.tobytes() else ["the heights"]
    for kind in kinds:
        colour = b"".join(data.read_grey(os.path.join(EXPORT, "layers", kind + ".png"), samples, 1))
        if merged("merged.r8", lambda path: lands.export_weightmap_to_file(land, "", kind, path)) != colour:
            wrong.append(kind)
    if wrong:
        raise RuntimeError("the landscape is not the export's: " + ", ".join(wrong))
    say("merged; all %d heights and %d masks are the export's, bit for bit" % (samples * samples, len(kinds)))
    report["counts"]["landscape_components"] = count * count
    return land


# ---- 3 and 4. meshes ----

def pipeline(nanite):
    """How a .glb comes in: one static mesh in its own space, its normals as they are, no materials. As Art/machines/unreal does it."""
    p = unreal.InterchangeGenericAssetsPipeline()
    p.set_editor_properties(dict(asset_type_sub_folders=False, scene_name_sub_folder=False, use_source_name_for_asset=True))
    p.common_meshes_properties.set_editor_properties(dict(
        bake_meshes=False, bake_pivot_meshes=False, recompute_normals=False, recompute_tangents=True, remove_degenerates=False,
        force_all_mesh_as_type=unreal.InterchangeForceMeshType.IFMT_STATIC_MESH))
    p.mesh_pipeline.set_editor_properties(dict(
        import_static_meshes=True, import_skeletal_meshes=False, collision=False, build_nanite=nanite, generate_lightmap_u_vs=False,
        combine_static_meshes_behavior=unreal.InterchangeCombineStaticMeshesBehavior.DO_NOT_COMBINE))
    p.material_pipeline.set_editor_property("import_materials", False)
    p.material_pipeline.texture_pipeline.set_editor_property("import_textures", False)
    p.animation_pipeline.set_editor_property("import_animations", False)
    stack = unreal.InterchangePipelineStackOverride()
    stack.set_editor_property("override_pipelines", [unreal.SoftObjectPath(p.get_path_name())])
    return stack, p     # the caller keeps p: nothing else does


def bring_in(files, folder, options):
    """Imports .glb files with one static mesh in each; returns the meshes in the order of the files."""
    tasks = []
    for file in files:
        task = unreal.AssetImportTask()
        for key, value in dict(filename=file, destination_path=folder, automated=True, replace_existing=True, replace_existing_settings=True,
                               save=False, options=options).items():
            task.set_editor_property(key, value)
        tasks.append(task)
    tools.import_asset_tasks(tasks)
    meshes = []
    for file, task in zip(files, tasks):
        made = [asset for asset in task.get_objects() if isinstance(asset, unreal.StaticMesh)]
        if len(made) != 1:
            raise RuntimeError("%s: %d static meshes came out of it, 1 wanted" % (file, len(made)))
        meshes.append(made[0])
    return meshes


def finish(mesh, material, nanite):
    """Material, collision and Nanite in one go: each change that Unreal hears of builds the mesh again, so it hears of the last one only."""
    quiet = unreal.PropertyAccessChangeNotifyMode.NEVER
    # Solid exactly as it looks: many formations have a way through or under them that a simple shape would close.
    body = mesh.get_editor_property("body_setup")
    body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE, quiet)
    settings = mesh.get_editor_property("nanite_settings")
    settings.set_editor_property("enabled", nanite)
    # What you bump into and what Lumen sees is the mesh without Nanite: all of its triangles, not a simpler one.
    settings.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES)
    settings.set_editor_property("fallback_percent_triangles", 1.0)
    mesh.set_editor_property("nanite_settings", settings, quiet)
    slots = len(mesh.get_editor_property("static_materials"))
    if slots != 1:
        raise RuntimeError("%s has %d material slots, 1 wanted" % (mesh.get_name(), slots))
    mesh.set_material(0, material)
    if (mesh.get_material(0) != material or mesh.get_editor_property("nanite_settings").get_editor_property("enabled") != nanite
            or mesh.get_editor_property("body_setup").get_editor_property("collision_trace_flag") != unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE):
        raise RuntimeError(mesh.get_name() + " did not take its material, collision or Nanite setting")
    save(mesh)


def put(mesh, label, folder, place, yaw=0.0):
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*place), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    if actor is None:
        raise RuntimeError("could not place " + label)
    actor.static_mesh_component.set_static_mesh(mesh)
    actor.set_actor_label(label)
    actor.set_folder_path("World/" + folder)
    return actor


def empty(folder):
    if assets.does_directory_exist(folder) and not assets.delete_directory(folder):
        raise RuntimeError("could not empty " + folder)


def water(world, looks):
    folder = FOLDER + "/Water"
    empty(folder)
    options, keep = pipeline(False)
    sheets, notes = data.water_surfaces(world)
    report["notes"] += notes
    files = [os.path.join(OUT, "SM_%s.glb" % sheet["id"]) for sheet in sheets]
    for file, sheet in zip(files, sheets):
        data.write_glb(file, "SM_" + sheet["id"], sheet["corners"], sheet["triangles"])
    for sheet, mesh in zip(sheets, bring_in(files, folder, options)):
        finish(mesh, looks[sheet["look"]], False)
        actor = put(mesh, sheet["name"], "Water", data.to_unreal(*sheet["origin"]))
        part = actor.static_mesh_component
        part.set_cast_shadow(False)
        part.set_editor_property("affect_distance_field_lighting", False)      # a sheet without thickness only spoils the distance fields
        # Ice carries you. Open water doesn't: whoever walks in stands on its bed.
        part.set_collision_profile_name("BlockAll" if sheet["solid"] else "NoCollision")
    report["counts"]["waters"] = len(sheets)
    say("%d waters" % len(sheets))


def formations(world, material):
    folder = FOLDER + "/Formations"
    empty(folder)
    options, keep = pipeline(True)
    wanted = [one for one in world["formations"] if "file" in one]
    report["notes"] += ["%s has no mesh: it is part of the ground" % one["name"] for one in world["formations"] if "file" not in one]
    meshes = bring_in([os.path.join(EXPORT, one["file"]) for one in wanted], folder, options)
    say("%d formations are in" % len(meshes))
    for one, mesh in zip(wanted, meshes):
        finish(mesh, material, True)
        put(mesh, one["name"], "Formations", data.to_unreal(one["x"], one["y"], one["z"]), yaw=float(one["yaw_deg"]))
    if len(meshes) != 47:
        wrong("%d formations with a mesh, 47 expected" % len(meshes))
    report["counts"].update(formations=len(meshes), formation_triangles=sum(mesh.get_num_triangles(0) for mesh in meshes))
    say("%d formations stand, %d triangles" % (len(meshes), report["counts"]["formation_triangles"]))


# ---- 5. the rest ----

def rest(world):
    sky = unreal.load_class(None, "/Script/AboveAmbient.AAEnvironment")
    if sky is None:
        raise RuntimeError("no class AAEnvironment: build the project first")
    actors.spawn_actor_from_class(sky, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0)).set_actor_label("Environment")
    station = next(site for site in world["sites"] if site["id"] == "station")
    # A compass bearing counts from north, Unreal's yaw from east; both turn the same way.
    start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(*data.to_unreal(world["start"]["x"], world["start"]["y"], station["z"] + 1.0)),
                                          unreal.Rotator(roll=0.0, pitch=0.0, yaw=station["heading_deg"] - 90.0))
    start.set_actor_label("PlayerStart")


def main():
    world = data.load(EXPORT)
    kinds = [kind["id"] for kind in world["biomes"]]
    missing = [kind for kind in kinds if kind not in data.KINDS]
    if missing:
        raise RuntimeError("no colour for " + ", ".join(missing))
    if not levels.new_level(MAP):
        raise RuntimeError("could not create " + MAP)
    steps = {}

    def step(name, work, *arguments):
        begun = time.time()
        steps[name] = work(*arguments)
        report["seconds"][name] = round(time.time() - begun, 1)
        return steps[name]

    ground = step("ground material", ground_material, kinds)
    rock = step("rock material", rock_material)
    looks = step("water materials", water_materials)
    step("landscape", landscape, world, ground, kinds)
    step("water", water, world, looks)
    step("formations", formations, world, rock)
    step("sky and player", rest, world)
    begun = time.time()
    if not levels.save_current_level():
        raise RuntimeError("could not save " + MAP)
    report["seconds"]["save"] = round(time.time() - begun, 1)
    say("saved")


try:
    main()
except Exception:
    report["problems"].append(traceback.format_exc())
    unreal.log_error("world: " + traceback.format_exc())
report["seconds"]["in all"] = round(time.time() - clock, 1)
with open(os.path.join(OUT, "build.json"), "w", encoding="utf-8") as file:
    json.dump(report, file, indent=1)
unreal.log("world: " + ("OK" if not report["problems"] else "%d PROBLEMS" % len(report["problems"])))
