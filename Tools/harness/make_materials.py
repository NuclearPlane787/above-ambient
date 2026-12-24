"""Creates the project's materials under Content/Materials. All of them are made here, from text.

  M_AA_Flat      one flat colour: vector parameter Color, scalar parameter Roughness.
                 Used by placed pieces (as dynamic instances, colours set in C++) and by the map.
  MI_AA_Snow, MI_AA_Rock, MI_AA_Ice, MI_AA_Trunk, MI_AA_Canopy
                 instances of M_AA_Flat for the valley map. PLACEHOLDER colours.
  M_AA_Timber    boards, by world position: upright on walls, lengthwise on floors and roofs. Parameters
                 Color, Roughness, BoardWidth (m), CellLines (1: also shows the metre grid).
  M_AA_Brick     bricks with joints, by world position. Parameters Color, JointColor, Roughness.
  M_AA_Glow      unlit, one colour that shines by itself: parameter Color. For lamps.
  M_AA_Ghost     translucent and unlit, parameters Color and Opacity: the build preview. Color is what the
                 screen shows, whether the eye is used to a bright day or a dark hut.
  M_AA_ThermalVisor
                 post-process material of the thermal visor: colours every pixel by the heat
                 sim's temperature at its world position, read from a volume texture that the
                 game fills at run time (parameter HeatVolume). Palette: inferno, 10 stops.

Run it through make-valley-map.ps1 (headless). Existing assets of these names are rebuilt in place.
make-valley-map.ps1 -VisorOnly sets AA_MATERIALS_ONLY=visor, which rebuilds only M_AA_ThermalVisor.
make-valley-map.ps1 -PiecesOnly sets AA_MATERIALS_ONLY=pieces: only M_AA_Timber, M_AA_Brick and M_AA_Glow.
make-valley-map.ps1 -GhostOnly sets AA_MATERIALS_ONLY=ghost: only M_AA_Ghost.
"""

import os

import unreal

FOLDER = "/Game/Materials"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def fresh_asset(name, asset_class, factory):
    """Returns the asset of this name, emptied if it already exists, so references to it stay valid."""
    path = "%s/%s" % (FOLDER, name)
    if eal.does_asset_exist(path):
        asset = unreal.load_asset(path)
        if asset is None or not isinstance(asset, asset_class):
            raise RuntimeError("%s exists but is not a %s" % (path, asset_class.__name__))
        if isinstance(asset, unreal.Material):
            mel.delete_all_material_expressions(asset)
        return asset
    asset = asset_tools.create_asset(name, FOLDER, asset_class, factory)
    if asset is None:
        raise RuntimeError("could not create %s" % path)
    return asset


def save(asset):
    if not eal.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError("could not save %s" % asset.get_path_name())


def vector_parameter(material, name, color, x, y):
    node = mel.create_material_expression(material, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(color[0], color[1], color[2], 1.0))
    return node


def scalar_parameter(material, name, value, x, y):
    node = mel.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


def make_flat():
    material = fresh_asset("M_AA_Flat", unreal.Material, unreal.MaterialFactoryNew())
    color = vector_parameter(material, "Color", (0.5, 0.5, 0.5), -400, 0)
    roughness = scalar_parameter(material, "Roughness", 0.9, -400, 250)
    mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    # Placed pieces are drawn as instanced static meshes.
    material.set_editor_property("used_with_instanced_static_meshes", True)
    mel.recompile_material(material)
    save(material)
    return material


# The pattern of a wall comes from the world position, so it runs on from one piece to the next and needs no
# texture. Where a pixel covers more than the pattern's lines, they fade into their mean.
# Inputs: WorldPosIn (only there so the material computes the pixel's world position), Normal, Depth, Color.
PATTERN_HEAD_HLSL = r"""
float3 P = LWCToFloat(GetWorldPosition(Parameters)) * 0.01;   // metres
float3 A = abs(Normal);
// Metres that one pixel covers here.
float PixelSize = max(Depth * 0.01 * 2.0 * ResolvedView.ViewSizeAndInvSize.z / max(ResolvedView.ViewToClip[0][0], 0.01), 0.0001);
"""

