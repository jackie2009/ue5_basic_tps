# -*- coding: utf-8 -*-
"""
构建高品质肉鸽金币掉落资产（复用 AExpOrbActor 体系，可幂等重复执行）：
  /Game/Items/Loots/GoldOrb/M_GoldOrb_Coin     锻造浮雕金属金币材质（滚花币边 + 浮雕徽章 + 扫光高光 + 呼吸与磁吸耀金过载）
  /Game/Items/Loots/GoldOrb/SFX_GoldOrb_Spawn  金币爆出清脆撒落音效
  /Game/Items/Loots/GoldOrb/SFX_GoldOrb_Pickup 金币吸收清脆金属叮当音（供连吸升调）
  /Game/Items/Loots/GoldOrb/BP_GoldOrb         继承 C++ AExpOrbActor（PayloadType=Gold，竖立旋转金币形态与暖金光效）
"""
import math
import os
import struct
import traceback
import wave
import unreal

DIR = "/Game/Items/Loots/GoldOrb"
EXP_DIR = "/Game/Items/Loots/ExpOrb"
SAVED_OUT = os.path.join(unreal.Paths.project_saved_dir(), "GoldOrbAssetBuild.log")
WAV_TMP_DIR = os.path.join(unreal.Paths.project_saved_dir(), "TempAudio", "GoldOrb")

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


