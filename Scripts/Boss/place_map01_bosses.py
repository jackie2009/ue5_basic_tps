# -*- coding: utf-8 -*-
"""1-1、1-3 的 Boss 在原位置换成新角色（可重复执行）。只替换这一个 Actor，场景与其他怪物不动。
1-2 直接改了 BP_SkeletonMarshal，不需要动地图。结果写入 Saved/PlaceMap01Bosses.txt"""
import os
import traceback
import unreal

MAPS = {  # 地图: (新蓝图, 怪物 ID, 缩放, 胶囊半高)
    "/Game/Maps/Map01/Lvl_Map01_01_Thornfall": ("/Game/Enemies/SkeletonArmy/BP_SkelGuardElite", 1119, 1.35, 96.0),
    "/Game/Maps/Map01/Lvl_Map01_03_Thornfall": ("/Game/Enemies/Reaper/BP_BoneReaper", 1139, 1.2, 150.0),
}


def swap(level, log):
    """在当前已打开的 level 里替换，不保存。返回新 Actor；已经换过则返回现有的"""
    bp, mid, scale, half = MAPS[level]
    cls = unreal.load_asset(bp).generated_class()
    ass = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actors = [a for a in ass.get_all_level_actors() if isinstance(a, unreal.MonsterCharacter)]
    done = [a for a in actors if a.get_class() == cls]
    if done:
        log.append("%s 已替换过" % level)
        return done[0]
    old = [a for a in actors if a.get_class().get_name() == "BP_SkeletonKing_C"]
    if len(old) != 1:
        raise RuntimeError("%s 里骷髅王数量不是 1：%d" % (level, len(old)))
    old = old[0]
    loc, rot, label, folder = old.get_actor_location(), old.get_actor_rotation(), old.get_actor_label(), old.get_folder_path()
    # 脚底高度保持不变
    z = loc.z - 96.0 * old.get_actor_scale3d().z + half * scale
    new = ass.spawn_actor_from_class(cls, unreal.Vector(loc.x, loc.y, z), rot)
    new.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    new.set_actor_location(unreal.Vector(loc.x, loc.y, z), False, True)
    new.set_editor_property("monster_base_id", mid)
    ass.destroy_actor(old)
    new.set_actor_label(label)
    new.set_folder_path(folder)
    log.append("%s: %s -> %s @ %s" % (level, label, cls.get_name(), new.get_actor_location()))
    return new


def main():
    log = []
    try:
        les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        for level in MAPS:
            les.load_level(level)
            swap(level, log)
            log.append("保存 %s" % unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True))
        log.append("ALL OK")
    except Exception:
        log.append("FATAL " + traceback.format_exc())
    open(os.path.join(unreal.Paths.project_saved_dir(), "PlaceMap01Bosses.txt"), "w", encoding="utf-8").write("\n".join(log))


if __name__ == "__main__":
    main()
