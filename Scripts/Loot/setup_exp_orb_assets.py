# -*- coding: utf-8 -*-
"""
构建高品质肉鸽技能经验球资产（可在 UnrealEditor-Cmd PythonScript 中幂等重复执行）：
  /Game/Items/Loots/ExpOrb/M_ExpOrb_Core     晶核流体自发光球（3D旋流 + 菲涅尔强描边 + 双频呼吸 + 顶点灵动微颤 + 磁吸充能过载）
  /Game/Items/Loots/ExpOrb/M_ExpOrb_Aura     半透明外层灵气罩（柔边菲涅尔 + 上升灵雾 + DepthFade）
  /Game/Items/Loots/ExpOrb/M_ExpOrb_Halo     面向相机体积星芒辉光（软指数光晕 + 细腻十字星芒 + DepthFade）
  /Game/Items/Loots/ExpOrb/M_ExpOrb_Ring     中/大经验球倾斜旋进轨道光环（双星追逐弧光）
  /Game/Items/Loots/ExpOrb/M_ExpOrb_Trail    彗星流光丝带拖尾（中心灼热核线 + 能量波纹 + 渐细收尾）
  /Game/Items/Loots/ExpOrb/M_ExpOrb_Burst    胸口吸收扩散冲击光环（高速扩张 + 放射芒线）
  /Game/Items/Loots/ExpOrb/M_ExpOrb_Mote     环绕/炸裂星尘微粒
  /Game/Items/Loots/ExpOrb/SFX_ExpOrb_Spawn  灵珠爆出微光音效（程序合成高纯净水晶微光 WAV）
  /Game/Items/Loots/ExpOrb/SFX_ExpOrb_Pickup 灵珠吸收水晶清脆音（供五声音阶连吸升调）
  /Game/Items/Loots/ExpOrb/BP_ExpOrb         继承 C++ AExpOrbActor 的正式经验球蓝图
"""
import math
import os
import struct
import traceback
import wave
import unreal

DIR = "/Game/Items/Loots/ExpOrb"
SAVED_OUT = os.path.join(unreal.Paths.project_saved_dir(), "ExpOrbAssetBuild.log")
WAV_TMP_DIR = os.path.join(unreal.Paths.project_saved_dir(), "TempAudio", "ExpOrb")

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary

log = []


def ensure_material(name):
    path = f"{DIR}/{name}"
    if eal.does_asset_exist(path):
        mat = unreal.load_asset(path)
    else:
        mat = at.create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew())
    assert mat is not None, f"创建材质失败: {path}"
    mel.delete_all_material_expressions(mat)
    return mat


def make_custom(mat, code, input_names, output_type, x, y, desc=""):
    node = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("output_type", output_type)
    if desc:
        node.set_editor_property("description", desc)
    node.set_editor_property("code", code)
    inputs = []
    for nm in input_names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", nm)
        inputs.append(ci)
    node.set_editor_property("inputs", inputs)
    return node


