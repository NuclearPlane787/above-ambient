"""Creates Content/Maps/Valley.umap: the gray-box freezing valley.

A flat valley floor about 512 x 512 m between two ridges, a frozen lake, rocks and trees, all from
the engine's basic shapes with the flat materials of make_materials.py. The sky, sun, moon and fog
are one C++ actor (AAAEnvironment); the field station hut is placed at run time by AAAFieldStation
from the same pieces as the build tool. Every number here is a PLACEHOLDER layout.

Coordinates below are metres: +X is east, +Y is north, z = 0 is the valley floor. The heat sim
covers 128 x 128 m around the origin, so the hut and the player start sit there.

Run it through make-valley-map.ps1 (headless). The layout is seeded, so a rebuild gives the same map.
"""

import math
import random

import unreal

MAP_PATH = "/Game/Maps/Valley"
MATERIALS = "/Game/Materials/"
SHAPES = "/Engine/BasicShapes/"

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
rng = random.Random(20261221)
counts = {}


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError("missing asset %s (run make_materials.py first)" % path)
    return asset


def shape(mesh, material, folder, label, center, size, yaw=0.0, pitch=0.0, roll=0.0):
    """Places one basic shape. center and size are metres; the basic shapes are 1 m across."""
    actor = actors.spawn_actor_from_class(
        unreal.StaticMeshActor,
        unreal.Vector(center[0] * 100.0, center[1] * 100.0, center[2] * 100.0),
        unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw),
    )
    if actor is None:
        raise RuntimeError("could not spawn %s" % label)
    component = actor.static_mesh_component
    component.set_static_mesh(mesh)
    component.set_material(0, material)
    actor.set_actor_scale3d(unreal.Vector(size[0], size[1], size[2]))
    counts[folder] = counts.get(folder, 0) + 1
    actor.set_actor_label("%s_%03d" % (label, counts[folder]))
    actor.set_folder_path("Valley/" + folder)
    return actor


def spawn_class(class_path, label, location, yaw=0.0):
    actor_class = unreal.load_class(None, class_path)
    if actor_class is None:
        raise RuntimeError("missing class %s (build the project first)" % class_path)
    actor = actors.spawn_actor_from_class(
        actor_class,
        unreal.Vector(location[0] * 100.0, location[1] * 100.0, location[2] * 100.0),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw),
    )
    if actor is None:
        raise RuntimeError("could not spawn %s" % label)
    actor.set_actor_label(label)
    return actor


LAKE_CENTER = (118.0, -46.0)
LAKE_RADII = (52.0, 38.0)


def on_lake(x, y, margin):
    dx = (x - LAKE_CENTER[0]) / (LAKE_RADII[0] + margin)
    dy = (y - LAKE_CENTER[1]) / (LAKE_RADII[1] + margin)
    return dx * dx + dy * dy < 1.0


def near_base(x, y, radius):
    return x * x + y * y < radius * radius


