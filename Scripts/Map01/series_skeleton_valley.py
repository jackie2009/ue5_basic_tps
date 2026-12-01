# -*- coding: utf-8 -*-
"""
骷髅山谷系列（Map01，3 关）怪物配置 —— 在 UE 编辑器里执行（py "<本文件>"）。

规则：
  ID = 1 系列 关卡 槽位        系列 1 = 骷髅山谷；槽位 1 刀兵 A / 2 盾卫 B / 3 寒术士 C / 9 Boss
  小怪：基础数值（第一关）× 关卡缩放；防御按护甲公式的 K = 4 + 7×等级 同步放大，减伤比例各关大致不变
  Boss：每关单独一只（D / E / F），各自一套掉落方案（MonsterLootProfiles.json 里的 Boss_ValleyD/E/F）
  小怪掉落：dropID = 1 系列 关卡 0（1110 / 1120 / 1130）→ Mob_Valley1/2/3，按 07 文档的各关底材档次掉落
            （掉落池由 Scripts/Items/gen_chapter1_loot.py 生成）

会做的事：
  1. MonsterBaseVo：写入 1111~1139 共 12 行；删掉之前临时加的 301 / 302
  2. BP_SkeletonKing 的默认 MonsterBaseID 改成 1119
结果写到 Saved/Map01Series.txt
"""
import unreal, os, csv, io, traceback

OUT = os.path.join(unreal.Paths.project_saved_dir(), "Map01Series.txt")
log = []

SERIES = 1
REMOVE_IDS = {301, 302}

# 属性下标（AttributeEnum，第 i 位 = 属性 i+1）
HP, ATK_L, ATK_H, DEF, CRIT, ICE, POISON = 1, 3, 4, 5, 7, 16, 43

# ---------------- 小怪（第一关基础值）
# 2026-12-01 数值基准：英雄没有等级，裸装 HP150 攻7-8 防4（RoleLevelBaseVo 1001）。
#   裸装能打第一关小怪（刀兵 6 下、盾卫 10 下、寒术士 5 下，能挨刀兵 11 下），拿到第一把 T1 武器后刀数减半；
#   Boss 要有装备才打得过。第二、三关和 Boss 是临时值，待按每关预期装备（含魔法词缀）标定。
MINIONS = {
    1: dict(name="骷髅刀兵", hp=38, atk=(14, 18), dfn=8, crit=5, ice=0, view=6, dist=150, exp=120, gold=110),
    2: dict(name="骷髅盾卫", hp=52, atk=(10, 13), dfn=16, crit=0, ice=0, view=5, dist=140, exp=130, gold=120),
    3: dict(name="骷髅寒术士", hp=34, atk=(9, 12), dfn=5, crit=5, ice=6, view=9, dist=170, exp=130, gold=120),
}
# 关卡缩放
STAGE = {
    1: dict(lvl=7, hp=1.0, atk=1.0, exp=1.0, gold=1.0),
    2: dict(lvl=12, hp=1.6, atk=1.3, exp=2.0, gold=1.8),
    3: dict(lvl=17, hp=2.3, atk=1.6, exp=3.2, gold=2.8),
}
K = lambda lvl: 4 + 7 * lvl

# ---------------- Boss
BOSSES = {
    1: dict(name="腐朽骷髅王", lvl=9, hp=440, atk=(22, 30), dfn=16, crit=5, ice=0, poison=0, dist=240, exp=1200, gold=600),
    2: dict(name="骸骨督军", lvl=14, hp=740, atk=(29, 37), dfn=30, crit=5, ice=0, poison=20, dist=250, exp=2400, gold=1100),
    3: dict(name="白骨君王", lvl=19, hp=1130, atk=(36, 46), dfn=46, crit=10, ice=10, poison=0, dist=270, exp=4200, gold=1900),
}


def attrs(hp, atk, dfn, crit, ice=0, poison=0):
    n = POISON if poison else (ICE if ice else CRIT)
    a = [0] * n
    a[HP - 1], a[ATK_L - 1], a[ATK_H - 1], a[DEF - 1], a[CRIT - 1] = hp, atk[0], atk[1], dfn, crit
    if ice:
        a[ICE - 1] = ice
    if poison:
        a[POISON - 1] = poison
    return a


