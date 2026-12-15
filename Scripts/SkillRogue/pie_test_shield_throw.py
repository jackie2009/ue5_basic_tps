# -*- coding: utf-8 -*-
"""
PIE 自动测试：盾牌投掷削弱（12-14）。在营地（有训练木桩）执行，不要先开 PIE。
结果写 Saved/ShieldThrowPIE.txt，完成后结束 PIE。
测：单目标只撞 1 次；多目标弹射伤害递减且不重复；身后的怪不索敌；撞墙回收；
    盾飞在外时格挡几率为 0；体力消耗；“命中目标”装备被动一次出招只判一次（普攻每下各判一次）。
测试时临时把配置里“电击”被动改成 100% / 无冷却，结束时还原（不保存资产）。
"""
import os, time, traceback, unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "ShieldThrowPIE.txt")
THROW, NORMAL = 200010, 100003
SLOT = -1  # 投掷所属的技能槽，运行时找
log = []
st = {"t0": None, "h": None, "gen": None, "wake": 0.0, "restore": []}

def w(*a):
    log.append(" ".join(str(x) for x in a)); open(OUT, "w", encoding="utf-8").write("\n".join(log))

def finish():
    for fn in st["restore"]:
        try: fn()
        except Exception: w("restore failed:\n" + traceback.format_exc())
    st["restore"] = []
    if st["h"] is not None:
        unreal.unregister_slate_post_tick_callback(st["h"]); st["h"] = None
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
    w("DONE")

def count_objects(cls):
    return len([o for o in unreal.ObjectIterator(cls) if not o.get_name().startswith("Default__")])

