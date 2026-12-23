# -*- coding: utf-8 -*-
"""
第一章（骷髅山谷）T1 / T2 底材与掉落配置生成器 —— 离线执行，直接改写 ItemSystem 的 4 份文本配置。

依据：
  游戏设计/07_普通难度装备底材与掉落分布.md   第 2～5 节（底材清单、各关档次权重、大类权重、首饰解锁、Boss 保底）
  游戏设计/08_装备属性与词缀规则.md           第 2、4 节（首饰最低魔法、部位词缀定位）
  游戏设计/09_章节地图与关卡怪物配置规则.md   第 3、6 节（怪物 dropID、Boss 掉落方案）

用法：python3 gen_chapter1_loot.py        （可重复执行，结果一样）
改完在 PIE 控制台输入 Loot.Reload 热重载。
"""
import csv, io, json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.normpath(os.path.join(HERE, "..", "..", "Content", "ItemSystem", "Data"))
if len(sys.argv) > 1:
    DATA = sys.argv[1]

# ============================================================================ 底材
# ID 规则：1 + 档次(1 位) + 部位 EquipType(2 位) + 变体(1 位)
#   武器变体：1 剑/刀  2 斧  3 棍棒  4 钉头锤  5 战锤  6 权杖；其它部位变体为 0
# 例：11071 = T1 剑「短剑」，12076 = T2 权杖，12050 = T2 戒指「铜戒指」
SHARP, BLUNT = 2, 1
T1_LV, T2_LV = 5, 11            # 底材等级：决定词缀 9 档插值的位置（第 1 章怪物 7～19 级）
SHARP_CRIT = "7:5"              # 04 文档：锐器底材自带暴击率 +5%
BLUNT_PEN = "44:60"             # 钝器底材自带破甲 60%（对方护甲、格挡减伤只按 40% 生效）
AXE_PEN = "44:35"               # 斧底材自带破甲 35%

# (ID, 名字, EquipType, 等级, 防御, 伤害下限, 伤害上限, 格挡, 物理子类型, 格宽, 格高, 图标, Avatar, 最低品质, 额外属性, 双手)
# 武器/盾图标按各自 3D 轮廓单独绘制，宽高比和格子数一致
ITEMS = [
    # ---------- T1（第一章前档）
    (11071, "短剑",   7, T1_LV, 0, 4, 9,  0, SHARP, 1, 2, "Icons/201.png",  "BP_Sword_01",  0, SHARP_CRIT, 0),
    (11072, "手斧",   7, T1_LV, 0, 5, 9,  0, SHARP, 2, 3, "Icons/2010.png", "BP_Axe",       0, SHARP_CRIT + ";" + AXE_PEN, 0),
    (11073, "木棒",   7, T1_LV, 0, 3, 9,  0, BLUNT, 1, 3, "Icons/206.png",  "BP_Hammer_01", 0, BLUNT_PEN, 0),
    (11110, "小圆盾", 11, T1_LV, 2, 0, 0, 12, 0, 2, 2, "Icons/801.png",  "BP_Shield_01", 0, "", 0),
    (11020, "粗布甲", 2, T1_LV, 3, 0, 0, 0, 0, 2, 3, "Icons/301.png",  "",             0, "", 0),
    (11010, "布帽",   1, T1_LV, 2, 0, 0, 0, 0, 2, 2, "Icons/401.png",  "",             0, "", 0),
    (11030, "皮手套", 3, T1_LV, 1, 0, 0, 0, 0, 2, 2, "Icons/508.png",  "",             0, "", 0),
    (11120, "布腰带", 12, T1_LV, 1, 0, 0, 0, 0, 2, 1, "Icons/50503.png","",            0, "", 0),
    (11040, "皮靴",   4, T1_LV, 2, 0, 0, 0, 0, 2, 2, "Icons/901.png",  "",             0, "", 0),
    # ---------- T2（第一章后档；双手武器跳过 T1 直接进入 T2）
    (12071, "弯刀",     7, T2_LV, 0, 7,  16, 0, SHARP, 1, 2, "Icons/203.png",  "BP_Sword_02",     0, SHARP_CRIT, 0),
    (12072, "双手战斧", 7, T2_LV, 0, 11, 19, 0, SHARP, 2, 4, "Icons/2011.png", "BP_2H_Axe_01",    0, SHARP_CRIT + ";" + AXE_PEN, 1),
    (12074, "钉头锤",   7, T2_LV, 0, 10, 14, 0, BLUNT, 1, 3, "Icons/207.png",  "BP_Hammer_02",    0, BLUNT_PEN, 0),
    (12075, "双手战锤", 7, T2_LV, 0, 12, 18, 0, BLUNT, 2, 4, "Icons/205.png",  "BP_2H_Hammer_01", 0, BLUNT_PEN, 1),
    (12076, "翼棱锤",   7, T2_LV, 0, 6,  18, 0, BLUNT, 1, 3, "Icons/209.png",  "BP_Hammer_03",    0, BLUNT_PEN, 0),
    (12077, "双手大剑", 7, T2_LV, 0, 9,  21, 0, SHARP, 2, 4, "Icons/2012.png", "BP_2H_Sword_01",  0, SHARP_CRIT, 1),
    (12110, "轻木盾",   11, T2_LV, 4, 0, 0, 16, 0, 2, 2, "Icons/802.png",  "BP_Shield_02",    0, "", 0),
    (12020, "皮甲",     2, T2_LV, 6, 0, 0, 0, 0, 2, 3, "Icons/302.png",  "",                0, "", 0),
    (12010, "皮帽",     1, T2_LV, 4, 0, 0, 0, 0, 2, 2, "Icons/402.png",  "",                0, "", 0),
    (12040, "重皮靴",   4, T2_LV, 3, 0, 0, 0, 0, 2, 2, "Icons/902.png",  "",                0, "", 0),
    (12050, "铜戒指",   5, T2_LV, 0, 0, 0, 0, 0, 1, 1, "Icons/782.png",  "",                1, "", 0),   # 08：首饰最低魔法（白→蓝，不重抽）
]
CH1_IDS = {r[0] for r in ITEMS}