def rows():
    out = []
    for st, S in STAGE.items():
        for slot, M in MINIONS.items():
            r = lambda v, m: int(round(v * m))
            dfn = r(M["dfn"], K(S["lvl"]) / K(STAGE[1]["lvl"]))
            out.append(dict(ID=1000 + SERIES * 100 + st * 10 + slot, Name=M["name"], nameColor="", Appr=31, Sound=960,
                            Lvl=S["lvl"], ViewRange=M["view"], Exp=r(M["exp"], S["exp"]), dropMoney=r(M["gold"], S["gold"]),
                            attackDistance=M["dist"], ignoreBuffs=[], dropID=1000 + SERIES * 100 + st * 10, autoHeal=0,
                            Attributes=attrs(r(M["hp"], S["hp"]), (r(M["atk"][0], S["atk"]), r(M["atk"][1], S["atk"])), dfn,
                                             M["crit"], ice=r(M["ice"], S["atk"]))))
        Bs = BOSSES[st]
        bid = 1000 + SERIES * 100 + st * 10 + 9
        out.append(dict(ID=bid, Name=Bs["name"], nameColor="#A335EEFF", Appr=38, Sound=320, Lvl=Bs["lvl"], ViewRange=11,
                        Exp=Bs["exp"], dropMoney=Bs["gold"], attackDistance=Bs["dist"], ignoreBuffs=[10, 29], dropID=bid, autoHeal=0,
                        Attributes=attrs(Bs["hp"], Bs["atk"], Bs["dfn"], Bs["crit"], Bs["ice"], Bs["poison"])))
    return out


def arr(v):
    return "(" + ",".join(str(x) for x in v) + ")" if v else ""


try:
    dfl = unreal.DataTableFunctionLibrary
    dt = unreal.load_asset("/Game/TableData/MonsterBaseVo")
    rdr = list(csv.reader(io.StringIO(dfl.export_data_table_to_csv_string(dt))))
    header, body = rdr[0], [r for r in rdr[1:] if r]
    col = {h: i for i, h in enumerate(header)}
    before = len(body)
    body = [r for r in body if int(r[col["ID"]]) not in REMOVE_IDS]
    by_id = {int(r[col["ID"]]): r for r in body}
    defaults = dict(bodyColor="", PassiveFight=0, avoidClosed=0, normalAttackSKill=0, skillIDs=[], skillIDRnds=[100])
    for nr in rows():
        vals = dict(defaults); vals.update(nr)
        row = by_id.get(nr["ID"])
        if row is None:
            row = [""] * len(header); row[0] = str(nr["ID"]); body.append(row)
        for h, v in vals.items():
            row[col[h]] = arr(v) if isinstance(v, list) else str(v)
        log.append("ROW %s %s Lvl%s HP%s 攻%s-%s 防%s %s" % (nr["ID"], nr["Name"], nr["Lvl"], nr["Attributes"][0],
                                                          nr["Attributes"][2], nr["Attributes"][3], nr["Attributes"][4],
                                                          ("冰%d" % nr["Attributes"][15]) if len(nr["Attributes"]) >= 16 and nr["Attributes"][15] else
                                                          ("毒%d%%" % nr["Attributes"][42]) if len(nr["Attributes"]) >= 43 else ""))
    buf = io.StringIO()
    csv.writer(buf, lineterminator="\n").writerows([header] + body)
    ok = dfl.fill_data_table_from_csv_string(dt, buf.getvalue())
    after = [l for l in dfl.export_data_table_to_csv_string(dt).splitlines()[1:] if l]
    log.append("fill %s 行数 %d -> %d" % (ok, before, len(after)))
    for l in after:
        if l.split(",")[0] in ("1111", "1119", "1123", "1129", "1139", "16"):
            log.append("回读 " + l)
    unreal.EditorAssetLibrary.save_loaded_asset(dt, False)

    bp_path = "/Game/Enemies/SkeletonLight/BP_SkeletonKing"
    bp = unreal.load_asset(bp_path)
    gen = unreal.EditorAssetLibrary.load_blueprint_class(bp_path)
    unreal.get_default_object(gen).set_editor_property("monster_base_id", 1119)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
    log.append("BP_SkeletonKing 默认 ID = %s" % unreal.get_default_object(
        unreal.EditorAssetLibrary.load_blueprint_class(bp_path)).get_editor_property("monster_base_id"))
    log.append("OK")
except Exception:
    log.append("FATAL " + traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
