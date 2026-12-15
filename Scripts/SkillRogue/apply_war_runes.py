# -*- coding: utf-8 -*-
"""
写入暗黑3 式技能符文与首饰通用战纹到 DA_SkillSystemConfig（11 号文档 v5.0）：
- skill_runes：11 条已实现的技能符文（带 unlock_level 解锁等级；Weight > 0 时同步进入首饰「符文强化」战纹池）
- general_war_runes：3 条已实现的首饰通用战纹（佩戴生效，同名不叠加）
同时调用 C++ USkillSystemAssetBuilder.build_character_level_and_skill_v5_assets() 创建/更新：
  DT_CharacterLevel、WBP_SkillRuneCard、WBP_SkillScreen、WBP_CombatCharater、WBP_HUD_SkillSlot、技能解锁等级。
可重复执行（整表覆盖）。编辑器里执行：
  py "/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Scripts/SkillRogue/apply_war_runes.py"
"""
import unreal

HEAVY, CHARGE, LEAP, THROW = 100004, 100001, 100010, 200010

# 技能符文：(ID, 名字, 基础描述, 首饰强化后描述, 所属技能ID, 解锁等级, 效果蓝图后缀, 基础加成, 强化后加成)
SKILL_RUNES = [
    ("HeavyShockwave", "震地余波",
     "重击命中时向前方放出冲击波，对前方其他敌人造成这一下 50% 的伤害。",
     "冲击波伤害提高到这一下的 80%。",
     HEAVY, 3, "", {"AftershockPercent": 50}, {"AftershockPercent": 80}),
    ("ChargeStun", "震慑冲锋",
     "盾牌冲锋撞中的敌人眩晕 2 秒（同一目标 6 秒内不重复晕）；Boss 改为打断当前出招。",
     "眩晕延长到 2.5 秒。",
     CHARGE, 4, "Stun", {"Duration": 2}, {"Duration": 2.5}),
    ("LeapQuake", "地震",
     "跳斩落地范围 +35%，命中的敌人减速 30%，持续 3 秒。",
     "落地范围 +65%，减速持续 5 秒。",
     LEAP, 5, "", {"AreaRadiusPercent": 35, "QuakeSlowDuration": 3, "QuakeSlowPercent": 30},
     {"AreaRadiusPercent": 65, "QuakeSlowDuration": 5, "QuakeSlowPercent": 30}),
    ("ThrowBounce", "多段弹射",
     "盾牌投掷额外弹射 2 次。",
     "盾牌额外弹射 3 次。",
     THROW, 7, "", {"HitCount": 2}, {"HitCount": 3}),
    ("HeavyOpening", "破招重击",
     "重击命中正在出招的敌人时打断它的出招，并额外 +30% 伤害。",
     "额外伤害提高到 +60%。",
     HEAVY, 10, "AttackBreak", {"BonusPercent": 30}, {"BonusPercent": 60}),
    ("LeapStun", "崩岳",
     "跳斩落地命中的敌人眩晕 2 秒（同一目标 6 秒内不重复晕）；Boss 改为打断当前出招。",
     "眩晕延长到 2.5 秒。",
     LEAP, 11, "Stun", {"Duration": 2}, {"Duration": 2.5}),
    ("ChargeRage", "蓄怒冲锋",
     "盾牌冲锋撞中敌人时获得 1 点怒气（每次施放最多 1 次）。",
     "获得的怒气提高到 1.5 点。",
     CHARGE, 12, "RageOnHit", {"Amount": 1}, {"Amount": 1.5}),
    ("ThrowStun", "重盾击晕",
     "盾牌投掷第一个命中的目标眩晕 0.7 秒（同一目标 6 秒内不重复晕）；Boss 改为打断当前出招。",
     "眩晕延长到 1.2 秒。",
     THROW, 14, "Stun", {"Duration": 0.7, "FirstOnly": 1}, {"Duration": 1.2, "FirstOnly": 1}),
    ("LeapCrush", "破军",
     "跳斩落地命中的第一个敌人额外受到 +60% 伤害。",
     "额外伤害提高到 +100%。",
     LEAP, 16, "FirstHit", {"BonusPercent": 60}, {"BonusPercent": 100}),
    ("ThrowRage", "蓄怒飞盾",
     "盾牌投掷命中敌人时获得 1 点怒气（每次施放最多 1 次，弹射不重复给）。",
     "获得的怒气提高到 1.5 点。",
     THROW, 21, "RageOnHit", {"Amount": 1}, {"Amount": 1.5}),
    ("LeapRage", "蓄怒跳斩",
     "跳斩落地命中敌人时获得 1 点怒气（每次施放最多 1 次）。",
     "获得的怒气提高到 1.5 点。",
     LEAP, 22, "RageOnHit", {"Amount": 1}, {"Amount": 1.5}),
]

