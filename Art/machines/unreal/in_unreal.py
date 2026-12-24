"""Runs inside Unreal's editor, started by machines.ps1. Brings the exported machines in, makes their one material, builds the map.

  1. palette    two small pictures from the table in kit/style.py: colour, and roughness with metal
  2. material   M_Machine, the one material of every machine, from the texts in material.py and frost/frost.hlsl, and the picture of frost it reads; M_MachineIce for the icicles
  3. import     every export/<name>.glb with its .json: Nanite, collision boxes, moving parts about their pivots; the .json as it is also to Content/Machines/Json, for the game
  4. check      every machine: size against Blender's, inside its cells, one material slot, moving parts; test_bars: place and vertex colours
  5. map        /Game/Machines/Machines, the machines in rows

It can run again at any time: assets are replaced in place and the map is built anew. Everything goes under /Game/Machines.
What to do comes in the environment variable AA_MACHINES, as JSON: names, style, layout, steps, out (a folder for results)."""
import json, math, os, shutil, struct, sys, traceback, zlib
import unreal

HERE = os.path.dirname(os.path.abspath(__file__)); KIT = os.path.dirname(HERE); sys.path[:0] = [HERE, KIT]
from kit import style as looks
import material as machine_material, showroom

JOB = json.loads(os.environ["AA_MACHINES"]); OUT = JOB["out"]; ROOT = "/Game/Machines"; EXPORT = os.path.join(KIT, "export")
eal, tools = unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools()
report = dict(machines={}, problems=[])

def say(text): unreal.log("machines: " + text)
def wrong(text): report["problems"].append(text); unreal.log_warning("machines: PROBLEM " + text)

def save(asset):
    if not eal.save_loaded_asset(asset, only_if_is_dirty=False): raise RuntimeError("could not save " + asset.get_path_name())

# ---- 1. palette ----
def png(path, w, h, rgba):
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    rows = b"".join(b"\0" + bytes(rgba[y * w * 4:(y + 1) * w * 4]) for y in range(h))
    with open(path, "wb") as f: f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))

def srgb(x): x = min(max(x, 0.0), 1.0); return 12.92 * x if x <= .0031308 else 1.055 * x ** (1 / 2.4) - .055

def bring_in(files, folder, options=None):
    tasks = []
    for f in files:
        t = unreal.AssetImportTask(); t.filename = f; t.destination_path = folder; t.automated = True; t.replace_existing = True; t.replace_existing_settings = True; t.save = False
        if options: t.options = options
        tasks.append(t)
    tools.import_asset_tasks(tasks); return [o for t in tasks for o in t.get_objects()]

def palette():
    w, h = looks.COLUMNS, looks.ROWS; colour, surface = bytearray(w * h * 4), bytearray(w * h * 4)
    for r, family in enumerate(looks.FAMILIES):
        for c, name in enumerate(looks.BASE):
            (rgb, rough, metal), i = looks.palette(JOB["style"], family)[name], (r * w + c) * 4
            colour[i:i + 4] = bytes([round(srgb(q) * 255) for q in rgb] + [255]); surface[i:i + 4] = bytes([round(rough * 255), round(metal * 255), round(looks.SPECIAL.get(name, 0) * 255), 255])
    done = []
    for name, data, is_colour in (("T_MachinePalette", colour, True), ("T_MachineSurface", surface, False)):
        path = os.path.join(OUT, name + ".png"); png(path, w, h, data); bring_in([path], ROOT + "/Look"); t = unreal.load_asset(f"{ROOT}/Look/{name}")
        for k, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_EDITOR_ICON, srgb=is_colour, filter=unreal.TextureFilter.TF_NEAREST, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, never_stream=True,
                         address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP).items(): t.set_editor_property(k, v)
        save(t); done.append(t)
    say(f"palette of {len(looks.BASE)} materials x {len(looks.FAMILIES)} kinds of machine, style {JOB['style']}"); return done

def frost():
    """frost/T_Frost.png: numbers, not a colour, so neither turned into sRGB nor compressed; coarser copies of it for the distance."""
    bring_in([os.path.join(KIT, "frost", "T_Frost.png")], ROOT + "/Look"); t = unreal.load_asset(ROOT + "/Look/T_Frost")
    for k, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP, srgb=False, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE, never_stream=True, address_x=unreal.TextureAddress.TA_WRAP, address_y=unreal.TextureAddress.TA_WRAP).items(): t.set_editor_property(k, v)
    save(t); return t