def make_vec_param(mat, name, rgba, x, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", unreal.LinearColor(rgba[0], rgba[1], rgba[2], rgba[3]))
    return p


def make_scalar_param(mat, name, val, x, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", float(val))
    return p


def finish_material(mat, name):
    mel.recompile_material(mat)
    ok = eal.save_loaded_asset(mat, only_if_is_dirty=False)
    assert ok, f"保存材质失败: {name}"
    log.append(f"OK Material: {DIR}/{name}")
    return mat


def build_core_material():
    mat = ensure_material("M_ExpOrb_Core")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", False)

    core_col = make_vec_param(mat, "CoreColor", (0.76, 1.0, 0.96, 1.0), -700, -320)
    body_col = make_vec_param(mat, "BodyColor", (0.03, 0.90, 0.70, 1.0), -700, -140)
    rim_col = make_vec_param(mat, "RimColor", (0.26, 1.0, 0.98, 1.0), -700, 40)
    phase = make_scalar_param(mat, "PhaseOffset", 0.0, -700, 220)
    charge = make_scalar_param(mat, "MagnetCharge", 0.0, -700, 320)
    breath_spd = make_scalar_param(mat, "BreathSpeed", 3.2, -700, 420)

    t_node = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -700, 520)
    lpos = mel.create_material_expression(mat, unreal.MaterialExpressionLocalPosition, -700, 620)
    nws = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -700, 720)
    camvec = mel.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -700, 820)

    emissive_hlsl = r"""
float3 dir = normalize(LocalPos + float3(1e-5, 0.0, 0.0));
float3 N = normalize(NormalWS);
float3 V = normalize(CameraVec);
float ndv = saturate(dot(N, V));

// 无缝 3D 等离子晶核旋流（基于 LocalPosition，完全无极点接缝且 LWC 安全）
float tFlow = Time * lerp(2.2, 5.4, MagnetCharge) + PhaseOffset;
float w1 = sin(dir.x * 5.8 + tFlow) * cos(dir.y * 5.4 - tFlow * 0.85) + sin(dir.z * 6.2 + tFlow * 1.15);
float w2 = cos((dir.x + dir.z) * 8.4 - tFlow * 1.45) * sin((dir.y - dir.x) * 7.6 + tFlow * 0.9);
float swirl = saturate(0.5 + 0.27 * w1 + 0.25 * w2);
float energyVein = smoothstep(0.28, 0.86, swirl);

// 层次分明：深邃高饱和晶液主体 + 紧凑炽亮星核 + 犀利电光菲涅尔描边（对抗 ACES 泛白）
float heart = pow(ndv, 3.8) * lerp(0.55, 1.0, energyVein);
float rim = pow(1.0 - ndv, 2.35);
float innerFlow = pow(ndv, 0.72) * energyVein;

float3 deepBody = BodyColor * (0.26 + 0.98 * innerFlow);
float3 col = lerp(deepBody, CoreColor, saturate(heart * 0.82));
col += RimColor * (rim * lerp(1.55, 2.65, MagnetCharge));
col = lerp(col, BodyColor * 0.65 + CoreColor * 0.75, MagnetCharge * 0.22);

// 双频有机呼吸脉动
float breath = 0.5 + 0.5 * sin(Time * BreathSpeed + PhaseOffset);
float micro = 0.5 + 0.5 * sin(Time * 11.2 + PhaseOffset * 2.9 + swirl * 3.6);
float pulse = lerp(0.84, 1.34, breath) * (0.92 + 0.16 * micro);
float hdrGain = lerp(2.2, 4.2, MagnetCharge) * pulse;
return col * hdrGain;
"""
    emissive = make_custom(
        mat,
        emissive_hlsl,
        ["CoreColor", "BodyColor", "RimColor", "PhaseOffset", "MagnetCharge", "BreathSpeed", "Time", "LocalPos", "NormalWS", "CameraVec"],
        unreal.CustomMaterialOutputType.CMOT_FLOAT3,
        -180,
        60,
        "ExpOrb Core Swirling Crystal Emissive",
    )

    mel.connect_material_expressions(core_col, "", emissive, "CoreColor")
    mel.connect_material_expressions(body_col, "", emissive, "BodyColor")
    mel.connect_material_expressions(rim_col, "", emissive, "RimColor")
    mel.connect_material_expressions(phase, "", emissive, "PhaseOffset")
    mel.connect_material_expressions(charge, "", emissive, "MagnetCharge")
    mel.connect_material_expressions(breath_spd, "", emissive, "BreathSpeed")
    mel.connect_material_expressions(t_node, "", emissive, "Time")
    mel.connect_material_expressions(lpos, "", emissive, "LocalPos")
    mel.connect_material_expressions(nws, "", emissive, "NormalWS")
    mel.connect_material_expressions(camvec, "", emissive, "CameraVec")
    mel.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    return finish_material(mat, "M_ExpOrb_Core")


