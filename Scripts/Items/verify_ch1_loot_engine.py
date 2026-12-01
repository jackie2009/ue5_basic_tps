# -*- coding: utf-8 -*-
"""用引擎里的掉落子系统验证第一章掉落（要先开 PIE，再 Shift+F1）：py "<本文件>"，结果写 Saved/Ch1LootEngine.txt
检查：dropID → Profile、各 Profile 模拟掉落、17 件覆盖、章节 Boss 首杀戒指、武器单元素。"""
import os, unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "Ch1LootEngine.txt")
CH1 = [11071, 11072, 11073, 12071, 12074, 12076, 11110, 12110, 11020, 12020,
       11010, 12010, 11030, 11120, 11040, 12040, 12050]
lines = []
def log(s): lines.append(str(s))

try:
    world = unreal.EditorLevelLibrary.get_game_world()
    if world is None:
        raise RuntimeError("需要先开 PIE（掉落子系统是 GameInstance 子系统）")
    gen = None
    libs = [n for n in dir(unreal) if "ubsystem" in n and "ibrary" in n]
    log("libs: %s" % libs)
    for n in libs:
        lib = getattr(unreal, n)
        if hasattr(lib, "get_game_instance_subsystem"):
            gen = lib.get_game_instance_subsystem(world, unreal.LootGeneratorSubsystem)
            break
    if gen is None:
        gi = unreal.GameplayStatics.get_game_instance(world)
        log("gi: %s %s" % (gi, [m for m in dir(gi) if "subsystem" in m]))
        if hasattr(gi, "get_subsystem"):
            gen = gi.get_subsystem(unreal.LootGeneratorSubsystem)
        for i in range(8):
            if gen: break
            path = "%s.LootGeneratorSubsystem_%d" % (gi.get_path_name(), i)
            gen = unreal.find_object(None, path)
            log("find %s → %s" % (path, gen))
    log("subsystem: %s" % gen)
    log("reload: %s" % gen.reload_all_loot_configs())

    tiers = {}
    for name in ("NORMAL", "ELITE", "CHAMPION", "BOSS"):
        if hasattr(unreal.MonsterLootTier, name): tiers[name] = getattr(unreal.MonsterLootTier, name)
    for did in (1110, 1120, 1130, 1119, 1129, 1139):
        log("dropID %d → %s" % (did, gen.resolve_profile_id("None", did, tiers.get("NORMAL"))))

    seen = set()
    for prof, lvl, kills in (("Mob_Valley1", 7, 20000), ("Mob_Valley2", 12, 20000), ("Mob_Valley3", 17, 20000),
                             ("Boss_ValleyD", 9, 2000), ("Boss_ValleyE", 14, 2000), ("Boss_ValleyF", 19, 2000)):
        ctx = unreal.LootContext()
        ctx.monster_level = lvl
        ctx.base_gold = 10
        rep = gen.simulate_profile(prof, kills, ctx, 12345)
        counts = dict(rep.item_counts)
        ch1 = {k: v for k, v in counts.items() if k in CH1}
        other = {k: v for k, v in counts.items() if k not in CH1}
        seen |= set(ch1)
        log("%s kills=%d 装备=%d (每只 %.3f) 金币=%d 第一章件=%s 非第一章=%s" % (
            prof, kills, rep.total_items, rep.total_items / float(kills), rep.total_gold,
            sorted(ch1.items()), sorted(other.items())))
    log("17 件覆盖: %d/17 缺: %s" % (len(seen & set(CH1)), sorted(set(CH1) - seen)))

    # 首杀戒指 + 武器单元素
    ctx = unreal.LootContext(); ctx.monster_level = 19; ctx.is_first_kill = True
    res = gen.roll_loot("Boss_ValleyF", ctx)
    if isinstance(res, tuple): res = res[-1]
    log("BossF 首杀: %s" % [(r.item.base_id, r.from_guaranteed) for r in res if not r.is_gold])
    ctx.is_first_kill = False
    ring = 0
    for i in range(200):
        r2 = gen.roll_loot("Boss_ValleyF", ctx)
        res2 = r2[-1] if isinstance(r2, tuple) else r2
        ring += sum(1 for r in res2 if (not r.is_gold) and r.item.base_id == 12050 and r.from_guaranteed)
    log("BossF 非首杀 200 次保底戒指次数: %d" % ring)

    multi = 0; weap = 0
    for i in range(3000):
        r2 = gen.roll_loot("Mob_Valley3", ctx)
        res2 = r2[-1] if isinstance(r2, tuple) else r2
        for r in res2:
            if r.is_gold: continue
            b = r.item.base_id
            if 10000 <= b < 20000 and (b // 10) % 100 == 7:
                    weap += 1
                    da = dict(r.item.dynamic_attributes)
                    el = [a for a in (14, 15, 16) if any(k % 1000 == a and v for k, v in da.items())]
                    if len(el) > 1: multi += 1
    log("武器 %d 把，双元素 %d 把" % (weap, multi))
    log("OK")
except Exception as e:
    import traceback
    log("ERROR " + traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(lines))
