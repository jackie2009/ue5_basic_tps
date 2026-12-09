# -*- coding: utf-8 -*-
"""去掉“吼叫”当挑衅：刀兵挑衅清空，Boss 只留指人。首次发现不吼由 C++ 控制。结果 Saved/NoAlertRoar.txt"""
import os, traceback
import unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "NoAlertRoar.txt")
log = []
try:
    blade = unreal.load_asset("/Game/Enemies/SkeletonArmy/BP_SkelBlade")
    cdo = unreal.get_default_object(blade.generated_class())
    cdo.set_editor_property("taunt_montages", [])
    cdo.set_editor_property("taunt_chance", 0.0)
    log.append("BP_SkelBlade taunt cleared")
    boss = unreal.load_asset("/Game/Enemies/SkeletonLight/BP_SkeletonKing")
    bcdo = unreal.get_default_object(boss.generated_class())
    keep = [m for m in bcdo.get_editor_property("taunt_montages") if m and "Anger" not in m.get_name()]
    bcdo.set_editor_property("taunt_montages", keep)
    log.append("BP_SkeletonKing taunts -> " + str([m.get_name() for m in keep]))
    for bp in (blade, boss):
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
    for p in ("/Game/Enemies/SkeletonArmy/BP_SkelGuard", "/Game/Enemies/SkeletonArmy/BP_SkelFrostMage"):
        c = unreal.get_default_object(unreal.load_asset(p).generated_class())
        log.append(p.split("/")[-1] + " taunts=" + str([m.get_name() for m in c.get_editor_property("taunt_montages") if m]))
    log.append("完成")
except Exception:
    log.append(traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
