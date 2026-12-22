"""Creates the project's materials under Content/Materials. All of them are made here, from text.

  M_AA_Flat      one flat colour: vector parameter Color, scalar parameter Roughness.
                 Used by placed pieces (as dynamic instances, colours set in C++) and by the map.
  MI_AA_Snow, MI_AA_Rock, MI_AA_Ice, MI_AA_Trunk, MI_AA_Canopy
                 instances of M_AA_Flat for the valley map. PLACEHOLDER colours.
  M_AA_Ghost     translucent and unlit, parameters Color and Opacity: the build preview.
  M_AA_ThermalVisor
                 post-process material of the thermal visor: colours every pixel by the heat
                 sim's temperature at its world position, read from a volume texture that the
                 game fills at run time (parameter HeatVolume). Palette: inferno, 10 stops.

Run it through make-valley-map.ps1 (headless). Existing assets of these names are rebuilt in place.
make-valley-map.ps1 -VisorOnly sets AA_MATERIALS_ONLY=visor, which rebuilds only M_AA_ThermalVisor.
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
    mel.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(material)
    save(material)
    return material


# The visor's pixel code. Inputs: WorldPosIn (only there so the material computes the pixel's world
# position), Normal (scene world normal), HeatVolume (kelvin per sim cell), and the parameters.
VISOR_HLSL = r"""
float3 N = Normal.xyz;
float NLength = length(N);
N = NLength > 0.5 ? N / NLength : float3(0.0, 0.0, 1.0);

// The sim cell 5 cm behind the surface: a wall shows the wall's temperature, not the air's.
float3 P = LWCToFloat(GetWorldPosition(Parameters)) - N * 5.0;
float3 Dims = BoxSize.xyz / CellSize;
float3 Cell = (P - BoxMin.xyz) / CellSize;

float Kelvin = AmbientKelvin;
if (all(Cell >= 0.0) && all(Cell < Dims))
{
    // Exactly one cell deep along the axis the surface faces; smooth across the other two.
    float3 A = abs(N);
    if (A.x >= A.y && A.x >= A.z) { Cell.x = floor(Cell.x) + 0.5; }
    else if (A.y >= A.z) { Cell.y = floor(Cell.y) + 0.5; }
    else { Cell.z = floor(Cell.z) + 0.5; }
    Kelvin = Texture3DSampleLevel(HeatVolume, HeatVolumeSampler, Cell / Dims, 0).r;
}

// Inferno (perceptually uniform, safe for colour-blind viewers), ten stops, as display colours.
const float3 Stops[10] = {
    float3(0.000, 0.000, 0.016), float3(0.106, 0.047, 0.259), float3(0.294, 0.047, 0.420),
    float3(0.471, 0.110, 0.427), float3(0.647, 0.173, 0.376), float3(0.812, 0.267, 0.275),
    float3(0.929, 0.412, 0.145), float3(0.984, 0.604, 0.024), float3(0.969, 0.816, 0.235),
    float3(0.988, 1.000, 0.643) };
float T = saturate((Kelvin - MinKelvin) / max(MaxKelvin - MinKelvin, 0.001)) * 9.0;
int Index = min((int)floor(T), 8);
float3 Color = lerp(Stops[Index], Stops[Index + 1], T - Index);

// A little shading from the surface normal, so shapes can still be told apart.
float Shade = 0.70 + 0.30 * saturate(dot(N, normalize(float3(0.35, 0.25, 0.90))));
return Color * Shade;
"""


def make_thermal_visor():
    material = fresh_asset("M_AA_ThermalVisor", unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    # After the tone mapper: the palette's colours reach the screen as they are, day or night.
    material.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)

    world = mel.create_material_expression(material, unreal.MaterialExpressionWorldPosition, -900, -300)
    normal = mel.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -900, -150)
    normal.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_WORLD_NORMAL)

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

    custom = mel.create_material_expression(material, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property("code", VISOR_HLSL)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("description", "ThermalVisor")
    wires = [
        ("WorldPosIn", world, ""), ("Normal", normal, "Color"), ("HeatVolume", volume, ""),
        ("BoxMin", box_min, ""), ("BoxSize", box_size, ""), ("CellSize", cell_size, ""),
        ("MinKelvin", min_kelvin, ""), ("MaxKelvin", max_kelvin, ""), ("AmbientKelvin", ambient, ""),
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
    flat = make_flat()
    # PLACEHOLDER colours: snow-white and grays.
    make_instance(flat, "MI_AA_Snow", (0.80, 0.83, 0.88), 0.85)
    make_instance(flat, "MI_AA_Rock", (0.17, 0.17, 0.19), 0.95)
    make_instance(flat, "MI_AA_Ice", (0.50, 0.62, 0.72), 0.12)
    make_instance(flat, "MI_AA_Trunk", (0.09, 0.08, 0.07), 0.95)
    make_instance(flat, "MI_AA_Canopy", (0.10, 0.13, 0.12), 0.9)
    make_ghost()
    make_thermal_visor()
    unreal.log("make_materials: OK")


main()
