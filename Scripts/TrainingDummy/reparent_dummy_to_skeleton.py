# -*- coding: utf-8 -*-
"""
木桩改继承 BP_SkeletonLight：受击飘字（BP_DamagePopUp）、HUD 血条刷新、死亡流程都在骷髅蓝图的 OnHurt / OnDead 里，
木桩直接继承就有。再把骷髅特有的东西关掉：骨骼网格置空（只显示木桩网格）、不要 AI 控制器、关掉 AI 感知、不掉落。
结果写到 Saved/TrainingDummyReparent.txt
"""
import unreal, os, traceback
out = []
def p(*a): out.append(" ".join(str(x) for x in a))
EAL = unreal.EditorAssetLibrary
BP_PATH = "/Game/Enemies/TrainingDummy/BP_TrainingDummy"
try:
    bp = unreal.load_asset(BP_PATH)
    parent = EAL.load_blueprint_class("/Game/Enemies/SkeletonLight/BP_SkeletonLight")
    unreal.BlueprintEditorLibrary.reparent_blueprint(bp, parent)
    p("父类 ->", parent)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)

    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        d = lib.get_data(h)
        o = lib.get_object_for_blueprint(d, bp)
        if o is None: continue
        if isinstance(o, unreal.AIPerceptionComponent):
            o.set_editor_property("auto_activate", False)
            p("关闭 AI 感知", o.get_name())
        p("组件", o.get_name(), o.get_class().get_name())

    cdo = unreal.get_default_object(EAL.load_blueprint_class(BP_PATH))
    cdo.set_editor_property("monster_base_id", 900)
    cdo.set_editor_property("auto_possess_ai", unreal.AutoPossessAI.DISABLED)
    cdo.set_editor_property("ai_controller_class", None)
    cdo.get_editor_property("mesh").set_editor_property("skeletal_mesh_asset", None)
    cdo.get_editor_property("character_movement").set_editor_property("run_physics_with_no_controller", True)
    cdo.get_editor_property("loot_drop_comp").set_editor_property("enable_drop", False)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(EAL.load_blueprint_class(BP_PATH))
    p("MonsterBaseID", cdo.get_editor_property("monster_base_id"), "AI", cdo.get_editor_property("ai_controller_class"),
      "Possess", cdo.get_editor_property("auto_possess_ai"), "骨骼网格", cdo.get_editor_property("mesh").get_editor_property("skeletal_mesh_asset"),
      "掉落", cdo.get_editor_property("loot_drop_comp").get_editor_property("enable_drop"),
      "胶囊", cdo.get_editor_property("capsule_component").get_editor_property("capsule_half_height"))
    EAL.save_loaded_asset(bp, False)
    p("OK")
except Exception:
    p("FATAL", traceback.format_exc())
open(os.path.join(unreal.Paths.project_saved_dir(), "TrainingDummyReparent.txt"), "w", encoding="utf-8").write("\n".join(out))
