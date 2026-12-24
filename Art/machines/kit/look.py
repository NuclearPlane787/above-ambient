"""Pictures of a machine: always the same light, the same places to stand, a person and a 1 m grid beside it.
heat: -1 frozen over, 0 running at room temperature, 1 as hot as it gets."""
import math, os
import bpy
from mathutils import Vector

CEILING = 1.9                                  # the brightest one colour of a glow can get, before the camera

def material(kit, name, heat, run=False):
    c, rough, metal = kit.palette[name]; st = kit.style; m = bpy.data.materials.get(kit.called(name)) or bpy.data.materials.new(kit.called(name)); m.use_nodes = True; t = m.node_tree; t.nodes.clear(); N, L = t.nodes.new, t.links.new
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
    if name == "belt":                                                                      # ribs across every belt, .25 m apart
        uv = N("ShaderNodeUVMap"); uv.uv_map = "run"; sp = N("ShaderNodeSeparateXYZ"); L(uv.outputs[0], sp.inputs[0]); s = math_("FRACT", math_("MULTIPLY", sp.outputs[0], 4.0)); rib = math_("MULTIPLY", math_("GREATER_THAN", s, .01), math_("LESS_THAN", s, .09)); c = tuple(c); base = mix(rib, c, tuple(q * 2.8 for q in c))
    noise = N("ShaderNodeTexNoise"); noise.inputs["Scale"].default_value = 9; noise.inputs["Detail"].default_value = 6; co = N("ShaderNodeTexCoord"); L(co.outputs["Object"], noise.inputs["Vector"]); nz = noise.outputs[0]
    tone = math_("ADD", 0.89 - .17 * st.tone, math_("ADD", math_("MULTIPLY", a.outputs[1], 0.34 * st.tone), math_("MULTIPLY", nz, 0.24))); g = N("ShaderNodeCombineColor"); [L(tone, g.inputs[i]) for i in range(3)]
    col = mix(1.0, base if name == "belt" else c, g.outputs[0], "MULTIPLY"); dirt = math_("MULTIPLY", math_("SUBTRACT", 1.0, sep.outputs[0]), math_("MULTIPLY", math_("ADD", 0.55, nz), st.dirt), True); col = mix(dirt, col, tuple(q * .22 + .004 for q in c)); r = rough
    if heat < 0:
        geo = N("ShaderNodeNewGeometry"); sx = N("ShaderNodeSeparateXYZ"); L(geo.outputs["Normal"], sx.inputs[0]); up = math_("ADD", math_("MULTIPLY", math_("MAXIMUM", sx.outputs[2], math_("MULTIPLY", sx.outputs[2], .3)), 0.55), math_("MULTIPLY", nz, 0.9)); f = math_("MULTIPLY", math_("MULTIPLY", math_("SUBTRACT", up, 0.28), 2.6 * -heat, True), sep.outputs[2], True); f = math_("MULTIPLY", f, math_("ADD", 0.35, sep.outputs[0]), True); f = math_("MULTIPLY", f, math_("SUBTRACT", 1.0, math_("MULTIPLY", rib, .5))) if name == "belt" else f
        col = mix(f, col, (0.80, 0.87, 0.93)); rr = N("ShaderNodeMix"); rr.inputs[2].default_value = rough; rr.inputs[3].default_value = 0.75; L(f, rr.inputs[0]); L(rr.outputs[0], b.inputs["Roughness"]); mm = math_("MULTIPLY", metal, math_("SUBTRACT", 1.0, f)); L(mm, b.inputs["Metallic"])
    else: b.inputs["Roughness"].default_value = r; b.inputs["Metallic"].default_value = metal
    if name in ("lamp", "signal") and run: b.inputs["Emission Color"].default_value = (*(q / max(c) * w for q, w in zip(c, (.78, .90, 1))), 1); b.inputs["Emission Strength"].default_value = 5
    elif heat > 0:
        x = math_("MULTIPLY", sep.outputs[1], heat); fire = N("ShaderNodeMapRange"); fire.interpolation_type = "SMOOTHSTEP"; L(x, fire.inputs["Value"]); fire.inputs["From Min"].default_value = .5; fire.inputs["From Max"].default_value = .8
        geo = N("ShaderNodeNewGeometry"); sx = N("ShaderNodeSeparateXYZ"); L(geo.outputs["Normal"], sx.inputs[0]); crust = math_("ADD", math_("ADD", math_("MULTIPLY", a.outputs[1], .22), math_("MULTIPLY", math_("ADD", math_("MULTIPLY", sx.outputs[2], .5), .5), .17)), math_("MULTIPLY", sep.outputs[0], .11))
        x = math_("MULTIPLY", x, math_("SUBTRACT", 1.0, math_("MULTIPLY", fire.outputs["Result"], crust)))                # in a fire no two coals are alike: what lies open is cooler than the gaps between
        over = math_("MAXIMUM", math_("SUBTRACT", x, 0.30), 0.0); bb = N("ShaderNodeBlackbody"); L(math_("ADD", 820.0, math_("MULTIPLY", x, 1050.0)), bb.inputs[0]); bright = math_("MULTIPLY", math_("POWER", over, 2.6), math_("ADD", 8.0, math_("MULTIPLY", nz, 44.0)))
        rgb, light = N("ShaderNodeSeparateColor"), N("ShaderNodeCombineColor"); L(bb.outputs[0], rgb.inputs[0])                            # each colour has a ceiling, red reaches it first: so what is hotter turns from red to orange to yellow, as in the eye, and never pink
        for i in range(3): L(math_("MULTIPLY", CEILING, math_("SUBTRACT", 1.0, math_("EXPONENT", math_("MULTIPLY", math_("MULTIPLY", rgb.outputs[i], bright), -1.0 / CEILING)))), light.inputs[i])
        L(light.outputs[0], b.inputs["Emission Color"]); b.inputs["Emission Strength"].default_value = 1.0
        hot = N("ShaderNodeMapRange"); hot.interpolation_type = "SMOOTHSTEP"; L(x, hot.inputs["Value"]); hot.inputs["From Min"].default_value = .36; hot.inputs["From Max"].default_value = .62                # what glows is scale and gives back little daylight
        col = mix(math_("MULTIPLY", hot.outputs["Result"], .85), col, (.012, .009, .008)); L(math_("MULTIPLY", metal, math_("SUBTRACT", 1.0, hot.outputs["Result"])), b.inputs["Metallic"]); L(math_("ADD", r, math_("MULTIPLY", hot.outputs["Result"], max(0, .8 - r))), b.inputs["Roughness"])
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

