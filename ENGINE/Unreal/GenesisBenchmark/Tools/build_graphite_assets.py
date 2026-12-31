"""Build the first functional GN-001-R6A Graphite material library in UE Editor Python."""
import os
import unreal


ROOT = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.abspath(os.path.join(ROOT, ".."))
SOURCE_DIR = os.path.join(PROJECT_ROOT, "Content", "GenesisGraphite", "SourceTextures")
TEXTURE_PATH = "/Game/GenesisGraphite/Textures"
MATERIAL_PATH = "/Game/GenesisGraphite/Materials"


def log(message):
    unreal.log("GN001_R6A: " + message)


def ensure_folder(path):
    unreal.EditorAssetLibrary.make_directory(path)


def import_textures():
    ensure_folder(TEXTURE_PATH)
    tasks = []
    for filename in sorted(os.listdir(SOURCE_DIR)):
        if not filename.lower().endswith(".png"):
            continue
        task = unreal.AssetImportTask()
        task.filename = os.path.join(SOURCE_DIR, filename)
        task.destination_path = TEXTURE_PATH
        task.automated = True
        task.replace_existing = True
        task.save = True
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    textures = {}
    for filename in sorted(os.listdir(SOURCE_DIR)):
        if filename.lower().endswith(".png"):
            asset_name = os.path.splitext(filename)[0]
            asset = unreal.EditorAssetLibrary.load_asset(TEXTURE_PATH + "/" + asset_name)
            if asset:
                try:
                    asset.set_editor_property("srgb", False)
                    asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
                    asset.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
                except Exception as exc:
                    log("texture property warning {}: {}".format(asset_name, exc))
                unreal.EditorAssetLibrary.save_loaded_asset(asset)
                textures[asset_name] = asset
    log("imported {} grayscale textures".format(len(textures)))
    return textures


def expr(material, klass, x, y):
    return unreal.MaterialEditingLibrary.create_material_expression(material, klass, x, y)


