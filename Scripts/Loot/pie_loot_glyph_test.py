# -*- coding: utf-8 -*-
"""
PIE 里自动测试地面装备掉落表现（编辑器里执行，不要先开 PIE）：
  py "/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Scripts/Loot/pie_loot_glyph_test.py"
自动开 PIE → 慢动作（slomo 0.15）下在英雄前方爆一次 Boss_ValleyF 掉落 → 恢复正常速度悬浮 →
慢动作下拾取最近一件 → 结束 PIE。方便边跑边截图看动画。日志写 Saved/LootGlyphPIE.txt。
"""
import os
import time
import traceback
import unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "LootGlyphPIE.txt")
log = []
state = {"t0": None, "spawn_t": None, "step": 0, "handle": None}

# (距离爆装的秒数, 动作)
SHOTS = [(12.0, "normal"), (14.0, "describe"), (20.0, "slow"), (20.2, "pickup"), (26.0, "normal"), (32.0, "end")]


def flush():
    with open(OUT, "w", encoding="utf-8") as f:
        f.write("\n".join(log))


def pie_world():
    return unreal.EditorLevelLibrary.get_game_world()


def describe(world):
    loot_cls = unreal.load_class(None, "/Script/basic_tps.LootPickupActor")
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, loot_cls)
    for a in actors:
        comp = a.get_editor_property("glyph_mesh")
        mesh = comp.get_editor_property("static_mesh") if comp else None
        n = len(a.get_editor_property("glyph_meshes"))
        log.append(f"  {a.get_display_label_text()} | {mesh.get_name() if mesh else None} | maps={n} | landed={a.has_landed()}")
    return actors


def tick(dt):
    try:
        now = time.time()
        world = pie_world()
        if state["t0"] is None:
            state["t0"] = now
        if world is None:
            if now - state["t0"] > 40:
                log.append("PIE 没有启动")
                finish()
            return
        pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
        if state["spawn_t"] is None:
            if pawn is None or now - state["t0"] < 5.0:
                return
            unreal.SystemLibrary.execute_console_command(world, "slomo 0.15")
            unreal.SystemLibrary.execute_console_command(world, "Loot.SpawnHere Boss_ValleyF 19 400 50")
            state["spawn_t"] = now
            # 镜头往右转一点，让掉落物不被英雄挡住
            pc = unreal.GameplayStatics.get_player_controller(world, 0)
            rot = pc.get_control_rotation()
            pc.set_control_rotation(unreal.Rotator(roll=0.0, pitch=-18.0, yaw=rot.yaw + 55.0))
            log.append("spawned")
            return
        el = now - state["spawn_t"]
        if state["step"] < len(SHOTS) and el >= SHOTS[state["step"]][0]:
            when, act = SHOTS[state["step"]]
            state["step"] += 1
            if act == "slow":
                unreal.SystemLibrary.execute_console_command(world, "slomo 0.15")
            elif act == "normal":
                unreal.SystemLibrary.execute_console_command(world, "slomo 1")
            elif act == "describe":
                describe(world)
            elif act == "pickup":
                sub = unreal.find_object(None, world.get_path_name() + ".LootWorldSubsystem_0")
                ok = sub.try_pickup_nearest_for_player(900.0) if sub else None
                log.append(f"pickup nearest -> {ok}")
            elif act == "end":
                unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
                finish()
            flush()
    except Exception:
        log.append("FATAL:\n" + traceback.format_exc())
        finish()


def finish():
    if state["handle"] is not None:
        unreal.unregister_slate_post_tick_callback(state["handle"])
        state["handle"] = None
    log.append("DONE")
    flush()


unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
state["handle"] = unreal.register_slate_post_tick_callback(tick)
log.append("started")
flush()
