# -*- coding: utf-8 -*-
"""
第一章掉落离线模拟：按 LootGeneratorSubsystem 的规则（池子权重、空掉、子池、固定道具不重复、Boss 首杀保底）
模拟“完整打一遍第一章”很多次，检查 T1 / T2 每件底材都能拿到、各关档次比例和 07 文档一致。

用法：python3 sim_chapter1_loot.py [次数=20000]
"""
import json, os, random, sys, collections

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.normpath(os.path.join(HERE, "..", "..", "Plugins", "ItemSystem", "Content", "Data"))
sys.path.insert(0, HERE)
import gen_chapter1_loot as G  # noqa: E402

rules = json.load(open(os.path.join(DATA, "LootRules.json"), encoding="utf-8"))
profs = json.load(open(os.path.join(DATA, "MonsterLootProfiles.json"), encoding="utf-8"))
POOLS, PROFILES, DROPMAP = rules["Pools"], profs["Profiles"], profs["DropIdMap"]
NAME = {r[0]: r[1] for r in G.ITEMS}
TIER = {r[0]: r[0] // 1000 % 10 for r in G.ITEMS}

# 每关怪物（09 文档第 5、7 节；小怪数量取自布局 JSON）
LAY = os.path.normpath(os.path.join(HERE, "..", "Map01"))
STAGE_KILLS = {}
for s in (1, 2, 3):
    lay = json.load(open(os.path.join(LAY, "Map01_Stage%02d_Layout.json" % s), encoding="utf-8"))
    minions = sum(1 for m in lay["monsters"] if not m["boss"])
    STAGE_KILLS[s] = [("%d" % (1100 + s * 10), minions), ("%d" % (1100 + s * 10 + 9), 1)]


def roll_pool(pid, used, allow_dup, out, rng, depth=0):
    pool = POOLS[pid]
    ents = [e for e in pool["Entries"]
            if not (e["Type"] == "FixedItem" and not allow_dup and e["ItemID"] in used)]
    tot = pool.get("NoDropWeight", 0) + sum(e["Weight"] for e in ents)
    if tot <= 0:
        return
    r = rng.uniform(0, tot)
    if r < pool.get("NoDropWeight", 0):
        return
    r -= pool.get("NoDropWeight", 0)
    for e in ents:
        if r < e["Weight"]:
            break
        r -= e["Weight"]
    if e["Type"] == "SubPool":
        roll_pool(e["SubPoolId"], used, allow_dup, out, rng, depth + 1)
    elif e["Type"] == "FixedItem":
        used.add(e["ItemID"]); out.append(e["ItemID"])


def kill(profile_id, first, rng):
    p = PROFILES[profile_id]
    out, used = [], set()
    for g in p.get("GuaranteedDrops", []):
        if g.get("bFirstKillOnly") and not first:
            continue
        out += [g["ItemID"]] * g.get("Count", 1); used.add(g["ItemID"])
    for rg in p["RollGroups"]:
        for _ in range(rng.randint(rg["RollCountMin"], rg["RollCountMax"])):
            roll_pool(rg["PoolId"], used, rg.get("bAllowDuplicate", True), out, rng)
    return out


def run(n, seed=1):
    rng = random.Random(seed)
    per_stage = {s: collections.Counter() for s in STAGE_KILLS}
    seen = collections.Counter()           # 一遍里至少拿到一次
    ring_first = 0
    for _ in range(n):
        got = set()
        for s, kills in STAGE_KILLS.items():
            for drop_id, cnt in kills:
                for _k in range(cnt):
                    items = kill(DROPMAP[drop_id], True, rng)   # 第一遍：每个 Boss 都是首杀
                    per_stage[s].update(items)
                    got.update(items)
                    if drop_id == "1139" and 12050 in items:
                        ring_first += 1
        seen.update(got)
    return per_stage, seen, ring_first


if __name__ == "__main__":
    N = int(sys.argv[1]) if len(sys.argv) > 1 else 20000
    per_stage, seen, ring_first = run(N)
    # 1. 配置完整性：每件第一章底材至少出现在一个池子里
    ch1_pools = {k: v for k, v in POOLS.items() if k.startswith("Pool_Ch1_")}
    reachable = {e["ItemID"] for v in ch1_pools.values() for e in v["Entries"] if e["Type"] == "FixedItem"}
    reachable |= {g["ItemID"] for k in ("Boss_ValleyF",) for g in PROFILES[k].get("GuaranteedDrops", [])}
    miss = sorted(set(NAME) - reachable)
    print("配置完整性：17 件底材 %s" % ("全部在第一章掉落池里" if not miss else "缺少 %s" % miss))
    # 2. 各关档次比例（07 第 5.1 节）
    for s in (1, 2, 3):
        c = per_stage[s]; tot = sum(c.values())
        t1 = sum(v for k, v in c.items() if TIER[k] == 1); ring = c[12050]
        print("第 1-%d 关：平均 %.1f 件装备 / 遍，T1 %.0f%%  T2 %.0f%%  （戒指 %.1f%%）"
              % (s, tot / N, t1 * 100 / tot, (tot - t1) * 100 / tot, ring * 100 / tot))
    # 3. 每件底材：打一遍第一章平均掉几件、至少拿到一件的概率
    print("\n%-6s %-6s %-4s %8s %8s %8s %10s" % ("ID", "名字", "档", "1-1", "1-2", "1-3", "一遍拿到"))
    for i in sorted(NAME, key=lambda x: (TIER[x], x)):
        print("%-6d %-6s T%d   %8.2f %8.2f %8.2f %9.0f%%" % (i, NAME[i], TIER[i], per_stage[1][i] / N, per_stage[2][i] / N,
                                                    per_stage[3][i] / N, seen[i] * 100 / N))
    print("\n白骨君王首杀掉戒指：%.1f%%" % (ring_first * 100 / N))
