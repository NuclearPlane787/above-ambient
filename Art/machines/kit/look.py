"""Pictures of a machine: always the same light, the same places to stand, a person and a 1 m grid beside it.
heat: -1 frozen over, 0 running at room temperature, 1 as hot as it gets."""
import math, os
import bpy
from mathutils import Vector

def material(kit, name, heat):
    c, rough, metal = kit.palette[name]; st = kit.style; m = bpy.data.materials.get(name) or bpy.data.materials.new(name); m.use_nodes = True; t = m.node_tree; t.nodes.clear(); N, L = t.nodes.new, t.links.new
    out, b, a, sep = N("ShaderNodeOutputMaterial"), N("ShaderNodeBsdfPrincipled"), N("ShaderNodeVertexColor"), N("ShaderNodeSeparateColor"); a.layer_name = "aa"; L(a.outputs[0], sep.inputs[0]); L(b.outputs[0], out.inputs[0])
    def math_(op, x, y=None, clamp=False):
        n = N("ShaderNodeMath"); n.operation = op; n.use_clamp = clamp
        for i, q in enumerate((x, y)):
            if q is None: continue
            if isinstance(q, (int, float)): n.inputs[i].default_value = q
            else: L(q, n.inputs[i])
        return n.outputs[0]
    def mix(f, x, y, kind="MIX"):
        n = N("ShaderNodeMix"); n.data_type = "RGBA"; n.blend_type = kind; n.inputs[0].default_value = f if isinstance(f, (int, float)) else 0
        if not isinstance(f, (int, float)): L(f, n.inputs[0])
        for i, q in ((6, x), (7, y)):
            if isinstance(q, tuple): n.inputs[i].default_value = (*q, 1)
            else: L(q, n.inputs[i])
        return n.outputs[2]
    noise = N("ShaderNodeTexNoise"); noise.inputs["Scale"].default_value = 9; noise.inputs["Detail"].default_value = 6; co = N("ShaderNodeTexCoord"); L(co.outputs["Object"], noise.inputs["Vector"]); nz = noise.outputs[0]
    tone = math_("ADD", 0.89 - .17 * st.tone, math_("ADD", math_("MULTIPLY", a.outputs[1], 0.34 * st.tone), math_("MULTIPLY", nz, 0.24))); g = N("ShaderNodeCombineColor"); [L(tone, g.inputs[i]) for i in range(3)]
    col = mix(1.0, c, g.outputs[0], "MULTIPLY"); dirt = math_("MULTIPLY", math_("SUBTRACT", 1.0, sep.outputs[0]), math_("MULTIPLY", math_("ADD", 0.55, nz), st.dirt), True); col = mix(dirt, col, tuple(q * .22 + .004 for q in c)); r = rough
    if heat < 0:
        geo = N("ShaderNodeNewGeometry"); sx = N("ShaderNodeSeparateXYZ"); L(geo.outputs["Normal"], sx.inputs[0]); up = math_("ADD", math_("MULTIPLY", sx.outputs[2], 0.55), math_("MULTIPLY", nz, 0.9)); f = math_("MULTIPLY", math_("MULTIPLY", math_("SUBTRACT", up, 0.28), 2.6 * -heat, True), sep.outputs[2], True); f = math_("MULTIPLY", f, math_("ADD", 0.35, sep.outputs[0]), True)
        col = mix(f, col, (0.80, 0.87, 0.93)); rr = N("ShaderNodeMix"); rr.inputs[2].default_value = rough; rr.inputs[3].default_value = 0.75; L(f, rr.inputs[0]); L(rr.outputs[0], b.inputs["Roughness"]); mm = math_("MULTIPLY", metal, math_("SUBTRACT", 1.0, f)); L(mm, b.inputs["Metallic"])
    else: b.inputs["Roughness"].default_value = r; b.inputs["Metallic"].default_value = metal
    if heat > 0:
        x = math_("MULTIPLY", sep.outputs[1], heat); over = math_("MAXIMUM", math_("SUBTRACT", x, 0.30), 0.0); bb = N("ShaderNodeBlackbody"); L(math_("ADD", 820.0, math_("MULTIPLY", x, 1050.0)), bb.inputs[0]); L(bb.outputs[0], b.inputs["Emission Color"])
        L(math_("MULTIPLY", math_("POWER", over, 2.6), math_("ADD", 4.0, math_("MULTIPLY", nz, 24.0))), b.inputs["Emission Strength"])
    L(col, b.inputs["Base Color"]); return m

