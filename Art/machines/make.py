"""Build one machine, check it, take its pictures, export it.

    blender -b --python-exit-code 1 -P make.py -- bloomery front,back,near,cold,night,export [style]
    python make.py crusher front,export B          (with the bpy package instead of the Blender app)

Pictures go to out/<name>-<shot>-<style>.jpg, exports to export/<name>.glb and .json. Exit code 1 if a check fails.
Shots: front, back, near (close up and hot), cold (frozen, on snow), night (running). Without a list: front."""
import importlib, os, sys, tempfile, threading, time
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import bpy
sys.stdout.reconfigure(line_buffering=True)                 # the app holds text back when it goes to a file, and the time cap would lose it
from kit import check, look
from kit.parts import Kit

SLOTS, CAP = 3, 600                                        # at most 3 of these run at once on this computer, each for at most 10 minutes
HEAT = {"front": 0.0, "back": 0.0, "near": 1.0, "cold": -1.0, "night": .8}

def take_slot():
    """Waits for one of the places, so many agents can work without choking the computer."""
    d = os.path.join(tempfile.gettempdir(), "above-ambient-blender"); os.makedirs(d, exist_ok=True); t = time.time()
    while time.time() - t < CAP:
        for i in range(SLOTS):
            p = os.path.join(d, f"slot-{i}")
            try:
                if os.path.exists(p) and time.time() - os.path.getmtime(p) > CAP + 60: os.remove(p)      # left behind by one that was killed
                os.close(os.open(p, os.O_CREAT | os.O_EXCL)); return p
            except OSError: pass
        time.sleep(1)
    sys.exit("no free place within the time cap")

def build(name, mod, style):
    bpy.ops.wm.read_factory_settings(use_empty=True); k = Kit(name, mod.CELLS, style, mod.FAMILY); mod.build(k); k.mesh(); return k

def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    name, shots, style = args[0], (args[1].split(",") if len(args) > 1 else ["front"]), args[2] if len(args) > 2 else "C"; mod = importlib.import_module("machines." + name); t = time.time()
    k = build(name, mod, style); t1 = time.time(); bad = check.problems(k)
    print(f"{name}: {k.tris()} triangles ({k.before} before hiding what nobody sees), {len(k.slots)} materials, {len(k.moving)} moving parts, built in {t1 - t:.1f} s, checked in {time.time() - t1:.1f} s: " + ("PASSES" if not bad else "FAILS"))
    for b in bad: print("  -", b)
    W, D, H = k.cells; d = max(W, D, H)
    for shot in shots:
        if shot == "export":
            os.makedirs(os.path.join(HERE, "export"), exist_ok=True); path = k.export(os.path.join(HERE, "export")); print("exported", os.path.basename(path) + ".glb", os.path.getsize(path + ".glb") // 1024, "KB"); continue
        os.makedirs(os.path.join(HERE, "out"), exist_ok=True); t1 = time.time(); look.clear(k.objects); look.person(look.stage(shot == "night", shot == "cold"), (W + .55, .15))
        for m in k.slots: look.material(k, m, HEAT[shot])
        eye = {"back": (W / 2 + d * 1.1, D + d * 1.2, 2.3), "near": (W / 2 - .9, -1.5, 1.45)}.get(shot, (W / 2 - d * .82, -d * 1.36, 1.7))
        look.shoot(os.path.join(HERE, "out", f"{name}-{shot}-{style}.jpg"), eye, (W / 2, D / 2, .85) if shot == "near" else (W / 2, D / 2, H * .43), lens=30 if shot == "near" else 34)
        print(f"picture {name}-{shot}-{style}.jpg in {time.time() - t1:.1f} s on {bpy.context.scene.cycles.device}")
    return 1 if bad else 0

place = take_slot(); alarm = threading.Timer(CAP, lambda: (print(f"time cap reached: {CAP} s", flush=True), os.remove(place), os._exit(3))); alarm.daemon = True; alarm.start(); code = 2
try: code = main()
finally:
    alarm.cancel()
    if os.path.exists(place): os.remove(place)
sys.exit(code)
