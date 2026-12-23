"""M_Machine, the one material of every machine. Runs inside Unreal (see in_unreal.py). It does what kit/look.py does in Blender.

In  UV 0           a place in the palette (T_MachinePalette: colour, T_MachineSurface: roughness, metal), written by the export of kit/parts.py
    vertex colour  R clean, G heat, B frost, A tone
    UV 1           belts only: metres along, and metres a second when Run is 1. A belt runs towards larger metres
    Four numbers per instance. For instanced meshes: per-instance custom data 0 to 3. For a mesh of its own: custom primitive data 0 to 3
      0 Heat   0 to 1          2 Run    1 at full speed, 0 standing; above 0 its lamps are lit
      1 Frost  0 to 1          3 Phase  seconds the belts have run already: they stand at (Phase + Run x time) x their own speed, so they can stop and start without a jump

Vertex colours arrive as they were in Blender, to 1 part in 255: the glTF importer turns them round once and building the mesh turns them back.
So nothing is undone here. unreal/check-bars.ps1 proves it on the pixels of the running game."""
import unreal
mel, eal = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary

SHADE = r"""
float n = saturate(Noise);
float3 paint = Palette.rgb; float kind = Surface.b;                                                // kind: 1 a belt, 0.5 a lamp
float rib = 0; if (kind > 0.75) { float s = frac((Along.x - Along.y * (Phase + Run * Seconds)) / 0.25); rib = smoothstep(0.0, 0.015, s) * (1 - smoothstep(0.085, 0.10, s)); paint *= 1 + 1.8 * rib; }       // ribs across, 0.25 m apart
float3 c = paint * (0.89 - 0.17 * Tone + ToneK * 0.34 * Tone + n * 0.24);                       // neighbouring bricks and planks differ
c = lerp(c, paint * 0.22 + 0.004, saturate((1 - Clean) * (0.55 + n) * Dirt));                    // soot and grime, in corners first
float rough = Surface.r, metal = Surface.g;
float f = saturate(saturate((max(NormalZ, NormalZ * 0.3) * 0.55 + n * 0.9 - 0.28) * 2.6 * Frost) * FrostK * (0.35 + Clean)) * (1 - 0.5 * rib);   // frost lies on top, less on walls and least below, thinner in corners and on the ribs of a belt
c = lerp(c, float3(0.80, 0.87, 0.93), f);
OutRoughness = lerp(rough, 0.75, f); OutMetallic = metal * (1 - f);
float x = HeatK * Heat; x *= 1 - smoothstep(0.5, 0.8, x) * (0.22 * ToneK + 0.17 * (NormalZ * 0.5 + 0.5) + 0.11 * Clean);     // in a fire no two coals are alike: what lies open is cooler than the gaps between
float T = 820 + 1050 * x;                                                                        // 820 to 1870 kelvin
float u = (0.860117757 + 1.54118254e-4 * T + 1.28641212e-7 * T * T) / (1.0 + 8.42420235e-4 * T + 7.08145163e-7 * T * T);
float v = (0.317398726 + 4.22806245e-5 * T + 4.20481691e-8 * T * T) / (1.0 - 2.89741816e-5 * T + 1.61456053e-7 * T * T);
float3 xyY = float3(3 * u, 2 * v, 0) / (2 * u - 8 * v + 4); float3 XYZ = float3(xyY.x, xyY.y, 1 - xyY.x - xyY.y) / xyY.y;
float3 glow = max(0, float3(dot(XYZ, float3(3.2404542, -1.5371385, -0.4985314)), dot(XYZ, float3(-0.9692660, 1.8760108, 0.0415560)), dot(XYZ, float3(0.0556434, -0.2040259, 1.0572252))));
glow *= pow(max(x - 0.30, 0), 2.6) * (8 + 44 * n); OutGlow = @C@ * (1 - exp(-glow / @C@)) * Glow;      // each colour has a ceiling, red reaches it first: so what is hotter turns from red to orange to yellow, never pink
float hot = smoothstep(0.36, 0.62, x); c = lerp(c, float3(0.012, 0.009, 0.008), 0.85 * hot); OutMetallic *= 1 - hot; OutRoughness = lerp(OutRoughness, max(OutRoughness, 0.8), hot);      // what glows is scale and gives back little daylight
if (kind > 0.25 && kind < 0.75 && Run > 0) OutGlow += Palette.rgb / max(max(Palette.r, Palette.g), max(Palette.b, 0.01)) * float3(0.78, 0.90, 1.0) * 2;       // a lamp lights in the colour of its glass
return c;
"""

