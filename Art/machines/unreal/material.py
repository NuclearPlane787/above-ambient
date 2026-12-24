"""M_Machine, the one material of every machine. Runs inside Unreal (see in_unreal.py). It does what kit/look.py does in Blender.

In  UV 0           a place in the palette (T_MachinePalette: colour, T_MachineSurface: roughness, metal), written by the export of kit/parts.py
    vertex colour  R clean, G heat, B frost, A tone
    UV 1           belts only: metres along, and metres a second when Run is 1. A belt runs towards larger metres
    Four numbers per instance. For instanced meshes: per-instance custom data 0 to 3. For a mesh of its own: custom primitive data 0 to 3
      0 Heat   0 to 1          2 Run    1 at full speed, 0 standing; above 0 its lamps are lit
      1 Frost  0 to 1          3 Phase  seconds the belts have run already: they stand at (Phase + Run x time) x their own speed, so they can stop and start without a jump

Vertex colours arrive as they were in Blender, to 1 part in 255: the glTF importer turns them round once and building the mesh turns them back.
So nothing is undone here. unreal/check-bars.ps1 proves it on the pixels of the running game.

Frost is a text of its own, frost/frost.hlsl, with a picture of its own, T_Frost. It sits in a branch: a machine without frost does not pay for it.
M_MachineIce, the material of the icicles, lets them grow by moving their corners: GROW below. What lies in their mesh: kit/ice.py. It reads one of the four numbers, frost."""
import os
import unreal
from kit import style as looks
mel, eal = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
FROST = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "frost", "frost.hlsl"), encoding="utf-8").read()

SHADE = r"""
float n = saturate(Noise);
float3 paint = Palette.rgb; float kind = Surface.b;                                                // kind: 1 a belt, 0.5 a lamp
float rib = 0; if (kind > 0.75) { float s = frac((Along.x - Along.y * (Phase + Run * Seconds)) / 0.25); rib = smoothstep(0.0, 0.015, s) * (1 - smoothstep(0.085, 0.10, s)); paint *= 1 + 1.8 * rib; }       // ribs across, 0.25 m apart
float3 c = paint * (0.89 - 0.17 * Tone + ToneK * 0.34 * Tone + n * 0.24);                       // neighbouring bricks and planks differ
c = lerp(c, paint * 0.22 + 0.004, saturate((1 - Clean) * (0.55 + n) * Dirt));                    // soot and grime, in corners first
float rough = Surface.r, metal = Surface.g; OutRoughness = rough; OutMetallic = metal; OutNormal = WorldN; float OutHeight = 0; float3 Moonlit = 0;
// How far the place and the normal change from one pixel to the next. Nanite knows it for each triangle. A mesh drawn without Nanite asks the neighbouring pixels, which is not allowed inside a branch.
// For Nanite the neighbours would be wrong: they may lie on another triangle, and every sharp edge would get a white line.
#if IS_NANITE_PASS
float3 PosX = Parameters.WorldPosition_DDX, PosY = Parameters.WorldPosition_DDY, TurnX = Parameters.WorldGeoNormal_DDX, TurnY = Parameters.WorldGeoNormal_DDY;
#else
float3 PosX = DDX(Parameters.WorldPosition_CamRelative), PosY = DDY(Parameters.WorldPosition_CamRelative), TurnX = DDX(WorldN), TurnY = DDY(WorldN);
#endif
@FROST@
float RiseX = DDX(OutHeight) * 100, RiseY = DDY(OutHeight) * 100;
BRANCH
if (OutHeight > 0) { float3 a = cross(PosY, WorldN), b = cross(WorldN, PosX); float det = dot(PosX, a); OutNormal = normalize(abs(det) * WorldN - sign(det) * (RiseX * a + RiseY * b)); }      // the ice stands out of the surface: a bump, as in M. Mikkelsen, "Bump mapping unparametrized surfaces on the GPU"
float x = HeatK * Heat; x *= 1 - smoothstep(0.5, 0.8, x) * (0.22 * ToneK + 0.17 * (NormalZ * 0.5 + 0.5) + 0.11 * Clean);     // in a fire no two coals are alike: what lies open is cooler than the gaps between
float T = 820 + 1050 * x;                                                                        // 820 to 1870 kelvin
float u = (0.860117757 + 1.54118254e-4 * T + 1.28641212e-7 * T * T) / (1.0 + 8.42420235e-4 * T + 7.08145163e-7 * T * T);
float v = (0.317398726 + 4.22806245e-5 * T + 4.20481691e-8 * T * T) / (1.0 - 2.89741816e-5 * T + 1.61456053e-7 * T * T);
float3 xyY = float3(3 * u, 2 * v, 0) / (2 * u - 8 * v + 4); float3 XYZ = float3(xyY.x, xyY.y, 1 - xyY.x - xyY.y) / xyY.y;
float3 glow = max(0, float3(dot(XYZ, float3(3.2404542, -1.5371385, -0.4985314)), dot(XYZ, float3(-0.9692660, 1.8760108, 0.0415560)), dot(XYZ, float3(0.0556434, -0.2040259, 1.0572252))));
glow *= pow(max(x - 0.30, 0), 2.6) * (8 + 44 * n); OutGlow = @C@ * (1 - exp(-glow / @C@)) * Glow + Moonlit;      // each colour has a ceiling, red reaches it first: so what is hotter turns from red to orange to yellow, never pink
float hot = smoothstep(0.36, 0.62, x); c = lerp(c, float3(0.012, 0.009, 0.008), 0.85 * hot); OutMetallic *= 1 - hot; OutRoughness = lerp(OutRoughness, max(OutRoughness, 0.8), hot);      // what glows is scale and gives back little daylight
if (kind > 0.25 && kind < 0.75 && Run > 0) OutGlow += Palette.rgb / max(max(Palette.r, Palette.g), max(Palette.b, 0.01)) * float3(0.78, 0.90, 1.0) * 2;       // a lamp lights in the colour of its glass
return c;
"""

