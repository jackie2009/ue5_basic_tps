# 肉鸽三选一：给 10 个技能写入 Lv2~5（技能表等级行 + 技能逻辑蓝图“每级加成”），R 槽进池需已掌握 2 个技能，不送开局点。
# 可重复执行：先删掉旧的 _LvN 行再重写。结果写 Saved/SkillRogueApply.txt
import unreal, os, csv, io
out = []
def w(*a): out.append(" ".join(str(x) for x in a))
MAXLV = 5

# 每个技能：行名、逻辑蓝图、每级加成、每级 CD(秒) 与体力、描述里随等级变化的片段
def lin(a, step, n): return a + step * (n - 1)
def fmt(v): return ("%g" % v)
SKILLS = {
    "HeavyStrike": dict(bp="/Game/TableDataExtra/Skills/BP_SKLG_HeavyStrike", bonus={"DamagePercent": 40, "BaseHarm": 4},
        cd=lambda n: 0.1, spell=lambda n: 0,
        subs=lambda n: [("350% 武器伤害 + 8 固定伤害", f"{lin(350,40,n)}% 武器伤害 + {lin(8,4,n)} 固定伤害")]),
    "Whirlwind": dict(bp="/Game/TableDataExtra/Skills/Warrior/BP_SKLG_Whirlwind", bonus={"DamagePercent": 10},
        cd=lambda n: 0.5, spell=lambda n: 0,
        subs=lambda n: [("60% 武器伤害", f"{lin(60,10,n)}% 武器伤害")]),
    "200001_7": dict(bp="/Game/TableDataExtra/Skills/BP_SKLG_ShieldPush", bonus={"BaseHarm": 10},
        cd=lambda n: lin(8,-0.5,n), spell=lambda n: 0,
        subs=lambda n: [("冷却 8 秒", f"冷却 {fmt(lin(8,-0.5,n))} 秒"), ("造成 15 点固定物理伤害", f"造成 {lin(15,10,n)} 点固定物理伤害")]),
    "LeapStrike": dict(bp="/Game/TableDataExtra/Skills/Warrior/BP_SKLG_LeapStrike", bonus={"DamagePercent": 30},
        cd=lambda n: lin(8,-0.5,n), spell=lambda n: lin(25,-2,n),
        subs=lambda n: [("消耗 25 点体力", f"消耗 {lin(25,-2,n)} 点体力"), ("冷却 8 秒", f"冷却 {fmt(lin(8,-0.5,n))} 秒"), ("200% 武器伤害", f"{lin(200,30,n)}% 武器伤害")]),
    "ShieldThrow": dict(bp="/Game/TableDataExtra/Skills/BP_SKLG_ShieldThrow", bonus={"DamagePercent": 20, "BaseHarm": 10},
        cd=lambda n: lin(4,-0.25,n), spell=lambda n: 8,
        subs=lambda n: [("冷却 4 秒", f"冷却 {fmt(lin(4,-0.25,n))} 秒"), ("100% 武器伤害 + 30 固定伤害", f"{lin(100,20,n)}% 武器伤害 + {lin(30,10,n)} 固定伤害")]),
    "Smite": dict(bp="/Game/TableDataExtra/Skills/Warrior/BP_SKLG_Smite", bonus={"DamagePercent": 25},
        cd=lambda n: lin(12,-0.5,n), spell=lambda n: 0,
        subs=lambda n: [("冷却 12 秒", f"冷却 {fmt(lin(12,-0.5,n))} 秒"), ("150% 纯物理伤害", f"{lin(150,25,n)}% 纯物理伤害")]),
    "JudgementMark": dict(bp="/Game/TableDataExtra/Skills/Warrior/BP_SKLG_JudgementMark", bonus={"DamagePercent": 20},
        cd=lambda n: lin(8,-0.5,n), spell=lambda n: 0,
        subs=lambda n: [("冷却 8 秒", f"冷却 {fmt(lin(8,-0.5,n))} 秒"), ("120% 武器伤害", f"{lin(120,20,n)}% 武器伤害")]),
    "HolyShield": dict(bp="/Game/TableDataExtra/Skills/Warrior/BP_SKLG_HolyShield", bonus={"BaseShieldAmount": 15},
        cd=lambda n: lin(60,-2.5,n), spell=lambda n: 0,
        subs=lambda n: [("冷却 60 秒", f"冷却 {fmt(lin(60,-2.5,n))} 秒"), ("吸收 10 + ", f"吸收 {lin(10,15,n)} + ")]),
    "StormBanner": dict(bp="/Game/TableDataExtra/Skills/Warrior/BP_SKLG_StormBanner", bonus={"BannerDuration": 1.5},
        cd=lambda n: lin(50,-1.25,n), spell=lambda n: 0,
        subs=lambda n: [("冷却 50 秒", f"冷却 {fmt(lin(50,-1.25,n))} 秒"), ("持续 10 秒", f"持续 {fmt(lin(10,1.5,n))} 秒")]),
    "BlessingBanner": dict(bp="/Game/TableDataExtra/Skills/Warrior/BP_SKLG_BlessingBanner", bonus={"BannerDuration": 2},
        cd=lambda n: lin(60,-1.25,n), spell=lambda n: 0,
        subs=lambda n: [("冷却 60 秒", f"冷却 {fmt(lin(60,-1.25,n))} 秒"), ("持续 20 秒", f"持续 {lin(20,2,n)} 秒")]),
}
try:
    # ---- 技能表 ----
    dt = unreal.load_asset("/Game/TableData/SkillBaseVo")
    rows = list(csv.reader(io.StringIO(unreal.DataTableFunctionLibrary.export_data_table_to_csv_string(dt))))
    header, body = rows[0], rows[1:]
    col = {h: i for i, h in enumerate(header)}
    body = [r for r in body if "_Lv" not in r[0]]
    byname = {r[0]: r for r in body}
    for name, cfg in SKILLS.items():
        base = byname[name]
        for n in range(2, MAXLV + 1):
            r = list(base)
            r[0] = f"{name}_Lv{n}"
            r[col["level"]] = str(n)
            r[col["CD"]] = str(int(round(cfg["cd"](n) * 1000)))
            r[col["Spell"]] = str(cfg["spell"](n))
            d = base[col["desc"]]
            for old, new in cfg["subs"](n):
                assert old in d, (name, old)
                d = d.replace(old, new)
            r[col["desc"]] = d
            body.append(r)
            w("ROW", r[0], "CD", r[col["CD"]], "Spell", r[col["Spell"]], "|", d)
    buf = io.StringIO()
    csv.writer(buf, lineterminator="\n").writerows([header] + body)
    ok = unreal.DataTableFunctionLibrary.fill_data_table_from_csv_string(dt, buf.getvalue())
    w("FILL", ok, "rows", len(body))
    unreal.EditorAssetLibrary.save_loaded_asset(dt, only_if_is_dirty=False)

    # ---- 技能逻辑蓝图：每级加成 ----
    for name, cfg in SKILLS.items():
        p = cfg["bp"]; short = p.rsplit("/", 1)[1]
        cls = unreal.load_object(None, f"{p}.{short}_C")
        cdo = unreal.get_default_object(cls)
        m = unreal.Map(unreal.Name, float)
        for k, v in cfg["bonus"].items():
            m[unreal.Name(k)] = float(v)
        cdo.set_editor_property("level_bonus", m)
        bp = unreal.load_asset(p)
        unreal.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False)
        w("BONUS", short, dict((str(k), v) for k, v in cdo.get_editor_property("level_bonus").items()))

    # ---- 配置表：R 槽（最后一个槽）进池需已掌握 2 个技能 ----
    da = unreal.load_asset("/Game/Data/Skill/DA_SkillSystemConfig")
    slots = da.get_editor_property("slot_catalogs")
    new_slots = []
    for i in range(len(slots)):  # 数组元素是拷贝，改完要整体写回
        s = slots[i]
        s.set_editor_property("required_mastered_skills", 2 if i == len(slots) - 1 else 0)
        new_slots.append(s)
    da.set_editor_property("slot_catalogs", new_slots)
    da.set_editor_property("starting_skill_points", 0)  # 不送开局点：第一次三选一在打 2~3 只怪后，之后一点一次
    unreal.EditorAssetLibrary.save_loaded_asset(da, only_if_is_dirty=False)
    w("SLOTS", [s.get_editor_property("required_mastered_skills") for s in da.get_editor_property("slot_catalogs")], "StartingSkillPoints", da.get_editor_property("starting_skill_points"))

    # ---- 校验：重新导出，按 ID 数行 ----
    rows2 = list(csv.reader(io.StringIO(unreal.DataTableFunctionLibrary.export_data_table_to_csv_string(dt))))[1:]
    cnt = {}
    for r in rows2: cnt.setdefault(r[1], []).append(r[col["level"]])
    for name, cfg in SKILLS.items():
        sid = byname[name][1]
        w("CHECK", name, sid, cnt.get(sid))
except Exception:
    import traceback; w("ERROR", traceback.format_exc())
open(os.path.join(unreal.Paths.project_dir(), "Saved", "SkillRogueApply.txt"), "w", encoding="utf-8").write("\n".join(out))
