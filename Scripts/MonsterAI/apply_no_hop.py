# -*- coding: utf-8 -*-
"""只改几项（不重建资产，保留其他调过的参数）：取消跳跃式闪避、出招后换位、限制倒退 / 横移速度。结果 Saved/NoHop.txt"""
import os, traceback
import unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "NoHop.txt")
log = []
VALS = {
    "/Game/Enemies/SkeletonArmy/BP_SkelBlade": dict(dodge_chance=0.0, back_off_chance=0.55, strafe_speed=110.0, backward_walk_speed=80.0),
    "/Game/Enemies/SkeletonArmy/BP_SkelGuard": dict(dodge_chance=0.0, back_off_chance=0.35, strafe_speed=95.0, backward_walk_speed=70.0),
    "/Game/Enemies/SkeletonArmy/BP_SkelFrostMage": dict(dodge_chance=0.0, back_off_chance=0.50, strafe_speed=100.0, backward_walk_speed=75.0),
    "/Game/Enemies/SkeletonLight/BP_SkeletonKing": dict(dodge_chance=0.0, back_off_chance=0.35, strafe_speed=130.0, backward_walk_speed=80.0),
}
try:
    for path, vals in VALS.items():
        bp = unreal.load_asset(path)
        if not bp:
            log.append("找不到 " + path); continue
        cdo = unreal.get_default_object(bp.generated_class())
        for k, v in vals.items():
            old = cdo.get_editor_property(k)
            cdo.set_editor_property(k, v)
            log.append(f"{path.split('/')[-1]}.{k}: {old} -> {v}")
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
    log.append("完成")
except Exception:
    log.append(traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