def graphics_card():
    """Render on the graphics card if there is one; returns what is used."""
    try:
        try: bpy.ops.preferences.addon_enable(module="cycles")
        except Exception: pass
        p = bpy.context.preferences.addons["cycles"].preferences
        for kind in ("OPTIX", "CUDA", "METAL"):
            try: p.compute_device_type = kind
            except TypeError: continue
            p.refresh_devices(); on = [d for d in p.devices if d.type == kind]
            if on:
                for d in p.devices: d.use = d.type == kind
                return kind
    except Exception as e: print("no graphics card:", e)
    return "CPU"

def clear(keep):
    """Takes away the last picture's light, floor and person, not the machine."""
    for o in [o for o in bpy.data.objects if o not in keep]: bpy.data.objects.remove(o, do_unlink=True)
    for group in (bpy.data.worlds, bpy.data.lights, bpy.data.cameras):
        for x in list(group): group.remove(x)

def stage(night=False, snow=False):
    sc = bpy.context.scene; device = graphics_card(); sc.render.engine = "CYCLES"; sc.cycles.device = "CPU" if device == "CPU" else "GPU"; sc.render.threads_mode = "FIXED"; sc.render.threads = min(6, os.cpu_count() or 1); sc.cycles.use_denoising = True; sc.cycles.samples = 24; sc.view_settings.view_transform = "AgX"; sc.view_settings.look = "AgX - Medium High Contrast"
    w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; bg = w.node_tree.nodes["Background"]; bg.inputs[0].default_value = (0.42, 0.55, 0.72, 1) if not night else (0.10, 0.145, 0.24, 1); bg.inputs[1].default_value = 0.75 if not night else 0.55
    s = bpy.data.lights.new("sun", "SUN"); s.energy = 3.6 if not night else 0.45; s.color = (1, .91, .80) if not night else (.7, .8, 1); s.angle = .05; o = bpy.data.objects.new("sun", s); o.rotation_euler = (math.radians(52), 0, math.radians(-38)); sc.collection.objects.link(o)
    def flat(name, c, r=.9): m = bpy.data.materials.new(name); m.use_nodes = True; b = m.node_tree.nodes["Principled BSDF"]; b.inputs["Base Color"].default_value = (*c, 1); b.inputs["Roughness"].default_value = r; return m
    bpy.ops.mesh.primitive_plane_add(size=60, location=(1, 1, -.002)); bpy.context.object.data.materials.append(flat("floor", (.27, .28, .29) if not snow else (.62, .66, .70)))
    line = flat("line", (.16, .17, .18) if not snow else (.50, .55, .60))
    for i in range(-6, 9):
        for ax in (0, 1): bpy.ops.mesh.primitive_plane_add(size=1, location=((i, 1, 0) if ax == 0 else (1, i, 0))); p = bpy.context.object; p.scale = (.012, 15, 1) if ax == 0 else (15, .012, 1); p.data.materials.append(line)
    man = flat("man", (.55, .42, .30)); return man

def person(man, at):
    """1.8 m tall, plain on purpose."""
    def limb(a, b, r):
        a, b = Vector(a) + Vector((*at, 0)), Vector(b) + Vector((*at, 0)); d = b - a
        bpy.ops.mesh.primitive_cylinder_add(vertices=20, radius=r, depth=d.length, location=(a + b) / 2, rotation=d.to_track_quat("Z", "Y").to_euler()); o = [bpy.context.object]
        for p in (a, b): bpy.ops.mesh.primitive_uv_sphere_add(segments=20, ring_count=10, radius=r, location=p); o.append(bpy.context.object)
        for x in o: x.data.materials.append(man); x.data.shade_smooth()
    for s in (-1, 1): limb((s * .10, 0, .08), (s * .09, 0, .82), .075); limb((s * .225, 0, 1.40), (s * .27, .02, .86), .050)
    limb((0, 0, .95), (0, 0, 1.32), .155); limb((0, 0, 1.655), (0, 0, 1.69), .108)

def shoot(path, eye, target, lens=35, size=(960, 720)):
    sc = bpy.context.scene; c = bpy.data.objects.get("cam")
    if not c: c = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(c); sc.camera = c
    c.location = eye; c.rotation_euler = (Vector(target) - Vector(eye)).to_track_quat("-Z", "Y").to_euler(); c.data.lens = lens; sc.render.resolution_x, sc.render.resolution_y = size; sc.render.filepath = path; sc.render.image_settings.file_format = "JPEG"; sc.render.image_settings.quality = 90; bpy.ops.render.render(write_still=True)
