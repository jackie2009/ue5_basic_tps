# -*- coding: utf-8 -*-
"""
写入第一批战纹到 DA_SkillSystemConfig（11 号文档 §4）：8 条专属战纹 + 3 条通用战纹，并写局内战纹经验门槛。
12-13 用户：背击条件太难打出来，破绽重击 / 背跃 / 乘隙改成不要求背击（破招重击 / 破军 / 乘隙）。
可重复执行（整表覆盖）。编辑器里执行：
  py "/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Scripts/SkillRogue/apply_war_runes.py"
"""
import unreal

HEAVY, CHARGE, LEAP, THROW = 100004, 100001, 100010, 200010
# (ID, 名字, 第 1 级描述, 强化描述, 专属技能, 通用槽位, 效果蓝图后缀（留空直接改技能）, 第 1 级加成, 强化后加成)
RUNES = [
    ("HeavyShockwave", "震地余波", "重击命中时向前方放出冲击波，对前方其他敌人造成这一下 50% 的伤害。", "冲击波伤害提高到这一下的 80%。",
     HEAVY, -1, "", {"AftershockPercent": 50}, {"AftershockPercent": 80}),
    ("HeavyOpening", "破招重击", "重击命中正在出招的敌人时打断它的出招，并额外 +30% 伤害。", "额外伤害提高到 +60%。",
     HEAVY, -1, "AttackBreak", {"BonusPercent": 30}, {"BonusPercent": 60}),
    ("LeapQuake", "地震", "跳斩落地范围 +35%，命中的敌人减速 30%，持续 3 秒。", "落地范围 +65%，减速持续 5 秒。",
     LEAP, -1, "", {"AreaRadiusPercent": 35, "QuakeSlowDuration": 3, "QuakeSlowPercent": 30}, {"AreaRadiusPercent": 65, "QuakeSlowDuration": 5, "QuakeSlowPercent": 30}),
    ("LeapCrush", "破军", "跳斩落地命中的第一个敌人额外受到 +60% 伤害。", "额外伤害提高到 +100%。",
     LEAP, -1, "FirstHit", {"BonusPercent": 60}, {"BonusPercent": 100}),
    ("ChargeStun", "震慑冲锋", "盾牌冲锋撞中的敌人眩晕 2 秒（同一目标 6 秒内不重复晕）；Boss 改为打断当前出招。", "眩晕延长到 2.5 秒。",
     CHARGE, -1, "Stun", {"Duration": 2}, {"Duration": 2.5}),
    ("LeapStun", "崩岳", "跳斩落地命中的敌人眩晕 2 秒（同一目标 6 秒内不重复晕）；Boss 改为打断当前出招。", "眩晕延长到 2.5 秒。",
     LEAP, -1, "Stun", {"Duration": 2}, {"Duration": 2.5}),
    ("ThrowBounce", "多段弹射", "盾牌投掷额外弹射 2 次。", "盾牌额外弹射 3 次。",
     THROW, -1, "", {"HitCount": 2}, {"HitCount": 3}),
    ("ThrowStun", "重盾击晕", "盾牌投掷第一个命中的目标眩晕 0.7 秒（同一目标 6 秒内不重复晕）；Boss 改为打断当前出招。", "眩晕延长到 1.2 秒。",
     THROW, -1, "Stun", {"Duration": 0.7, "FirstOnly": 1}, {"Duration": 1.2, "FirstOnly": 1}),
    ("Chase", "追猎", "Q 槽技能命中后，你 2 秒内移动速度 +20%。", "移动速度提高到 +35%。",
     0, 1, "Chase", {"MovePercent": 20, "Duration": 2}, {"MovePercent": 35, "Duration": 2}),
    ("Opening", "乘隙", "命中正在出招或刚出完招的敌人时，额外 +25% 伤害。", "额外伤害提高到 +45%。",
     0, -1, "Opening", {"BonusPercent": 25}, {"BonusPercent": 45}),
    ("RageSurge", "怒涌", "右键技能击杀敌人时返还 0.5 点怒气。", "返还 1 点怒气。",
     0, 0, "RageSurge", {"Refund": 0.5}, {"Refund": 1}),
]

def fmap(d):
    m = unreal.Map(unreal.Name, float)
    for k, v in d.items():
        m[unreal.Name(k)] = float(v)
    return m

da = unreal.load_asset("/Game/Data/Skill/DA_SkillSystemConfig")
entries = []
for rid, name, d1, d2, sid, slot, modifier, b1, b2 in RUNES:
    e = unreal.WarRuneEntry()
    e.set_editor_property("rune_id", unreal.Name(rid))
    e.set_editor_property("display_name", name)
    e.set_editor_property("desc_lv1", d1)
    e.set_editor_property("desc_lv2", d2)
    e.set_editor_property("skill_id", sid)
    e.set_editor_property("slot_index", slot)
    if modifier:
        path = "/Game/TableDataExtra/Skills/Warrior/Runes/BP_RUNE_" + modifier
        bp = unreal.load_asset(path)
        if not bp or not bp.generated_class():
            raise RuntimeError(f"{rid} 找不到效果蓝图 {path}")
        e.set_editor_property("modifier_class", bp.generated_class())
    e.set_editor_property("bonus_lv1", fmap(b1))
    e.set_editor_property("bonus_lv2", fmap(b2))
    e.set_editor_property("weight", 1.0)
    entries.append(e)
da.set_editor_property("war_runes", entries)
# 现在只有 1-1 一关（约 3,000 经验）：约 8 次战纹；做第二关时再调
da.set_editor_property("rune_exp_thresholds", [200, 250, 300, 350, 400, 450, 500, 550, 650, 750, 900, 1050])
da.set_editor_property("rune_overflow_growth_multiplier", 1.15)
unreal.EditorAssetLibrary.save_loaded_asset(da, only_if_is_dirty=False)
print("war runes:", len(da.get_editor_property("war_runes")))
