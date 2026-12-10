# 裁决律令引爆特效重做：MGEF_JudgementBurst 的粒子换成全新制作的 NS_JudgementBurst（build_judgement_burst.py 生成，金白圣光）；
# 粒子和 2.5 米伤害球都放回目标身上（原来从“地面波”复制来，偏了 1.84 米）；伤害球在游戏里隐藏。
# 可重复执行。结果写 Saved/JudgementBurstApply.txt
import unreal, os
BP_PATH = "/Game/CombatActors/MagicEffect/JudgementMark/MGEF_JudgementBurst"
NS_PATH = "/Game/VFX/JudgementBurst/NS_JudgementBurst"
VFX_SCALE = 1.0
VFX_HEIGHT = 20.0   # 相对目标胶囊体中心（约胸口）往上一点
out = []
def w(*a): out.append(" ".join(str(x) for x in a))
try:
    bp = unreal.load_asset(BP_PATH)
    ns = unreal.load_asset(NS_PATH)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        d = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(d, bp)
        if isinstance(obj, unreal.NiagaraComponent):
            obj.set_editor_property("asset", ns)
            obj.set_editor_property("relative_location", unreal.Vector(0, 0, VFX_HEIGHT))
            obj.set_editor_property("relative_scale3d", unreal.Vector(VFX_SCALE, VFX_SCALE, VFX_SCALE))
            w("NIAGARA", obj.get_name(), obj.get_editor_property("asset").get_path_name(), obj.get_editor_property("relative_location"), obj.get_editor_property("relative_scale3d"))
        elif isinstance(obj, unreal.SphereComponent):
            obj.set_editor_property("relative_location", unreal.Vector(0, 0, 0))
            obj.set_editor_property("hidden_in_game", True)
            w("SPHERE", obj.get_name(), "radius", obj.get_editor_property("sphere_radius"), "scale", obj.get_editor_property("relative_scale3d"),
              "loc", obj.get_editor_property("relative_location"), "hidden", obj.get_editor_property("hidden_in_game"))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    w("SAVE", unreal.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False))
except Exception:
    import traceback; w("ERROR", traceback.format_exc())
open(os.path.join(unreal.Paths.project_dir(), "Saved", "JudgementBurstApply.txt"), "w", encoding="utf-8").write("\n".join(out))
