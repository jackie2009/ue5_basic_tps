# -*- coding: utf-8 -*-
"""
PIE 自动测试：12-15 资源分工 + 蓄怒战纹。在营地 Lvl_Camp01 执行，不要先开 PIE。结果写 Saved/ResourceRulesPIE.txt。
测：技能不耗体力（冲锋 / 跳斩 / 投掷），冲锋低体力也能放；普攻耗体力；怒气上限 3；脱战 6 秒后衰减；
    蓄怒冲锋 / 跳斩 / 飞盾命中 +1（飞盾配多段弹射也只 +1）。
跑之前建议关掉编辑器后台降帧（bThrottleCPUWhenNotForeground），否则帧数太低动画通知会漏。
"""
import os, time, traceback, unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "ResourceRulesPIE.txt")
CHARGE, LEAP, THROW, NORMAL = 100001, 100010, 200010, 100003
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
    pc = hero.get_controller()
    sub = unreal.SkillProgressionSubsystem.get_for_actor(hero)
    sc = hero.get_component_by_class(unreal.SkillComponent)
    data = lambda a: a.get_component_by_class(unreal.CharacterDataComponent)
    dummies = sorted(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter),
                     key=lambda a: a.get_actor_location().distance(hero.get_actor_location()))
    z = hero.get_actor_location().z
    sub.reset_progression()
    for sid in (CHARGE, LEAP, THROW):
        sub.debug_set_learned(sid, True)
    slot_of = {}
    for sid in (CHARGE, LEAP, THROW):
        for i in range(6):
            if sub.equip_skill_to_slot(i, sid):
                slot_of[sid] = i; break
    w("技能槽", slot_of, "怒气上限", hero.get_max_rage_charges())

    # 出生点西南的平地：英雄 (-900,-700) 朝 +Y；points =（前方, 右侧），右侧 = -X
    HX, HY = -900.0, -700.0
    park = [(-600.0, -1600.0), (-400.0, -1600.0), (-800.0, -1600.0)]
    def setup(points):
        for i, d in enumerate(dummies):
            if i < len(points):
                f, r = points[i]; x, y = HX - r, HY + f
            else:
                x, y = park[i % len(park)]
            d.set_actor_location(unreal.Vector(x, y, d.get_actor_location().z), False, True)
            data(d).set_current_hp(data(d).get_max_hp())
        hero.set_actor_location(unreal.Vector(HX, HY, z), False, True)
        hero.set_actor_rotation(unreal.Rotator(0, 0, 90), True)
        pc.set_control_rotation(unreal.Rotator(0, -10, 90))

    def cast(sid, target):
        # 冲锋 / 跳斩 / 投掷都在 Q 槽，施放前先装上要测的那个
        sub.equip_skill_to_slot(slot_of[sid], sid)
        lg_ok = hero.use_skill_slot(slot_of[sid], 1, target)
        lg = sc.get_editor_property("active_skill_logic")
        return lg_ok, (lg.get_class().get_name() if lg else None)

    def lost(n=3):
        return [int(data(d).get_max_hp() - data(d).get_current_hp()) for d in dummies[:n]]

    # 1. 技能不耗体力；冲锋在体力 10 时也能放
    for sid, name in ((THROW, "盾牌投掷"), (LEAP, "跳斩"), (CHARGE, "盾牌冲锋")):
        setup([(550, 0)]); yield 1.0
        mp = 10.0 if sid == CHARGE else data(hero).get_max_mp()
        data(hero).set_current_mp(mp)
        mp0 = data(hero).get_current_mp()
        ok = cast(sid, dummies[0])
        mp1 = data(hero).get_current_mp()
        w(name, "施放", ok, "体力 前/后", round(mp0, 1), round(mp1, 1), "（应不变）")
        yield 2.5
        w("   木桩掉血", lost(1))
        yield 6.5

    # 2. 普攻耗体力
    setup([(130, 0)]); yield 1.0
    data(hero).set_current_mp(data(hero).get_max_mp())
    mp0 = data(hero).get_current_mp()
    r = sc.use_skill(NORMAL, 1, 0, dummies[0])
    w("普攻", r, "体力 前/后", round(mp0, 1), round(data(hero).get_current_mp(), 1), "（应减少）")
    yield 1.2

    # 3. 怒气上限 3：2.8 + 1 = 3
    hero.set_current_rage(2.8); hero.add_rage(1.0)
    w("怒气 2.8 + 1 =", round(hero.get_current_rage(), 2), "（应为 3）")

    # 4. 脱战衰减：3 点放着不动，6 秒后每秒 -0.5
    hero.set_current_rage(3.0)
    samples = []
    for _ in range(10):
        yield 1.0
        samples.append(round(hero.get_current_rage(), 2))
    w("脱战怒气每秒（前 6 秒左右不变，之后每秒 -0.5）", samples)

    # 5. 蓄怒战纹：命中 +1，每次施放一次
    for rune in ("ChargeRage", "LeapRage", "ThrowRage"):
        sub.debug_set_rune(rune, 1)
    for sid, name, pts in ((CHARGE, "蓄怒冲锋", [(550, 0)]), (LEAP, "蓄怒跳斩", [(550, 0)]),
                           (THROW, "蓄怒飞盾 + 多段弹射 2（撞 3 个木桩）", [(550, 0), (700, 220), (700, -220)])):
        if sid == THROW:
            sub.debug_set_rune("ThrowBounce", 2)
        setup(pts); yield 1.0
        hero.set_current_rage(0.0)
        data(hero).set_current_mp(data(hero).get_max_mp())
        ok = cast(sid, dummies[0])
        yield 2.5
        w(name, "施放", ok, "怒气", round(hero.get_current_rage(), 2), "（应为 1）", "掉血", lost(len(pts)))
        yield 6.5
    sub.debug_set_rune("ThrowBounce", 0)

    # 6. 没装战纹时冲锋命中不加怒气（跳斩也不再自带 0.3）
    for rune in ("ChargeRage", "LeapRage", "ThrowRage"):
        sub.debug_set_rune(rune, 0)
    for sid, name in ((CHARGE, "冲锋 无战纹"), (LEAP, "跳斩 无战纹")):
        setup([(550, 0)]); yield 1.0
        hero.set_current_rage(0.0)
        ok = cast(sid, dummies[0])
        yield 2.5
        w(name, "施放", ok, "怒气", round(hero.get_current_rage(), 2), "（应为 0）", "掉血", lost(1))
        yield 6.5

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
