# -*- coding: utf-8 -*-
"""
PIE 自动测试技能分支（营地，有训练木桩）。编辑器里执行，不要先开 PIE：
  py "/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Scripts/SkillRogue/pie_test_skill_branches.py"
开 PIE → 用三选一把重击 / 跳斩 / 盾牌投掷升到 Lv5 并选分支 → 对木桩施放，比较伤害、范围、减速、眩晕、弹射数。
测完自动结束 PIE。结果写 Saved/SkillBranchPIE.txt
"""
import os, math, time, traceback, unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "SkillBranchPIE.txt")
HEAVY, LEAP, THROW = 100004, 100010, 200010
STOP_AFTER_HEAVY = False   # 调试用：只跑重击两条分支
log = []
st = {"t0": None, "h": None, "gen": None, "wake": 0.0}

def w(*a):
    log.append(" ".join(str(x) for x in a)); flush()
def flush():
    open(OUT, "w", encoding="utf-8").write("\n".join(log))

def finish():
    if st["h"] is not None:
        unreal.unregister_slate_post_tick_callback(st["h"]); st["h"] = None
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
    w("DONE")

def run():
    world = unreal.EditorLevelLibrary.get_game_world()
    hero = unreal.GameplayStatics.get_player_pawn(world, 0)
    sub = unreal.SkillProgressionSubsystem.get_for_actor(hero)
    dummies = sorted(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter),
                     key=lambda a: a.get_actor_location().distance(hero.get_actor_location()))
    w("hero", hero.get_name(), "dummies", [d.get_name() for d in dummies])
    if len(dummies) < 3:
        w("需要 3 个木桩"); return
    data = lambda a: a.get_component_by_class(unreal.CharacterDataComponent)
    buff = lambda a: a.get_component_by_class(unreal.BuffComponent)
    base = hero.get_actor_location()
    z = base.z

    far = [(-400, 450), (-400, -450)]   # 用不到的木桩放在英雄身后（别挪太远，掉出地面后碰撞会对不上）

    def grant(sid, lvl, branch):
        sub.reset_progression()
        sub.debug_set_skill(sid, lvl, branch)
        return sub.get_skill_level(sid), sub.get_skill_branch(sid), sub.get_skill_branch_level(sid)

    def grant_by_picks(sid, lvl, branch):
        sub.reset_progression()
        for _ in range(300):
            if sub.get_skill_level(sid) >= lvl: break
            if not sub.has_pending_pick(): sub.add_bonus_skill_points(1)
            ch = list(sub.get_pick_choices())
            pick = sid if sid in ch else ch[0]
            br = (branch if pick == sid else 1) if sub.is_branch_pick(pick) else 0
            sub.pick_skill(pick, br)
        sub.close_pick_screen()
        return sub.get_skill_level(sid), sub.get_skill_branch(sid), sub.get_skill_branch_level(sid)

    def reset_dummies(points, yaw=0.0):
        # points: 每个木桩相对 base 的 (x, y)；全部朝 yaw
        for d, (x, y) in zip(dummies, points):
            d.set_actor_location(unreal.Vector(base.x + x, base.y + y, d.get_actor_location().z), False, True)
            d.set_actor_rotation(unreal.Rotator(0, 0, yaw), True)
            data(d).set_current_hp(data(d).get_max_hp())

    def place_hero(x, y, yaw):
        hero.set_actor_location(unreal.Vector(base.x + x, base.y + y, z), False, True)
        hero.set_actor_rotation(unreal.Rotator(0, 0, yaw), True)
        hero.get_controller().set_control_rotation(unreal.Rotator(0, -10, yaw))

    def losses():
        return [data(d).get_max_hp() - data(d).get_current_hp() for d in dummies]

    def logic_state(tag):
        lg = hero.get_component_by_class(unreal.SkillComponent).get_editor_property("active_skill_logic")
        if not lg:
            w("   ", tag, "没有 ActiveSkillLogic"); return
        vals = {}
        for p in ["SkillLevel", "SkillBranch", "SkillBranchLevel", "DamagePercent", "ShockwavePercent", "bBackstabCrit",
                  "bBackstabInterrupt", "BackstabBonusPercent", "AreaRadiusPercent", "HitSlowSeconds", "StunSeconds", "HitCount"]:
            try: vals[p] = lg.get_editor_property(p)
            except Exception as ex: vals[p] = "?"
        w("   ", tag, lg.get_class().get_name(), vals)

    def cast(slot):
        hero.set_current_rage(3.0)
        data(hero).set_current_hp(data(hero).get_max_hp())
        data(hero).set_current_mp(data(hero).get_max_mp())
        ok = hero.use_skill_slot(slot, 1, None)
        logic_state("slot%d ok=%s" % (slot, ok))
        return ok

    # ---------- 重击 B：破绽重击 Lv2（背击必暴 + 打断 + 再 +30%）----------
    w("三选一路径：重击选到 Lv5 分支 B", grant_by_picks(HEAVY, 5, 2)); yield 1.0
    if os.environ.get("ONLY_SHOCKWAVE", "0") == "1":
        w("重击 A", grant(HEAVY, 5, 1), sub.equip_skill_to_slot(0, HEAVY))
        reset_dummies([(400, 0), (600, 60)] + far[:1], yaw=180)
        place_hero(250, 0, 0); yield 0.5
        w("  施放", cast(0))
        for k in range(14):
            yield 0.2
            hl = hero.get_actor_location(); fw = hero.get_actor_forward_vector()
            c = unreal.Vector(hl.x + fw.x * 300, hl.y + fw.y * 300, hl.z)
            near = unreal.SystemLibrary.sphere_overlap_actors(world, c, 300.0, [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY3], None, [hero])
            w("   t=%.1f" % (0.2 * (k + 1)), "掉血", losses(), "英雄", [round(hl.x - base.x), round(hl.y - base.y), round(hl.z - base.z)], "朝向", [round(fw.x, 2), round(fw.y, 2)],
              "木桩", [[round(d.get_actor_location().x - base.x), round(d.get_actor_location().y - base.y), round(d.get_actor_location().z - base.z)] for d in dummies[:2]],
              "球内", [a.get_name()[-10:] for a in near])
        return
    w("重击 B", grant(HEAVY, 5, 2), "装备", sub.equip_skill_to_slot(0, HEAVY))
    reset_dummies([(400, 0)] + far, yaw=0)          # 木桩朝 +X
    place_hero(250, 0, 0); yield 1.0                 # 英雄在木桩正后方，面朝 +X
    w("  背后施放", cast(0)); yield 3.0
    back = losses()[0]
    reset_dummies([(400, 0)] + far, yaw=180)         # 木桩转身面朝英雄
    place_hero(250, 0, 0); yield 0.5
    w("  正面施放", cast(0)); yield 3.0
    front = losses()[0]
    w("  背后伤害", back, "正面伤害", front, "倍数 %.2f（预期约 1.6×暴击×1.3）" % (back / max(1, front)))

    # ---------- 重击 A：震地余波 Lv2（前方其他敌人吃 80%）----------
    yield 1.5
    w("重击 A", grant(HEAVY, 5, 1))
    reset_dummies([(400, 0), (600, 60)] + far[:1], yaw=180)
    place_hero(250, 0, 0); yield 1.0
    w("  施放", cast(0))
    yield 3.0
    l = losses()
    w("  主目标", l[0], "后方木桩", l[1], "比例 %.2f（预期 0.80）" % (l[1] / max(1, l[0])))
    if STOP_AFTER_HEAVY:
        return

    # ---------- 跳斩 A：地震 Lv2（范围 +65%、减速）----------
    w("跳斩 A", grant(LEAP, 5, 1), "装备", sub.equip_skill_to_slot(1, LEAP))
    reset_dummies([(700, 0), (760, 270)] + far[:1], yaw=180)
    place_hero(0, 0, 0); yield 0.5
    w("  施放", cast(1)); yield 0.3
    for _ in range(12):
        yield 0.25
        if losses()[0] > 0: break
    l = losses()
    w("  伤害", l[:2], "减速后移速倍率", [round(buff(d).get_effective_move_speed_scale(), 2) for d in dummies[:2]], "英雄落点", hero.get_actor_location())
    yield 8.0  # 等冷却
    # 同样摆位不带分支对比范围
    w("跳斩 无分支 Lv3", grant(LEAP, 3, 0), sub.equip_skill_to_slot(1, LEAP))
    reset_dummies([(700, 0), (760, 270)] + far[:1], yaw=180)
    place_hero(0, 0, 0); yield 0.5
    w("  施放", cast(1)); yield 0.3
    for _ in range(12):
        yield 0.25
        if losses()[0] > 0: break
    w("  伤害", losses()[:2], "移速倍率", [round(buff(d).get_effective_move_speed_scale(), 2) for d in dummies[:2]])
    yield 2.0

    # ---------- 盾牌投掷 A：多段弹射 Lv2（共 5 下）----------
    w("盾牌投掷 A", grant(THROW, 5, 1), "装备", [sub.equip_skill_to_slot(s, THROW) for s in range(4)])
    tslot = [s for s in range(4) if sub.get_equipped_skill(s) == THROW][0]
    reset_dummies([(500, 0), (650, 250), (650, -250)], yaw=180)
    place_hero(0, 0, 0); yield 0.5
    hits = []
    w("  施放", cast(tslot))
    prev = losses()
    for _ in range(30):
        yield 0.2
        cur = losses()
        for i in range(3):
            if cur[i] > prev[i]: hits.append(i)
        prev = cur
    w("  命中顺序", hits, "共", len(hits), "下（预期 5）")

    # ---------- 盾牌投掷 B：重盾击晕 Lv2（首个目标晕 1.2 秒，6 秒内不重复）----------
    w("盾牌投掷 B", grant(THROW, 5, 2), [sub.equip_skill_to_slot(s, THROW) for s in range(4)])
    reset_dummies([(500, 0), (650, 250), (650, -250)], yaw=180)
    place_hero(0, 0, 0); yield 4.0
    w("  施放", cast(tslot))
    speeds = []
    for _ in range(15):
        yield 0.2
        speeds.append([round(buff(d).get_effective_action_speed(), 2) for d in dummies])
    w("  行为速度（0 = 眩晕中）", speeds)
    yield 0.5
    yield 1.0
    w("  再投一次（6 秒内，同一目标不应再晕）", cast(tslot))
    speeds = []
    for _ in range(10):
        yield 0.2
        speeds.append([round(buff(d).get_effective_action_speed(), 2) for d in dummies])
    w("  行为速度", speeds)

    place_hero(0, 0, 0)
    sub.reset_progression()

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
