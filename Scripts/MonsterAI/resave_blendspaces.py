import unreal
aes = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
for k in ("Foot", "Sorc"):
    bs = unreal.load_asset(f"/Game/Enemies/SkeletonArmy/BS_{k}_Loco")
    aes.open_editor_for_assets([bs])
    bs.modify()
    unreal.EditorAssetLibrary.save_loaded_asset(bs, False)
    aes.close_all_editors_for_asset(bs)
