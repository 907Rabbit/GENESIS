import unreal


def main():
    for owner in (unreal.MaterialEditingLibrary, unreal.Material, unreal.MaterialInstanceConstant):
        names = [name for name in dir(owner) if any(token in name.lower() for token in ("stat", "shader", "instruction", "compile"))]
        unreal.log("GN001_R6C API {}: {}".format(owner.__name__, names))
    for path in [
        "/Game/GenesisGraphite/Materials/M_GenesisGraphite_Master",
        "/Game/GenesisGraphite/Materials/M_R6C_AB02",
        "/Game/GenesisGraphite/Materials/M_R6C_AB13",
    ]:
        asset = unreal.EditorAssetLibrary.load_asset(path)
        unreal.log("GN001_R6C material {} loaded={} class={}".format(path, bool(asset), asset.get_class().get_name() if asset else "none"))
        if asset:
            try:
                unreal.MaterialEditingLibrary.recompile_material(asset)
                unreal.log("GN001_R6C statistics {}: {}".format(path, unreal.MaterialEditingLibrary.get_statistics(asset)))
            except Exception as exc:
                unreal.log_warning("GN001_R6C statistics unavailable {}: {}".format(path, exc))


main()