def build_aura_material():
    mat = ensure_material("M_ExpOrb_Aura")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", False)

    aura_col = make_vec_param(mat, "AuraColor", (0.06, 0.88, 0.78, 1.0), -700, -180)
    phase = make_scalar_param(mat, "PhaseOffset", 0.0, -700, 0)
    charge = make_scalar_param(mat, "MagnetCharge", 0.0, -700, 100)
    t_node = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -700, 200)
    lpos = mel.create_material_expression(mat, unreal.MaterialExpressionLocalPosition, -700, 300)
    nws = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -700, 400)
    camvec = mel.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -700, 500)

    depth_fade = mel.create_material_expression(mat, unreal.MaterialExpressionDepthFade, -520, 620)
    depth_fade.set_editor_property("fade_distance_default", 22.0)

    aura_hlsl = r"""
float3 dir = normalize(LocalPos + float3(1e-5, 0.0, 0.0));
float3 N = normalize(NormalWS);
float3 V = normalize(CameraVec);
float ndv = saturate(dot(N, V));

// 柔边菲涅尔灵气罩：中空透亮、边缘发辉光且最外缘柔和过渡（绝无硬球切边）
float fres = pow(1.0 - ndv, 2.3) * smoothstep(0.04, 0.36, ndv);
float t = Time * lerp(2.6, 6.0, MagnetCharge) + PhaseOffset;
float wisp = 0.55 + 0.45 * sin(dir.z * 9.0 - t * 1.4 + sin(dir.x * 5.0 + dir.y * 5.0 + t));
float breath = lerp(0.75, 1.25, 0.5 + 0.5 * sin(Time * 3.2 + PhaseOffset + 1.1));
float intensity = fres * wisp * breath * lerp(1.35, 2.8, MagnetCharge) * saturate(DepthFadeVal);
return AuraColor * intensity;
"""
    custom = make_custom(
        mat,
        aura_hlsl,
        ["AuraColor", "PhaseOffset", "MagnetCharge", "Time", "LocalPos", "NormalWS", "CameraVec", "DepthFadeVal"],
        unreal.CustomMaterialOutputType.CMOT_FLOAT3,
        -160,
        120,
        "ExpOrb Translucent Fresnel Aura Shell",
    )
    mel.connect_material_expressions(aura_col, "", custom, "AuraColor")
    mel.connect_material_expressions(phase, "", custom, "PhaseOffset")
    mel.connect_material_expressions(charge, "", custom, "MagnetCharge")
    mel.connect_material_expressions(t_node, "", custom, "Time")
    mel.connect_material_expressions(lpos, "", custom, "LocalPos")
    mel.connect_material_expressions(nws, "", custom, "NormalWS")
    mel.connect_material_expressions(camvec, "", custom, "CameraVec")
    mel.connect_material_expressions(depth_fade, "", custom, "DepthFadeVal")
    mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    one = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -160, 460)
    one.set_editor_property("r", 1.0)
    mel.connect_material_property(one, "", unreal.MaterialProperty.MP_OPACITY)

    return finish_material(mat, "M_ExpOrb_Aura")