def run():
    world = unreal.EditorLevelLibrary.get_game_world()
    hero = unreal.GameplayStatics.get_player_pawn(world, 0)
    pc = hero.get_controller()
    sub = unreal.SkillProgressionSubsystem.get_for_actor(hero)
    sc = hero.get_component_by_class(unreal.SkillComponent)
    gear = pc.get_component_by_class(unreal.EquipmentComponent)
    data = lambda a: a.get_component_by_class(unreal.CharacterDataComponent)
    dummies = sorted(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter),
                     key=lambda a: a.get_actor_location().distance(hero.get_actor_location()))
    w("木桩数量", len(dummies), "副手", gear.get_item(unreal.EquipSlot.SUB_HAND).get_editor_property("base_id"),
      "主手", gear.get_item(unreal.EquipSlot.MAIN_HAND).get_editor_property("base_id"))
    base = hero.get_actor_location(); z = base.z
    sub.reset_progression()
    sub.debug_set_learned(THROW, True)
    global SLOT
    for i in range(6):
        if sub.equip_skill_to_slot(i, THROW):
            SLOT = i; break
    w("投掷装到槽", SLOT)

    # 营地出生点附近有很多静态箱子（会被当成墙挡住盾牌），南边是墙和悬空。
    # 测试放在出生点西南的平地（地面 z=0，没有静态物体）：英雄站 (-900,-700) 朝 +Y；
    # points 是（前方距离, 右侧距离），朝 +Y 时右侧 = -X
    HX, HY = -900.0, -700.0
    def setup(points):
        # 用不到的木桩停在英雄身后（南边）y=-1600 的平地，离前方目标 14 米以上，超出 12 米弹射范围
        park = [(-600.0, -1600.0), (-400.0, -1600.0), (-800.0, -1600.0)]
        for i, d in enumerate(dummies):
            if i < len(points):
                f, r = points[i]
                x, y = HX - r, HY + f
            else:
                x, y = park[i % len(park)]
            d.set_actor_location(unreal.Vector(x, y, d.get_actor_location().z), False, True)
            data(d).set_current_hp(data(d).get_max_hp())
        hero.set_actor_location(unreal.Vector(HX, HY, z), False, True)
        hero.set_actor_rotation(unreal.Rotator(0, 0, 90), True)
        pc.set_control_rotation(unreal.Rotator(0, -10, 90))

    def lost(n=4):
        return [int(data(d).get_max_hp() - data(d).get_current_hp()) for d in dummies[:n]]

    def throw(tag, sample_block=False, trace=False):
        data(hero).set_current_mp(data(hero).get_max_mp())
        mp0 = data(hero).get_current_mp()
        ok = hero.use_skill_slot(SLOT, 1, None)
        w(tag, "施放", ok, "体力消耗", round(mp0 - data(hero).get_current_mp(), 1))
        blocks, timeline = [], []
        if trace:
            last = None
            for _ in range(120):
                yield 0.02
                for m in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MagicEffect):
                    if not m.get_class().get_name().startswith("MGEF_ShieldThrow"): continue
                    g = m.get_editor_property
                    ct = g("CurrentTarget")
                    row = (g("HitNum"), dummies.index(ct) if ct in dummies else ct, g("bReturning"), g("bFreeFlight"), len(g("HitSet")), tuple(lost(3)))
                    if row != last:
                        l = m.get_actor_location(); a = g("AimPoint")
                        w("     盾 HitNum/目标/回收/自由/已撞/掉血", row, "位置 (%d,%d,%d)" % (l.x, l.y, l.z), "落点 (%d,%d,%d)" % (a.x, a.y, a.z))
                        last = row
        for _ in range(16):
            yield 0.15
            blocks.append(round(hero.get_block_chance(), 0))
            timeline.append(lost(3))
        # 去掉重复的时间点，只保留掉血有变化的
        steps = [timeline[0]] + [timeline[i] for i in range(1, len(timeline)) if timeline[i] != timeline[i - 1]]
        w("   掉血变化", steps)
        if sample_block:
            w("   格挡几率（每 0.15 秒，盾飞在外应为 0）", blocks)
        yield 5.2  # 冷却 5 秒

    # 1. 单个目标在前方 5 米，其他木桩都在身后很远：只撞 1 下
    setup([(550, 0)]); yield 1.0
    yield from throw("1 单目标", sample_block=True)

    # 2. 三个木桩：默认撞 2 下，第 2 下 70%
    setup([(550, 0), (700, 220), (700, -220)]); yield 1.0
    yield from throw("2 三目标 默认 2 下")

    # 3. 多段弹射 2 级（共 5 下）：三个木桩各 1 下 100/70/40，不重复
    sub.debug_set_rune("ThrowBounce", 2)
    setup([(550, 0), (700, 220), (700, -220)]); yield 1.0
    yield from throw("3 三目标 多段弹射2")
    sub.debug_set_rune("ThrowBounce", 0)

    # 4. 木桩在身后 5 米：不索敌，直飞前方后回收
    setup([(-500, 0)]); yield 1.0
    yield from throw("4 只有身后目标")

    # 5. 墙（开 PIE 前放在编辑器世界）：英雄在墙南 2.5 米朝 +Y，木桩在墙北 2.5 米
    walls = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.StaticMeshActor) if a.get_actor_label().startswith("ShieldThrowTestWall")]
    if walls:
        wl = walls[0].get_actor_location()
        for i, d in enumerate(dummies):
            p = unreal.Vector(wl.x, wl.y + 250, d.get_actor_location().z) if i == 0 else unreal.Vector(-600.0 if i == 1 else -400.0, -1600.0, d.get_actor_location().z)
            d.set_actor_location(p, False, True); data(d).set_current_hp(data(d).get_max_hp())
        hero.set_actor_location(unreal.Vector(wl.x, wl.y - 250, z), False, True)
        hero.set_actor_rotation(unreal.Rotator(0, 0, 90), True)
        pc.set_control_rotation(unreal.Rotator(0, -10, 90))
        yield 0.8
        w("   墙", wl, "英雄", hero.get_actor_location(), "木桩", dummies[0].get_actor_location())
        yield from throw("5 中间有墙（木桩不应掉血）")
    else:
        w("   没找到测试墙，跳过")

    # 6. “命中目标”被动一次出招只判一次：电击临时 100% / 无冷却，挂到主手
    da = sub.get_config()
    arr = list(da.get_editor_property("equipment_passives"))
    idx = [i for i, e in enumerate(arr) if str(e.get_editor_property("id")) == "Spark"][0]
    old_chance, old_cd = arr[idx].get_editor_property("chance"), arr[idx].get_editor_property("cooldown")
    e = arr[idx]; e.set_editor_property("chance", 100.0); e.set_editor_property("cooldown", 0.0); arr[idx] = e
    da.set_editor_property("equipment_passives", arr)
    def restore_cfg():
        a2 = list(da.get_editor_property("equipment_passives")); e2 = a2[idx]
        e2.set_editor_property("chance", old_chance); e2.set_editor_property("cooldown", old_cd); a2[idx] = e2
        da.set_editor_property("equipment_passives", a2)
    st["restore"].append(restore_cfg)
    main = gear.get_item(unreal.EquipSlot.MAIN_HAND)
    orig_ids = list(main.get_editor_property("passive_i_ds"))
    main.set_editor_property("passive_i_ds", [unreal.Name("Spark")])
    w("   主手挂电击", gear.equip(main, unreal.EquipSlot.MAIN_HAND))
    spark_cls = arr[idx].get_editor_property("skill_class")

    sub.debug_set_rune("ThrowBounce", 2)
    setup([(550, 0), (700, 220), (700, -220)]); yield 1.0
    unreal.SystemLibrary.collect_garbage(); yield 0.3
    n0 = count_objects(spark_cls)
    data(hero).set_current_mp(data(hero).get_max_mp())
    w("6 三目标 多段弹射2 + 电击100% 施放", hero.use_skill_slot(SLOT, 1, None))
    yield 1.6
    w("   电击触发次数（应为 1）", count_objects(spark_cls) - n0, "掉血", lost(3))
    yield 4.0
    sub.debug_set_rune("ThrowBounce", 0)

    # 普攻两下：每一下各判一次 → 2
    setup([(130, 0)]); yield 1.0
    unreal.SystemLibrary.collect_garbage(); yield 0.3
    n0 = count_objects(spark_cls)
    for k in range(2):
        r = sc.use_skill(NORMAL, 1, 0, dummies[0])
        w("   普攻", k + 1, r)
        yield 1.0
    w("   普攻两下后电击触发次数（应为 2）", count_objects(spark_cls) - n0, "木桩掉血", lost(1))

    main.set_editor_property("passive_i_ds", orig_ids)
    gear.equip(main, unreal.EquipSlot.MAIN_HAND)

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

# 开 PIE 前在编辑器世界放一堵测试墙（静态、BlockAll）。测试后用 reset_camp_after_test 不保存重载地图。
_eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for _old in _eas.get_all_level_actors():
    if _old.get_actor_label().startswith("ShieldThrowTestWall"):
        _eas.destroy_actor(_old)
# 营地 Lvl_Camp01 英雄出生在约 (-760, 480, 92)；墙放在出生点北边 25 米外的空地，不挡前 4 项测试
if True:
    _wall = _eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(-760, 480 - 1500, 150), unreal.Rotator(0, 0, 0))
    _wall.set_actor_label("ShieldThrowTestWall")
    _wall.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
    _wall.set_actor_scale3d(unreal.Vector(4.0, 0.2, 4.0))
    w("测试墙", _wall.get_actor_location())
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
st["h"] = unreal.register_slate_post_tick_callback(tick)
w("started")
