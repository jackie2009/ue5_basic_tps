# -*- coding: utf-8 -*-
"""
编译后执行一次：神圣护盾特效改成“随身护盾球”（不挂骨骼插槽，按身体骨骼拟合椭球罩住角色）。
  py "/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Scripts/Buff/set_holy_shield_bubble.py"
结果写 Saved/SetHolyShieldBubble.txt
"""
import traceback
import unreal

OUT = unreal.Paths.project_saved_dir() + "SetHolyShieldBubble.txt"
PATHS = [
    "/Game/CombatActors/BuffEffect/BP_BuffEffect_HolyShield",
]
lines = []
try:
    for path in PATHS:
        bp = unreal.EditorAssetLibrary.load_asset(path)
        if not bp:
            lines.append(f"{path}: 找不到")
            continue
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("body_bubble", True)
        bp.modify()
        ok = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
        lines.append(f"{path}: bBodyBubble={cdo.get_editor_property('body_bubble')} saved={ok}")
    lines.append("ALL_OK")
except Exception:
    lines.append("ERROR " + traceback.format_exc())
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
