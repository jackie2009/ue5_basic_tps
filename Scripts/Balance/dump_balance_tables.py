# -*- coding: utf-8 -*-
"""导出数值平衡要用的表：py "<本文件>"，结果写 Saved/BalanceDump.txt"""
import os, unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "BalanceDump.txt")
L = []
for path in ("/Game/TableData/SkillBaseVo", "/Game/TableData/RoleBaseVo", "/Game/TableData/RoleLevelBaseVo", "/Game/TableData/MonsterBaseVo"):
    dt = unreal.EditorAssetLibrary.load_asset(path)
    if not dt:
        L.append("缺 " + path); continue
    csv = unreal.DataTableFunctionLibrary.export_data_table_to_csv_string(dt)
    rows = csv.splitlines()
    if path.endswith("RoleLevelBaseVo"):
        rows = rows[:4]
    if path.endswith("MonsterBaseVo"):
        rows = [r for r in rows[:1]] + [r for r in rows[1:] if r.split(",")[0] in ("1111","1112","1113","1119","1121","1129","1139")]
    L.append("==== " + path)
    L.extend(rows)
for bp in ("/Game/EssentialSwordShieldAnimationPack/Blueprint/BP_Hero_Sword", "/Game/Enemies/SkeletonLight/BP_SkeletonLight", "/Game/Enemies/BP_MonsterBase"):
    a = unreal.EditorAssetLibrary.load_asset(bp)
    if not a:
        L.append("缺 " + bp); continue
    cdo = unreal.get_default_object(a.generated_class())
    L.append("==== CDO " + bp)
    for name in dir(cdo):
        if name.startswith("_"): continue
        low = name.lower()
        if any(k in low for k in ("skill", "attack", "combo", "montage", "cool", "interval", "speed", "rage", "stamina")):
            try:
                v = cdo.get_editor_property(name)
                L.append("  %s = %s" % (name, str(v)[:300]))
            except Exception:
                pass
# 动画长度
for am in ("/Game/Enemies/SkeletonLight/AM_SkeletonLight_Attack",):
    a = unreal.EditorAssetLibrary.load_asset(am)
    if a: L.append("MONTAGE %s len=%.3f rate=%s" % (am, a.get_play_length(), a.get_editor_property("rate_scale")))
reg = unreal.AssetRegistryHelpers.get_asset_registry()
for d in reg.get_assets_by_path("/Game/EssentialSwordShieldAnimationPack", recursive=True):
    if str(d.asset_class_path.asset_name) == "AnimMontage":
        n = str(d.asset_name)
        if "ttack" in n or "ombo" in n or "Slash" in n or "Punch" in n:
            a = unreal.EditorAssetLibrary.load_asset(str(d.package_name))
            L.append("MONTAGE %s len=%.3f rate=%s" % (d.package_name, a.get_play_length(), a.get_editor_property("rate_scale")))
open(OUT, "w", encoding="utf-8").write("\n".join(L))
