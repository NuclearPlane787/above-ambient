"""Runs inside the game on /Game/Maps/World with graphics but without a window, started by measure-world.ps1.

It puts the player's eyes at a list of places, waits until every shader is compiled and the light has settled, and saves
what the screen would show. It also notes the memory of the program and what compiling cost.
The environment variable AA_WORLD_JOB names a JSON file: export, out, folder (for the pictures) and views, a list of
  { name, x, y, look: [x, y] or [x, y, z] }     eyes 1.6 m over the ground at x, y, looking at a place on the map;
                                                with z the eyes hang that high over the sea instead
  { name, formation, away, bearing }            a formation from that far away; bearing: seen from there, or its front
"""

import ctypes
import ctypes.wintypes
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

with open(os.environ["AA_WORLD_JOB"], encoding="utf-8") as job:
    JOB = json.load(job)
SETTLE_FRAMES = JOB.get("settle_frames", 150)
EYES_M = 1.6

world_map = data.load(JOB["export"])
level = unreal.find_object(None, "/Game/Maps/World.World")
report = {"pictures": [], "problems": []}
clock = time.time()


def say(text):
    unreal.log("world: %6.1f s  %s" % (time.time() - clock, text))


def command(text):
    unreal.SystemLibrary.execute_console_command(level, text)


def memory():
    """The program's memory in MB: resident now, resident at most, and all that it asked for."""
    class Counters(ctypes.Structure):
        _fields_ = [("cb", ctypes.wintypes.DWORD), ("faults", ctypes.wintypes.DWORD)] + [(name, ctypes.c_size_t) for name in (
            "peak_resident", "resident", "peak_paged", "paged", "peak_nonpaged", "nonpaged", "pagefile", "peak_pagefile", "private")]
    counters = Counters()
    counters.cb = ctypes.sizeof(counters)
    kernel = ctypes.WinDLL("kernel32")
    kernel.GetCurrentProcess.restype = ctypes.wintypes.HANDLE
    kernel.K32GetProcessMemoryInfo.argtypes = [ctypes.wintypes.HANDLE, ctypes.c_void_p, ctypes.wintypes.DWORD]
    if not kernel.K32GetProcessMemoryInfo(kernel.GetCurrentProcess(), ctypes.byref(counters), counters.cb):
        return None
    return {"resident_mb": counters.resident >> 20, "peak_resident_mb": counters.peak_resident >> 20, "private_mb": counters.private >> 20}


def ground(x, y, ignored):
    """The height in metres of what one stands on at a place: land or ice."""
    found = unreal.SystemLibrary.line_trace_single(level, unreal.Vector(*data.to_unreal(x, y, 1500)), unreal.Vector(*data.to_unreal(x, y, -100)),
                                                   unreal.TraceTypeQuery.ECC_VISIBILITY, True, ignored, unreal.DrawDebugTrace.NONE, True)
    return found.to_tuple()[5].z / 100.0 if found else None