TIMBER_HLSL = PATTERN_HEAD_HLSL + r"""
float Across = A.z > 0.5 ? P.y : (A.x > A.y ? P.y : P.x);
float Lengthwise = A.z > 0.5 ? P.x : P.z;
float Board = Across / BoardWidth;
float Index = floor(Board);
float ToSeam = (0.5 - abs(frac(Board) - 0.5)) * BoardWidth;   // metres to the nearest seam
float Seam = 1.0 - smoothstep(0.004, 0.004 + max(PixelSize, 0.004), ToSeam);
float Tone = frac(sin(Index * 12.9898 + (A.z > 0.5 ? 3.1 : 0.0)) * 43758.5453);
// A little grain along each board.
float Grain = sin(Lengthwise * 2.3 + Tone * 40.0) * 0.5 + sin(Across * 190.0 + Tone * 17.0 + sin(Lengthwise * 1.7) * 1.5) * 0.5;
float Near = saturate(2.0 - PixelSize / 0.012);
float3 Wood = Color * (lerp(0.84, 1.14, Tone) + 0.05 * Grain * Near);
Wood *= 1.0 - 0.62 * Seam * saturate(1.6 - PixelSize / 0.05);
// The metre grid.
float2 ToLine = 0.5 - abs(frac(P.xy) - 0.5);
float Cell = CellLines * step(0.5, A.z) * (1.0 - smoothstep(0.008, 0.008 + max(PixelSize, 0.004), min(ToLine.x, ToLine.y)));
return Wood * (1.0 - 0.45 * Cell * saturate(1.6 - PixelSize / 0.06));
"""

BRICK_HLSL = PATTERN_HEAD_HLSL + r"""
const float2 Size = float2(0.25, 1.0 / 12.0);   // a brick with its joint, metres
float2 At = A.z > 0.5 ? P.xy : float2(A.x > A.y ? P.y : P.x, P.z);
float Row = floor(At.y / Size.y);
float2 Brick = float2(At.x / Size.x + 0.5 * frac(Row * 0.5) * 2.0, At.y / Size.y);
float2 Index = floor(Brick);
float2 ToJoint = (0.5 - abs(Brick - Index - 0.5)) * Size;
float Joint = 1.0 - smoothstep(0.004, 0.004 + max(PixelSize, 0.003), min(ToJoint.x, ToJoint.y));
float Tone = frac(sin(dot(Index, float2(12.9898, 78.233))) * 43758.5453);
float3 Bricks = lerp(Color * lerp(0.72, 1.28, Tone), JointColor, Joint);
float Far = saturate((PixelSize - 0.012) / 0.03);
return lerp(Bricks, lerp(Color, JointColor, 0.16), Far);
"""


def make_pattern(name, code, parameters):
    """A material whose colour comes from HLSL above. Parameters: (name, default), a number or a colour."""
    material = fresh_asset(name, unreal.Material, unreal.MaterialFactoryNew())
    wires = [
        ("WorldPosIn", mel.create_material_expression(material, unreal.MaterialExpressionWorldPosition, -900, -300)),
        ("Normal", mel.create_material_expression(material, unreal.MaterialExpressionVertexNormalWS, -900, -200)),
        ("Depth", mel.create_material_expression(material, unreal.MaterialExpressionPixelDepth, -900, -100)),
    ]
    for index, (parameter, default) in enumerate(parameters):
        make = vector_parameter if isinstance(default, tuple) else scalar_parameter
        wires.append((parameter, make(material, parameter, default, -900, 200 * index)))
    custom = mel.create_material_expression(material, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property("code", code)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("description", name)
    inputs = []
    for input_name, _ in wires:
        custom_input = unreal.CustomInput()
        custom_input.set_editor_property("input_name", input_name)
        inputs.append(custom_input)
    custom.set_editor_property("inputs", inputs)
    for input_name, source in wires:
        if not mel.connect_material_expressions(source, "", custom, input_name):
            raise RuntimeError("could not wire %s into %s" % (input_name, name))
    if not mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_BASE_COLOR):
        raise RuntimeError("could not connect the code of %s" % name)
    roughness = scalar_parameter(material, "Roughness", 0.9, -300, 400)
    mel.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    material.set_editor_property("used_with_instanced_static_meshes", True)
    mel.recompile_material(material)
    save(material)
    return material