def build_halo_material():
    mat = ensure_material("M_ExpOrb_Halo")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    halo_col = make_vec_param(mat, "HaloColor", (0.05, 0.90, 0.72, 1.0), -700, -200)
    core_col = make_vec_param(mat, "CoreColor", (0.80, 1.0, 0.96, 1.0), -700, -20)
    phase = make_scalar_param(mat, "PhaseOffset", 0.0, -700, 160)
    charge = make_scalar_param(mat, "MagnetCharge", 0.0, -700, 260)
    t_node = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -700, 360)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -700, 460)
    depth_fade = mel.create_material_expression(mat, unreal.MaterialExpressionDepthFade, -700, 580)
    depth_fade.set_editor_property("fade_distance_default", 26.0)

    halo_hlsl = r"""
float2 p = (UV - 0.5) * 2.0;
float d = length(p);
float edgeMask = smoothstep(1.0, 0.32, d);

// 紧凑宝石体积光晕（衬托而非淹没晶核）+ 细腻锐利十字星芒
float softGlow = exp(-d * d * 12.5) * edgeMask * 0.62;
float outerHaze = exp(-d * d * 4.5) * edgeMask * 0.16;
float ax = abs(p.x);
float ay = abs(p.y);
float starMain = (exp(-ax * 38.0) * exp(-ay * 5.2) + exp(-ay * 38.0) * exp(-ax * 5.2)) * smoothstep(0.95, 0.15, d);
float2 pr = float2(p.x * 0.7071 - p.y * 0.7071, p.x * 0.7071 + p.y * 0.7071);
float starDiag = (exp(-abs(pr.x) * 46.0) * exp(-abs(pr.y) * 9.0) + exp(-abs(pr.y) * 46.0) * exp(-abs(pr.x) * 9.0)) * smoothstep(0.70, 0.12, d) * 0.42;

float breath = lerp(0.80, 1.24, 0.5 + 0.5 * sin(Time * 3.2 + PhaseOffset));
float twinkle = 0.78 + 0.34 * sin(Time * 8.5 + PhaseOffset * 2.1);

float3 col = HaloColor * (softGlow + outerHaze) + CoreColor * ((starMain + starDiag) * 0.68 * twinkle);
return col * breath * lerp(0.95, 2.05, MagnetCharge) * saturate(DepthFadeVal);
"""
    custom = make_custom(
        mat,
        halo_hlsl,
        ["HaloColor", "CoreColor", "PhaseOffset", "MagnetCharge", "Time", "UV", "DepthFadeVal"],
        unreal.CustomMaterialOutputType.CMOT_FLOAT3,
        -160,
        100,
        "ExpOrb Soft Volumetric Bloom and Star Glint",
    )
    mel.connect_material_expressions(halo_col, "", custom, "HaloColor")
    mel.connect_material_expressions(core_col, "", custom, "CoreColor")
    mel.connect_material_expressions(phase, "", custom, "PhaseOffset")
    mel.connect_material_expressions(charge, "", custom, "MagnetCharge")
    mel.connect_material_expressions(t_node, "", custom, "Time")
    mel.connect_material_expressions(uv, "", custom, "UV")
    mel.connect_material_expressions(depth_fade, "", custom, "DepthFadeVal")
    mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    one = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -160, 420)
    one.set_editor_property("r", 1.0)
    mel.connect_material_property(one, "", unreal.MaterialProperty.MP_OPACITY)

    return finish_material(mat, "M_ExpOrb_Halo")


def build_ring_material():
    mat = ensure_material("M_ExpOrb_Ring")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    ring_col = make_vec_param(mat, "RingColor", (0.48, 1.0, 0.92, 1.0), -700, -160)
    phase = make_scalar_param(mat, "PhaseOffset", 0.0, -700, 20)
    charge = make_scalar_param(mat, "MagnetCharge", 0.0, -700, 120)
    t_node = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -700, 220)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -700, 320)
    depth_fade = mel.create_material_expression(mat, unreal.MaterialExpressionDepthFade, -700, 440)
    depth_fade.set_editor_property("fade_distance_default", 16.0)

    ring_hlsl = r"""
float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float ang = atan2(p.y, p.x);

float ringSharp = exp(-pow(r - 0.74, 2.0) * 340.0);
float ringSoft = exp(-pow(r - 0.74, 2.0) * 48.0) * 0.34;
float edgeMask = smoothstep(0.98, 0.85, r);

// 双流星弧光沿轨道追逐旋转
float t = Time * lerp(3.4, 8.2, MagnetCharge) + PhaseOffset;
float comet = 0.28 + 0.72 * pow(0.5 + 0.5 * cos(ang * 2.0 - t), 2.2);
float fineSpark = 0.85 + 0.25 * sin(ang * 10.0 + t * 1.5);

float gain = (ringSharp * 1.65 + ringSoft) * comet * fineSpark * edgeMask * lerp(1.5, 3.2, MagnetCharge) * saturate(DepthFadeVal);
return RingColor * gain;
"""
    custom = make_custom(
        mat,
        ring_hlsl,
        ["RingColor", "PhaseOffset", "MagnetCharge", "Time", "UV", "DepthFadeVal"],
        unreal.CustomMaterialOutputType.CMOT_FLOAT3,
        -160,
        80,
        "ExpOrb Orbiting Energy Ring",
    )
    mel.connect_material_expressions(ring_col, "", custom, "RingColor")
    mel.connect_material_expressions(phase, "", custom, "PhaseOffset")
    mel.connect_material_expressions(charge, "", custom, "MagnetCharge")
    mel.connect_material_expressions(t_node, "", custom, "Time")
    mel.connect_material_expressions(uv, "", custom, "UV")
    mel.connect_material_expressions(depth_fade, "", custom, "DepthFadeVal")
    mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    one = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -160, 380)
    one.set_editor_property("r", 1.0)
    mel.connect_material_property(one, "", unreal.MaterialProperty.MP_OPACITY)

    return finish_material(mat, "M_ExpOrb_Ring")