# ---- icicles ---- what lies in their mesh: kit/ice.py
GROW = r"""
float grown = saturate((Frost - @FROM@) / (@TO@ - @FROM@)), late = 0.35 * Luck;                       // the same number for the whole machine; some icicles begin a little later, all are done at the end
float s = saturate((grown - late) / (1 - late)), w = sqrt(saturate(s * 4));                          // how long, how thick: thick early, then only longer
return -100 * float3(Side * (1 - w), -Low.x * (Low.x > 0 ? 1 - s : 1 - w));                          // from where the corner is in the mesh back towards the root
"""

ICE = r"""
float root = smoothstep(0.35, 0.0, Down);                                                            // clear ice: dark in itself, it shines with what it mirrors and what falls through it; white with air only where it clings
OutRoughness = 0.05 + 0.25 * root; OutThrough = float3(0.11, 0.22, 0.35);
return lerp(float3(0.03, 0.07, 0.12), float3(0.45, 0.60, 0.74), (0.35 + 0.30 * Luck) * root);
"""

GRID = r"""
float2 p = Place.xy / 100, d = abs(frac(p - 0.5) - 0.5); float w = max(0.010, Depth * 0.000012);
return @K@ * lerp(float3(0.20, 0.205, 0.21), float3(0.085, 0.09, 0.095), max(saturate(1.5 - d.x / w), saturate(1.5 - d.y / w)) * saturate(1.6 - Depth / 4000));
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

def make(folder, palette, surface, frost, style, save):
    """All materials. style: of kit/style.py, which also knows from which frost to which icicles grow."""
    P = unreal.MaterialProperty
    # the machines
    m = fresh(folder, "M_Machine"); m.set_editor_properties(dict(used_with_instanced_static_meshes=True, used_with_nanite=True, tangent_space_normal=False)); vc = vertex_colour(m); uv = node(m, "TextureCoordinate", -1200, -500, coordinate_index=0)
    look = []
    for name, tex, kind, y in (("Palette", palette, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -600), ("Surface", surface, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, -350)):
        t = node(m, "TextureSampleParameter2D", -900, y, parameter_name=name, texture=tex, sampler_type=kind, mip_value_mode=unreal.TextureMipValueMode.TMVM_MIP_LEVEL, const_mip_value=0); join(uv, "", t, "UVs"); look.append(t)
    place = node(m, "LocalPosition", -1500, 300, local_origin=unreal.LocalPositionOrigin.INSTANCE); luck = node(m, "PerInstanceRandom", -1500, 420); far = node(m, "Multiply", -1350, 420, const_b=1777.0); join(luck, "", far, "A"); shift = node(m, "Add", -1200, 330); join(place, "", shift, "A"); join(far, "", shift, "B")
    noise = node(m, "Noise", -900, 300, scale=.09, quality=1, noise_function=unreal.NoiseFunction.NOISEFUNCTION_GRADIENT_TEX3D, turbulence=False, levels=3, output_min=0.0, output_max=1.0, level_scale=2.0); join(shift, "", noise, "World Position")
    along = node(m, "TextureCoordinate", -900, -120, coordinate_index=1); clock = node(m, "Time", -900, 1250); normal = node(m, "VertexNormalWS", -1200, 520); up = node(m, "ComponentMask", -900, 520, r=False, g=False, b=True, a=False); join(normal, "", up, "")
    local = node(m, "Transform", -900, 580, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_INSTANCE); join(normal, "", local, "")
    facing = node(m, "DotProduct", -900, 1330); join(normal, "", facing, "A"); join(node(m, "CameraVectorWS", -1200, 1330), "", facing, "B")
    eye = node(m, "WorldPosition", -1500, 1420, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE); far_away = node(m, "Length", -1200, 1420); join(eye, "", far_away, ""); metres = node(m, "Multiply", -900, 1420, const_b=.01); join(far_away, "", metres, "A")
    tile = node(m, "TextureObjectParameter", -900, 1500, parameter_name="FrostTex", texture=frost, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    number = lambda name, value, y: node(m, "ScalarParameter", -900, y, parameter_name=name, default_value=value)
    c = code(m, "Machine", SHADE.replace("@C@", str(CEILING)).replace("@FROST@", FROST), dict(Palette=(look[0], "RGB"), Surface=(look[1], "RGB"), Clean=(vc, "R"), HeatK=(vc, "G"), FrostK=(vc, "B"), ToneK=(vc, "A"), Noise=(noise, ""), NormalZ=(up, ""), Along=(along, ""), Seconds=(clock, ""),
        Heat=(per_instance(m, "Heat", 0, 650), ""), Frost=(per_instance(m, "Frost", 1, 750), ""), Run=(per_instance(m, "Run", 2, 850), ""), Phase=(per_instance(m, "Phase", 3, 950), ""), Tone=(number("Tone", style.tone, 1050), ""), Dirt=(number("Dirt", style.dirt, 1120), ""), Glow=(number("Glow", GLOW, 1190), ""),
        FrostTex=(tile, ""), Cm=(shift, ""), LocalN=(local, ""), WorldN=(normal, ""), Up=(up, ""), Facing=(facing, ""), Depth=(metres, "")), -300, 0, (("OutRoughness", 1), ("OutMetallic", 1), ("OutGlow", 3), ("OutNormal", 3)))
    to(m, c, "", P.MP_BASE_COLOR); to(m, c, "OutNormal", P.MP_NORMAL); to(m, c, "OutRoughness", P.MP_ROUGHNESS); to(m, c, "OutMetallic", P.MP_METALLIC); to(m, c, "OutGlow", P.MP_EMISSIVE_COLOR); mel.recompile_material(m); save(m)
    # the icicles, a mesh of their own
    i = fresh(folder, "M_MachineIce"); i.set_editor_properties(dict(used_with_instanced_static_meshes=True, used_with_nanite=True, shading_model=unreal.MaterialShadingModel.MSM_SUBSURFACE)); vc = vertex_colour(i); ends = {"@FROM@": f"{looks.FROM:.4f}", "@TO@": f"{looks.TO:.4f}"}; text = GROW
    for a, b in ends.items(): text = text.replace(a, b)
    grow = code(i, "Grow", text, dict(Low=(node(i, "TextureCoordinate", -900, 700, coordinate_index=0), ""), Side=(node(i, "TextureCoordinate", -900, 800, coordinate_index=1), ""), Luck=(vc, "G"), Frost=(per_instance(i, "Frost", 1, 600), "")), -600, 700)
    turn = node(i, "Transform", -300, 700, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD); join(grow, "", turn, ""); to(i, turn, "", P.MP_WORLD_POSITION_OFFSET)
    c = code(i, "Ice", ICE, dict(Down=(vc, "R"), Luck=(vc, "G")), -300, 0, (("OutRoughness", 1), ("OutThrough", 3)))
    to(i, c, "", P.MP_BASE_COLOR); to(i, c, "OutRoughness", P.MP_ROUGHNESS); to(i, c, "OutThrough", P.MP_SUBSURFACE_COLOR); to(i, node(i, "Constant", -300, 250, r=.35), "", P.MP_OPACITY); to(i, node(i, "Constant", -300, 330, r=1.0), "", P.MP_SPECULAR); mel.recompile_material(i); save(i)
    # for the test: vertex colours G, B and A as they reach the pixel, as a base colour
    q = fresh(folder, "M_MachineProbe"); q.set_editor_properties(dict(used_with_instanced_static_meshes=True, used_with_nanite=True)); vc = vertex_colour(q)
    c = code(q, "Probe", "return float3(G, B, A);", dict(G=(vc, "G"), B=(vc, "B"), A=(vc, "A")), -300, 0); to(q, c, "", P.MP_BASE_COLOR); mel.recompile_material(q); save(q)
    # the floor of the showroom, with the 1 m grid; and one nearly as bright as the snow of the game's valley, but gray: the eye there gets used to the snow, so everything looks darker than on the dark floor
    for name, bright in (("M_Grid", 1.0), ("M_GridPale", 3.2)):
      g = fresh(folder, name); c = code(g, "Grid", GRID.replace("@K@", str(bright)), dict(Place=(node(g, "WorldPosition", -900, 0), ""), Depth=(node(g, "PixelDepth", -900, 200), "")), -300, 0); to(g, c, "", P.MP_BASE_COLOR); rough = node(g, "Constant", -300, 300, r=.9); to(g, rough, "", P.MP_ROUGHNESS); mel.recompile_material(g); save(g)
    # the person beside the machines, and the boards over them
    b = fresh(folder, "M_Board"); to(b, node(b, "Constant3Vector", -300, 0, constant=unreal.LinearColor(.015, .017, .02, 1)), "", P.MP_BASE_COLOR); to(b, node(b, "Constant", -300, 200, r=.8), "", P.MP_ROUGHNESS); mel.recompile_material(b); save(b)
    h = fresh(folder, "M_Person"); to(h, node(h, "Constant3Vector", -300, 0, constant=unreal.LinearColor(.42, .32, .23, 1)), "", P.MP_BASE_COLOR); to(h, node(h, "Constant", -300, 200, r=.9), "", P.MP_ROUGHNESS); mel.recompile_material(h); save(h)

CEILING = 1.9    # the brightest one colour of a glow can get, before Glow; the same number as in kit/look.py
GLOW = 0.6       # how bright a glow is against the game's daylight (sun 8 lux); set by eye