# 首饰通用战纹：(ID, 名字, 效果描述, 槽位 -1=全部, 效果蓝图后缀, 加成)
GENERAL_WAR_RUNES = [
    ("Chase", "追猎", "Q 槽技能命中后，你 2 秒内移动速度 +20%。", 1, "Chase", {"MovePercent": 20, "Duration": 2}),
    ("Opening", "乘隙", "命中正在出招或刚出完招的敌人时，额外 +25% 伤害。", -1, "Opening", {"BonusPercent": 25}),
    ("RageSurge", "怒涌", "右键技能击杀敌人时返还 0.5 点怒气。", 0, "RageSurge", {"Refund": 0.5}),
]


def fmap(d):
    m = unreal.Map(unreal.Name, float)
    for k, v in d.items():
        m[unreal.Name(k)] = float(v)
    return m


def load_modifier_class(rid, modifier):
    if not modifier:
        return None
    path = "/Game/TableDataExtra/Skills/Warrior/Runes/BP_RUNE_" + modifier
    bp = unreal.load_asset(path)
    if not bp or not bp.generated_class():
        raise RuntimeError(f"{rid} 找不到效果蓝图 {path}")
    return bp.generated_class()


# 1. 创建/更新 DT_CharacterLevel、WBP_SkillRuneCard、WBP_SkillScreen、WBP_CombatCharater、WBP_HUD_SkillSlot 及技能解锁等级
ok = unreal.SkillSystemAssetBuilder.build_character_level_and_skill_v5_assets()
if not ok:
    raise RuntimeError("build_character_level_and_skill_v5_assets 失败")

# 2. 写入技能符文与首饰通用战纹到 DA_SkillSystemConfig
da = unreal.load_asset("/Game/Data/Skill/DA_SkillSystemConfig")

skill_entries = []
for rid, name, d1, d2, sid, unlock_lv, modifier, b1, b2 in SKILL_RUNES:
    e = unreal.WarRuneEntry()
    e.set_editor_property("rune_id", unreal.Name(rid))
    e.set_editor_property("display_name", name)
    e.set_editor_property("desc_lv1", d1)
    e.set_editor_property("desc_lv2", d2)
    e.set_editor_property("skill_id", sid)
    e.set_editor_property("slot_index", -1)
    e.set_editor_property("unlock_level", unlock_lv)
    cls = load_modifier_class(rid, modifier)
    if cls:
        e.set_editor_property("modifier_class", cls)
    e.set_editor_property("bonus_lv1", fmap(b1))
    e.set_editor_property("bonus_lv2", fmap(b2))
    e.set_editor_property("weight", 1.0)
    skill_entries.append(e)

general_entries = []
for rid, name, d1, slot, modifier, b1 in GENERAL_WAR_RUNES:
    e = unreal.WarRuneEntry()
    e.set_editor_property("rune_id", unreal.Name(rid))
    e.set_editor_property("display_name", name)
    e.set_editor_property("desc_lv1", d1)
    e.set_editor_property("desc_lv2", "")
    e.set_editor_property("skill_id", 0)
    e.set_editor_property("slot_index", slot)
    e.set_editor_property("unlock_level", 1)
    cls = load_modifier_class(rid, modifier)
    if cls:
        e.set_editor_property("modifier_class", cls)
    e.set_editor_property("bonus_lv1", fmap(b1))
    e.set_editor_property("bonus_lv2", fmap({}))
    e.set_editor_property("weight", 1.0)
    general_entries.append(e)

da.set_editor_property("skill_runes", skill_entries)
da.set_editor_property("general_war_runes", general_entries)
unreal.EditorAssetLibrary.save_loaded_asset(da, only_if_is_dirty=False)
print("skill_runes:", len(da.get_editor_property("skill_runes")),
      "general_war_runes:", len(da.get_editor_property("general_war_runes")))