def build_trail_material():
    mat = ensure_material("M_ExpOrb_Trail")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    trail_col = make_vec_param(mat, "TrailColor", (0.06, 0.90, 0.74, 1.0), -700, -180)
    core_col = make_vec_param(mat, "CoreColor", (0.85, 1.0, 0.98, 1.0), -700, 0)
    t_node = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -700, 180)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -700, 280)
    vcol = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -700, 400)

    trail_hlsl = r"""
float u = saturate(UV.x); // 0 = 头部, 1 = 尾尖
float v = saturate(UV.y); // 0..1 宽度
float across = sin(v * 3.14159265);
float coreSpine = pow(across, 5.2);
float outerSheath = pow(across, 1.65) * 0.52;

float headBlend = smoothstep(0.0, 0.06, u);
float tailFade = pow(1.0 - u, 1.45);
float flowWave = 0.74 + 0.26 * sin(u * 22.0 - Time * 24.0) * across;
float streak = 0.80 + 0.20 * cos(u * 38.0 - Time * 32.0 + v * 6.28318);

float3 baseCol = lerp(TrailColor, CoreColor, saturate(coreSpine * 0.88));
float strength = (coreSpine * 1.45 + outerSheath) * headBlend * tailFade * flowWave * streak * saturate(VertAlpha);
return baseCol * (strength * 3.2);
"""
    custom = make_custom(
        mat,
        trail_hlsl,
        ["TrailColor", "CoreColor", "Time", "UV", "VertAlpha"],
        unreal.CustomMaterialOutputType.CMOT_FLOAT3,
        -160,
        80,
        "ExpOrb Comet Energy Ribbon Trail",
    )
    mel.connect_material_expressions(trail_col, "", custom, "TrailColor")
    mel.connect_material_expressions(core_col, "", custom, "CoreColor")
    mel.connect_material_expressions(t_node, "", custom, "Time")
    mel.connect_material_expressions(uv, "", custom, "UV")
    mel.connect_material_expressions(vcol, "A", custom, "VertAlpha")
    mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    one = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -160, 380)
    one.set_editor_property("r", 1.0)
    mel.connect_material_property(one, "", unreal.MaterialProperty.MP_OPACITY)

    return finish_material(mat, "M_ExpOrb_Trail")


def build_burst_material():
    mat = ensure_material("M_ExpOrb_Burst")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    burst_col = make_vec_param(mat, "BurstColor", (0.45, 1.0, 0.94, 1.0), -700, -140)
    progress = make_scalar_param(mat, "Progress", 0.0, -700, 40)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -700, 160)

    burst_hlsl = r"""
float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float ang = atan2(p.y, p.x);
float t = saturate(Progress);

float targetR = lerp(0.16, 0.88, 1.0 - pow(1.0 - t, 2.0));
float ringCore = exp(-pow(r - targetR, 2.0) * lerp(360.0, 620.0, t));
float ringSoft = exp(-pow(r - targetR, 2.0) * 90.0) * 0.28;
float innerFlash = exp(-r * r * 18.0) * pow(1.0 - t, 2.8) * 1.3;
float rays = pow(0.5 + 0.5 * cos(ang * 8.0), 10.0) * exp(-pow(r - targetR * 0.94, 2.0) * 110.0) * 0.72;

float fade = pow(1.0 - t, 1.65) * smoothstep(1.0, 0.86, r);
float3 col = lerp(BurstColor, float3(1.0, 1.0, 1.0), saturate(ringCore * 0.6 + innerFlash * 0.6));
return col * ((ringCore * 2.5 + ringSoft + innerFlash + rays) * fade * 2.4);
"""
    custom = make_custom(
        mat,
        burst_hlsl,
        ["BurstColor", "Progress", "UV"],
        unreal.CustomMaterialOutputType.CMOT_FLOAT3,
        -160,
        40,
        "ExpOrb Chest Absorption Shockwave Ring",
    )
    mel.connect_material_expressions(burst_col, "", custom, "BurstColor")
    mel.connect_material_expressions(progress, "", custom, "Progress")
    mel.connect_material_expressions(uv, "", custom, "UV")
    mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    one = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -160, 320)
    one.set_editor_property("r", 1.0)
    mel.connect_material_property(one, "", unreal.MaterialProperty.MP_OPACITY)

    return finish_material(mat, "M_ExpOrb_Burst")