class Photographer:
    def __init__(self):
        self.handle, self.work = None, self.run()

    def start(self):
        unreal.EditorPythonScripting.set_keep_python_script_alive(True)
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def tick(self, _):
        try:
            next(self.work)
        except StopIteration:
            self.finish()
        except Exception:
            report["problems"].append(traceback.format_exc())
            unreal.log_error("world: " + traceback.format_exc())
            self.finish()

    def rocks(self):
        return [a for a in unreal.GameplayStatics.get_all_actors_of_class(level, unreal.StaticMeshActor)
                if "/Formations/" in a.static_mesh_component.get_editor_property("static_mesh").get_path_name()]

    def place(self, view, pawn, rocks):
        """Where the eyes are and what they look at, in metres on the map."""
        if "formation" in view:
            one = next(f for f in world_map["formations"] if f["id"] == view["formation"])
            away = view.get("away") or max(35.0, 1.15 * max(one["height_m"], one["width_m"]))
            bearing = math.radians(one["yaw_deg"] if view.get("bearing") is None else view["bearing"])
            x, y = one["x"] + away * math.sin(bearing), one["y"] + away * math.cos(bearing)
            tx, ty, tz = one["x"], one["y"], one["z"] + 0.42 * one["height_m"]
        else:
            x, y, look = view["x"], view["y"], view["look"]
            tx, ty = look[:2]
            tz = look[2] if len(look) > 2 else None
        # On the land, the ice or, where that is lower, on the sea.
        z = view["z"] if "z" in view else max(ground(x, y, rocks + [pawn]), 0.0) + EYES_M
        return x, y, z, tx, ty, ground(tx, ty, [pawn]) if tz is None else tz

    def run(self):
        for _ in range(30):
            yield
        pawn = unreal.GameplayStatics.get_player_pawn(level, 0)
        controller = unreal.GameplayStatics.get_player_controller(level, 0)
        rocks = self.rocks()
        # Between two still pictures nothing moves, so shadows are drawn anew each frame: old pages leave dark splinters after a jump.
        command("r.Shadow.Virtual.Cache.ForceInvalidateDirectional 1")
        # The player's own eyes, held where they are put: nothing falls, walks or bumps.
        pawn.set_actor_enable_collision(False)
        pawn.get_editor_property("character_movement").set_movement_mode(unreal.MovementMode.MOVE_NONE)
        if controller.get_hud():
            controller.get_hud().set_editor_property("show_hud", False)
        eyes = unreal.GameplayStatics.get_player_camera_manager(level, 0)
        above = eyes.get_camera_location().z - pawn.get_actor_location().z
        report["memory_at_start"] = memory()
        for view in JOB["views"]:
            x, y, z, tx, ty, tz = self.place(view, pawn, rocks)
            yaw = math.degrees(math.atan2(tx - x, ty - y)) - 90.0
            pitch = math.degrees(math.atan2(tz - z, math.hypot(tx - x, ty - y)))
            wanted = unreal.Vector(*data.to_unreal(x, y, z))
            pawn.set_actor_location(unreal.Vector(wanted.x, wanted.y, wanted.z - above), False, True)
            controller.set_control_rotation(unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
            waited = 0.0
            for _ in range(3):
                # Shaders are asked for as they come into view, so ask, wait, draw a few frames and ask again.
                begun = time.time()
                unreal.AutomationLibrary.finish_loading_before_screenshot()
                waited += time.time() - begun
                for _ in range(12):
                    yield
            for _ in range(SETTLE_FRAMES):
                yield
            if (eyes.get_camera_location() - wanted).length() > 5.0:
                raise RuntimeError("%s: the eyes are not where they were put" % view["name"])
            file = os.path.join(JOB["folder"], view["name"] + ".png").replace("\\", "/")
            if os.path.exists(file):
                os.remove(file)
            command('Shot filename="%s" -nosuffix' % file)
            for _ in range(600):
                yield
                if os.path.exists(file) and os.path.getsize(file) > 0:
                    break
            else:
                raise RuntimeError("no picture came of " + view["name"])
            for _ in range(3):
                yield
            report["pictures"].append({"name": view["name"], "x": round(x, 1), "y": round(y, 1), "eyes_m": round(z, 1), "bearing_deg": round((yaw + 90.0) % 360.0),
                                       "pitch_deg": round(pitch, 1), "waited_for_shaders_s": round(waited, 1)})
            say("picture %s from (%.0f, %.0f), %.0f m up, to %.0f degrees; %.1f s for shaders" % (view["name"], x, y, z, (yaw + 90.0) % 360.0, waited))
        report["memory_at_end"] = memory()

    def finish(self):
        unreal.unregister_slate_post_tick_callback(self.handle)
        report["seconds"] = round(time.time() - clock, 1)
        with open(os.path.join(JOB["out"], "pictures.json"), "w", encoding="utf-8") as file:
            json.dump(report, file, indent=1)
        say("done")
        unreal.EditorPythonScripting.set_keep_python_script_alive(False)


Photographer().start()
