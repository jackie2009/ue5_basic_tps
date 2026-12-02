# -*- coding: utf-8 -*-
"""PIE 里测跳斩 / 旋风斩（营地，有训练木桩）：py "<本文件>"
t=1s 跳斩（槽位 1）；t=6s 旋风斩（槽位 0，把槽位 0 的“按住”检测临时改成 E 键 = IA_Skill3，测试时按住 E）；
结果写 Saved/PieLeapWhirlwind.txt"""
import os, math, traceback, unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "PieLeapWhirlwind.txt")
L = []
st = {"t": 0.0, "phase": 0, "handle": None}

def w(s): L.append("%.2f %s" % (st["t"], s))
def flush(): open(OUT, "w", encoding="utf-8").write("\n".join(L))

world = unreal.EditorLevelLibrary.get_game_world()
hero = unreal.GameplayStatics.get_player_pawn(world, 0)
hdata = hero.get_component_by_class(unreal.CharacterDataComponent)
dummies = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter)]
dummy = min(dummies, key=lambda a: a.get_actor_location().distance(hero.get_actor_location())) if dummies else None
ddata = dummy.get_component_by_class(unreal.CharacterDataComponent) if dummy else None

def snap(tag):
    anim = hero.mesh.get_anim_instance()
    m = anim.get_current_active_montage()
    sec = anim.montage_get_current_section(m) if m else ""
    d = hero.get_actor_location().distance(dummy.get_actor_location()) if dummy else -1
    w("%s 英雄%s 距木桩%.0f 体力%d 怒气%.2f 木桩HP%d 蒙太奇%s/%s" % (tag, [round(x) for x in (hero.get_actor_location().x, hero.get_actor_location().y, hero.get_actor_location().z)],
        d, hdata.get_current_mp(), hero.get_current_rage(), ddata.get_current_hp() if ddata else -1, m.get_name() if m else "-", sec))

def face_and_place(dist, pitch):
    dl = dummy.get_actor_location(); hl = hero.get_actor_location()
    v = unreal.Vector(dl.x - hl.x, dl.y - hl.y, 0)
    n = max(1.0, math.hypot(v.x, v.y))
    pos = unreal.Vector(dl.x - v.x / n * dist, dl.y - v.y / n * dist, hl.z)
    yaw = math.degrees(math.atan2(v.y, v.x))
    hero.set_actor_location(pos, False, True)
    hero.set_actor_rotation(unreal.Rotator(0, 0, yaw), True)
    hero.get_controller().set_control_rotation(unreal.Rotator(0, pitch, yaw))

def tick(dt):
    try:
        st["t"] += dt
        t = st["t"]
        if st["phase"] == 0:
            # 关卡里摆的英雄是生成器改蓝图默认值之前加载的，怒气覆盖还是空的；重开关卡后就有。测试时直接补上
            hero.set_editor_property("skill_rage_cost_overrides", {100005: 0, 100006: 0})
            sub = unreal.SkillProgressionSubsystem.get_for_actor(hero)
            sub.add_bonus_skill_points(10)
            w("学习 跳斩 %s 旋风斩 %s；装备 槽1 %s 槽0 %s" % (sub.learn_skill(100005), sub.learn_skill(100006), sub.equip_skill_to_slot(1, 100005), sub.equip_skill_to_slot(0, 100006)))
            w("木桩 %s 阵营 %s；英雄输入 %s" % (dummy.get_name() if dummy else None, ddata.get_editor_property("faction") if ddata else None, hero.get_editor_property("skill_slot_input_actions")))
            st["phase"] = 1
        elif st["phase"] == 1 and t >= 3.0:
            face_and_place(600, -12)
            snap("跳斩前")
            w("释放跳斩 %s" % hero.use_skill_slot(1, 1, None))
            st["phase"] = 2; st["next"] = t
        elif st["phase"] == 2:
            if t >= st["next"]:
                snap("跳斩中"); st["next"] = t + 0.2
            if t >= 5.6:
                snap("跳斩后")
                face_and_place(150, -10)
                acts = list(hero.get_editor_property("skill_slot_input_actions"))
                acts[0] = acts[2]
                hero.set_editor_property("skill_slot_input_actions", acts)
                hero.set_current_rage(0.0)
                st["phase"] = 3
        elif st["phase"] == 3 and t >= 8.0:
            snap("旋风前")
            w("释放旋风斩 %s" % hero.use_skill_slot(0, 1, None))
            st["phase"] = 4; st["next"] = t
        elif st["phase"] == 4:
            if t >= st["next"]:
                snap("旋风中"); st["next"] = t + 0.25
            if t >= 15.0:
                snap("结束")
                st["phase"] = 9
                unreal.unregister_slate_post_tick_callback(st["handle"])
        flush()
    except Exception:
        w("ERROR " + traceback.format_exc()); flush()
        unreal.unregister_slate_post_tick_callback(st["handle"])

w("hero=%s dummies=%d" % (hero.get_name() if hero else None, len(dummies)))
flush()
st["handle"] = unreal.register_slate_post_tick_callback(tick)
