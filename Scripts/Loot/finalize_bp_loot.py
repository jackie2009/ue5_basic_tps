# -*- coding: utf-8 -*-
"""
C++ 改完并编译后执行（编辑器里）：
  py "/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Scripts/Loot/finalize_bp_loot.py"
1. 重新编译并保存 BP_Loot（去掉旧的包裹模型 / 光柱组件残留）
2. 检查 BP_Loot 拿到了圣光符号资产
3. 删除写实包裹资产 /Game/Items/Loots/LootBag
结果写到 Saved/FinalizeBPLoot.txt
"""
import os
import traceback
import unreal

BP_PATH = "/Game/Items/Loots/BP_Loot"
BAG_DIR = "/Game/Items/Loots/LootBag"
OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "FinalizeBPLoot.txt")
eal = unreal.EditorAssetLibrary
log = []

try:
    bp = unreal.load_asset(BP_PATH)
    assert bp, "找不到 BP_Loot"
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(eal.load_blueprint_class(BP_PATH))
    meshes = cdo.get_editor_property("glyph_meshes")
    log.append(f"glyph_meshes: {len(meshes)} 个")
    for k in ("glyph_material", "sigil_material", "pillar_material", "land_sound", "rare_land_sound", "pickup_sound", "deny_sound"):
        v = cdo.get_editor_property(k)
        log.append(f"{k}: {v.get_path_name() if v else 'None'}")
    assert len(meshes) == 14, "符号模型不全（先跑 setup_loot_glyph_assets.py，再重启编辑器让 CDO 重新加载）"
    bp.modify()
    assert eal.save_loaded_asset(bp, only_if_is_dirty=False), "保存 BP_Loot 失败"
    log.append("OK 保存 BP_Loot")

    # BP_Loot 保存后不再引用包裹
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    for a in eal.list_assets(BAG_DIR, recursive=True, include_folder=False):
        pkg = a.split(".")[0]
        refs = [r for r in reg.get_referencers(pkg, unreal.AssetRegistryDependencyOptions()) or [] if not str(r).startswith(BAG_DIR)]
        if refs:
            log.append(f"仍被引用 {pkg}: {[str(r) for r in refs]}")
    if eal.does_directory_exist(BAG_DIR):
        ok = eal.delete_directory(BAG_DIR)
        log.append(f"删除 {BAG_DIR}: {ok}")
    log.append("ALL_OK")
except Exception:
    log.append("FATAL:\n" + traceback.format_exc())
finally:
    with open(OUT, "w", encoding="utf-8") as f:
        f.write("\n".join(log))
    for line in log:
        unreal.log("[FinalizeBPLoot] " + line)