def main():
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.new_level(MAP_PATH):
        raise RuntimeError("could not create %s (make-valley-map.ps1 -Force removes an old one first)" % MAP_PATH)

    cube = load(SHAPES + "Cube")
    cone = load(SHAPES + "Cone")
    sphere = load(SHAPES + "Sphere")
    cylinder = load(SHAPES + "Cylinder")
    snow = load(MATERIALS + "MI_AA_Snow")
    rock = load(MATERIALS + "MI_AA_Rock")
    ice = load(MATERIALS + "MI_AA_Ice")
    trunk = load(MATERIALS + "MI_AA_Trunk")
    canopy = load(MATERIALS + "MI_AA_Canopy")

    # Sky, sun, moon, fog, exposure.
    spawn_class("/Script/AboveAmbient.AAEnvironment", "Environment", (0.0, 0.0, 0.0))

    # Ground: a slab whose top is z = 0. Much wider than the valley, so nobody walks off an edge.
    shape(cube, snow, "Ground", "Floor", (0.0, 0.0, -5.0), (3000.0, 3000.0, 10.0))

    # Two ridges, north and south, 256 m from the middle: the valley floor between them is 512 m
    # wide. Each ridge is a row of snow cones with rock cones and slabs showing through.
    for side in (-1.0, 1.0):
        x = -900.0
        while x <= 900.0:
            width = rng.uniform(240.0, 360.0)
            height = rng.uniform(110.0, 190.0)
            # The foot of the cone stops at the edge of the valley floor.
            y = side * (256.0 + width * 0.5 + rng.uniform(0.0, 25.0))
            shape(cone, snow, "Ridges", "RidgePeak", (x, y, height * 0.5 - 2.0), (width, width, height), yaw=rng.uniform(0.0, 360.0))
            # A steeper, darker crag beside it.
            crag_width = width * rng.uniform(0.35, 0.5)
            crag_height = height * rng.uniform(0.55, 0.8)
            crag_x = x + rng.uniform(-40.0, 40.0)
            crag_y = side * (256.0 + crag_width * 0.5 + rng.uniform(20.0, 60.0))
            shape(cone, rock, "Ridges", "RidgeCrag", (crag_x, crag_y, crag_height * 0.5 - 2.0), (crag_width, crag_width, crag_height), yaw=rng.uniform(0.0, 360.0))
            # A higher row behind.
            back_width = rng.uniform(380.0, 520.0)
            back_height = rng.uniform(230.0, 330.0)
            shape(cone, snow, "Ridges", "RidgeBack", (x + rng.uniform(-60.0, 60.0), side * (470.0 + back_width * 0.5), back_height * 0.5 - 2.0), (back_width, back_width, back_height))
            x += rng.uniform(95.0, 150.0)
        # Rock slabs leaning out of the foot of the ridge.
        for _ in range(16):
            sx = rng.uniform(-420.0, 420.0)
            size = (rng.uniform(14.0, 34.0), rng.uniform(10.0, 22.0), rng.uniform(8.0, 20.0))
            shape(cube, rock, "Ridges", "RidgeSlab", (sx, side * rng.uniform(262.0, 292.0), size[2] * 0.2), size,
                  yaw=rng.uniform(0.0, 360.0), pitch=rng.uniform(-28.0, 28.0), roll=rng.uniform(-28.0, 28.0))

    # Low snow hills far up and down the valley, so the horizon is not a ruled line.
    for end in (-1.0, 1.0):
        for index in range(7):
            radius = rng.uniform(170.0, 300.0)
            height = rng.uniform(40.0, 90.0)
            shape(sphere, snow, "Ground", "FarHill", (end * rng.uniform(640.0, 900.0), -360.0 + index * 120.0 + rng.uniform(-30.0, 30.0), -2.0),
                  (radius * 2.0, radius * 2.0, height * 2.0))

    # The frozen lake: a flat disc 2 cm proud of the snow.
    shape(cylinder, ice, "Lake", "Lake", (LAKE_CENTER[0], LAKE_CENTER[1], -0.48), (LAKE_RADII[0] * 2.0, LAKE_RADII[1] * 2.0, 1.0))

    # Rocks on the valley floor: tilted cubes and squashed spheres, half buried.
    placed = 0
    attempts = 0
    while placed < 70 and attempts < 2000:
        attempts += 1
        x = rng.uniform(-250.0, 250.0)
        y = rng.uniform(-245.0, 245.0)
        if near_base(x, y, 34.0) or on_lake(x, y, 6.0):
            continue
        scale = rng.choice((0.8, 1.2, 1.6, 2.4, 3.5, 5.5))
        size = (scale * rng.uniform(0.8, 1.6), scale * rng.uniform(0.8, 1.6), scale * rng.uniform(0.6, 1.1))
        if rng.random() < 0.6:
            shape(cube, rock, "Rocks", "Rock", (x, y, size[2] * 0.15), size,
                  yaw=rng.uniform(0.0, 360.0), pitch=rng.uniform(-25.0, 25.0), roll=rng.uniform(-25.0, 25.0))
        else:
            shape(sphere, rock, "Rocks", "Boulder", (x, y, size[2] * 0.1), size, yaw=rng.uniform(0.0, 360.0))
        placed += 1

    # Trees: a dark cone on a trunk, with a snow cap. Groves near the ridges, a few on the floor.
    groves = []
    for _ in range(14):
        side = rng.choice((-1.0, 1.0))
        groves.append((rng.uniform(-240.0, 240.0), side * rng.uniform(150.0, 235.0), rng.uniform(18.0, 40.0), rng.randint(8, 16)))
    for _ in range(6):
        groves.append((rng.uniform(-220.0, 220.0), rng.uniform(-130.0, 130.0), rng.uniform(10.0, 22.0), rng.randint(4, 8)))
    trees = 0
    for grove_x, grove_y, grove_radius, grove_count in groves:
        for _ in range(grove_count):
            angle = rng.uniform(0.0, 2.0 * math.pi)
            distance = grove_radius * math.sqrt(rng.random())
            x = grove_x + math.cos(angle) * distance
            y = grove_y + math.sin(angle) * distance
            if near_base(x, y, 46.0) or on_lake(x, y, 4.0) or abs(y) > 250.0:
                continue
            height = rng.uniform(6.0, 11.0)
            width = height * rng.uniform(0.38, 0.5)
            trunk_height = height * 0.22
            shape(cylinder, trunk, "Trees", "Trunk", (x, y, trunk_height * 0.5), (0.45, 0.45, trunk_height + 0.4))
            canopy_height = height - trunk_height
            shape(cone, canopy, "Trees", "Canopy", (x, y, trunk_height + canopy_height * 0.5), (width, width, canopy_height))
            # Snow on the top third.
            cap_height = canopy_height * 0.36
            shape(cone, snow, "Trees", "SnowCap", (x, y, trunk_height + canopy_height - cap_height * 0.5 + 0.05),
                  (width * 0.40, width * 0.40, cap_height))
            trees += 1

    # The field station: its hut covers x and y from -4 to 4 m, door on the west side at y = 1.5 m.
    spawn_class("/Script/AboveAmbient.AAFieldStation", "FieldStation", (-4.0, -4.0, 0.0))

    # The player starts 10 m west of the door, facing the hut, with the valley beyond it.
    start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-1400.0, 150.0, 100.0), unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
    if start is None:
        raise RuntimeError("could not spawn the player start")
    start.set_actor_label("PlayerStart")

    if not levels.save_current_level():
        raise RuntimeError("could not save %s" % MAP_PATH)

    unreal.log("make_valley_map: OK, %d rocks, %d trees, %d actors in all" % (placed, trees, sum(counts.values()) + 3))


main()
