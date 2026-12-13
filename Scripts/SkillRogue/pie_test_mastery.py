# -*- coding: utf-8 -*-
"""
PIE 自动测试：技能点学技能 + 槽位精通（营地，有训练木桩）。编辑器里执行，不要先开 PIE。
结果写 Saved/SkillMasteryPIE.txt，最后打开技能界面截图到 Saved/SkillMasteryPIE.png
"""
import os, time, base64, traceback, asyncio, unreal

SAVED = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
OUT = os.path.join(SAVED, "SkillMasteryPIE.txt")
HEAVY, CHARGE, SMITE, LEAP = 100004, 100001, 100012, 100010
log = []
st = {"t0": None, "h": None, "gen": None, "wake": 0.0, "shot": False}

def w(*a):
    log.append(" ".join(str(x) for x in a)); open(OUT, "w", encoding="utf-8").write("\n".join(log))

def finish(end=True):
    if st["h"] is not None:
        unreal.unregister_slate_post_tick_callback(st["h"]); st["h"] = None
    if end:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
    w("DONE")

def run():
    world = unreal.EditorLevelLibrary.get_game_world()
    hero = unreal.GameplayStatics.get_player_pawn(world, 0)
    sub = unreal.SkillProgressionSubsystem.get_for_actor(hero)
    data = lambda a: a.get_component_by_class(unreal.CharacterDataComponent)
    dummies = sorted(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter),
                     key=lambda a: a.get_actor_location().distance(hero.get_actor_location()))
    w("dummies", len(dummies))
    base = hero.get_actor_location(); z = base.z

    sub.reset_progression()
    w("开局已学", [s for s in (HEAVY, CHARGE, SMITE, LEAP) if sub.is_skill_unlocked(s)],
      "装备", [sub.get_equipped_skill(i) for i in range(4)], "点数", sub.get_available_skill_points())
    w("没点时学跳斩", sub.learn_skill(LEAP))
    w("加经验 1499 得点", sub.add_skill_exp(1499), "再 +1 得点", sub.add_skill_exp(1), "可用", sub.get_available_skill_points(),
      "有三选一", sub.has_pending_pick())
    w("学跳斩", sub.learn_skill(LEAP), "可用", sub.get_available_skill_points(), "Q 槽装备", sub.get_equipped_skill(1))
    w("Q 槽切回冲锋", sub.equip_skill_to_slot(1, CHARGE), "再切跳斩", sub.equip_skill_to_slot(1, LEAP))
    sub.add_bonus_skill_points(2)
    w("升 Q 精通", sub.upgrade_slot_mastery(1), sub.upgrade_slot_mastery(1), "Q 精通", sub.get_slot_mastery(1), "可用", sub.get_available_skill_points())

    s0 = sub.build_skill_view_state(LEAP)
    s0 = s0[-1] if isinstance(s0, tuple) else s0
    w("跳斩界面冷却（精通 2）", round(s0.cooldown_seconds, 2), "精通", s0.mastery_level)

    def reset_dummy(x, y, yaw):
        for k, (fx, fy) in enumerate([(-400, 450), (-400, -450)]):
            if k + 1 < len(dummies):
                o = dummies[k + 1]
                o.set_actor_location(unreal.Vector(base.x + fx, base.y + fy, o.get_actor_location().z), False, True)
        d = dummies[0]
        d.set_actor_location(unreal.Vector(base.x + x, base.y + y, d.get_actor_location().z), False, True)
        d.set_actor_rotation(unreal.Rotator(0, 0, yaw), True)
        data(d).set_current_hp(data(d).get_max_hp())

    def place_hero():
        hero.set_actor_location(unreal.Vector(base.x + 250, base.y, z), False, True)
        hero.set_actor_rotation(unreal.Rotator(0, 0, 0), True)
        hero.get_controller().set_control_rotation(unreal.Rotator(0, -10, 0))

    def heavy_avg(mastery, n=3):
        sub.debug_set_slot_mastery(0, mastery)
        total = 0
        for _ in range(n):
            reset_dummy(400, 0, 180); place_hero()
            yield 1.0
            hero.set_current_rage(3.0)
            data(hero).set_current_mp(data(hero).get_max_mp())
            hp0 = data(dummies[0]).get_current_hp()
            okc = hero.use_skill_slot(0, 1, None)
            yield 3.2
            loss = hp0 - data(dummies[0]).get_current_hp()
            total += loss
            w("   重击 精通%d ok=%s 伤害 %d" % (mastery, okc, loss))
        st["avg"] = total / n

    if dummies:
        yield from heavy_avg(0); a0 = st["avg"]
        yield from heavy_avg(5); a5 = st["avg"]
        w("重击平均伤害 精通0 %.1f 精通5 %.1f 倍数 %.2f（预期约 1.40，有浮动/暴击）" % (a0, a5, a5 / max(1, a0)))

    # Q 槽冷却：放跳斩后看冷却
    sub.debug_set_slot_mastery(1, 5)
    place_hero(); yield 0.5
    data(hero).set_current_mp(data(hero).get_max_mp())
    sc = hero.get_component_by_class(unreal.SkillComponent)
    t = time.time()
    w("放跳斩", hero.use_skill_slot(1, 1, None))
    fr = []
    for _ in range(8):
        yield 1.0
        fr.append(round(sc.get_skill_cooldown_fraction(LEAP), 2))
    w("跳斩冷却进度（精通 5，冷却 8×0.8=6.4 秒）每秒", fr)

    # 回营地不清永久进度
    w("已学数", sub.get_learned_skill_count(), "Q 精通", sub.get_slot_mastery(1))
    sub.debug_set_slot_mastery(1, 2)
    sub.add_bonus_skill_points(3)
    sub.open_skill_screen(); yield 1.0
    w("技能界面已打开（等截图，PIE 不自动结束）")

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
            finish(end=False)
    except Exception:
        w("FATAL:\n" + traceback.format_exc()); finish()

unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
st["h"] = unreal.register_slate_post_tick_callback(tick)
w("started")