GRID = r"""
float2 p = Place.xy / 100, d = abs(frac(p - 0.5) - 0.5); float w = max(0.010, Depth * 0.000012);
return lerp(float3(0.20, 0.205, 0.21), float3(0.085, 0.09, 0.095), max(saturate(1.5 - d.x / w), saturate(1.5 - d.y / w)) * saturate(1.6 - Depth / 4000));
"""

def fresh(folder, name):
    path = f"{folder}/{name}"
    if eal.does_asset_exist(path): m = unreal.load_asset(path); mel.delete_all_material_expressions(m); return m
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())

def node(m, kind, x, y, **props):
    e = mel.create_material_expression(m, getattr(unreal, "MaterialExpression" + kind), x, y)
    for k, v in props.items(): e.set_editor_property(k, v)
    return e

def join(a, out, b, into):
    if not mel.connect_material_expressions(a, out, b, into): raise RuntimeError(f"could not connect {a.get_name()}.{out} to {b.get_name()}.{into}; its inputs are {list(mel.get_material_expression_input_names(b))}")

def code(m, title, text, wires, x, y, outputs=()):
    """A piece of HLSL with named inputs. outputs: (name, how many numbers) beside the returned colour."""
    kinds = {1: unreal.CustomMaterialOutputType.CMOT_FLOAT1, 3: unreal.CustomMaterialOutputType.CMOT_FLOAT3}; inputs, more = [], []
    for name in wires: i = unreal.CustomInput(); i.set_editor_property("input_name", name); inputs.append(i)
    for name, n in outputs: o = unreal.CustomOutput(); o.set_editor_properties(dict(output_name=name, output_type=kinds[n])); more.append(o)
    c = node(m, "Custom", x, y, code=text, description=title, output_type=kinds[3], inputs=inputs, additional_outputs=more)
    for name, (source, out) in wires.items(): join(source, out, c, name)
    return c

def to(m, e, out, prop):
    if not mel.connect_material_property(e, out, prop): raise RuntimeError(f"could not connect {out} to {prop}")

def vertex_colour(m): return node(m, "VertexColor", -900, 0)

def per_instance(m, name, index, y):
    """A number per instance: custom data of instanced meshes, or custom primitive data of a mesh of its own."""
    alone = node(m, "ScalarParameter", -1200, y, parameter_name=name, default_value=0.0, use_custom_primitive_data=True, primitive_data_index=index)
    many = node(m, "PerInstanceCustomData", -900, y, data_index=index, const_default_value=0.0); join(alone, "", many, ""); return many

