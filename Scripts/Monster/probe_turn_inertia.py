# PIE 里运行：把英雄放到最近怪物身后 2.5 米，设为攻击目标，逐帧记录怪物转身，结果 Saved/TurnProbe.txt
import unreal, os, math, traceback
OUT = os.path.join(unreal.Paths.project_dir(), "Saved", "TurnProbe.txt")
rows = []
state = {"t": 0.0, "h": None}

def dump(extra=""):
    open(OUT, "w", encoding="utf-8").write("\n".join(rows) + extra)

def tick(dt):
    try:
        m, hero = state["m"], state["hero"]
        state["t"] += dt
        yaw = m.get_actor_rotation().yaw
        d = (yaw - state["prev"] + 540) % 360 - 180
        state["prev"] = yaw
        to = hero.get_actor_location() - m.get_actor_location()
        want = math.degrees(math.atan2(to.y, to.x))
        err = (want - yaw + 540) % 360 - 180
        inst = m.mesh.get_anim_instance()
        rows.append("t=%.2f yaw=%.1f speed=%.0f err=%.1f montage=%s target=%s heroHP=%s" % (state["t"], yaw, d / dt if dt > 0 else 0, err,
            inst.is_any_montage_playing() if inst else None, m.get_attack_target_actor() is not None, hero.character_data_comp.get_current_hp()))
        if state["t"] > 2.5:
            unreal.unregister_slate_post_tick_callback(state["h"])
            dump()
    except Exception:
        unreal.unregister_slate_post_tick_callback(state["h"])
        dump("\nERROR " + traceback.format_exc())

try:
    world = unreal.EditorLevelLibrary.get_game_world()
    hero = unreal.GameplayStatics.get_player_pawn(world, 0)
    mons = list(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter))
    mons.sort(key=lambda a: (a.get_actor_location() - hero.get_actor_location()).length())
    # 找一只没在出招的怪
    idle = [a for a in mons if a.is_alive() and not a.mesh.get_anim_instance().is_any_montage_playing()]
    m = idle[0] if idle else mons[0]
    fwd = m.get_actor_forward_vector()
    loc = m.get_actor_location()
    hero.set_actor_location(unreal.Vector(loc.x - fwd.x * 250, loc.y - fwd.y * 250, loc.z + 20), False, True)
    ctrl = m.get_controller()
    bb = ctrl.get_editor_property("blackboard") if ctrl else None
    if bb:
        bb.set_value_as_object("attackTarget", hero)
    rows.append("monster %s turnRate %.0f accel %.0f" % (m.get_name(), m.get_editor_property("turn_rate_deg_per_sec"), m.get_editor_property("turn_acceleration")))
    state.update(m=m, hero=hero, prev=m.get_actor_rotation().yaw)
    state["h"] = unreal.register_slate_post_tick_callback(tick)
    dump("\nrunning")
except Exception:
    dump("\nERROR " + traceback.format_exc())