# ---- 3. import ----
def pipeline():
    """How the .glb files come in: meshes only, each part a mesh in its own space, normals as Blender made them, Nanite on."""
    p = unreal.InterchangeGenericAssetsPipeline(); m, c = p.mesh_pipeline, p.common_meshes_properties
    p.set_editor_properties(dict(asset_type_sub_folders=False, scene_name_sub_folder=False, use_source_name_for_asset=False))
    c.set_editor_properties(dict(bake_meshes=False, bake_pivot_meshes=False, recompute_normals=False, recompute_tangents=True, remove_degenerates=False, use_full_precision_u_vs=False, force_all_mesh_as_type=unreal.InterchangeForceMeshType.IFMT_STATIC_MESH))
    m.set_editor_properties(dict(import_static_meshes=True, import_skeletal_meshes=False, combine_static_meshes_behavior=unreal.InterchangeCombineStaticMeshesBehavior.DO_NOT_COMBINE, collision=False, build_nanite=True, generate_lightmap_u_vs=False))
    p.material_pipeline.set_editor_property("import_materials", False); p.material_pipeline.texture_pipeline.set_editor_property("import_textures", False); p.animation_pipeline.set_editor_property("import_animations", False)
    stack = unreal.InterchangePipelineStackOverride(); stack.set_editor_property("override_pipelines", [unreal.SoftObjectPath(p.get_path_name())]); return stack, p

def machine_json(name): return json.load(open(os.path.join(EXPORT, name + ".json")))

def describe(name):
    """The machine's description as a plain file beside its meshes, Content/Machines/Json/<name>.json: the game reads ports, moving parts and collision there."""
    folder = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()), "Machines", "Json"); os.makedirs(folder, exist_ok=True); shutil.copyfile(os.path.join(EXPORT, name + ".json"), os.path.join(folder, name + ".json"))

def import_machine(name, material, ice, options):
    folder, info = f"{ROOT}/{name}", machine_json(name)
    if eal.does_directory_exist(folder) and not eal.delete_directory(folder): raise RuntimeError(f"could not empty {folder}")      # importing over old meshes tells only of the first one, and keeps parts that are gone
    made = bring_in([os.path.join(EXPORT, name + ".glb")], folder, options); meshes = {}
    frozen = info["ice"]["mesh"] if "ice" in info else None; want = [info["body"]] + [m["mesh"] for m in info["moving"]] + [frozen] * bool(frozen)
    for mesh in made:
        if isinstance(mesh, unreal.StaticMesh): meshes[mesh.get_name()] = mesh
        else: wrong(f"{name}: the import also made {mesh.get_name()} ({type(mesh).__name__})")
    if sorted(meshes) != sorted(want): raise RuntimeError(f"{name}: meshes {sorted(meshes)}, expected {sorted(want)}")
    for mesh_name, mesh in meshes.items():
        slots = len(mesh.static_materials)
        if slots != 1: wrong(f"{mesh_name}: {slots} material slots, 1 wanted")
        for i in range(slots): mesh.set_material(i, ice if mesh_name == frozen else material)
        n = mesh.get_editor_property("nanite_settings"); n.set_editor_property("enabled", True)
        if mesh_name == frozen: n.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA)      # from afar fewer icicles, but thicker ones: no less ice
        else: n.set_editor_property("lerp_u_vs", False)                                        # UV 0 is a number in a table: half way between two materials is a third one
        mesh.set_editor_property("nanite_settings", n)
        # boxes from the .json on the body; moving parts and icicles have none, so a player never gets shoved by a flywheel
        body = mesh.get_editor_property("body_setup"); shapes, boxes = unreal.KAggregateGeom(), []
        for lo, hi in (info["collision"] if mesh_name == info["body"] else []):
            b = unreal.KBoxElem(); b.set_editor_properties(dict(center=unreal.Vector(*[(p + q) * 50 for p, q in zip(lo, hi)]), x=(hi[0] - lo[0]) * 100, y=(hi[1] - lo[1]) * 100, z=(hi[2] - lo[2]) * 100)); boxes.append(b)
        shapes.set_editor_property("box_elems", boxes); body.set_editor_property("agg_geom", shapes); body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        mesh.set_editor_property("body_setup", body); save(mesh)
    return info, meshes