def build_mote_material():
    mat = ensure_material("M_ExpOrb_Mote")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", False)

    mote_col = make_vec_param(mat, "MoteColor", (0.70, 1.0, 0.95, 1.0), -600, -40)
    nws = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -600, 140)
    camvec = mel.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -600, 240)

    mote_hlsl = r"""
float ndv = saturate(dot(normalize(NormalWS), normalize(CameraVec)));
float core = pow(ndv, 1.25);
return lerp(MoteColor, float3(1.0, 1.0, 1.0), core * 0.65) * (core * 5.2 + 0.8);
"""
    custom = make_custom(
        mat,
        mote_hlsl,
        ["MoteColor", "NormalWS", "CameraVec"],
        unreal.CustomMaterialOutputType.CMOT_FLOAT3,
        -160,
        60,
        "ExpOrb Spark Mote",
    )
    mel.connect_material_expressions(mote_col, "", custom, "MoteColor")
    mel.connect_material_expressions(nws, "", custom, "NormalWS")
    mel.connect_material_expressions(camvec, "", custom, "CameraVec")
    mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    one = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -160, 320)
    one.set_editor_property("r", 1.0)
    mel.connect_material_property(one, "", unreal.MaterialProperty.MP_OPACITY)

    return finish_material(mat, "M_ExpOrb_Mote")


def write_wav(path, samples, sample_rate=44100):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        packed = bytearray()
        for s in samples:
            clamped = max(-0.98, min(0.98, s))
            packed.extend(struct.pack("<h", int(clamped * 32767.0)))
        wf.writeframes(bytes(packed))


def synthesize_audio_wavs():
    sr = 44100

    # 1. SFX_ExpOrb_Pickup.wav：通透水晶灵珠钟琴 + 丝绒低频手感脉冲（适合五声音阶连吸升调）
    dur_pick = 0.40
    n_pick = int(sr * dur_pick)
    pick_samples = []
    # 主音 C6(1046.5) + 纯五度 G6(1568.0) + 高八度 C7(2093.0) + 泛音闪烁 E7(2637.0)
    partials = [
        (1046.50, 0.44, 10.5),
        (1567.98, 0.24, 14.0),
        (2093.00, 0.19, 17.5),
        (2637.02, 0.11, 23.0),
        (3135.96, 0.06, 28.0),
    ]
    for i in range(n_pick):
        t = i / sr
        attack = 1.0 - math.exp(-t / 0.0028)
        v = 0.0
        for freq, amp, decay in partials:
            # 极微弱上升滑音，增强“被吸进去”的弹性爽感
            f_inst = freq * (1.0 + 0.018 * math.exp(-t * 36.0))
            v += amp * math.sin(2.0 * math.pi * f_inst * t) * math.exp(-t * decay)
        # 温润低中频触感脉冲（类似水滴/魂核入体的小震动）
        thump_f = 290.0 * (1.0 + 0.45 * math.exp(-t * 45.0))
        v += 0.26 * math.sin(2.0 * math.pi * thump_f * t) * math.exp(-t * 38.0)
        fade_out = 1.0 if t < dur_pick - 0.03 else max(0.0, (dur_pick - t) / 0.03)
        pick_samples.append(v * attack * fade_out * 0.85)
    pick_wav = os.path.join(WAV_TMP_DIR, "SFX_ExpOrb_Pickup.wav")
    write_wav(pick_wav, pick_samples, sr)

    # 2. SFX_ExpOrb_Spawn.wav：轻灵魔法星屑散落音（怪物爆球时轻声点缀）
    dur_spawn = 0.34
    n_spawn = int(sr * dur_spawn)
    spawn_samples = []
    notes = [
        (0.000, 587.33, 0.24),
        (0.022, 880.00, 0.22),
        (0.048, 1174.66, 0.20),
        (0.078, 1760.00, 0.14),
    ]
    for i in range(n_spawn):
        t = i / sr
        v = 0.0
        for onset, freq, amp in notes:
            dt = t - onset
            if dt > 0.0:
                env = (1.0 - math.exp(-dt / 0.003)) * math.exp(-dt * 18.0)
                v += amp * (math.sin(2.0 * math.pi * freq * dt) + 0.35 * math.sin(2.0 * math.pi * freq * 2.0 * dt)) * env
        fade_out = 1.0 if t < dur_spawn - 0.03 else max(0.0, (dur_spawn - t) / 0.03)
        spawn_samples.append(v * fade_out * 0.72)
    spawn_wav = os.path.join(WAV_TMP_DIR, "SFX_ExpOrb_Spawn.wav")
    write_wav(spawn_wav, spawn_samples, sr)

    return [pick_wav, spawn_wav]