def stage(night=False, snow=False, across=(2, 2), behind=False):
    """behind: the sun stands behind the machine, for a picture of its back."""
    sc = bpy.context.scene; device = graphics_card(); sc.render.engine = "CYCLES"; sc.cycles.device = "CPU" if device == "CPU" else "GPU"; sc.render.threads_mode = "FIXED"; sc.render.threads = min(6, os.cpu_count() or 1); sc.cycles.use_denoising = True; sc.cycles.samples = 24; sc.view_settings.view_transform = "AgX"; sc.view_settings.look = "AgX - Medium High Contrast"
    w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; bg = w.node_tree.nodes["Background"]; bg.inputs[0].default_value = (0.42, 0.55, 0.72, 1) if not night else (0.10, 0.145, 0.24, 1); bg.inputs[1].default_value = 0.75 if not night else 0.55
    s = bpy.data.lights.new("sun", "SUN"); s.energy = 3.6 if not night else 0.45; s.color = (1, .91, .80) if not night else (.7, .8, 1); s.angle = .05; o = bpy.data.objects.new("sun", s); o.rotation_euler = (math.radians(52), 0, math.radians(-38 + 180 * behind)); sc.collection.objects.link(o)
    def flat(name, c, r=.9): m = bpy.data.materials.new(name); m.use_nodes = True; b = m.node_tree.nodes["Principled BSDF"]; b.inputs["Base Color"].default_value = (*c, 1); b.inputs["Roughness"].default_value = r; return m
    X, Y = across; bpy.ops.mesh.primitive_plane_add(size=80 + 6 * max(X, Y), location=(X / 2, Y / 2, -.002)); bpy.context.object.data.materials.append(flat("floor", (.27, .28, .29) if not snow else (.62, .66, .70)))
    line = flat("line", (.16, .17, .18) if not snow else (.50, .55, .60))
    far = 7 + int(max(X, Y) * .8)
    for ax, n, mid in ((0, X, Y / 2), (1, Y, X / 2)):
        for i in range(-far, int(n) + far + 1): bpy.ops.mesh.primitive_plane_add(size=1, location=(i, mid, 0) if ax == 0 else (mid, i, 0)); p = bpy.context.object; L = 2 * far + (Y if ax == 0 else X); p.scale = (.012, L, 1) if ax == 0 else (L, .012, 1); p.data.materials.append(line)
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

def shoot(path, eye, target, lens=35, size=(1120, 840)):
    sc = bpy.context.scene; c = bpy.data.objects.get("cam")
    if not c: c = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(c); sc.camera = c
    c.location = eye; c.rotation_euler = (Vector(target) - Vector(eye)).to_track_quat("-Z", "Y").to_euler(); c.data.lens = lens; sc.render.resolution_x, sc.render.resolution_y = size; sc.render.filepath = path; sc.render.image_settings.file_format = "PNG" if path.endswith(".png") else "JPEG"; sc.render.image_settings.quality = 90; bpy.ops.render.render(write_still=True)

def plain(name, colour):
    """A colour without light or shade."""
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name); m.use_nodes = True; t = m.node_tree; t.nodes.clear(); e = t.nodes.new("ShaderNodeEmission"); e.inputs[0].default_value = (*colour, 1); o = t.nodes.new("ShaderNodeOutputMaterial"); t.links.new(e.outputs[0], o.inputs[0]); return m

def dress(o, material):
    """Shows this object in one material, without touching the mesh it shares with others."""
    for s in o.material_slots: s.link = "OBJECT"; s.material = material

def outline_stage():
    """Nothing but white."""
    sc = bpy.context.scene; device = graphics_card(); sc.render.engine = "CYCLES"; sc.cycles.device = "CPU" if device == "CPU" else "GPU"; sc.cycles.samples = 8; sc.view_settings.view_transform = "Standard"; sc.view_settings.look = "None"; w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[0].default_value = (1, 1, 1, 1); w.node_tree.nodes["Background"].inputs[1].default_value = 1.0
