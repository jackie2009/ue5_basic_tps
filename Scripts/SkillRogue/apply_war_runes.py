# -*- coding: utf-8 -*-
"""从项目现有的 DA_SkillSystemConfig 重建技能面板，保留技能符文和首饰战纹配置。"""
import unreal

if not unreal.SkillSystemAssetBuilder.build_d2_skill_tree_assets():
    raise RuntimeError("技能配置或技能面板生成失败")
if not unreal.SkillSystemAssetBuilder.verify_skill_system_wbp_assets():
    raise RuntimeError("技能面板绑定验证失败")
