# PIE 用：自动测格挡（怪出招命中前 0.2 秒按格挡）和药水。结果 Saved/ParryPotionTest.txt
import os, math
import unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "ParryPotionTest.txt")
world = unreal.EditorLevelLibrary.get_game_world()
open(OUT, 'w', encoding='utf-8').write('started')
hero = unreal.GameplayStatics.get_player_pawn(world, 0)
lines = []
allm = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter) if a.get_class().get_name() in ("BP_SkelBlade_C", "BP_SkelGuard_C")]
def crowd(x):
    return sum(1 for o in allm if o != x and unreal.MathLibrary.vector_distance(o.get_actor_location(), x.get_actor_location()) < 1300)
allm.sort(key=crowd)
center = allm[0]
c = center.get_actor_location()
ps = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PlayerStart)
home = ps[0].get_actor_location() if ps else hero.get_actor_location()
f = unreal.Vector(home.x - c.x, home.y - c.y, 0.0); fl = max(1.0, math.hypot(f.x, f.y)); f = unreal.Vector(f.x / fl, f.y / fl, 0.0)
nav = unreal.NavigationSystemV1.project_point_to_navigation(world, unreal.Vector(c.x + f.x * 450, c.y + f.y * 450, c.z), None, None, unreal.Vector(200, 200, 300))
dst = nav if nav else unreal.Vector(c.x + f.x * 450, c.y + f.y * 450, c.z)
hero.set_actor_location(unreal.Vector(dst.x, dst.y, dst.z + 100), False, True)
HIT = {"AM_Foot_SwingR": 0.42, "AM_Foot_SwingL": 0.45, "AM_Foot_Chop": 0.43, "AM_Foot_ChopHeavy": 0.43, "AM_Foot_Thrust": 0.49, "AM_Foot_ShieldBash": 0.46}
mobs = [m for m in allm if unreal.MathLibrary.vector_distance(m.get_actor_location(), c) < 1500]
st = {"t": 0.0, "done": set(), "pending": [], "potion": False, "pot_log": 0.0}
data = hero.get_editor_property("character_data_comp")
lines.append(f"中心 {center.get_name()} 跟踪 {len(mobs)} 只")

def cur(m):
    ai = m.mesh.get_anim_instance()
    mt = ai.get_current_active_montage() if ai else None
    return ai, mt

def tick(dt):
    try:
        _tick(dt)
    except Exception:
        import traceback
        lines.append('ERR ' + traceback.format_exc())
        unreal.unregister_slate_post_tick_callback(h)
        open(OUT, 'w', encoding='utf-8').write('\n'.join(lines))

def _tick(dt):
    st["t"] += dt
    t = st["t"]
    # 一直面向最近的怪（模拟玩家对着敌人）
    near = min(mobs, key=lambda m: unreal.MathLibrary.vector_distance(m.get_actor_location(), hero.get_actor_location()))
    yaw = unreal.MathLibrary.find_look_at_rotation(hero.get_actor_location(), near.get_actor_location()).yaw
    ctrl = hero.get_controller()
    if ctrl: ctrl.set_control_rotation(unreal.Rotator(0, -10, yaw))
    if t < 14.0:
        for m in mobs:
            if not unreal.SystemLibrary.is_valid(m): continue
            ai, mt = cur(m)
            if not mt or mt.get_name() not in HIT: continue
            key = (m.get_name(), ai.montage_get_position(mt) < 0.1, int(t * 2))
            pos = ai.montage_get_position(mt)
            ident = (m.get_name(), mt.get_name(), round(t - pos, 1))
            if ident in st["done"]: continue
            if pos >= HIT[mt.get_name()] - 0.2:
                st["done"].add(ident)
                hp0 = data.get_current_hp()
                ok = hero.try_parry()
                st["pending"].append((t + 0.45, m, mt.get_name(), hp0, ok))
        for p in list(st["pending"]):
            if t >= p[0]:
                st["pending"].remove(p)
                _, m, name, hp0, ok = p
                ai, mt2 = cur(m)
                lines.append(f"{p[0]-0.45:5.2f} {m.get_name()[-6:]} {name} 按格挡={ok} 英雄血 {hp0}->{data.get_current_hp()} 怪现在动作={mt2.get_name() if mt2 else '-'}")
    elif not st["potion"]:
        st["potion"] = True
        mx = data.get_max_hp(); data.set_current_hp(int(mx * 0.3))
        hero.set_actor_location(unreal.Vector(home.x, home.y, home.z + 100), False, True)
        lines.append(f"--- 药水：血设为 {data.get_current_hp()}/{mx} 瓶数 {hero.get_editor_property('potion_charges')}")
        st["drink_at"] = t + 1.0
    elif "drink_at" in st and t >= st["drink_at"]:
        del st["drink_at"]
        lines.append(f"  {t:5.2f} 喝={hero.try_drink_potion()} 下落中={hero.get_movement_component().is_falling()}")
    elif t < 18.5:
        if t - st["pot_log"] > 0.3:
            st["pot_log"] = t
            ai = hero.mesh.get_anim_instance(); mt = ai.get_current_active_montage()
            lines.append(f"  {t:5.2f} 血 {data.get_current_hp()} 瓶 {hero.get_editor_property('potion_charges')} 冷却 {hero.get_potion_cooldown_remaining():.1f} 动作 {mt.get_name() if mt else '-'}")
    else:
        lines.append(f"再喝一次（冷却中应失败）= {hero.try_drink_potion()}")
        unreal.unregister_slate_post_tick_callback(h)
        open(OUT, "w", encoding="utf-8").write("\n".join(lines))

h = unreal.register_slate_post_tick_callback(tick)