# ============================================================================ 07 第 5 节
# 战斗类别 / 部位 → {档次: [底材]}
WEAPON = {"剑": {1: [11071], 2: [12071, 12077]}, "斧": {1: [11072], 2: [12072]}, "钝器": {1: [11073], 2: [12074, 12075, 12076]}}
SHIELD = {"盾": {1: [11110], 2: [12110]}}
ARMOR = {"身体": {1: [11020], 2: [12020]}, "头盔": {1: [11010], 2: [12010]}, "手套": {1: [11030]},
         "腰带": {1: [11120]}, "鞋子": {1: [11040], 2: [12040]}}
JEWEL = {"戒指": {2: [12050]}}
CATS = {"Weapon": WEAPON, "Shield": SHIELD, "Armor": ARMOR, "Jewelry": JEWEL}

STAGES = {   # 小关：大类权重（5.2）、档次权重（5.1）
    1: dict(cat={"Weapon": 35, "Shield": 10, "Armor": 55, "Jewelry": 0}, tier={1: 100}),
    2: dict(cat={"Weapon": 34, "Shield": 10, "Armor": 51, "Jewelry": 5}, tier={1: 70, 2: 30}),
    3: dict(cat={"Weapon": 34, "Shield": 10, "Armor": 51, "Jewelry": 5}, tier={1: 30, 2: 70}),
}


def resolve_tier(tiers, t):
    """空档回退：取 ≤ t 的最近一档；没有更低的（首饰）就取已解锁的最低一档。"""
    lower = [x for x in tiers if x <= t]
    return max(lower) if lower else min(tiers)


def group_weights(groups, tier_w):
    """一个大类内：先等权抽战斗类别 / 部位，再按档次权重抽底材（同档多件平分）。返回 {ID: 权重}，总和 100。"""
    out = {}
    tw = sum(tier_w.values())
    for g in groups.values():
        for t, w in tier_w.items():
            ids = g[resolve_tier(g, t)]
            for i in ids:
                out[i] = out.get(i, 0) + 100.0 / len(groups) * w / tw / len(ids)
    return out


def fixed_pool(weights):
    return {"NoDropWeight": 0, "Entries": [
        {"Type": "FixedItem", "Weight": round(w, 3), "ItemID": i, "ForcedQuality": -1} for i, w in sorted(weights.items())]}