def make(folder, palette, surface, style, save):
    P = unreal.MaterialProperty
    # the machines
    m = fresh(folder, "M_Machine"); m.set_editor_properties(dict(used_with_instanced_static_meshes=True, used_with_nanite=True)); vc = vertex_colour(m); uv = node(m, "TextureCoordinate", -1200, -500, coordinate_index=0)
    look = []
    for name, tex, kind, y in (("Palette", palette, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -600), ("Surface", surface, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, -350)):
        t = node(m, "TextureSampleParameter2D", -900, y, parameter_name=name, texture=tex, sampler_type=kind, mip_value_mode=unreal.TextureMipValueMode.TMVM_MIP_LEVEL, const_mip_value=0); join(uv, "", t, "UVs"); look.append(t)
    place = node(m, "LocalPosition", -1500, 300, local_origin=unreal.LocalPositionOrigin.INSTANCE); luck = node(m, "PerInstanceRandom", -1500, 420); far = node(m, "Multiply", -1350, 420, const_b=1777.0); join(luck, "", far, "A"); shift = node(m, "Add", -1200, 330); join(place, "", shift, "A"); join(far, "", shift, "B")
    noise = node(m, "Noise", -900, 300, scale=.09, quality=1, noise_function=unreal.NoiseFunction.NOISEFUNCTION_GRADIENT_TEX3D, turbulence=False, levels=3, output_min=0.0, output_max=1.0, level_scale=2.0); join(shift, "", noise, "World Position")
    along = node(m, "TextureCoordinate", -900, -120, coordinate_index=1); clock = node(m, "Time", -900, 1250); normal = node(m, "VertexNormalWS", -1200, 520); up = node(m, "ComponentMask", -900, 520, r=False, g=False, b=True, a=False); join(normal, "", up, "")
    number = lambda name, value, y: node(m, "ScalarParameter", -900, y, parameter_name=name, default_value=value)
    c = code(m, "Machine", SHADE.replace("@C@", str(CEILING)), dict(Palette=(look[0], "RGB"), Surface=(look[1], "RGB"), Clean=(vc, "R"), HeatK=(vc, "G"), FrostK=(vc, "B"), ToneK=(vc, "A"), Noise=(noise, ""), NormalZ=(up, ""), Along=(along, ""), Seconds=(clock, ""),
        Heat=(per_instance(m, "Heat", 0, 650), ""), Frost=(per_instance(m, "Frost", 1, 750), ""), Run=(per_instance(m, "Run", 2, 850), ""), Phase=(per_instance(m, "Phase", 3, 950), ""), Tone=(number("Tone", style.tone, 1050), ""), Dirt=(number("Dirt", style.dirt, 1120), ""), Glow=(number("Glow", GLOW, 1190), "")), -300, 0, (("OutRoughness", 1), ("OutMetallic", 1), ("OutGlow", 3)))
    to(m, c, "", P.MP_BASE_COLOR); to(m, c, "OutRoughness", P.MP_ROUGHNESS); to(m, c, "OutMetallic", P.MP_METALLIC); to(m, c, "OutGlow", P.MP_EMISSIVE_COLOR); mel.recompile_material(m); save(m)
    # for the test: vertex colours G, B and A as they reach the pixel, as a base colour
    q = fresh(folder, "M_MachineProbe"); q.set_editor_properties(dict(used_with_instanced_static_meshes=True, used_with_nanite=True)); vc = vertex_colour(q)
    c = code(q, "Probe", "return float3(G, B, A);", dict(G=(vc, "G"), B=(vc, "B"), A=(vc, "A")), -300, 0); to(q, c, "", P.MP_BASE_COLOR); mel.recompile_material(q); save(q)
    # the floor of the showroom, with the 1 m grid
    g = fresh(folder, "M_Grid"); c = code(g, "Grid", GRID, dict(Place=(node(g, "WorldPosition", -900, 0), ""), Depth=(node(g, "PixelDepth", -900, 200), "")), -300, 0); to(g, c, "", P.MP_BASE_COLOR); rough = node(g, "Constant", -300, 300, r=.9); to(g, rough, "", P.MP_ROUGHNESS); mel.recompile_material(g); save(g)
    # the person beside the machines
    h = fresh(folder, "M_Person"); to(h, node(h, "Constant3Vector", -300, 0, constant=unreal.LinearColor(.42, .32, .23, 1)), "", P.MP_BASE_COLOR); to(h, node(h, "Constant", -300, 200, r=.9), "", P.MP_ROUGHNESS); mel.recompile_material(h); save(h)

CEILING = 1.9    # the brightest one colour of a glow can get, before Glow; the same number as in kit/look.py
GLOW = 0.6       # how bright a glow is against the game's daylight (sun 8 lux); set by eye
