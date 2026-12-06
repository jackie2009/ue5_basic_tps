# -*- coding: utf-8 -*-
"""
PIE 自动测试神圣护盾随身球（编辑器里执行，不要先开 PIE）：
  py "/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Scripts/Buff/pie_holy_shield_bubble_test.py"
开 PIE → 给英雄挂一个 BP_BuffEffect_HolyShield → 记录站立 / 跳跃时球心、半径和挂接情况 → 12 秒后结束 PIE。
结果写 Saved/HolyShieldBubblePIE.txt
"""
import os
import time
import traceback
import unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "HolyShieldBubblePIE.txt")
BUFF_PATH = "/Game/TableDataExtra/Buffs/BP_BFLG_HolyShield.BP_BFLG_HolyShield_C"
log = []
st = {"t0": None, "spawned": None, "fx": None, "next": 0.0, "jumped": False, "h": None}


def flush():
    with open(OUT, "w", encoding="utf-8") as f:
        f.write("\n".join(log))


def v(x):
    return f"({x.x:.0f},{x.y:.0f},{x.z:.0f})"


def dump(tag, hero, fx):
    root = fx.get_editor_property("root_component")
    parent = root.get_attach_parent() if root else None
    log.append(f"[{tag}] hero={v(hero.get_actor_location())} fx={v(fx.get_actor_location())} fxRot={fx.get_actor_rotation()} "
               f"bubble={fx.get_editor_property('body_bubble')} rootParent={parent.get_name() if parent else None} tick={fx.is_actor_tick_enabled()}")
    for c in fx.get_components_by_class(unreal.SceneComponent):
        p = c.get_attach_parent()
        po = p.get_owner().get_name() if p and p.get_owner() else None
        line = f"    {c.get_name()} <{c.get_class().get_name()}> parent={p.get_name() if p else None}@{po} world={v(c.get_world_location())} scale={c.get_world_scale()}"
        if isinstance(c, unreal.StaticMeshComponent):
            origin, extent, _r = unreal.SystemLibrary.get_component_bounds(c)
            line += f" bounds_center={v(origin)} extent={v(extent)}"
        log.append(line)


def tick(dt):
    try:
        now = time.time()
        if st["t0"] is None:
            st["t0"] = now
        world = unreal.EditorLevelLibrary.get_game_world()
        if world is None:
            if now - st["t0"] > 40:
                log.append("PIE 没有启动"); finish()
            return
        hero = unreal.GameplayStatics.get_player_pawn(world, 0)
        if hero is None or now - st["t0"] < 5.0:
            return
        if st["fx"] is None:
            # 走正式的 Buff 流程：BuffComponent.AddBuff → 生成 BP_BuffEffect_HolyShield
            cls = unreal.load_class(None, BUFF_PATH)
            buff = unreal.new_object(cls, outer=hero)
            buff.init_base_data(hero, hero, 60.0, 50)
            comp = hero.get_component_by_class(unreal.BuffComponent)
            comp.add_buff(buff)
            fx = buff.get_editor_property("view")
            if fx is None:
                log.append("buff 没有生成特效 Actor"); finish(); return
            st["fx"] = fx
            st["spawned"] = now
            st["next"] = now + 0.5
            log.append(f"spawned {fx.get_name()} owner={fx.get_owner().get_name() if fx.get_owner() else None}")
            flush()
            return
        el = now - st["spawned"]
        if not st["jumped"] and el > 3.0:
            hero.jump()
            st["jumped"] = True
            st["next"] = now
            log.append("jump()")
        if now >= st["next"]:
            st["next"] = now + (0.12 if st["jumped"] and el < 4.5 else 0.8)
            dump(f"{el:.2f}s", hero, st["fx"])
            flush()
        if el > 8.0:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
            finish()
    except Exception:
        log.append("FATAL:\n" + traceback.format_exc())
        finish()


def finish():
    if st["h"] is not None:
        unreal.unregister_slate_post_tick_callback(st["h"])
        st["h"] = None
    log.append("DONE")
    flush()


unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
st["h"] = unreal.register_slate_post_tick_callback(tick)
log.append("started")
flush()