def make_pieces():
    make_pattern("M_AA_Timber", TIMBER_HLSL, [("Color", (0.31, 0.21, 0.13)), ("BoardWidth", 0.2), ("CellLines", 0.0)])
    make_pattern("M_AA_Brick", BRICK_HLSL, [("Color", (0.36, 0.13, 0.085)), ("JointColor", (0.40, 0.38, 0.35))])
    glow = fresh_asset("M_AA_Glow", unreal.Material, unreal.MaterialFactoryNew())
    glow.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mel.connect_material_property(vector_parameter(glow, "Color", (4.0, 2.4, 1.0), -400, 0), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    glow.set_editor_property("used_with_instanced_static_meshes", True)
    mel.recompile_material(glow)
    save(glow)


def make_instance(parent, name, color, roughness):
    instance = fresh_asset(name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(instance, parent)
    mel.set_material_instance_vector_parameter_value(instance, "Color", unreal.LinearColor(color[0], color[1], color[2], 1.0))
    mel.set_material_instance_scalar_parameter_value(instance, "Roughness", roughness)
    mel.update_material_instance(instance)
    save(instance)
    return instance


def make_ghost():
    material = fresh_asset("M_AA_Ghost", unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    color = vector_parameter(material, "Color", (0.1, 1.0, 0.2), -400, 0)
    opacity = scalar_parameter(material, "Opacity", 0.35, -400, 250)
    # Without this a preview that is right by day glares in a dark hut, and the eye, blinded by it, makes the
    # hut around it black.
    steady = mel.create_material_expression(material, unreal.MaterialExpressionEyeAdaptationInverse, -200, 0)
    full = mel.create_material_expression(material, unreal.MaterialExpressionConstant, -400, 150)
    full.set_editor_property("r", 1.0)
    if not (mel.connect_material_expressions(color, "", steady, "LightValueInput")
            and mel.connect_material_expressions(full, "", steady, "AlphaInput")):
        raise RuntimeError("M_AA_Ghost: could not connect the eye's adaptation")
    mel.connect_material_property(steady, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(material)
    save(material)
    return material


# The visor's pixel code. Inputs: WorldPosIn (only there so the material computes the pixel's world
# position), Normal (scene world normal), Depth and Picture (the pixel's own; their neighbours are looked
# up in the code), HeatVolume (per sim cell what a surface across x, across y and across z shows when seen
# from there, in kelvin, and the zone), and the parameters.
VISOR_HLSL = r"""
float3 ToEye = normalize(ResolvedView.TranslatedWorldCameraOrigin - GetTranslatedWorldPosition(Parameters));
float3 N = Normal.xyz;
float NLength = length(N);
// The sky has no normal, and neither has what gives light of its own, a lamp or a fire: there the buffer holds
// zeros, which are read as this slanting one. A lamp is taken to face the player.
bool bNone = NLength <= 0.5 || all(abs(N / NLength + 0.57735) < 0.004);
bool bSky = bNone && Depth.r > 20000.0;
N = bSky ? float3(0.0, 0.0, 1.0) : bNone ? ToEye : N / NLength;

// UAAHeatBridgeSubsystem::GetSurfaceCelsius does the same. A machine 5 cm behind the surface shows its own
// temperature. Walls, roofs and floors are thinner than a cell: what they show is kept in the cell one
// looks from, 10 cm in front, or 45 cm for what faces down, because the lid of a roof vent lies that high.
// That may be a cell of a machine: one sees the wall behind it past it.
float3 A = abs(N);
float3 Pick = (A.x >= A.y && A.x >= A.z) ? float3(1.0, 0.0, 0.0) : (A.y >= A.z ? float3(0.0, 1.0, 0.0) : float3(0.0, 0.0, 1.0));
float3 Place = (LWCToFloat(GetWorldPosition(Parameters)) - BoxMin.xyz) / CellSize;
float3 Dims = BoxSize.xyz / CellSize;
float3 Behind = Place - N * 0.05;
float3 Cell = Place + N * (N.z < -0.5 ? 0.45 : 0.10);
// The zones are those of the bridge: from 64 on a machine, 64 for each and beyond that the zone it stands in.
bool bMachine = !bSky && all(Behind >= 0.0) && all(Behind < Dims) && HeatVolume.Load(int4(int3(Behind), 0)).a >= 64.0;
// A wall stands on the border between two cells, 6 or 10 cm thick on either side: a machine right against it,
// on this side or the other, must not be taken for it. Only a machine itself is on both sides of a border.
float Toward = dot(N, Pick) < 0.0 ? -1.0 : 1.0;
float Off = (dot(Place, Pick) - round(dot(Place, Pick))) * Toward;
if (bMachine && abs(dot(N, Pick)) > 0.8 && Off > 0.03 && Off < 0.13)
{
    float Here = HeatVolume.Load(int4(int3(clamp(Place, 0.0, Dims - 1.0)), 0)).a;
    float There = HeatVolume.Load(int4(int3(clamp(Place - Pick * Toward * 0.16, 0.0, Dims - 1.0)), 0)).a;
    bMachine = floor(Here / 64.0) == floor(There / 64.0);
}
Cell = bMachine ? Behind : Cell;

// Outdoors, beyond the sim's box and in the sky: the clock's temperature.
float Kelvin = AmbientKelvin;
if (!bSky && all(Cell >= 0.0) && all(Cell < Dims))
{
    float4 Own = HeatVolume.Load(int4(int3(Cell), 0));
    if (Own.a > 0.5)
    {
        // Exactly one cell deep along the axis the surface faces, smooth across the other two. Only cells
        // of the same zone run into each other: no warmth seems to go through a wall or out of a machine.
        // But a wall goes on behind a machine, and a floor under it.
        float3 Flat = 1.0 - Pick;
        float3 Corner = floor(Cell - 0.5 * Flat);
        float3 Part = (Cell - 0.5 * Flat - Corner) * Flat;
        float Sum = 0.0;
        float Weight = 0.0;
        for (int Index = 0; Index < 8; ++Index)
        {
            float3 Side = float3(Index & 1, (Index >> 1) & 1, (Index >> 2) & 1);
            float3 Shares = lerp(1.0 - Part, Part, Side);
            float Share = Shares.x * Shares.y * Shares.z;
            float4 There = HeatVolume.Load(int4(int3(clamp(Corner + Side, 0.0, Dims - 1.0)), 0));
            bool bSame = bMachine ? floor(There.a / 64.0) == floor(Own.a / 64.0) : There.a > 0.5 && fmod(floor(There.a), 64.0) == fmod(floor(Own.a), 64.0);
            Share *= bSame ? 1.0 : 0.0;
            // The temperature of a machine is what its number has beyond the zone: KelvinPerZone in the bridge.
            Sum += (bMachine ? frac(There.a) * 1024.0 : dot(There.rgb, Pick)) * Share;
            Weight += Share;
        }
        Kelvin = Weight > 0.0001 ? Sum / Weight : bMachine ? frac(Own.a) * 1024.0 : dot(Own.rgb, Pick);
    }
}

// Inferno (perceptually uniform, safe for colour-blind viewers), ten stops, as display colours.
const float3 Stops[10] = {
    float3(0.000, 0.000, 0.016), float3(0.106, 0.047, 0.259), float3(0.294, 0.047, 0.420),
    float3(0.471, 0.110, 0.427), float3(0.647, 0.173, 0.376), float3(0.812, 0.267, 0.275),
    float3(0.929, 0.412, 0.145), float3(0.984, 0.604, 0.024), float3(0.969, 0.816, 0.235),
    float3(0.988, 1.000, 0.643) };
float T = saturate((Kelvin - MinKelvin) / max(MaxKelvin - MinKelvin, 0.001)) * 9.0;
int Stop = min((int)floor(T), 8);
float3 Color = lerp(Stops[Stop], Stops[Stop + 1], T - Stop);

// A little shading from the surface normal, so shapes can still be told apart.
Color *= 0.70 + 0.30 * saturate(dot(N, normalize(float3(0.35, 0.25, 0.90))));

// Faint outlines of the normal picture. Shapes from depth and normals: they are there at night too.
// What is only drawn on a surface (boards, bricks, papers) from the picture itself, fainter still.
const int DepthId = 1;     // PPI_SceneDepth
const int NormalId = 8;    // PPI_WorldNormal
const int PictureId = 14;  // PPI_PostProcessInput0
const float3 Grey = float3(0.30, 0.59, 0.11);
float2 UV = GetViewportUV(Parameters);
float2 Pixel = max(1.0, GetSceneTextureViewSize(DepthId).y / 1000.0) * GetSceneTextureViewSize(DepthId).zw;
const float2 Ways[4] = { float2(1.0, 0.0), float2(-1.0, 0.0), float2(0.0, 1.0), float2(0.0, -1.0) };
float Near = 1.0 / max(Depth.r, 1.0);  // of a flat surface this runs evenly over the screen
float Nearest = Near;
float Turn = 0.0;
float4 Nears;
float4 Lights;
for (int Way = 0; Way < 4; ++Way)
{
    float2 At = saturate(UV + Ways[Way] * Pixel);
    float2 AtBuffer = ClampSceneTextureUV(ViewportUVToSceneTextureUV(At, DepthId), DepthId);
    Nears[Way] = 1.0 / max(SceneTextureLookup(AtBuffer, DepthId, false).r, 1.0);
    Nearest = max(Nearest, Nears[Way]);
    float3 Other = SceneTextureLookup(AtBuffer, NormalId, false).xyz;
    float OtherLength = length(Other);
    Turn = max(Turn, bSky || OtherLength <= 0.5 ? 0.0 : 1.0 - dot(N, Other / OtherLength));
    float2 AtPicture = ClampSceneTextureUV(ViewportUVToSceneTextureUV(At, PictureId), PictureId);
    Lights[Way] = dot(SceneTextureLookup(AtPicture, PictureId, true).rgb, Grey);
}
float Jump = (abs(Nears.x + Nears.y - 2.0 * Near) + abs(Nears.z + Nears.w - 2.0 * Near)) / Nearest;
float Shape = max(smoothstep(0.04, 0.14, Jump), smoothstep(0.08, 0.45, Turn));
float Mean = dot(Lights, 0.25) + 0.03;
float Drawn = smoothstep(0.08, 0.50, (abs(Lights.x - Lights.y) + abs(Lights.z - Lights.w)) / Mean);
// Far off, a thing is made of nothing but edges: they get fainter with the distance. And boards end where
// a pixel covers more than a few centimetres of them, by the distance or because they are seen from the side.
float Covered = Depth.r * 2.0 * GetSceneTextureViewSize(DepthId).z / max(abs(dot(N, ToEye)), 0.05);  // cm, for a view about 90 degrees wide
float Close = saturate(1.4 - Covered / 3.0);
float Away = lerp(0.45, 1.0, saturate(1.25 - Depth.r / 24000.0));
float Line = max(Shape * Away, Drawn * 0.4 * Close) * OutlineStrength;
float Light = dot(Color, Grey);
return lerp(Color, Light < 0.45 ? float3(0.72, 0.78, 0.86) : float3(0.05, 0.03, 0.05), saturate(Line));
"""


def make_thermal_visor():
    material = fresh_asset("M_AA_ThermalVisor", unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    # After the tone mapper: the palette's colours reach the screen as they are, day or night.
    material.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)

    world = mel.create_material_expression(material, unreal.MaterialExpressionWorldPosition, -900, -300)
    def scene_texture(texture_id, y):
        node = mel.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -900, y)
        node.set_editor_property("scene_texture_id", texture_id)
        return node

    normal = scene_texture(unreal.SceneTextureId.PPI_WORLD_NORMAL, -150)
    depth = scene_texture(unreal.SceneTextureId.PPI_SCENE_DEPTH, -600)
    picture = scene_texture(unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0, -450)

    volume = mel.create_material_expression(material, unreal.MaterialExpressionTextureObjectParameter, -900, 50)
    volume.set_editor_property("parameter_name", "HeatVolume")
    default_volume = unreal.load_asset("/Engine/EngineResources/DefaultVolumeTexture")
    if default_volume is None:
        raise RuntimeError("the engine's default volume texture is missing")
    volume.set_editor_property("texture", default_volume)
    volume.set_editor_property(
        "sampler_type",
        unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if default_volume.get_editor_property("srgb")
        else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    # Defaults match the heat bridge's box; the game sets them again at run time.
    box_min = vector_parameter(material, "BoxMin", (-6400.0, -6400.0, -200.0), -900, 250)
    box_size = vector_parameter(material, "BoxSize", (12800.0, 12800.0, 3200.0), -900, 450)
    cell_size = scalar_parameter(material, "CellSize", 100.0, -900, 650)
    min_kelvin = scalar_parameter(material, "MinKelvin", 243.15, -900, 750)
    max_kelvin = scalar_parameter(material, "MaxKelvin", 333.15, -900, 850)
    ambient = scalar_parameter(material, "AmbientKelvin", 268.15, -900, 950)
    outlines = scalar_parameter(material, "OutlineStrength", 0.45, -900, 1050)

    custom = mel.create_material_expression(material, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property("code", VISOR_HLSL)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("description", "ThermalVisor")
    wires = [
        ("WorldPosIn", world, ""), ("Normal", normal, "Color"), ("HeatVolume", volume, ""),
        ("BoxMin", box_min, ""), ("BoxSize", box_size, ""), ("CellSize", cell_size, ""),
        ("MinKelvin", min_kelvin, ""), ("MaxKelvin", max_kelvin, ""), ("AmbientKelvin", ambient, ""),
        ("Depth", depth, "Color"), ("Picture", picture, "Color"), ("OutlineStrength", outlines, ""),
    ]
    inputs = []
    for name, _, _ in wires:
        custom_input = unreal.CustomInput()
        custom_input.set_editor_property("input_name", name)
        inputs.append(custom_input)
    custom.set_editor_property("inputs", inputs)
    for name, source, output in wires:
        if not mel.connect_material_expressions(source, output, custom, name):
            raise RuntimeError("could not wire %s into the visor's code" % name)

    if not mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("could not connect the visor's code to the material")
    mel.recompile_material(material)
    save(material)
    return material


def main():
    if os.environ.get("AA_MATERIALS_ONLY", "").lower() == "visor":
        make_thermal_visor()
        unreal.log("make_materials: OK (visor only)")
        return
    if os.environ.get("AA_MATERIALS_ONLY", "").lower() == "pieces":
        make_pieces()
        unreal.log("make_materials: OK (pieces only)")
        return
    if os.environ.get("AA_MATERIALS_ONLY", "").lower() == "ghost":
        make_ghost()
        unreal.log("make_materials: OK (ghost only)")
        return
    flat = make_flat()
    # PLACEHOLDER colours: snow-white and grays.
    make_instance(flat, "MI_AA_Snow", (0.80, 0.83, 0.88), 0.85)
    make_instance(flat, "MI_AA_Rock", (0.17, 0.17, 0.19), 0.95)
    make_instance(flat, "MI_AA_Ice", (0.50, 0.62, 0.72), 0.12)
    make_instance(flat, "MI_AA_Trunk", (0.09, 0.08, 0.07), 0.95)
    make_instance(flat, "MI_AA_Canopy", (0.10, 0.13, 0.12), 0.9)
    make_pieces()
    make_ghost()
    make_thermal_visor()
    unreal.log("make_materials: OK")


main()