# ---- 4. check ----
def triangles(mesh, kind):
    """Every corner of every triangle: place in cm, colour as Unreal holds it. kind: SOURCE_MODEL (as imported) or RENDER_DATA (as drawn without Nanite)."""
    q, want = unreal.GeometryScript_MeshQueries, unreal.GeometryScriptMeshReadLOD(); want.set_editor_properties(dict(lod_type=kind, lod_index=0)); dyn = unreal.DynamicMesh()
    unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh_v2(mesh, dyn, unreal.GeometryScriptCopyMeshFromAssetOptions(), want); _, ids, _ = q.get_all_triangle_i_ds(dyn)
    for t in unreal.GeometryScript_List.convert_index_list_to_array(ids): yield from zip(q.get_triangle_positions(dyn, t)[1:4], q.get_triangle_vertex_colors(dyn, t)[1:4])

def check(name, info, meshes):
    boxes = [(meshes[info["body"]], (0, 0, 0))] + [(meshes[m["mesh"]], m["pivot"]) for m in info["moving"]]; lo, hi = [1e9] * 3, [-1e9] * 3
    for mesh, at in boxes:
        b = mesh.get_bounding_box()
        for i, (p, q) in enumerate(((b.min.x, b.max.x), (b.min.y, b.max.y), (b.min.z, b.max.z))): lo[i] = min(lo[i], p / 100 + at[i]); hi[i] = max(hi[i], q / 100 + at[i])
    off = max(abs(a - b) for i in range(3) for a, b in ((lo[i], info["size"][i][0]), (hi[i], info["size"][i][1]))) * 100; W, D, H = info["cells"]
    if off > 1: wrong(f"{name}: its size differs from Blender's by {off:.2f} cm")
    if info.get("item"): lo, hi = ([q + s / 2 if i < 2 else q for i, (q, s) in enumerate(zip(p, (W, D, H)))] for p in (lo, hi))          # an item's origin is the middle of its foot
    if min(lo) < -.005 or hi[0] > W + .005 or hi[1] > D + .005 or hi[2] > H + 1.005: wrong(f"{name}: stands outside its cells, {lo} to {hi}, cells {W} x {D} x {H}")
    body = meshes[info["body"]]; boxes_in = len(body.get_editor_property("body_setup").get_editor_property("agg_geom").get_editor_property("box_elems"))
    if boxes_in != len(info["collision"]): wrong(f"{name}: {boxes_in} collision boxes, {len(info['collision'])} wanted")
    nanite = sum(m.get_num_nanite_triangles() for m, _ in boxes); ice = info.get("ice"); wanted = dict(info["mesh_triangles"])
    if ice:
        wanted[ice["mesh"]] = ice["triangles"]; b = meshes[ice["mesh"]].get_bounding_box(); low, high = (b.min.x, b.min.y, b.min.z), (b.max.x, b.max.y, b.max.z)
        if any(p < (l - .10) * 100 - .5 or q > (h + .10) * 100 + .5 for p, q, l, h in zip(low, high, lo, hi)): wrong(f"{name}: icicles more than a hand's width off the machine, {low} to {high} cm")
    for m in meshes.values():
        want, got = wanted[m.get_name()], m.get_num_nanite_triangles()
        if want != got: wrong(f"{m.get_name()}: {got} triangles in Nanite, {want} in Blender")
    report["machines"][name] = dict(cells=info["cells"], low=[round(c * 100, 2) for c in lo], high=[round(c * 100, 2) for c in hi], off_cm=round(off, 3), triangles_blender=info["triangles"], triangles_nanite=nanite, parts=len(boxes), collision=boxes_in, icicles=ice["icicles"] if ice else 0)
    say(f"{name}: {len(boxes)} meshes, {nanite} triangles, x {lo[0] * 100:.1f} to {hi[0] * 100:.1f}, y {lo[1] * 100:.1f} to {hi[1] * 100:.1f}, z {lo[2] * 100:.1f} to {hi[2] * 100:.1f} cm, {off:.3f} cm off Blender's" + (f", {ice['icicles']} icicles" if ice else ""))

