# 技能分支（11 号文档第 5 节）：先做重击、跳斩、盾牌投掷的 6 条分支试玩。
# 写两处：DA_SkillSystemConfig 里技能条目的“分支 A / B”（名字和描述，三选一卡面用），
#        技能逻辑蓝图的“分支 A / B 加成”（变量名 → 值，分支 Lv1 / Lv2 各填总量；效果开关在 USkillLogicBase 的 Branch|Effect 分类）。
# 可重复执行。结果写 Saved/SkillBranchApply.txt
import unreal, os
out = []
def w(*a): out.append(" ".join(str(x) for x in a))

# SkillID: (逻辑蓝图, [(分支名, Lv1描述, Lv2描述, Lv1加成, Lv2加成), A, B])
BRANCHES = {
    100004: ("/Game/TableDataExtra/Skills/BP_SKLG_HeavyStrike", [
        ("震地余波", "命中时向前方放出冲击波，对前方其他敌人造成这一下 50% 的伤害。",
                     "冲击波伤害提高到这一下的 80%。",
         {"ShockwavePercent": 50}, {"ShockwavePercent": 80}),
        ("破绽重击", "背击命中必定暴击，并打断怪物当前出招。",
                     "背击命中必定暴击并打断出招，伤害再 +30%。",
         {"bBackstabCrit": 1, "bBackstabInterrupt": 1}, {"bBackstabCrit": 1, "bBackstabInterrupt": 1, "BackstabBonusPercent": 30}),
    ]),
    100010: ("/Game/TableDataExtra/Skills/Warrior/BP_SKLG_LeapStrike", [
        ("地震", "落地范围 +35%，命中的敌人减速 30%，持续 3 秒。",
                 "落地范围 +65%，减速持续 5 秒。",
         {"AreaRadiusPercent": 35, "HitSlowSeconds": 3}, {"AreaRadiusPercent": 65, "HitSlowSeconds": 5}),
        ("背跃", "落点在目标背后 120° 内时（背击），伤害再 +50%。",
                 "背击时伤害再 +90%。",
         {"BackstabBonusPercent": 50}, {"BackstabBonusPercent": 90}),
    ]),
    200010: ("/Game/TableDataExtra/Skills/BP_SKLG_ShieldThrow", [
        ("多段弹射", "盾牌额外弹射 2 次。",
                     "盾牌额外弹射 3 次。",
         {"HitCount": 2}, {"HitCount": 3}),
        ("重盾击晕", "第一个命中的目标眩晕 0.7 秒（同一目标 6 秒内不重复晕）；Boss 改为打断当前出招。",
                     "眩晕延长到 1.2 秒。",
         {"StunSeconds": 0.7}, {"StunSeconds": 1.2}),
    ]),
}

def to_map(d):
    m = unreal.Map(unreal.Name, float)
    for k, v in d.items():
        m[unreal.Name(k)] = float(v)
    return m

try:
    # ---- 配置表：分支名字与描述 ----
    da = unreal.load_asset("/Game/Data/Skill/DA_SkillSystemConfig")
    slots = da.get_editor_property("slot_catalogs")
    new_slots = []
    for i in range(len(slots)):  # 数组元素是拷贝，改完整体写回
        s = slots[i]
        skills = s.get_editor_property("skills")
        new_skills = []
        for j in range(len(skills)):
            e = skills[j]
            sid = e.get_editor_property("skill_id")
            if sid in BRANCHES:
                arr = []
                for name, d1, d2, _, _ in BRANCHES[sid][1]:
                    b = unreal.SkillBranchEntry()
                    b.set_editor_property("display_name", name)
                    b.set_editor_property("desc_lv1", d1)
                    b.set_editor_property("desc_lv2", d2)
                    arr.append(b)
                e.set_editor_property("branches", arr)
                w("DA", sid, [str(b.get_editor_property("display_name")) for b in e.get_editor_property("branches")])
            new_skills.append(e)
        s.set_editor_property("skills", new_skills)
        new_slots.append(s)
    da.set_editor_property("slot_catalogs", new_slots)
    unreal.EditorAssetLibrary.save_loaded_asset(da, only_if_is_dirty=False)

    # ---- 技能逻辑蓝图：分支加成 ----
    for sid, (p, branches) in BRANCHES.items():
        short = p.rsplit("/", 1)[1]
        cls = unreal.load_object(None, f"{p}.{short}_C")
        cdo = unreal.get_default_object(cls)
        for prop, (_, _, _, lv1, lv2) in zip(["branch_a_bonus", "branch_b_bonus"], branches):
            for var in list(lv1) + list(lv2):
                try:
                    w("  VAR", short, var, "=", cdo.get_editor_property(var))
                except Exception as ex:
                    w("  MISSING VAR", short, var, ex)
            bonus = unreal.SkillBranchBonus()
            bonus.set_editor_property("lv1", to_map(lv1))
            bonus.set_editor_property("lv2", to_map(lv2))
            cdo.set_editor_property(prop, bonus)
        # 必须编译：蓝图实例只拷贝“上次编译时和原生默认值不同”的属性，只改 CDO 不编译，新建的技能实例拿不到分支加成
        bp = unreal.load_asset(p)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(unreal.load_object(None, f"{p}.{short}_C"))
        unreal.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False)
        probe = unreal.new_object(cdo.get_class())
        w("PROBE new_object", short, {str(k): v for k, v in probe.get_editor_property("branch_a_bonus").get_editor_property("lv1").items()})
        for prop in ["branch_a_bonus", "branch_b_bonus"]:
            b = cdo.get_editor_property(prop)
            w("SKLG", short, prop, {str(k): v for k, v in b.get_editor_property("lv1").items()}, {str(k): v for k, v in b.get_editor_property("lv2").items()})
    # 只读：盾牌投掷现有变量（确认 HitCount 的含义、原有 Stun 开关是否关着）
    cdo = unreal.get_default_object(unreal.load_object(None, "/Game/TableDataExtra/Skills/BP_SKLG_ShieldThrow.BP_SKLG_ShieldThrow_C"))
    for var in ["HitCount", "Stun", "RepeatHitSameTarget", "NextTargetRange", "MaxAngle", "MaxDistance"]:
        try: w("SHIELDTHROW", var, "=", cdo.get_editor_property(var))
        except Exception as ex: w("SHIELDTHROW", var, "?", ex)
except Exception:
    import traceback; w("ERROR", traceback.format_exc())
open(os.path.join(unreal.Paths.project_dir(), "Saved", "SkillBranchApply.txt"), "w", encoding="utf-8").write("\n".join(out))
