# -*- coding: utf-8 -*-
"""
PIE 自动测试战纹（营地，有训练木桩）。编辑器里执行，不要先开 PIE。
结果写 Saved/WarRunePIE.txt；最后弹出战纹三选一并停住（PIE 不自动结束，方便截图）。
"""
import os, time, traceback, unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "WarRunePIE.txt")
HEAVY, CHARGE, LEAP, THROW = 100004, 100001, 100010, 200010
log = []
st = {"t0": None, "h": None, "gen": None, "wake": 0.0}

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
    sc = hero.get_component_by_class(unreal.SkillComponent)
    data = lambda a: a.get_component_by_class(unreal.CharacterDataComponent)
    buff = lambda a: a.get_component_by_class(unreal.BuffComponent)

    def logic(tag, props):
        lg = sc.get_editor_property("active_skill_logic")
        vals = {}
        for p in props:
            try: vals[p] = lg.get_editor_property(p)
            except Exception: vals[p] = "?"
        modifiers = []
        if lg:
            for effect in lg.get_editor_property("modifiers"):
                cls = effect.get_class()
                bp, found = unreal.BlueprintEditorLibrary.get_blueprint_for_class(cls)
                keys = unreal.BlueprintEditorLibrary.list_member_variable_names(bp, False) if found else []
                modifiers.append((cls.get_name(), {key: effect.get_editor_property(key) for key in keys}))
        w("   ", tag, lg.get_class().get_name() if lg else None, vals, "效果", modifiers)

    sub.reset_progression()
    sub.debug_set_learned(LEAP, True)
    sub.debug_set_learned(THROW, True)
    sub.equip_skill_to_slot(1, LEAP)

    # 1. 经验：战纹进度与技能点各算各的
    w("加经验 199", sub.add_skill_exp(199), "战纹次数", sub.get_rune_picks_earned(), "有三选一", sub.has_pending_pick())
    w("再 +1", sub.add_skill_exp(1), "战纹次数", sub.get_rune_picks_earned(), "有三选一", sub.has_pending_pick())
    yield 2.0
    w("等球后三选一打开", sub.is_pick_screen_open())
    sub.close_pick_screen()
    sub.reset_progression()
    sub.debug_set_learned(LEAP, True); sub.debug_set_learned(THROW, True); sub.equip_skill_to_slot(1, LEAP)
    yield 0.5

    # 2. 专属战纹加到技能实例上（没拿 / 第 1 级 / 强化）
    def cast(slot, tag, props):
        hero.set_current_rage(3.0)
        data(hero).set_current_mp(data(hero).get_max_mp())
        ok = hero.use_skill_slot(slot, 1, None)
        logic(tag + " ok=%s" % ok, props)
    cast(0, "重击 无战纹", ["AftershockPercent"]); yield 3.2
    sub.debug_set_rune("HeavyShockwave", 1); cast(0, "重击 震地余波1", ["AftershockPercent"]); yield 3.2
    sub.debug_set_rune("HeavyShockwave", 2); sub.debug_set_rune("HeavyOpening", 2)
    cast(0, "重击 震地2+破招2", ["AftershockPercent"]); yield 3.2
    sub.debug_set_rune("LeapCrush", 1)
    cast(1, "跳斩 破军1（重击战纹不应生效）", ["AreaRadiusPercent", "QuakeSlowDuration", "QuakeSlowPercent"]); yield 2.0

    # 3. 通用战纹：追猎（Q 槽命中后加速）、乘隙、怒涌 变量
    sub.debug_set_rune("Chase", 2); sub.debug_set_rune("Opening", 1); sub.debug_set_rune("RageSurge", 1)
    yield 8.0  # 等跳斩冷却
    dummies = sorted(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter),
                     key=lambda a: a.get_actor_location().distance(hero.get_actor_location()))
    if dummies:
        d = dummies[0]
        hl = hero.get_actor_location()
        d.set_actor_location(unreal.Vector(hl.x + 500, hl.y, d.get_actor_location().z), False, True)
        hero.set_actor_rotation(unreal.Rotator(0, 0, 0), True)
        hero.get_controller().set_control_rotation(unreal.Rotator(0, -15, 0))
        yield 0.5
        w("Q 跳斩前 移速倍率", round(buff(hero).get_effective_move_speed_scale(), 2))
        cast(1, "跳斩 追猎2", [])
        sp = []
        for _ in range(10):
            yield 0.4
            sp.append(round(buff(hero).get_effective_move_speed_scale(), 2))
        w("   移速倍率（每 0.4 秒，命中后约 1.35 持续 2 秒）", sp, "木桩掉血", data(d).get_max_hp() - data(d).get_current_hp())
    cast(0, "重击（怒涌/乘隙）", []); yield 3.2
    w("技能页战纹说明 跳斩:", sub.describe_skill_runes(LEAP) if hasattr(sub, "describe_skill_runes") else "(C++ only)")

    # 4. 回营地清空战纹（模拟）：reset_progression 会清；这里只看等级
    w("战纹等级", {r: sub.get_rune_level(r) for r in ["HeavyShockwave", "HeavyOpening", "Chase", "Opening", "RageSurge", "LeapQuake", "LeapCrush"]})

    # 5. 弹一次三选一停住截图
    sub.debug_add_rune_picks(2)
    yield 2.5
    w("三选一打开", sub.is_pick_screen_open(), "剩余", sub.has_pending_pick())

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
