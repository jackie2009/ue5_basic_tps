# -*- coding: utf-8 -*-
"""给当前关卡里的传送门设置目标关卡（Python 设 TSoftObjectPtr<UWorld> 的写法探测 + 设置）。结果写 Saved/PortalTargets.txt"""
import unreal, os, traceback

OUT = os.path.join(unreal.Paths.project_saved_dir(), "PortalTargets.txt")
log = []
TARGETS = {
    "Portal_Lvl_Map01_01": "/Game/Maps/Map01/Lvl_Map01_01",
    "Portal_Lvl_Map01_02": "/Game/Maps/Map01/Lvl_Map01_02",
    "Portal_ToCamp": "/Game/Maps/Camp/Lvl_Camp01",
}


def try_set(actor, level):
    obj = level + "." + level.rsplit("/", 1)[1]
    attempts = [
        ("SoftObjectPath", lambda: unreal.SoftObjectPath(obj)),
        ("str", lambda: obj),
        ("find_object", lambda: unreal.find_object(None, obj)),
        ("load_asset", lambda: unreal.EditorAssetLibrary.load_asset(level)),
    ]
    for name, make in attempts:
        try:
            v = make()
            if v is None:
                log.append("  %s -> None" % name)
                continue
            actor.set_editor_property("target_level", v)
            got = actor.get_editor_property("target_level")
            log.append("  %s OK -> %s" % (name, got))
            return True
        except Exception as e:
            log.append("  %s 失败: %s" % (name, str(e)[:200]))
    return False


try:
    ss = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    n = 0
    for a in ss.get_all_level_actors():
        lab = a.get_actor_label()
        if lab in TARGETS:
            log.append(lab)
            if try_set(a, TARGETS[lab]):
                n += 1
                try:
                    a.rerun_construction_scripts()
                except Exception:
                    pass
    log.append("设置 %d 个" % n)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
except Exception:
    log.append("FATAL " + traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
