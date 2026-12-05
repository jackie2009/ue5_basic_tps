# 只读：导出技能配置、技能表行、技能逻辑蓝图数值到 Saved/SkillRogueDump.txt
import unreal, os
out = []
def w(*a): out.append(" ".join(str(x) for x in a))
proj = unreal.Paths.project_dir()
try:
    da = unreal.load_asset("/Game/Data/Skill/DA_SkillSystemConfig")
    w("ExpThresholds", list(da.get_editor_property("exp_threshold_per_point") if False else da.get_editor_property("exp_thresholds_per_point")))
    ids = []
    for i, slot in enumerate(da.get_editor_property("slot_catalogs")):
        w("SLOT", i, slot.get_editor_property("key_cap_label"), slot.get_editor_property("slot_title"))
        for e in slot.get_editor_property("skills"):
            sid = e.get_editor_property("skill_id"); ids.append(sid)
            w("  ENTRY", sid, e.get_editor_property("display_name_override"), "tier", e.get_editor_property("tier"),
              "pre", e.get_editor_property("prerequisite_skill_id"), "default", e.get_editor_property("unlocked_by_default"))
            w("    DESC", e.get_editor_property("description_override"))
    dt = unreal.load_asset("/Game/TableData/SkillBaseVo")
    csv = unreal.DataTableFunctionLibrary.export_data_table_to_csv_string(dt)
    lines = csv.splitlines()
    w("CSVHEADER", lines[0])
    for l in lines[1:]:
        parts = l.split(",")
        if len(parts) > 1 and any(l.split(",")[1].strip('"') == str(s) for s in ids):
            w("ROW", l)
    for sid in ids:
        pass
    # 技能逻辑蓝图
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    for a in reg.get_assets_by_path("/Game/TableDataExtra/Skills", recursive=True):
        name = str(a.asset_name)
        if not name.startswith("BP_SKLG"): continue
        path = str(a.package_name)
        cls = unreal.load_object(None, path + "." + name + "_C")
        if not cls: continue
        cdo = unreal.get_default_object(cls)
        vals = {}
        for prop in ["damage_percent", "base_harm", "level_bonus", "BaseShieldAmount", "BannerDuration", "BannerRadius", "LeapDistance"]:
            try: vals[prop] = cdo.get_editor_property(prop)
            except Exception as ex: pass
        w("SKLG", path, vals)
except Exception as ex:
    import traceback; w("ERROR", traceback.format_exc())
open(os.path.join(proj, "Saved", "SkillRogueDump.txt"), "w", encoding="utf-8").write("\n".join(out))