def build_pools():
    pools = {}
    for s, S in STAGES.items():
        equip = []
        for cat, w in S["cat"].items():
            if w <= 0:
                continue
            pid = "Pool_Ch1_S%d_%s" % (s, cat)
            pools[pid] = fixed_pool(group_weights(CATS[cat], S["tier"]))
            equip.append({"Type": "SubPool", "Weight": w, "SubPoolId": pid})
        pools["Pool_Ch1_S%d_Equip" % s] = {"NoDropWeight": 0, "Entries": equip}
        # 小怪：与 Pool_CommonMob 相同的空掉 / 装备 / 金币比例，装备换成本关池
        pools["Pool_Ch1_S%d_Mob" % s] = {"NoDropWeight": 60, "Entries": [
            {"Type": "SubPool", "Weight": 25, "SubPoolId": "Pool_Ch1_S%d_Equip" % s},
            {"Type": "Gold", "Weight": 15, "GoldScaleMin": 0.8, "GoldScaleMax": 1.3}]}
    # 章节 Boss 保底：只含 T2 底材，大类权重同 1-3，没有 T2 的类别（斧、手套、腰带）不参与
    t2 = []
    for cat, w in STAGES[3]["cat"].items():
        groups = {k: {2: v[2]} for k, v in CATS[cat].items() if 2 in v}
        if not groups or w <= 0:
            continue
        pid = "Pool_Ch1_T2_%s" % cat
        pools[pid] = fixed_pool(group_weights(groups, {2: 100}))
        t2.append({"Type": "SubPool", "Weight": w, "SubPoolId": pid})
    pools["Pool_Ch1_BossF_T2"] = {"NoDropWeight": 0, "Entries": t2}
    return pools


def build_profiles():
    mob = lambda s: {"Tier": "Normal", "GoldChance": 0.65, "GoldScaleMin": 0.8, "GoldScaleMax": 1.25,
                     "RollGroups": [{"PoolId": "Pool_Ch1_S%d_Mob" % s, "RollCountMin": 1, "RollCountMax": 1, "bAllowDuplicate": True}]}
    p = {"Mob_Valley%d" % s: mob(s) for s in STAGES}
    p["Mob_Valley1"]["RandomMonsterGuarantee"] = {"Count": 2, "PoolId": "Pool_Ch1_S1_Equip", "ForcedQuality": 1}
    p["Boss_ValleyD"] = {"Tier": "Boss", "GoldChance": 1.0, "GoldScaleMin": 1.0, "GoldScaleMax": 1.4,
                         "RollGroups": [{"PoolId": "Pool_Ch1_S1_Equip", "RollCountMin": 2, "RollCountMax": 3, "bAllowDuplicate": False}]}
    p["Boss_ValleyE"] = {"Tier": "Boss", "GoldChance": 1.0, "GoldScaleMin": 1.1, "GoldScaleMax": 1.5,
                         "RollGroups": [{"PoolId": "Pool_Ch1_S2_Equip", "RollCountMin": 3, "RollCountMax": 4, "bAllowDuplicate": False}]}
    p["Boss_ValleyF"] = {"Tier": "Boss", "GoldChance": 1.0, "GoldScaleMin": 1.3, "GoldScaleMax": 1.8, "UniqueWeightMultiplier": 1.5,
                         # 07：第一章 Boss 首杀保底戒指（品质照常抽，戒指底材最低魔法）
                         "GuaranteedDrops": [{"ItemID": 12050, "ForcedQuality": -1, "Count": 1, "bFirstKillOnly": True}],
                         "RollGroups": [
                             {"PoolId": "Pool_Ch1_S3_Equip", "RollCountMin": 4, "RollCountMax": 6, "bAllowDuplicate": False},
                             # 09 第 6 节「本章专属池 1 次」+ 07「章节 Boss 至少一件本章后档」：第一章还没有专属暗金，先用 T2 保底池
                             {"PoolId": "Pool_Ch1_BossF_T2", "RollCountMin": 1, "RollCountMax": 1, "bAllowDuplicate": False}]}
    return p


DROP_IDS = {"1110": "Mob_Valley1", "1120": "Mob_Valley2", "1130": "Mob_Valley3",
            "1119": "Boss_ValleyD", "1129": "Boss_ValleyE", "1139": "Boss_ValleyF"}

# ============================================================================ 08 第 4 节：部位词缀定位
# 格挡几率只出现在盾牌上（也和 04 文档格挡方案一一致）；暴击率留在武器、手套、戒指、项链（盾牌也不出暴击）；头盔加「体力上限」→ 活力区容量
AFFIX_OFF = [et * 1000 + 8 for et in (1, 2, 3, 4, 5, 7, 8, 12)] + [et * 1000 + 7 for et in (1, 2, 4, 11, 12)]
AFFIX_ON = {1037: 2037}   # 头盔活力区容量：数值借用身体护甲同属性的档位


