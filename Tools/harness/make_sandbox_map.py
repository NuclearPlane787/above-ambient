"""Creates Content/Maps/Sandbox.umap.

The map is empty apart from a sun, a sky and a player start, so that a capture shows a horizon
instead of a black frame. Everything is a built-in engine actor: no meshes, materials or other assets.

Run it through make-sandbox-map.ps1 (headless). It refuses to replace an existing map.
"""

import unreal

MAP_PATH = "/Game/Maps/Sandbox"


def spawn(actor_class, label, location=(0.0, 0.0, 0.0), pitch=0.0, yaw=0.0):
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actors.spawn_actor_from_class(
        actor_class,
        unreal.Vector(location[0], location[1], location[2]),
        unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw),
    )
    if actor is None:
        raise RuntimeError("could not spawn %s" % label)
    actor.set_actor_label(label)
    return actor


def main():
    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        raise RuntimeError("%s already exists; delete it first if you really mean to rebuild it" % MAP_PATH)

    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.new_level(MAP_PATH):
        raise RuntimeError("could not create %s" % MAP_PATH)

    sun = spawn(unreal.DirectionalLight, "Sun", location=(0.0, 0.0, 1000.0), pitch=-35.0, yaw=-60.0)
    sun.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sun.light_component.set_editor_property("atmosphere_sun_light", True)

    spawn(unreal.SkyAtmosphere, "SkyAtmosphere")

    sky_light = spawn(unreal.SkyLight, "SkyLight", location=(0.0, 0.0, 1000.0))
    sky_light.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sky_light.light_component.set_editor_property("real_time_capture", True)

    spawn(unreal.PlayerStart, "PlayerStart", location=(0.0, 0.0, 200.0))

    if not levels.save_current_level():
        raise RuntimeError("could not save %s" % MAP_PATH)

    unreal.log("make_sandbox_map: saved %s" % MAP_PATH)


main()
