# -*- coding: utf-8 -*-
"""
PIE 测试：震慑冲锋 / 崩岳（命中眩晕 2 秒）和重击震地余波冲击波。营地木桩，编辑器里执行，不要先开 PIE。
结果写 Saved/StunRunePIE.txt
注意：把木桩瞬移到别处后它的碰撞常常对不上，跳斩 / 重击会打空（盾牌冲锋带目标能打中）。
跳斩测法：木桩不动，把英雄放到中间木桩前 5.5 米、朝向木桩、视角俯 25° 再放（12-13 这样测到 3 个木桩都晕约 2 秒）。
"""
import os, time, traceback, unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "StunRunePIE.txt")
HEAVY, CHARGE, LEAP = 100004, 100001, 100010
log = []
st = {"t0": None, "h": None, "gen": None, "wake": 0.0}

def w(*a):
    log.append(" ".join(str(x) for x in a)); open(OUT, "w", encoding="utf-8").write("\n".join(log))

def finish():
    if st["h"] is not None:
        unreal.unregister_slate_post_tick_callback(st["h"]); st["h"] = None
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
    w("DONE")

def run():
    world = unreal.EditorLevelLibrary.get_game_world()
    hero = unreal.GameplayStatics.get_player_pawn(world, 0)
    sub = unreal.SkillProgressionSubsystem.get_for_actor(hero)
    data = lambda a: a.get_component_by_class(unreal.CharacterDataComponent)
    buff = lambda a: a.get_component_by_class(unreal.BuffComponent)
    dummies = sorted(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter),
                     key=lambda a: a.get_actor_location().distance(hero.get_actor_location()))
    base = hero.get_actor_location(); z = base.z
    sub.reset_progression()
    sub.debug_set_learned(LEAP, True)

    def setup(points):
        far = [(-400, 450), (-400, -450), (-400, 0)]
        for i, d in enumerate(dummies):
            x, y = points[i] if i < len(points) else far[i]
            d.set_actor_location(unreal.Vector(base.x + x, base.y + y, d.get_actor_location().z), False, True)
            d.set_actor_rotation(unreal.Rotator(0, 0, 180), True)
            data(d).set_current_hp(data(d).get_max_hp())
        hero.set_actor_location(unreal.Vector(base.x, base.y, z), False, True)
        hero.set_actor_rotation(unreal.Rotator(0, 0, 0), True)
        hero.get_controller().set_control_rotation(unreal.Rotator(0, -10, 0))

    def cast(slot, target):
        hero.set_current_rage(3.0)
        data(hero).set_current_mp(data(hero).get_max_mp())
        return hero.use_skill_slot(slot, 1, target)

    def watch(tag, n=14):
        sp = []
        for _ in range(n):
            yield 0.25
            sp.append([round(buff(d).get_effective_action_speed(), 1) for d in dummies[:2]])
        w("   ", tag, "木桩行为速度（0 = 眩晕）每 0.25 秒", sp, "掉血", [data(d).get_max_hp() - data(d).get_current_hp() for d in dummies[:2]])

    # 1. 盾牌冲锋 + 震慑冲锋
    sub.equip_skill_to_slot(1, CHARGE)
    sub.debug_set_rune("ChargeStun", 1)
    setup([(350, 0), (380, 60)]); yield 1.0
    w("冲锋", cast(1, dummies[0]))
    yield from watch("冲锋 震慑冲锋1")
    yield 7.0

    # 2. 跳斩 + 崩岳
    sub.equip_skill_to_slot(1, LEAP)
    sub.debug_set_rune("LeapStun", 1)
    setup([(600, 0), (650, 120)]); yield 1.0
    w("跳斩", cast(1, dummies[0]))
    yield from watch("跳斩 崩岳1")
    yield 1.0

    # 3. 重击 + 震地余波：主目标在前，第二个木桩在后方 2.5 米
    sub.debug_set_rune("HeavyShockwave", 2)
    for k in range(2):
        setup([(150, 0), (400, 0)]); yield 1.0
        w("重击", cast(0, dummies[0]))
        yield 3.0
        l = [data(d).get_max_hp() - data(d).get_current_hp() for d in dummies[:2]]
        w("   重击 震地余波2 第%d次 主目标 %d 后方木桩 %d（预期约 80%%）" % (k + 1, l[0], l[1]))

def tick(dt):
    try:
        now = time.time()
        if st["t0"] is None: st["t0"] = now
        world = unreal.EditorLevelLibrary.get_game_world()
        if world is None:
            if now - st["t0"] > 40: w("PIE 没有启动"); finish()
            return
        if unreal.GameplayStatics.get_player_pawn(world, 0) is None or now - st["t0"] < 5.0:
            return
        if st["gen"] is None:
            st["gen"] = run()
        if now < st["wake"]:
            return
        try:
            st["wake"] = now + next(st["gen"])
        except StopIteration:
            finish()
    except Exception:
        w("FATAL:\n" + traceback.format_exc()); finish()

unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
st["h"] = unreal.register_slate_post_tick_callback(tick)
w("started")