# ============================================================================ 写文件
def dump(obj):
    s = json.dumps(obj, ensure_ascii=False, indent=2)
    # 短数字数组写成一行（和原文件风格一致）
    return re.sub(r"\[\s+([-\d.,\s]+?)\s+\]", lambda m: "[" + ", ".join(x.strip() for x in m.group(1).split(",")) + "]", s) + "\n"


def write_items():
    path = os.path.join(DATA, "ItemBase.csv")
    raw = open(path, encoding="utf-8-sig").read()
    rows = list(csv.reader(io.StringIO(raw)))
    header, body = rows[0], [r for r in rows[1:] if r]
    col = {h: i for i, h in enumerate(header)}
    old = [r for r in body if int(r[col["ID"]]) not in CH1_IDS]
    for r in old:   # 旧测试底材不再进入通用随机掉落（测试、专属池、prop 命令照常可用）
        r[col["CanWorldDrop"]] = "0"
    new = []
    for (i, name, et, lv, ac, dc, dc2, blk, pt, cx, cy, icon, avatar, qmin, extra, twoh) in ITEMS:
        r = [""] * len(header)
        vals = {"---": i, "ID": i, "Name": name, "EquipType": et, "Level": lv, "Ac": ac, "Dc": dc, "Dc2": dc2, "Block": blk,
                "PhysType": pt, "CellSizeX": cx, "CellSizeY": cy, "Icon": icon, "Avatar": avatar, "Desc": "", "QualityMin": qmin,
                "HiQualityScale": 100, "ExtraAttributes": extra, "DropWeight": 100, "CanWorldDrop": 1, "TwoHanded": twoh}
        for k, v in vals.items():
            if k in col:
                r[col[k]] = str(v)
        new.append(r)
    buf = io.StringIO()
    csv.writer(buf, lineterminator="\n").writerows([header] + new + old)   # 新底材放最前：测试种子装备取每个部位的第一件
    open(path, "w", encoding="utf-8-sig", newline="").write(buf.getvalue())
    return len(new), len(old)


def write_rules():
    path = os.path.join(DATA, "LootRules.json")
    d = json.load(open(path, encoding="utf-8"))
    d["Pools"] = {k: v for k, v in d["Pools"].items() if not k.startswith("Pool_Ch1_")}
    d["Pools"].update(build_pools())
    open(path, "w", encoding="utf-8").write(dump(d))


def write_profiles():
    path = os.path.join(DATA, "MonsterLootProfiles.json")
    d = json.load(open(path, encoding="utf-8"))
    d["Profiles"].update(build_profiles())
    d["DropIdMap"].update(DROP_IDS)
    d["DropIdMap"] = dict(sorted(d["DropIdMap"].items(), key=lambda kv: int(kv[0])))
    open(path, "w", encoding="utf-8").write(dump(d))


def write_affixes():
    path = os.path.join(DATA, "RandomAffixes.json")
    d = json.load(open(path, encoding="utf-8"))
    by = {r["ID"]: r for r in d["Affixes"]}
    for k in AFFIX_OFF:
        if k in by:
            by[k]["bEnable"] = False
    for k, src in AFFIX_ON.items():
        by[k]["bEnable"] = True
        if not any(by[k]["MaxValues"]):
            by[k]["MinValues"] = list(by[src]["MinValues"])
            by[k]["MaxValues"] = list(by[src]["MaxValues"])
    open(path, "w", encoding="utf-8").write(json.dumps(d, ensure_ascii=False, indent=2))   # 保持原文件格式
    return sum(1 for r in d["Affixes"] if r["bEnable"])


if __name__ == "__main__":
    n_new, n_old = write_items()
    write_rules()
    write_profiles()
    n_aff = write_affixes()
    print("ItemBase：第一章底材 %d 件，旧测试底材 %d 件（CanWorldDrop=0）" % (n_new, n_old))
    print("LootRules：%d 个 Pool_Ch1_* 掉落池" % len(build_pools()))
    print("MonsterLootProfiles：%s" % ", ".join(build_profiles()))
    print("RandomAffixes：启用词缀 %d 条" % n_aff)
