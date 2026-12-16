# -*- coding: utf-8 -*-
"""
PIE 自动测试：编辑器英雄存档。连开两次 PIE：
  第 1 次：改等级 / 经验 / 金币 / 背包 / 技能栏符文 / 血瓶，Save.Now 后结束；
  第 2 次：检查这些是否读回来了。
测完删除存档（不留测试数据）。结果写 Saved/HeroSavePIE.txt。在营地 Lvl_Camp01 执行，不要先开 PIE。
"""
import os, time, traceback, unreal

OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "HeroSavePIE.txt")
SLOT = "EditorHero"
log = []
st = {"phase": 1, "t0": None, "h": None, "gen": None, "wake": 0.0, "expect": {}, "ended_at": None}

def w(*a):
    log.append(" ".join(str(x) for x in a)); open(OUT, "w", encoding="utf-8").write("\n".join(log))

def les():
    return unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)

def ctx():
    world = unreal.EditorLevelLibrary.get_game_world()
    hero = unreal.GameplayStatics.get_player_pawn(world, 0)
    pc = hero.get_controller()
    lvl = unreal.CharacterLevelSubsystem.get_for_actor(hero)
    sk = unreal.SkillProgressionSubsystem.get_for_actor(hero)
    bag = pc.get_component_by_class(unreal.InventoryGridComponent)
    eq = pc.get_component_by_class(unreal.EquipmentComponent)
    return world, hero, pc, lvl, sk, bag, eq

def snapshot():
    world, hero, pc, lvl, sk, bag, eq = ctx()
    slots = list(sk.get_equipped_skill_slots())
    runes = {s: str(sk.get_selected_skill_rune(s)) for s in slots if s > 0}
    return {
        "level": lvl.get_current_level(), "exp": lvl.get_current_level_exp(),
        "gold": bag.get_editor_property("gold") if bag else None,
        "bag": len(bag.get_entries()) if bag else None,
        "mainhand": eq.get_item(unreal.EquipSlot.MAIN_HAND).get_editor_property("base_id") if eq else None,
        "subhand": eq.get_item(unreal.EquipSlot.SUB_HAND).get_editor_property("base_id") if eq else None,
        "slots": slots, "runes": runes, "potions": hero.get_editor_property("potion_charges"),
        "maxhp": hero.get_component_by_class(unreal.CharacterDataComponent).get_max_hp(),
    }

def phase1():
    world, hero, pc, lvl, sk, bag, eq = ctx()
    w("第 1 次 开始（应是新角色）", snapshot())
    lvl.set_level(7)
    lvl.add_exp(1234)
    yield 0.5
    # 给一个已解锁技能选第一个可用符文
    picked = None
    for s in sk.get_equipped_skill_slots():
        if s <= 0: continue
        for rs in sk.build_skill_rune_states(s):
            rid = rs.get_editor_property("rune_id")
            if str(rid) != "None" and rs.get_editor_property("is_unlocked"):
                picked = (s, rid); break
        if picked: break
    if picked:
        w("选符文", picked, sk.select_skill_rune(picked[0], picked[1]))
    if bag:
        bag.add_gold(777)
    if bag and eq:
        # 把盾牌卸到背包里：同时测装备栏和背包
        res = eq.unequip(unreal.EquipSlot.SUB_HAND)
        shield = res if isinstance(res, unreal.ItemInstance) else (res[1] if isinstance(res, tuple) else None)
        w("卸下盾牌", shield.get_editor_property("base_id") if shield else None)
        if shield:
            w("放进背包", bag.add_item(shield))
    hero.set_potion_charges(1)
    yield 0.5
    st["expect"] = snapshot()
    w("第 1 次 改完", st["expect"])
    unreal.SystemLibrary.execute_console_command(world, "Save.Now")
    yield 0.5
    w("存档文件存在", unreal.GameplayStatics.does_save_game_exist(SLOT, 0))

def phase2():
    yield 1.0
    got = snapshot()
    w("第 2 次 读回", got)
    exp = st["expect"]
    for k in ["level", "exp", "gold", "bag", "mainhand", "subhand", "slots", "runes", "potions", "maxhp"]:
        w("   ", k, "OK" if got.get(k) == exp.get(k) else "不一致", exp.get(k), "->", got.get(k))

def tick(dt):
    try:
        now = time.time()
        if st["t0"] is None: st["t0"] = now
        world = unreal.EditorLevelLibrary.get_game_world()
        if st["phase"] in (1, 3):
            if world is None:
                if now - st["t0"] > 40: w("PIE 没有启动"); stop()
                return
            if unreal.GameplayStatics.get_player_pawn(world, 0) is None or now - st["t0"] < 5.0:
                return
            if st["gen"] is None:
                st["gen"] = phase1() if st["phase"] == 1 else phase2()
            if now < st["wake"]:
                return
            try:
                st["wake"] = now + next(st["gen"])
            except StopIteration:
                les().editor_request_end_play()
                st["gen"] = None
                st["phase"] += 1
                st["ended_at"] = now
        elif st["phase"] == 2:
            # 等第 1 次 PIE 完全结束再开第 2 次
            if world is None and now - st["ended_at"] > 3.0:
                st["phase"] = 3; st["t0"] = now
                les().editor_request_begin_play()
        elif st["phase"] == 4:
            if world is None and now - st["ended_at"] > 3.0:
                unreal.GameplayStatics.delete_game_in_slot(SLOT, 0)
                w("已删除测试存档", not unreal.GameplayStatics.does_save_game_exist(SLOT, 0))
                stop()
    except Exception:
        w("FATAL:\n" + traceback.format_exc()); stop()

def stop():
    if st["h"] is not None:
        unreal.unregister_slate_post_tick_callback(st["h"]); st["h"] = None
    if unreal.EditorLevelLibrary.get_game_world() is not None:
        les().editor_request_end_play()
    w("DONE")

unreal.GameplayStatics.delete_game_in_slot(SLOT, 0)
les().editor_request_begin_play()
st["h"] = unreal.register_slate_post_tick_callback(tick)
w("started")
