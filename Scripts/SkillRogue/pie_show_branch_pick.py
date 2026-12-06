# -*- coding: utf-8 -*-
"""PIE 里弹出一个带分支的三选一，方便截图看卡面（编辑器里执行，不要先开 PIE）：
  py "/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Scripts/SkillRogue/pie_show_branch_pick.py"
重击 Lv3（这次选分支）、跳斩 Lv4 已选 A（这次强化）、盾牌投掷 Lv1（分支预览），其他技能都设成满级不进池。
不自动结束 PIE。结果 Saved/BranchPickShow.txt"""
import os, time, traceback, unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "BranchPickShow.txt")
st = {"t0": time.time(), "h": None}
def tick(dt):
    world = unreal.EditorLevelLibrary.get_game_world()
    if world is None or time.time() - st["t0"] < 6:
        return
    unreal.unregister_slate_post_tick_callback(st["h"])
    out = []
    try:
        hero = unreal.GameplayStatics.get_player_pawn(world, 0)
        sub = unreal.SkillProgressionSubsystem.get_for_actor(hero)
        sub.reset_progression()
        da = sub.get_config()
        for slot in da.get_editor_property("slot_catalogs"):
            for e in slot.get_editor_property("skills"):
                sid = e.get_editor_property("skill_id")
                sub.debug_set_skill(sid, sub.get_skill_max_level(sid), 1)
        sub.debug_set_skill(100004, 3, 0)
        sub.debug_set_skill(100010, 4, 1)
        sub.debug_set_skill(200010, 1, 0)
        sub.add_bonus_skill_points(1)
        out.append("choices %s open %s" % (list(sub.get_pick_choices()), sub.is_pick_screen_open()))
    except Exception:
        out.append(traceback.format_exc())
    open(OUT, "w", encoding="utf-8").write("\n".join(out))
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
st["h"] = unreal.register_slate_post_tick_callback(tick)
