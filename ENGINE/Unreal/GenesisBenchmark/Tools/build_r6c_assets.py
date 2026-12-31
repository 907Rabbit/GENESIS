"""Build reversible GN-001-R6C material-graph ablation variants."""
import unreal


MATERIAL_PATH = "/Game/GenesisGraphite/Materials"
TEXTURE_PATH = "/Game/GenesisGraphite/Textures"


def log(message):
    unreal.log("GN001_R6C: " + message)


def expr(material, klass, x, y):
    return unreal.MaterialEditingLibrary.create_material_expression(material, klass, x, y)


def scalar(material, name, default, x, y):
    node = expr(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", default)
    return node


def tex(material, name, asset_name, x, y):
    node = expr(material, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("texture", unreal.EditorAssetLibrary.load_asset(TEXTURE_PATH + "/" + asset_name))
    return node


def connect(out_node, out_pin, in_node, in_pin):
    unreal.MaterialEditingLibrary.connect_material_expressions(out_node, out_pin, in_node, in_pin)


def multiply(material, a, b, x, y):
    node = expr(material, unreal.MaterialExpressionMultiply, x, y)
    connect(a, "", node, "A")
    connect(b, "", node, "B")
    return node


def add(material, a, b, x, y):
    node = expr(material, unreal.MaterialExpressionAdd, x, y)
    connect(a, "", node, "A")
    connect(b, "", node, "B")
    return node


def build_variant(name, use_cross=True, use_irregular=True, use_paper=True, simple_tone=False, remove_quality_mul=False, reduce_samples=False):
    path = MATERIAL_PATH + "/" + name
    material = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if not material:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MATERIAL_PATH, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property("two_sided", False)
    unreal.MaterialEditingLibrary.delete_all_material_expressions(material)

    uv = expr(material, unreal.MaterialExpressionTextureCoordinate, -1200, -100)
    scale = scalar(material, "StrokeScale", 3.0, -1200, 100)
    uv_scale = multiply(material, uv, scale, -1000, 0)

    fine = tex(material, "FinePencil", "T01_FinePencil", -800, -300)
    connect(uv_scale, "", fine, "Coordinates")
    layers = multiply(material, fine, scalar(material, "PencilDensity", 1.0, -550, -500), -300, -250)

    if use_cross and not reduce_samples:
        cross = tex(material, "Crosshatch", "T04_DirectionalCrosshatch", -800, -50)
        connect(uv_scale, "", cross, "Coordinates")
        layers = add(material, layers, multiply(material, cross, scalar(material, "CrosshatchingIntensity", 0.55, -550, -650), -300, 0), -50, -150)

    if use_irregular and not reduce_samples:
        irregular = tex(material, "IrregularGraphite", "T05_IrregularGraphite", -800, 200)
        connect(uv_scale, "", irregular, "Coordinates")
        layers = add(material, layers, multiply(material, irregular, scalar(material, "StrokeIrregularity", 0.25, -550, 350), -300, 250), 150, -100)

    if simple_tone:
        tone = layers
    else:
        shading = scalar(material, "ShadingResponse", 0.7, 100, 100)
        shading_pow = expr(material, unreal.MaterialExpressionPower, 350, -100)
        connect(layers, "", shading_pow, "Base")
        connect(shading, "", shading_pow, "Exponent")
        surface_tone = scalar(material, "SurfaceTone", 0.88, 350, -300)
        graphite_darkness = scalar(material, "GraphiteDarkness", 0.18, 350, -450)
        tone = expr(material, unreal.MaterialExpressionLinearInterpolate, 600, -150)
        connect(surface_tone, "", tone, "A")
        connect(graphite_darkness, "", tone, "B")
        connect(shading_pow, "", tone, "Alpha")

    final_tone = tone
    if use_paper and not reduce_samples:
        paper = tex(material, "PaperGrain", "T06_PaperGrain", -800, 450)
        connect(uv_scale, "", paper, "Coordinates")
        paper_mul = multiply(material, paper, scalar(material, "PaperTextureContribution", 0.08, 350, 350), 600, 300)
        if remove_quality_mul:
            paper_term = paper_mul
        else:
            paper_term = multiply(material, paper_mul, scalar(material, "QualityTier", 1.0, 350, 500), 800, 300)
        final_tone = add(material, tone, paper_term, 1000, -100)

    unreal.MaterialEditingLibrary.connect_material_property(final_tone, "", unreal.MaterialProperty.MP_BASE_COLOR)
    unreal.MaterialEditingLibrary.connect_material_property(scalar(material, "Roughness", 0.82, 850, 80), "", unreal.MaterialProperty.MP_ROUGHNESS)
    unreal.MaterialEditingLibrary.layout_material_expressions(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    return material


def instance(master, name, texture_name, overrides=None):
    path = MATERIAL_PATH + "/" + name
    asset = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if not asset:
        asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MATERIAL_PATH, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    unreal.MaterialEditingLibrary.set_material_instance_parent(asset, master)
    texture = unreal.EditorAssetLibrary.load_asset(TEXTURE_PATH + "/" + texture_name)
    unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(asset, "FinePencil", texture)
    for parameter, value in {
        "PencilDensity": 0.85,
        "CrosshatchingIntensity": 0.35,
        "StrokeIrregularity": 0.25,
        "ShadingResponse": 0.7,
        "GraphiteDarkness": 0.22,
        "SurfaceTone": 0.83,
        "PaperTextureContribution": 0.08,
        "QualityTier": 1.0,
        "StrokeScale": 3.0,
        "Roughness": 0.82,
    }.items():
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(asset, parameter, value)
    for parameter, value in (overrides or {}).items():
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(asset, parameter, value)
    unreal.EditorAssetLibrary.save_loaded_asset(asset)


def main():
    specs = {
        "AB02": dict(use_cross=False),
        "AB04": dict(use_irregular=False),
        "AB05": dict(use_paper=False),
        "AB07": dict(simple_tone=True),
        "AB08": dict(reduce_samples=True),
        "AB11": dict(remove_quality_mul=True),
        "AB13": dict(use_cross=False, use_irregular=False, use_paper=False, simple_tone=True, remove_quality_mul=True),
    }
    textures = {
        "Concrete": "T02_MediumPencil",
        "Steel": "T01_FinePencil",
        "Wood": "T03_HeavyPencil",
        "Stone": "T04_DirectionalCrosshatch",
        "Glass": "T01_FinePencil",
        "Vegetation": "T05_IrregularGraphite",
    }
    for ablation, spec in specs.items():
        master = build_variant("M_R6C_{}".format(ablation), **spec)
        for suffix, texture in textures.items():
            instance(master, "MI_R6C_{}_{}".format(ablation, suffix), texture)
    profile_specs = {
        "LOW_GRAPHITE": {"PencilDensity": 0.65, "CrosshatchingIntensity": 0.18, "PaperTextureContribution": 0.0, "QualityTier": 0.5},
        "MEDIUM_GRAPHITE": {"PencilDensity": 0.85, "CrosshatchingIntensity": 0.35, "PaperTextureContribution": 0.08, "QualityTier": 1.0},
        "HIGH_GRAPHITE": {"PencilDensity": 1.05, "CrosshatchingIntensity": 0.55, "PaperTextureContribution": 0.11, "QualityTier": 1.0},
        "TECHNICAL_DRAFTING": {"PencilDensity": 0.75, "CrosshatchingIntensity": 0.60, "PaperTextureContribution": 0.03, "StrokeScale": 4.0, "QualityTier": 1.0},
    }
    master = unreal.EditorAssetLibrary.load_asset(MATERIAL_PATH + "/M_GenesisGraphite_Master")
    for profile, overrides in profile_specs.items():
        for suffix, texture in textures.items():
            instance(master, "MI_R6C_Profile_{}_{}".format(profile, suffix), texture, overrides)
    log("built {} graph variants, {} ablation instances, and {} profile instances".format(len(specs), len(specs) * len(textures), len(profile_specs) * len(textures)))


main()