def import_audio_assets(wav_paths):
    tasks = []
    for wav_path in wav_paths:
        task = unreal.AssetImportTask()
        task.filename = wav_path
        task.destination_path = DIR
        task.destination_name = os.path.splitext(os.path.basename(wav_path))[0]
        task.replace_existing = True
        task.automated = True
        task.save = True
        tasks.append(task)
    at.import_asset_tasks(tasks)
    for wav_path in wav_paths:
        asset_name = os.path.splitext(os.path.basename(wav_path))[0]
        asset_path = f"{DIR}/{asset_name}"
        assert eal.does_asset_exist(asset_path), f"音频导入失败: {asset_path}"
        asset = unreal.load_asset(asset_path)
        eal.save_loaded_asset(asset, only_if_is_dirty=False)
        log.append(f"OK Audio: {asset_path}")


def build_exp_orb_blueprint(mats):
    bp_path = f"{DIR}/BP_ExpOrb"
    parent_cls = unreal.load_class(None, "/Script/basic_tps.ExpOrbActor")
    assert parent_cls is not None, "找不到 /Script/basic_tps.ExpOrbActor（请先编译 basic_tpsEditor）"

    if eal.does_asset_exist(bp_path):
        bp = unreal.load_asset(bp_path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent_cls)
        bp = at.create_asset("BP_ExpOrb", DIR, unreal.Blueprint, factory)
        log.append("新建 BP_ExpOrb")

    gen_cls = eal.load_blueprint_class(bp_path)
    cdo = unreal.get_default_object(gen_cls)
    cdo.set_editor_property("core_material", mats["core"])
    cdo.set_editor_property("aura_material", mats["aura"])
    cdo.set_editor_property("halo_material", mats["halo"])
    cdo.set_editor_property("ring_material", mats["ring"])
    cdo.set_editor_property("trail_material", mats["trail"])
    cdo.set_editor_property("burst_material", mats["burst"])
    cdo.set_editor_property("mote_material", mats["mote"])

    cdo.get_editor_property("core_mesh").set_material(0, mats["core"])
    cdo.get_editor_property("aura_mesh").set_material(0, mats["aura"])
    cdo.get_editor_property("halo_plane").set_material(0, mats["halo"])
    cdo.get_editor_property("orbital_ring_mesh").set_material(0, mats["ring"])
    cdo.get_editor_property("burst_ring_mesh").set_material(0, mats["burst"])
    cdo.get_editor_property("spark_motes").set_material(0, mats["mote"])
    cdo.get_editor_property("trail_comp").set_editor_property("trail_material", mats["trail"])

    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    ok = eal.save_loaded_asset(bp, only_if_is_dirty=False)
    assert ok, "保存 BP_ExpOrb 失败"
    log.append(f"OK Blueprint: {bp_path}")


try:
    mats = {
        "core": build_core_material(),
        "aura": build_aura_material(),
        "halo": build_halo_material(),
        "ring": build_ring_material(),
        "trail": build_trail_material(),
        "burst": build_burst_material(),
        "mote": build_mote_material(),
    }
    wavs = synthesize_audio_wavs()
    import_audio_assets(wavs)
    build_exp_orb_blueprint(mats)
    log.append("ALL_OK")
except Exception:
    log.append("FATAL:\n" + traceback.format_exc())
    raise
finally:
    with open(SAVED_OUT, "w", encoding="utf-8") as f:
        f.write("\n".join(log))
    for line in log:
        unreal.log("[ExpOrbSetup] " + line)