def build_coin_material():
    mat = ensure_material("M_GoldOrb_Coin")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", False)

    core_col = make_vec_param(mat, "CoreColor", (1.0, 0.97, 0.72, 1.0), -700, -320)
    body_col = make_vec_param(mat, "BodyColor", (1.0, 0.74, 0.08, 1.0), -700, -140)
    rim_col = make_vec_param(mat, "RimColor", (1.0, 0.90, 0.28, 1.0), -700, 40)
    phase = make_scalar_param(mat, "PhaseOffset", 0.0, -700, 220)
    charge = make_scalar_param(mat, "MagnetCharge", 0.0, -700, 320)
    breath_spd = make_scalar_param(mat, "BreathSpeed", 3.2, -700, 420)

    t_node = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -700, 520)
    lpos = mel.create_material_expression(mat, unreal.MaterialExpressionLocalPosition, -700, 620)
    nws = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -700, 720)
    camvec = mel.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, -700, 820)

    coin_hlsl = r"""
// BasicShapes/Cylinder 局部坐标: X,Y in [-50,50], Z in [-50,50]
float2 fp = LocalPos.xy / 50.0;
float fz = abs(LocalPos.z) / 50.0;
float r = length(fp);
float ang = atan2(fp.y, fp.x);

float3 N = normalize(NormalWS);
float3 V = normalize(CameraVec);
float ndv = saturate(dot(N, V));

// 判断硬币表面 vs 滚花侧边
float isFace = smoothstep(0.86, 0.95, fz);

// 1. 滚花硬币侧边（32 齿锻造防滑纹 + 金属棱光）
float edgeRidges = 0.74 + 0.26 * sin(ang * 32.0);
float edgeShade = edgeRidges * (0.72 + 0.48 * pow(1.0 - ndv, 1.4));

// 2. 硬币双面浮雕：厚实外框边沿 + 凹陷币面底色 + 16珠点内环 + 皇家菱星徽章
float outerRim = smoothstep(0.75, 0.82, r);
float rimBevel = exp(-pow(r - 0.79, 2.0) * 650.0);
float beadRing = exp(-pow(r - 0.66, 2.0) * 900.0) * (0.45 + 0.55 * pow(0.5 + 0.5 * cos(ang * 16.0), 3.0));

// 四角皇家星徽 + 中心菱形浮雕
float ax = abs(fp.x);
float ay = abs(fp.y);
float starDist = min(ax * 2.2 + ay * 0.62, ay * 2.2 + ax * 0.62);
float starEmblem = 1.0 - smoothstep(0.46, 0.53, starDist);
float innerDiamond = 1.0 - smoothstep(0.20, 0.25, ax + ay);
float emblem = saturate(max(starEmblem, innerDiamond));
float emblemBevel = exp(-pow(starDist - 0.49, 2.0) * 420.0);

// 币面明暗层次（凹底暖铜金 -> 浮雕亮皇家金 -> 棱线香槟金高光）
float faceRelief = lerp(0.36, 0.96, saturate(outerRim + emblem * 0.88 + beadRing * 0.7));
// 伪浮雕定向立体受光（左上亮、右下微暗）
float reliefTilt = saturate(0.55 + 0.45 * (fp.x * 0.7 + fp.y * 0.7));
faceRelief *= lerp(0.78, 1.18, reliefTilt);
faceRelief += (rimBevel * 0.48 + emblemBevel * 0.42);

float surfaceVal = lerp(edgeShade, faceRelief, isFace);

// 3. 动态金属反光与扫光（自旋时闪出真正黄金的流动镜面高光）
float3 L1 = normalize(float3(0.45, 0.35, 0.82));
float3 H1 = normalize(L1 + V);
float specBroad = pow(saturate(dot(N, H1)), 9.0);
float specSharp = pow(saturate(dot(N, H1)), 36.0);

// 斜向扫光带（随时间周期划过币面）
float sweepPos = frac(Time * 0.55 + PhaseOffset * 0.17) * 3.4 - 1.7;
float sweepBand = exp(-pow((fp.x + fp.y) - sweepPos, 2.0) * 14.0) * isFace;

// 菲涅尔暖金轮廓光
float fres = pow(1.0 - ndv, 2.15);

// 4. 色彩合成：深琥珀古铜凹槽 -> 饱满皇家纯金主体 -> 炽亮香槟金高光
float3 bronzeShadow = BodyColor * float3(0.48, 0.30, 0.08);
float3 col = lerp(bronzeShadow, BodyColor * 1.18, saturate(surfaceVal));
col += RimColor * (fres * lerp(0.95, 1.85, MagnetCharge) + specBroad * 0.58);
col += CoreColor * (specSharp * 1.25 + sweepBand * 0.95);
col = lerp(col, CoreColor * 1.15 + RimColor * 0.35, MagnetCharge * 0.25);

// 有机呼吸与磁吸耀金增幅
float breath = 0.5 + 0.5 * sin(Time * BreathSpeed + PhaseOffset);
float pulse = lerp(0.88, 1.24, breath);
float hdrGain = lerp(1.95, 3.65, MagnetCharge) * pulse;
return col * hdrGain;
"""
    emissive = make_custom(
        mat,
        coin_hlsl,
        ["CoreColor", "BodyColor", "RimColor", "PhaseOffset", "MagnetCharge", "BreathSpeed", "Time", "LocalPos", "NormalWS", "CameraVec"],
        unreal.CustomMaterialOutputType.CMOT_FLOAT3,
        -180,
        60,
        "GoldOrb Embossed Forged Metallic Coin Emissive",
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

    mel.recompile_material(mat)
    ok = eal.save_loaded_asset(mat, only_if_is_dirty=False)
    assert ok, "保存 M_GoldOrb_Coin 失败"
    log.append(f"OK Material: {DIR}/M_GoldOrb_Coin")
    return mat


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


def synthesize_gold_wavs():
    sr = 44100

    # 1. SFX_GoldOrb_Pickup.wav：真实清脆金属金币“叮铃”撞击 + 亮金余韵
    dur_pick = 0.36
    n_pick = int(sr * dur_pick)
    pick_samples = []
    # 金属硬币非整数泛音比 (1 : 1.56 : 2.38 : 3.24) 呈现 unmistakable 金币质感
    partials = [
        (2180.0, 0.38, 12.5),
        (3405.0, 0.27, 15.5),
        (5190.0, 0.18, 21.0),
        (7060.0, 0.10, 27.0),
        (1090.0, 0.16, 18.0),  # 轻微低八度金属厚实度
    ]
    for i in range(n_pick):
        t = i / sr
        attack = 1.0 - math.exp(-t / 0.0014)
        v = 0.0
        for freq, amp, decay in partials:
            # 极轻微双击颤动模拟硬币落袋碰撞
            ring = math.sin(2.0 * math.pi * freq * t)
            v += amp * ring * math.exp(-t * decay)
        # 25ms 后补一下极轻的二次小回响（像钱袋里金币相碰）
        if t > 0.028:
            dt = t - 0.028
            v += 0.22 * (math.sin(2.0 * math.pi * 2750.0 * dt) + 0.6 * math.sin(2.0 * math.pi * 4320.0 * dt)) * math.exp(-dt * 26.0)
        fade = 1.0 if t < dur_pick - 0.025 else max(0.0, (dur_pick - t) / 0.025)
        pick_samples.append(v * attack * fade * 0.85)
    pick_wav = os.path.join(WAV_TMP_DIR, "SFX_GoldOrb_Pickup.wav")
    write_wav(pick_wav, pick_samples, sr)

    # 2. SFX_GoldOrb_Spawn.wav：一串金币清脆撒落（3 声错峰微碰撞）
    dur_spawn = 0.34
    n_spawn = int(sr * dur_spawn)
    spawn_samples = []
    clinks = [
        (0.000, 2050.0, 0.24),
        (0.036, 2520.0, 0.22),
        (0.078, 2980.0, 0.20),
    ]
    for i in range(n_spawn):
        t = i / sr
        v = 0.0
        for onset, base_f, amp in clinks:
            dt = t - onset
            if dt > 0.0:
                env = (1.0 - math.exp(-dt / 0.0015)) * math.exp(-dt * 24.0)
                v += amp * (
                    math.sin(2.0 * math.pi * base_f * dt)
                    + 0.65 * math.sin(2.0 * math.pi * base_f * 1.56 * dt)
                    + 0.38 * math.sin(2.0 * math.pi * base_f * 2.38 * dt)
                ) * env
        fade = 1.0 if t < dur_spawn - 0.025 else max(0.0, (dur_spawn - t) / 0.025)
        spawn_samples.append(v * fade * 0.78)
    spawn_wav = os.path.join(WAV_TMP_DIR, "SFX_GoldOrb_Spawn.wav")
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


def make_style(core, body, rim, aura, scale, trail_w, light_i, light_r, motes, ring):
    s = unreal.ExpOrbVisualStyle()
    s.set_editor_property("core_color", unreal.LinearColor(*core))
    s.set_editor_property("body_color", unreal.LinearColor(*body))
    s.set_editor_property("rim_color", unreal.LinearColor(*rim))
    s.set_editor_property("aura_color", unreal.LinearColor(*aura))
    s.set_editor_property("base_mesh_scale", float(scale))
    s.set_editor_property("trail_width", float(trail_w))
    s.set_editor_property("light_intensity", float(light_i))
    s.set_editor_property("light_radius", float(light_r))
    s.set_editor_property("mote_count", int(motes))
    s.set_editor_property("show_orbital_ring", bool(ring))
    return s


def build_gold_orb_blueprint(coin_mat):
    bp_path = f"{DIR}/BP_GoldOrb"
    parent_cls = unreal.load_class(None, "/Script/basic_tps.ExpOrbActor")
    assert parent_cls is not None, "找不到 /Script/basic_tps.ExpOrbActor（请先编译 basic_tpsEditor）"

    if eal.does_asset_exist(bp_path):
        bp = unreal.load_asset(bp_path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent_cls)
        bp = at.create_asset("BP_GoldOrb", DIR, unreal.Blueprint, factory)
        log.append("新建 BP_GoldOrb")

    # 复用已构建的通用星芒/轨道环/拖尾/冲击波/星尘材质
    halo_mat = unreal.load_asset(f"{EXP_DIR}/M_ExpOrb_Halo")
    ring_mat = unreal.load_asset(f"{EXP_DIR}/M_ExpOrb_Ring")
    trail_mat = unreal.load_asset(f"{EXP_DIR}/M_ExpOrb_Trail")
    burst_mat = unreal.load_asset(f"{EXP_DIR}/M_ExpOrb_Burst")
    mote_mat = unreal.load_asset(f"{EXP_DIR}/M_ExpOrb_Mote")
    aura_mat = unreal.load_asset(f"{EXP_DIR}/M_ExpOrb_Aura")
    cyl_mesh = unreal.load_asset("/Engine/BasicShapes/Cylinder")
    assert all([halo_mat, ring_mat, trail_mat, burst_mat, mote_mat, cyl_mesh]), "缺少前置 ExpOrb 材质或 Cylinder"

    gen_cls = eal.load_blueprint_class(bp_path)
    cdo = unreal.get_default_object(gen_cls)

    # 金币载体与立体硬币形态配置
    cdo.set_editor_property("payload_type", unreal.ExpOrbPayloadType.GOLD)
    cdo.set_editor_property("core_mesh_aspect_scale", unreal.Vector(1.0, 1.0, 0.20))
    cdo.set_editor_property("core_mesh_base_rotation", unreal.Rotator(0.0, 0.0, 90.0))
    cdo.set_editor_property("use_aura_shell", False)
    cdo.set_editor_property("hover_spin_speed", 220.0)
    cdo.set_editor_property("stretch_on_magnetize", False)

    # 三档暖金色系（铜金小币 -> 皇家纯金币 -> 耀日大金勋章）
    small_style = make_style(
        core=(1.0, 0.96, 0.66, 1.0),
        body=(1.0, 0.70, 0.08, 1.0),
        rim=(1.0, 0.88, 0.24, 1.0),
        aura=(1.0, 0.72, 0.14, 1.0),
        scale=0.165,
        trail_w=12.0,
        light_i=16.0,
        light_r=160.0,
        motes=2,
        ring=False,
    )
    med_style = make_style(
        core=(1.0, 0.98, 0.74, 1.0),
        body=(1.0, 0.77, 0.06, 1.0),
        rim=(1.0, 0.92, 0.30, 1.0),
        aura=(1.0, 0.78, 0.16, 1.0),
        scale=0.22,
        trail_w=17.0,
        light_i=26.0,
        light_r=205.0,
        motes=3,
        ring=False,
    )
    large_style = make_style(
        core=(1.0, 0.99, 0.84, 1.0),
        body=(1.0, 0.62, 0.03, 1.0),
        rim=(1.0, 0.86, 0.18, 1.0),
        aura=(1.0, 0.70, 0.12, 1.0),
        scale=0.285,
        trail_w=24.0,
        light_i=44.0,
        light_r=260.0,
        motes=5,
        ring=True,
    )
    cdo.set_editor_property("small_style", small_style)
    cdo.set_editor_property("medium_style", med_style)
    cdo.set_editor_property("large_style", large_style)

    # 材质槽绑定
    cdo.set_editor_property("core_material", coin_mat)
    cdo.set_editor_property("aura_material", aura_mat)
    cdo.set_editor_property("halo_material", halo_mat)
    cdo.set_editor_property("ring_material", ring_mat)
    cdo.set_editor_property("trail_material", trail_mat)
    cdo.set_editor_property("burst_material", burst_mat)
    cdo.set_editor_property("mote_material", mote_mat)

    # 组件直接配置（蓝图视口打开即见立姿浮雕金币）
    core_mesh = cdo.get_editor_property("core_mesh")
    core_mesh.set_static_mesh(cyl_mesh)
    core_mesh.set_relative_scale3d(unreal.Vector(0.22, 0.22, 0.044))
    core_mesh.set_relative_rotation(unreal.Rotator(0.0, 0.0, 90.0), False, False)
    core_mesh.set_material(0, coin_mat)

    cdo.get_editor_property("aura_mesh").set_visibility(False)
    cdo.get_editor_property("halo_plane").set_material(0, halo_mat)
    cdo.get_editor_property("orbital_ring_mesh").set_material(0, ring_mat)
    cdo.get_editor_property("burst_ring_mesh").set_material(0, burst_mat)
    cdo.get_editor_property("spark_motes").set_material(0, mote_mat)
    cdo.get_editor_property("trail_comp").set_editor_property("trail_material", trail_mat)

    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    ok = eal.save_loaded_asset(bp, only_if_is_dirty=False)
    assert ok, "保存 BP_GoldOrb 失败"
    log.append(f"OK Blueprint: {bp_path}")


try:
    coin_mat = build_coin_material()
    wavs = synthesize_gold_wavs()
    import_audio_assets(wavs)
    build_gold_orb_blueprint(coin_mat)
    log.append("ALL_OK")
except Exception:
    log.append("FATAL:\n" + traceback.format_exc())
    raise
finally:
    with open(SAVED_OUT, "w", encoding="utf-8") as f:
        f.write("\n".join(log))
    for line in log:
        unreal.log("[GoldOrbSetup] " + line)
