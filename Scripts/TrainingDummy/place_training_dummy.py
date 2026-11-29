# -*- coding: utf-8 -*-
"""在当前关卡玩家前方 4 米放一个训练木桩（已放过则只报告位置），选中它并保存关卡。结果写到 Saved/TrainingDummyPlace.txt"""
import unreal, os, traceback
OUT = os.path.join(unreal.Paths.project_saved_dir(), "TrainingDummyPlace.txt")
lines = []
try:
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actors = eas.get_all_level_actors()
    dummies = [a for a in actors if a.get_class().get_name().startswith("BP_TrainingDummy")]
    if dummies:
        d = dummies[0]; lines.append("已存在 %s %s" % (d.get_actor_label(), d.get_actor_location()))
    else:
        hero = next((a for a in actors if a.get_class().get_name().startswith("BP_Hero")), None)
        if hero:
            fwd = hero.get_actor_forward_vector(); fwd.z = 0
            loc = hero.get_actor_location() + fwd.normal() * 400.0
            rot = unreal.MathLibrary.make_rot_from_x(fwd * -1.0)
        else:
            loc, rot = unreal.Vector(0, 0, 100), unreal.Rotator(0, 0, 0)
        cls = unreal.EditorAssetLibrary.load_blueprint_class("/Game/Enemies/TrainingDummy/BP_TrainingDummy")
        d = eas.spawn_actor_from_class(cls, loc, rot)
        d.set_actor_label("TrainingDummy")
        lines.append("放置 %s 于 %s（参照 %s）" % (d.get_actor_label(), d.get_actor_location(), hero.get_actor_label() if hero else "原点"))
    eas.set_selected_level_actors([d])
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    lines.append("关卡已保存")
except Exception:
    lines.append("FATAL " + traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(lines))
