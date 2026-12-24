"""What make.py and group.py share: a place among the runs, building machines, putting them somewhere, finding where to stand."""
import importlib, math, os, sys, tempfile, threading, time
import bpy
from mathutils import Matrix, Vector
from . import motion
from .parts import Kit

SLOTS, CAP = 3, 600                                        # at most 3 of these run at once on this computer, each for at most 10 minutes
HEAT = {"front": 0.0, "back": 0.0, "near": 1.0, "night": .8, "above": 0.0}      # the pictures there are, and how hot the machine is in each

def take_slot():
    """Waits for one of the places, so many agents can work without choking the computer. A place is a lock on a file: the system gives it back when the program ends, however it ends."""
    d = os.path.join(tempfile.gettempdir(), "above-ambient-blender"); os.makedirs(d, exist_ok=True); t = time.time()
    while time.time() - t < CAP:
        for i in range(SLOTS):
            f = os.open(os.path.join(d, f"place-{i}"), os.O_CREAT | os.O_RDWR)
            try:
                if os.name == "nt": import msvcrt; msvcrt.locking(f, msvcrt.LK_NBLCK, 1)
                else: import fcntl; fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                return f
            except OSError: os.close(f)
        time.sleep(1)
    sys.exit("no free place within the time cap")

def load(name): return importlib.import_module(name if "." in name else "machines." + name)

def build(name, mod, style, only=None):
    """All pieces of a file: a machine is one, a set has several. only: one piece of a set."""
    kits = []
    for n, p in getattr(mod, "PIECES", {name: dict(cells=getattr(mod, "CELLS", None), build=getattr(mod, "build", None))}).items():
        if only and n != only: continue
        k = Kit(n, p["cells"], style, p.get("family", mod.FAMILY)); k.modern = mod.__name__.startswith("drafts."); k.limit, k.floor = p.get("triangles", getattr(mod, "TRIANGLES", 10000 if mod.__name__.startswith("drafts.") else 0)), p.get("floor", True); k.item = p.get("item", False); p["build"](k); k.mesh(); kits.append(k)
    return kits

def arrange(kits, layout):
    """Puts the pieces where the layout says. Returns [(kit, matrix)] and the corner of it all, masts included."""
    if not layout:
        x, layout = 0, []
        for k in kits: layout.append((k.name, (x, 0, 0), 0)); x += k.cells[0] + 1
    out, by, far = [], {k.name: k for k in kits}, Vector((0, 0, 0))
    for n, at, q in layout:
        W, D, H = by[n].cells; R = Matrix.Rotation(q * math.pi / 2, 4, "Z"); c = R @ Vector((W, D, 0)); M = Matrix.Translation(Vector(at) - Vector((min(0, c.x), min(0, c.y), 0))) @ R; out.append((by[n], M)); e = Vector(at) + Vector((abs(c.x), abs(c.y), max(H, max(p.z for p in by[n].v)))); far = Vector([max(p, r) for p, r in zip(far, e)])
    return out, far

def pose(scene, t, on=False, all=False):
    """Shows every piece where it stands, its moving parts at time t; on: switches, valves and needles as they stand while it runs; all: those too at t, and contents as high as t. Returns the objects in the picture."""
    shown = []
    for k, M in scene:
        for i, o in enumerate(k.objects):
            c = bpy.data.objects.new("shown", o.data); bpy.context.scene.collection.objects.link(c); P = Matrix.Translation(o.location); q = k.moving[i - 1] if i else None; put = q and q["motion"]["kind"] in motion.PUT; c.matrix_world = M @ P @ (motion.pose(q, t) if q and all else motion.pose(q, motion.at_work(q)) if put and on else motion.pose(q, t) if q and t and not put else Matrix()); shown.append(c)
    return shown

def beside(shot, far): return -.55 if shot == "above" else far.x + .55                                  # where the person stands: out of the way of the eye

def far_enough(way, z, aim, far, lens, ratio=.75, fill=.46, person=None):
    """Where to stand in direction `way` at height z, and where to look, so that everything from (0, 0, 0) to `far`, and the person beside it, fills the picture. ratio: its height over its width."""
    pts = [Vector((x, y, h)) for x in (0, far.x) for y in (0, far.y) for h in (0, far.z)] + [Vector(((far.x + .55 if person is None else person) + e, .15, h)) for e in (-.25, .25) for h in (0, 1.8)]; way = Vector((*way, 0)).normalized(); aim = Vector(aim); a, b = .5, 200
    def look(t):
        eye = Vector((aim.x, aim.y, z)) + way * t; at = aim
        for _ in range(4):
            f = (at - eye).normalized(); right = f.cross(Vector((0, 0, 1))).normalized(); up = right.cross(f)
            if any((p - eye).dot(f) < .3 for p in pts): return eye, at, False
            u = [(p - eye).dot(right) / (p - eye).dot(f) for p in pts]; v = [(p - eye).dot(up) / (p - eye).dot(f) for p in pts]; d = (at - eye).length; at = at + (right * (max(u) + min(u)) + up * (max(v) + min(v))) * d / 2
        return eye, at, max(u) - min(u) < 2 * fill * 36 / lens and max(v) - min(v) < 2 * fill * 36 * ratio / lens
    for _ in range(40): t = (a + b) / 2; a, b = (a, t) if look(t)[2] else (t, b)
    return look(b)[:2]

def camera(shot, far, first=None):
    """Eye, aim and lens of a picture; far: the corner of all there is to see; first: of a set's first piece. The shots are described in make.py."""
    W, D, H = far; start = (W / 2, D / 2, H * .45)
    if "/" in shot: q = [float(c) for c in shot.rstrip("hr").split("/")]; return q[:3], q[3:], 30
    if shot == "near": W, D, H = first or far; return (W / 2 - .9, -1.5, 1.45), (W / 2, D / 2, .85), 30
    way, z = {"back": ((.62, .78), max(2.3, H * .5)), "above": ((.60, -.80), H + 2)}.get(shot, ((-.52, -.85), max(1.7, H * .36))); eye, aim = far_enough(way, z, start, far, 34, person=beside(shot, far))
    for _ in range(5 if shot == "above" else 0): eye, aim = far_enough(way, H * .45 + math.hypot(eye[0] - W / 2, eye[1] - D / 2) * .78, start, far, 34, person=beside(shot, far))        # 38 degrees down
    return eye, aim, 34

def guarded(main):
    """Runs main() in one of the places, under the time cap, and ends the program with its exit code."""
    place = take_slot(); alarm = threading.Timer(CAP, lambda: (print(f"time cap reached: {CAP} s", flush=True), os._exit(3))); alarm.daemon = True; alarm.start(); code = 2
    try: code = main()
    finally: alarm.cancel(); os.close(place)
    sys.exit(code)