def check_moves(name, info, meshes):
    """Every moving part, moved about its pivot by Unreal's own transforms, fills the box it filled in Blender a third of the way through its cycle."""
    worst = 0.0
    for m in info["moving"]:
        t = showroom.moved(m, info["moved"]["t"]); lo, hi = [1e9] * 3, [-1e9] * 3
        for p, _ in triangles(meshes[m["mesh"]], unreal.GeometryScriptLODType.SOURCE_MODEL):
            q = t.transform_location(p); lo = [min(a, b / 100) for a, b in zip(lo, (q.x, q.y, q.z))]; hi = [max(a, b / 100) for a, b in zip(hi, (q.x, q.y, q.z))]
        off = max(abs(a - b) for (p, q), l, h in zip(info["moved"]["boxes"][m["name"]], lo, hi) for a, b in ((p, l), (q, h))) * 100; worst = max(worst, off)
        if off > 1: wrong(f"{name}: moving part {m['name']} stands {off:.1f} cm off when it has moved ({m['motion']['kind']})")
    if info["moving"]: report["machines"][name]["moved_off_cm"] = round(worst, 3); say(f"{name}: {len(info['moving'])} moving parts, moved: {worst:.3f} cm off Blender's")

def check_bars(meshes):
    """test_bars: exactly 100 units wide, posts low to high from x 10 to 90 at the front (+y). The vertex colours are measured in the picture (check-bars.ps1); what the mesh holds is only noted."""
    mesh = meshes["test_bars"]; b = mesh.get_bounding_box(); width = b.max.x - b.min.x; posts = {}; span = lambda v: (min(v), max(v))
    if abs(width - 100) > .001: wrong(f"test_bars: {width} units wide, exactly 100 wanted")
    for kind in ("SOURCE_MODEL", "RENDER_DATA"):
        for p, c in triangles(mesh, getattr(unreal.GeometryScriptLODType, kind)):
            if p.y > 80 and p.z > 11: posts.setdefault(int(p.x // 20), {}).setdefault(kind, []).append((p.x, p.y, p.z, c.g, c.b, c.a))      # the posts, not the plate they stand on
    rows = []
    for i in sorted(posts):
        v = posts[i]["SOURCE_MODEL"]; r = dict(x=round(sum(span([p[0] for p in v])) / 2, 3), y=round(sum(span([p[1] for p in v])) / 2, 3), top=round(max(p[2] for p in v), 3)); rows.append(r)
        for kind, w in posts[i].items(): r[kind.lower()] = [sorted({round(p[k], 4) for p in w}) for k in (3, 4, 5)]
        say(f"test_bars post {i + 1}: x {r['x']}, y {r['y']}, top {r['top']}; heat, frost, tone in the mesh {r['source_model']}, as drawn {r.get('render_data')}")
    report["test_bars"] = dict(width=width, posts=rows)
    if [round(r["x"], 2) for r in rows] != [10, 30, 50, 70, 90]: wrong(f"test_bars: posts at x {[r['x'] for r in rows]}")
    if any(abs(r["y"] - 90) > .01 for r in rows): wrong("test_bars: the posts are not at the front")
    if [r["top"] for r in rows] != sorted(r["top"] for r in rows) or len({r["top"] for r in rows}) != 5: wrong("test_bars: the posts don't rise from left to right")

def main():
    steps = JOB["steps"]; colour, surface = palette() if "palette" in steps else [unreal.load_asset(f"{ROOT}/Look/{n}") for n in ("T_MachinePalette", "T_MachineSurface")]
    if "material" in steps: machine_material.make(ROOT + "/Look", colour, surface, frost(), looks.STYLES[JOB["style"]], save); say("material made")
    mat, ice = (unreal.load_asset(ROOT + "/Look/" + n) for n in ("M_Machine", "M_MachineIce"))
    if "import" in steps:
        options, keep = pipeline()
        for name in JOB["names"]:
            info, meshes = import_machine(name, mat, ice, options); check(name, info, meshes); check_moves(name, info, meshes); describe(name)
            if name == "test_bars": check_bars(meshes)
    if "map" in steps:
        folder = os.path.join(EXPORT, "sets"); sets = {f[:-5]: json.load(open(os.path.join(folder, f))) for f in os.listdir(folder)} if os.path.isdir(folder) else {}
        showroom.build(ROOT, JOB, {n: machine_json(n) for n in JOB["names"]}, sets, say)

try:
    main(); done = "OK" if not report["problems"] else f"{len(report['problems'])} PROBLEMS"
except Exception: report["problems"].append(traceback.format_exc()); unreal.log_error("machines: " + traceback.format_exc()); done = "FAILED"
json.dump(report, open(os.path.join(OUT, "unreal.json"), "w"), indent=1); unreal.log("machines: finished, " + done)