def scalar(material, name, default, x, y):
    node = expr(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", default)
    return node


def texture_param(material, name, texture, x, y):
    node = expr(material, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("texture", texture)
    return node


def connect(out_node, out_pin, in_node, in_pin):
    unreal.MaterialEditingLibrary.connect_material_expressions(out_node, out_pin, in_node, in_pin)


def build_master(textures):
    ensure_folder(MATERIAL_PATH)
    path = MATERIAL_PATH + "/M_GenesisGraphite_Master"
    material = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if not material:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_GenesisGraphite_Master", MATERIAL_PATH, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property("two_sided", False)
    unreal.MaterialEditingLibrary.delete_all_material_expressions(material)

    uv = expr(material, unreal.MaterialExpressionTextureCoordinate, -1200, -100)
    scale = scalar(material, "StrokeScale", 3.0, -1200, 100)
    uv_scale = expr(material, unreal.MaterialExpressionMultiply, -1000, 0)
    connect(uv, "", uv_scale, "A")
    connect(scale, "", uv_scale, "B")

    fine = texture_param(material, "FinePencil", textures["T01_FinePencil"], -800, -300)
    cross = texture_param(material, "Crosshatch", textures["T04_DirectionalCrosshatch"], -800, -50)
    irregular = texture_param(material, "IrregularGraphite", textures["T05_IrregularGraphite"], -800, 200)
    paper = texture_param(material, "PaperGrain", textures["T06_PaperGrain"], -800, 450)
    for sample in (fine, cross, irregular, paper):
        connect(uv_scale, "", sample, "Coordinates")

    # The generated stroke maps are stored as coverage maps: white marks mean
    # more graphite. Direct connections avoid a fragile OneMinus expression
    # pin across UE material-expression API versions.
    fine_dark = fine
    cross_dark = cross
    irregular_dark = irregular

    pencil_density = scalar(material, "PencilDensity", 1.0, -550, -500)
    cross_intensity = scalar(material, "CrosshatchingIntensity", 0.55, -550, -650)
    irregularity = scalar(material, "StrokeIrregularity", 0.25, -550, 350)
    density_mul = expr(material, unreal.MaterialExpressionMultiply, -300, -250)
    connect(fine_dark, "", density_mul, "A")
    connect(pencil_density, "", density_mul, "B")
    cross_mul = expr(material, unreal.MaterialExpressionMultiply, -300, 0)
    connect(cross_dark, "", cross_mul, "A")
    connect(cross_intensity, "", cross_mul, "B")
    add_layers = expr(material, unreal.MaterialExpressionAdd, -50, -150)
    connect(density_mul, "", add_layers, "A")
    connect(cross_mul, "", add_layers, "B")
    irregular_mul = expr(material, unreal.MaterialExpressionMultiply, -300, 250)
    connect(irregular_dark, "", irregular_mul, "A")
    connect(irregularity, "", irregular_mul, "B")
    add_irregular = expr(material, unreal.MaterialExpressionAdd, 150, -100)
    connect(add_layers, "", add_irregular, "A")
    connect(irregular_mul, "", add_irregular, "B")

    shading = scalar(material, "ShadingResponse", 0.7, 100, 100)
    shading_pow = expr(material, unreal.MaterialExpressionPower, 350, -100)
    connect(add_irregular, "", shading_pow, "Base")
    connect(shading, "", shading_pow, "Exponent")
    surface_tone = scalar(material, "SurfaceTone", 0.88, 350, -300)
    graphite_darkness = scalar(material, "GraphiteDarkness", 0.18, 350, -450)
    tone = expr(material, unreal.MaterialExpressionLinearInterpolate, 600, -150)
    connect(surface_tone, "", tone, "A")
    connect(graphite_darkness, "", tone, "B")
    connect(shading_pow, "", tone, "Alpha")

    paper_contribution = scalar(material, "PaperTextureContribution", 0.08, 350, 350)
    quality = scalar(material, "QualityTier", 1.0, 350, 500)
    paper_mul = expr(material, unreal.MaterialExpressionMultiply, 600, 300)
    connect(paper, "R", paper_mul, "A")
    connect(paper_contribution, "", paper_mul, "B")
    paper_quality = expr(material, unreal.MaterialExpressionMultiply, 800, 300)
    connect(paper_mul, "", paper_quality, "A")
    connect(quality, "", paper_quality, "B")
    final_tone = expr(material, unreal.MaterialExpressionAdd, 1000, -100)
    connect(tone, "", final_tone, "A")
    connect(paper_quality, "", final_tone, "B")

    unreal.MaterialEditingLibrary.connect_material_property(final_tone, "", unreal.MaterialProperty.MP_BASE_COLOR)
    roughness = scalar(material, "Roughness", 0.82, 850, 80)
    unreal.MaterialEditingLibrary.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    unreal.MaterialEditingLibrary.layout_material_expressions(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    log("master material built: {}".format(path))
    return material


def build_grayscale_post():
    path = MATERIAL_PATH + "/M_GenesisGraphite_GrayscalePost"
    material = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if not material:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_GenesisGraphite_GrayscalePost", MATERIAL_PATH, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    unreal.MaterialEditingLibrary.delete_all_material_expressions(material)
    scene = expr(material, unreal.MaterialExpressionSceneTexture, -400, 0)
    scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    desaturation = expr(material, unreal.MaterialExpressionDesaturation, 0, 0)
    fraction = scalar(material, "GrayscaleEnforcement", 1.0, -250, 180)
    connect(scene, "", desaturation, "")
    connect(fraction, "", desaturation, "Fraction")
    unreal.MaterialEditingLibrary.connect_material_property(desaturation, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    unreal.MaterialEditingLibrary.layout_material_expressions(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    log("final grayscale post-process built: {}".format(path))
    return material


def make_instance(master, name, texture_name, values, textures):
    path = MATERIAL_PATH + "/" + name
    asset = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if not asset:
        asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MATERIAL_PATH, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    unreal.MaterialEditingLibrary.set_material_instance_parent(asset, master)
    unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(asset, "FinePencil", textures[texture_name])
    for parameter, value in values.items():
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(asset, parameter, value)
    unreal.EditorAssetLibrary.save_loaded_asset(asset)
    return asset


def main():
    textures = import_textures()
    required = ["T01_FinePencil", "T04_DirectionalCrosshatch", "T05_IrregularGraphite", "T06_PaperGrain"]
    missing = [name for name in required if name not in textures]
    if missing:
        raise RuntimeError("missing required textures: {}".format(missing))
    master = build_master(textures)
    build_grayscale_post()
    library = {
        "MI_Graphite_Concrete": ("T02_MediumPencil", {"PencilDensity": 0.85, "CrosshatchingIntensity": 0.35, "GraphiteDarkness": 0.22, "SurfaceTone": 0.83, "PaperTextureContribution": 0.08, "StrokeScale": 3.0}),
        "MI_Graphite_Steel": ("T01_FinePencil", {"PencilDensity": 0.62, "CrosshatchingIntensity": 0.28, "GraphiteDarkness": 0.18, "SurfaceTone": 0.91, "PaperTextureContribution": 0.04, "StrokeScale": 4.0}),
        "MI_Graphite_Wood": ("T03_HeavyPencil", {"PencilDensity": 1.05, "CrosshatchingIntensity": 0.42, "GraphiteDarkness": 0.28, "SurfaceTone": 0.76, "PaperTextureContribution": 0.06, "StrokeScale": 2.2}),
        "MI_Graphite_Stone": ("T04_DirectionalCrosshatch", {"PencilDensity": 0.95, "CrosshatchingIntensity": 0.72, "GraphiteDarkness": 0.34, "SurfaceTone": 0.70, "PaperTextureContribution": 0.10, "StrokeScale": 2.4}),
        "MI_Graphite_Glass": ("T01_FinePencil", {"PencilDensity": 0.35, "CrosshatchingIntensity": 0.15, "GraphiteDarkness": 0.12, "SurfaceTone": 0.95, "PaperTextureContribution": 0.02, "StrokeScale": 5.0}),
        "MI_Graphite_Vegetation": ("T05_IrregularGraphite", {"PencilDensity": 1.12, "CrosshatchingIntensity": 0.60, "GraphiteDarkness": 0.30, "SurfaceTone": 0.68, "PaperTextureContribution": 0.11, "StrokeScale": 2.0}),
    }
    for name, (texture_name, values) in library.items():
        make_instance(master, name, texture_name, values, textures)

    # R6B art candidates are deliberately parameter-only variants of the same
    # compiled master. This keeps the comparison honest: no candidate changes
    # geometry, lighting, post-process, or coordinate source.
    candidate_specs = {
        "A1": {"density": 0.85, "cross": 0.45, "dark": -0.02, "tone": 0.03, "paper": 0.70, "scale": 1.10},
        "A2": {"density": 0.75, "cross": 0.30, "dark": -0.04, "tone": 0.05, "paper": 0.50, "scale": 1.00},
        "A3": {"density": 1.15, "cross": 1.50, "dark": 0.05, "tone": -0.03, "paper": 1.10, "scale": 0.95},
        "A4": {"density": 0.75, "cross": 0.55, "dark": -0.01, "tone": 0.02, "paper": 0.40, "scale": 1.40},
        "A5": {"density": 1.25, "cross": 1.15, "dark": 0.10, "tone": -0.08, "paper": 1.00, "scale": 0.90},
        "A6": {"density": 1.00, "cross": 1.00, "dark": 0.00, "tone": 0.00, "paper": 1.00, "scale": 1.00},
    }
    for candidate, spec in candidate_specs.items():
        for base_name, (texture_name, base_values) in library.items():
            suffix = base_name.replace("MI_Graphite_", "")
            values = dict(base_values)
            values["PencilDensity"] = max(0.05, base_values["PencilDensity"] * spec["density"])
            values["CrosshatchingIntensity"] = max(0.0, min(1.0, base_values["CrosshatchingIntensity"] * spec["cross"]))
            values["GraphiteDarkness"] = max(0.0, min(0.95, base_values["GraphiteDarkness"] + spec["dark"]))
            values["SurfaceTone"] = max(0.05, min(1.0, base_values["SurfaceTone"] + spec["tone"]))
            values["PaperTextureContribution"] = max(0.0, min(1.0, base_values["PaperTextureContribution"] * spec["paper"]))
            values["StrokeScale"] = max(0.25, base_values["StrokeScale"] * spec["scale"])
            make_instance(master, "MI_R6B_{}_{}".format(candidate, suffix), texture_name, values, textures)
    log("material library complete: {} base + {} candidate instances".format(len(library), len(candidate_specs) * len(library)))


main()
