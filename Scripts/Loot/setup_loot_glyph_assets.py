# -*- coding: utf-8 -*-
"""
地面装备掉落物（BP_Loot）的圣光符号表现资产，在编辑器里执行，可重复执行：
  py "/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Scripts/Loot/setup_loot_glyph_assets.py"

  /Game/Items/Loots/Glyph/SM_LootGlyph_*   符号化 lowpoly 模型（需要导入时由 gen_loot_glyphs.py 临时生成 OBJ）
  /Game/Items/Loots/Glyph/M_LootGlyph      金色圣光半透明材质（棱面明暗 + 菲涅尔品质色描边 + 上扫光 + 全息扫描线 + 自下而上显形）
  /Game/Items/Loots/Glyph/M_LootSigil      地面法阵（双环 + 符文刻度 + 反转六芒星 + 落地盖章冲击环）
  /Game/Items/Loots/Glyph/M_LootPillar     品质光柱（柔和中心 + 上升脉冲，上下两端淡出）
  /Game/Items/Loots/Glyph/SFX_Loot_*       程序合成音效：落地、稀有落地、拾取、背包满
结果写到 Saved/LootGlyphAssetBuild.txt
模型和音效已存在时跳过导入（BP_Loot 引用着它们，带 replace_existing 重新导入会让编辑器崩溃）；
要重新导入，先在内容浏览器删掉对应资产，或把 FORCE_REIMPORT 改成 True 后在没有打开任何引用它们的关卡/蓝图时执行。
"""
import math
import os
import random
import runpy
import struct
import tempfile
import traceback
import wave
import unreal

DIR = "/Game/Items/Loots/Glyph"
PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
GLYPH_GENERATOR = os.path.join(PROJECT, "Scripts", "Loot", "gen_loot_glyphs.py")
SAVED_OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "LootGlyphAssetBuild.txt")
WAV_TMP_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "TempAudio", "LootGlyph")
FORCE_REIMPORT = False
GLYPHS = ["Generic", "Sword", "Axe", "Mace", "Hammer", "Scepter", "Shield", "Helmet", "Armor", "Gloves", "Boots", "Belt", "Ring", "Amulet"]

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
log = []


# ------------------------------------------------------------ 材质工具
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
    node.set_editor_property("description", desc)
    node.set_editor_property("code", code)
    inputs = []
    for nm in input_names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", nm)
        inputs.append(ci)
    node.set_editor_property("inputs", inputs)
    return node


def vec_param(mat, name, rgba, x, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", unreal.LinearColor(*rgba))
    return p


def scalar_param(mat, name, val, x, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", float(val))
    return p


def mask(mat, src, r, g, b, a, x, y):
    m = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x, y)
    m.set_editor_property("r", r)
    m.set_editor_property("g", g)
    m.set_editor_property("b", b)
    m.set_editor_property("a", a)
    mel.connect_material_expressions(src, "", m, "")
    return m


def wire(mat, custom, sources):
    for name, node in sources.items():
        mel.connect_material_expressions(node, "", custom, name)


def finish(mat, name):
    mel.recompile_material(mat)
    assert eal.save_loaded_asset(mat, only_if_is_dirty=False), f"保存失败 {name}"
    log.append(f"OK Material: {DIR}/{name}")
    return mat


def common_nodes(mat, x=-900):
    return {
        "Time": mel.create_material_expression(mat, unreal.MaterialExpressionTime, x, 600),
        "LocalPos": mel.create_material_expression(mat, unreal.MaterialExpressionLocalPosition, x, 700),
        "NormalWS": mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, x, 800),
        "CameraVec": mel.create_material_expression(mat, unreal.MaterialExpressionCameraVectorWS, x, 900),
    }


GLYPH_HLSL = r"""
float3 N = normalize(NormalWS);
float3 V = normalize(CameraVec);
float ndv = abs(dot(N, V));
float rim = pow(1.0 - ndv, 2.0);
float h = saturate((LocalPos.z - MinZ) / max(MaxZ - MinZ, 1.0));

// 固定方向的棱面明暗：lowpoly 每个面亮度不同，模型轮廓更好认
float3 L = normalize(float3(0.35, -0.45, 0.82));
float facet = 0.5 + 0.5 * saturate(dot(N, L));

// 全息扫描线（模型局部坐标，向上流动）
float scanF = frac(LocalPos.z * 0.22 - Time * 0.9 + Phase);
float scan = smoothstep(0.0, 0.06, scanF) * (1.0 - smoothstep(0.10, 0.18, scanF));

// 自下而上的圣光扫光，约 2.6 秒一次
float sweepPos = frac(Time * 0.38 + Phase * 0.1) * 1.8 - 0.4;
float sheen = exp(-pow((h - sweepPos) * 7.0, 2.0));

// 轻微闪烁，让它更“虚”
float flick = 0.93 + 0.07 * sin(Time * 23.0 + Phase * 3.1) * sin(Time * 7.3 + Phase);

// 显形：只显示 h < edge 的部分，边缘一道品质色亮线
float edge = Reveal * 1.15 - 0.05;
float revealMask = 1.0 - smoothstep(edge - 0.06, edge, h);
float revealLine = exp(-pow((h - edge) * 18.0, 2.0)) * (1.0 - step(1.0, Reveal));

float3 gold = BaseColor.rgb;
float3 col = gold * facet * 1.25;
col += lerp(gold, AccentColor.rgb, 0.6) * rim * 2.0;
col += float3(1.0, 0.82, 0.5) * sheen * 1.5;
col += gold * scan * 0.5;
col += AccentColor.rgb * revealLine * 6.0;
col *= Intensity * flick * (1.0 + Highlight * 0.75);
col = lerp(col, float3(2.6, 1.8, 0.9), saturate(Flash) * 0.7);
col = lerp(col, float3(3.2, 0.25, 0.12), saturate(Deny) * 0.85);

float a = saturate(0.55 + rim * 0.45 + sheen * 0.3 + scan * 0.1 + Highlight * 0.1 + Flash * 0.3);
a = saturate(a * revealMask + revealLine) * saturate(Opacity);
return float4(col, a);
"""


def build_glyph_material():
    mat = ensure_material("M_LootGlyph")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", False)
    src = {
        "BaseColor": vec_param(mat, "BaseColor", (1.0, 0.58, 0.16, 1.0), -900, -400),
        "AccentColor": vec_param(mat, "AccentColor", (1.0, 0.60, 0.18, 1.0), -900, -250),
        "Intensity": scalar_param(mat, "Intensity", 1.0, -900, -100),
        "Reveal": scalar_param(mat, "Reveal", 1.05, -900, -20),
        "Flash": scalar_param(mat, "Flash", 0.0, -900, 60),
        "Highlight": scalar_param(mat, "Highlight", 0.0, -900, 140),
        "Deny": scalar_param(mat, "Deny", 0.0, -900, 220),
        "Opacity": scalar_param(mat, "Opacity", 1.0, -900, 300),
        "MinZ": scalar_param(mat, "MinZ", -30.0, -900, 380),
        "MaxZ": scalar_param(mat, "MaxZ", 30.0, -900, 460),
        "Phase": scalar_param(mat, "Phase", 0.0, -900, 540),
    }
    src.update(common_nodes(mat, -1150))
    custom = make_custom(mat, GLYPH_HLSL, list(src.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT4, -400, 100, "Loot Holy Glyph")
    wire(mat, custom, src)
    rgb = mask(mat, custom, True, True, True, False, -150, 40)
    alpha = mask(mat, custom, False, False, False, True, -150, 200)
    mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    return finish(mat, "M_LootGlyph")


SIGIL_HLSL = r"""
float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float ang = atan2(p.y, p.x);
const float TAU = 6.2831853;

float aOut = ang + Spin;
float aIn = ang - Spin * 1.6;

#define RING(rr, w) exp(-pow((r - (rr)) / (w), 2.0))
float rings = RING(0.93, 0.016) + RING(0.84, 0.010) * 0.85 + RING(0.50, 0.010) * 0.8 + RING(0.20, 0.010) * 0.6;

// 符文刻度：外环之间一圈长短不一的刻痕
float cell = aOut * 18.0 / TAU;
float id = floor(cell);
float f = frac(cell);
float len = 0.35 + 0.45 * frac(sin(id * 12.9898) * 43758.5453);
float dash = smoothstep(0.08, 0.14, f) * (1.0 - smoothstep(0.08 + len * 0.8, 0.14 + len * 0.8, f));
float band = smoothstep(0.855, 0.865, r) * (1.0 - smoothstep(0.905, 0.915, r));
float runes = dash * band;

// 反转的六芒星（两个三角形）
float sector = TAU / 3.0;
float a1 = fmod(aIn + TAU * 4.0, sector) - sector * 0.5;
float a2 = fmod(aIn + sector * 0.5 + TAU * 4.0, sector) - sector * 0.5;
float d1 = r * cos(a1) - 0.84 * 0.5;
float d2 = r * cos(a2) - 0.84 * 0.5;
float star = (exp(-pow(d1 / 0.010, 2.0)) + exp(-pow(d2 / 0.010, 2.0))) * (1.0 - smoothstep(0.83, 0.85, r));

// 内圈放射细线
float spokes = pow(abs(cos(aOut * 6.0)), 60.0) * smoothstep(0.21, 0.25, r) * (1.0 - smoothstep(0.46, 0.50, r)) * 0.5;

float pool = exp(-r * r * 5.0) * 0.45;
float halo = exp(-pow((r - 0.92) / 0.13, 2.0)) * 0.28;

// 落地盖章：一圈向外扩散的冲击环 + 整体闪亮
float st = saturate(Stamp);
float on = step(0.0001, Stamp) * (1.0 - st);
float shockR = lerp(0.25, 1.0, 1.0 - pow(1.0 - st, 3.0));
float shock = exp(-pow((r - shockR) / lerp(0.03, 0.09, st), 2.0)) * on * 2.5;
float burst = 1.0 + 2.2 * on * on;

float lines = rings + runes * 0.9 + star * 0.8 + spokes;
float3 lineCol = lerp(BaseColor.rgb, Color.rgb, 0.45);
float3 col = lineCol * lines * 1.3 + Color.rgb * (pool * 0.6 + halo * 0.6) + lerp(Color.rgb, float3(1.0, 0.9, 0.7), 0.5) * shock;
float breathe = 0.85 + 0.15 * sin(Time * 2.4);
col *= Appear * burst * breathe * (1.0 + Highlight * 0.9);
col *= 1.0 - smoothstep(0.97, 1.0, r);
return col;
"""


def build_sigil_material():
    mat = ensure_material("M_LootSigil")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    src = {
        "Color": vec_param(mat, "Color", (1.0, 0.60, 0.18, 1.0), -900, -300),
        "BaseColor": vec_param(mat, "BaseColor", (1.0, 0.70, 0.30, 1.0), -900, -150),
        "Appear": scalar_param(mat, "Appear", 1.0, -900, 0),
        "Stamp": scalar_param(mat, "Stamp", 1.0, -900, 80),
        "Highlight": scalar_param(mat, "Highlight", 0.0, -900, 160),
        "Spin": scalar_param(mat, "Spin", 0.0, -900, 240),
        "UV": mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -900, 320),
        "Time": mel.create_material_expression(mat, unreal.MaterialExpressionTime, -900, 400),
    }
    custom = make_custom(mat, SIGIL_HLSL, list(src.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT3, -400, 60, "Loot Ground Sigil")
    wire(mat, custom, src)
    mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    return finish(mat, "M_LootSigil")


PILLAR_HLSL = r"""
float3 N = normalize(NormalWS);
float3 V = normalize(CameraVec);
float ndv = abs(dot(N, V));
float h = saturate((LocalPos.z - MinZ) / max(MaxZ - MinZ, 1.0));
float core = pow(ndv, 2.5);
float vfade = smoothstep(0.0, 0.06, h) * pow(1.0 - h, 1.6);
float streak = 0.78 + 0.22 * sin(h * 30.0 - Time * 7.0 + atan2(LocalPos.y, LocalPos.x) * 3.0);
float rise = frac(h * 2.0 - Time * 0.8);
float pulse = smoothstep(0.0, 0.25, rise) * (1.0 - smoothstep(0.25, 0.55, rise));
float3 col = Color.rgb * core * 1.0 * streak * (1.0 + pulse * 0.7) + float3(1.0, 0.9, 0.7) * pow(core, 5.0) * 0.3;
return col * vfade * Intensity * saturate(DepthFadeVal);
"""


def build_pillar_material():
    mat = ensure_material("M_LootPillar")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", False)
    depth = mel.create_material_expression(mat, unreal.MaterialExpressionDepthFade, -900, 420)
    depth.set_editor_property("fade_distance_default", 24.0)
    src = {
        "Color": vec_param(mat, "Color", (1.0, 0.60, 0.18, 1.0), -900, -200),
        "Intensity": scalar_param(mat, "Intensity", 1.0, -900, -50),
        "MinZ": scalar_param(mat, "MinZ", -50.0, -900, 50),
        "MaxZ": scalar_param(mat, "MaxZ", 50.0, -900, 130),
        "DepthFadeVal": depth,
    }
    src.update(common_nodes(mat, -1150))
    custom = make_custom(mat, PILLAR_HLSL, list(src.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT3, -400, 60, "Loot Quality Pillar")
    wire(mat, custom, src)
    mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    return finish(mat, "M_LootPillar")


# ------------------------------------------------------------ 模型
def import_glyph_meshes(glyph_mat):
    pending = [g for g in GLYPHS if FORCE_REIMPORT or not eal.does_asset_exist(f"{DIR}/SM_LootGlyph_{g}")]
    if not pending:
        log.append("模型已存在，跳过导入")
        return

    generate = runpy.run_path(GLYPH_GENERATOR)["write_glyph"]
    with tempfile.TemporaryDirectory(prefix="ue_loot_glyphs_") as obj_dir:
        tasks = []
        for g in pending:
            t = unreal.AssetImportTask()
            t.filename = generate(g, obj_dir)
            t.destination_path = DIR
            t.destination_name = f"SM_LootGlyph_{g}"
            t.replace_existing = True
            t.automated = True
            t.save = True
            tasks.append(t)
        at.import_asset_tasks(tasks)

    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for g in GLYPHS:
        path = f"{DIR}/SM_LootGlyph_{g}"
        assert eal.does_asset_exist(path), f"模型导入失败: {path}"
        mesh = unreal.load_asset(path)
        try:
            ns = mesh.get_editor_property("nanite_settings")
            ns.set_editor_property("enabled", False)
            mesh.set_editor_property("nanite_settings", ns)
        except Exception as e:  # noqa
            log.append(f"  nanite 设置跳过 {g}: {e}")
        try:
            bs = sms.get_lod_build_settings(mesh, 0)
            bs.set_editor_property("recompute_normals", False)
            bs.set_editor_property("recompute_tangents", True)
            bs.set_editor_property("generate_lightmap_u_vs", False)
            sms.set_lod_build_settings(mesh, 0, bs)
        except Exception as e:  # noqa
            log.append(f"  build settings 跳过 {g}: {e}")
        try:
            sms.remove_collisions(mesh)
        except Exception:
            pass
        for i in range(max(1, len(mesh.get_editor_property("static_materials")))):
            try:
                mesh.set_material(i, glyph_mat)
            except Exception as e:  # noqa
                log.append(f"  材质槽 {i} 设置失败 {g}: {e}")
        eal.save_loaded_asset(mesh, only_if_is_dirty=False)
        box = mesh.get_bounding_box()
        size = box.max - box.min
        log.append(f"OK Mesh {g}: size=({size.x:.1f}, {size.y:.1f}, {size.z:.1f}) min_z={box.min.z:.1f} max_z={box.max.z:.1f}")
        if g == "Sword" and not (size.z > size.x and size.z > size.y):
            log.append("AXIS_WARNING: 剑的最长边不是 Z，OBJ 导入坐标轴不对")
    extra = [a for a in eal.list_assets(DIR, recursive=True, include_folder=False)
             if not any(k in a for k in ("SM_LootGlyph_", "M_LootGlyph", "M_LootSigil", "M_LootPillar", "SFX_Loot_"))]
    if extra:
        log.append("导入时多出来的资产（检查后可删）: " + ", ".join(extra))


# ------------------------------------------------------------ 音效
SR = 44100


def write_wav(path, samples):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    peak = max(1e-6, max(abs(s) for s in samples))
    gain = min(1.0, 0.92 / peak)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, s * gain)) * 32767)) for s in samples))


def env_ad(t, attack, decay):
    return (1.0 - math.exp(-t / attack)) * math.exp(-t * decay)


def tail_fade(samples, ms=30):
    n = int(SR * ms / 1000)
    for i in range(n):
        samples[-1 - i] *= i / n
    return samples


def synth_land():
    """普通落地：低频闷响 + 金色钟音"""
    dur = 0.75
    out = []
    for i in range(int(SR * dur)):
        t = i / SR
        thump_f = 95.0 * (1.0 + 0.9 * math.exp(-t * 40.0))
        v = 0.55 * math.sin(2 * math.pi * thump_f * t) * math.exp(-t * 22.0)
        for f, a, d in ((880.0, 0.20, 5.0), (1318.5, 0.16, 6.0), (1760.0, 0.10, 8.0), (2637.0, 0.05, 11.0)):
            v += a * math.sin(2 * math.pi * f * t + 0.3 * math.sin(2 * math.pi * 5.0 * t)) * env_ad(t, 0.004, d)
        out.append(v)
    return tail_fade(out)


def synth_land_rare():
    """稀有落地：闷响 + 和弦圣光长音 + 高音星屑"""
    rnd = random.Random(7)
    dur = 1.6
    sparks = [(0.05 + rnd.random() * 0.9, 2600 + rnd.random() * 2400) for _ in range(14)]
    out = []
    for i in range(int(SR * dur)):
        t = i / SR
        thump_f = 80.0 * (1.0 + 1.0 * math.exp(-t * 35.0))
        v = 0.6 * math.sin(2 * math.pi * thump_f * t) * math.exp(-t * 16.0)
        vib = 1.0 + 0.004 * math.sin(2 * math.pi * 5.5 * t)
        for f, a in ((440.0, 0.13), (554.37, 0.11), (659.25, 0.11), (880.0, 0.09), (1108.7, 0.05)):
            v += a * (math.sin(2 * math.pi * f * vib * t) + 0.25 * math.sin(4 * math.pi * f * vib * t)) * env_ad(t, 0.03, 2.4)
        for f, a, d in ((1760.0, 0.16, 4.0), (2637.0, 0.08, 6.0)):
            v += a * math.sin(2 * math.pi * f * t) * env_ad(t, 0.003, d)
        for onset, f in sparks:
            dt = t - onset
            if 0 < dt < 0.25:
                v += 0.05 * math.sin(2 * math.pi * f * dt) * env_ad(dt, 0.002, 18.0)
        out.append(v)
    return tail_fade(out, 60)


def synth_pickup():
    """拾取：向上滑音的“升华”声 + 末尾亮钟 + 柔和气流"""
    rnd = random.Random(3)
    dur = 0.62
    out = []
    lp = 0.0
    phase = 0.0
    for i in range(int(SR * dur)):
        t = i / SR
        k = min(1.0, t / 0.32)
        f = 520.0 * (1.0 + 2.4 * k * k)
        phase += 2 * math.pi * f / SR
        sweep = 0.30 * math.sin(phase) * (1.0 - math.exp(-t / 0.01)) * (1.0 - k * 0.6) * math.exp(-max(0.0, t - 0.32) * 14.0)
        lp += (rnd.uniform(-1, 1) - lp) * 0.06
        whoosh = 0.5 * lp * math.sin(math.pi * min(1.0, t / 0.4)) * (1.0 if t < 0.4 else math.exp(-(t - 0.4) * 20.0))
        v = sweep + whoosh
        dt = t - 0.30
        if dt > 0:
            for fb, a, d in ((1568.0, 0.22, 7.0), (2349.3, 0.13, 9.0), (3136.0, 0.07, 12.0)):
                v += a * math.sin(2 * math.pi * fb * dt) * env_ad(dt, 0.002, d)
        out.append(v)
    return tail_fade(out)


def synth_deny():
    """背包满：两声低沉短促的“咚咚”"""
    dur = 0.32
    out = []
    for i in range(int(SR * dur)):
        t = i / SR
        v = 0.0
        for onset, f in ((0.0, 220.0), (0.13, 185.0)):
            dt = t - onset
            if dt > 0:
                s = math.sin(2 * math.pi * f * dt)
                v += 0.5 * (s + 0.3 * math.sin(6 * math.pi * f * dt)) * env_ad(dt, 0.002, 26.0)
        out.append(v)
    return tail_fade(out, 20)


def import_sounds():
    wavs = {
        "SFX_Loot_Land": synth_land(),
        "SFX_Loot_LandRare": synth_land_rare(),
        "SFX_Loot_Pickup": synth_pickup(),
        "SFX_Loot_Deny": synth_deny(),
    }
    if not FORCE_REIMPORT and all(eal.does_asset_exist(f"{DIR}/{n}") for n in wavs):
        log.append("音效已存在，跳过导入")
        return
    tasks = []
    for name, samples in wavs.items():
        path = os.path.join(WAV_TMP_DIR, name + ".wav")
        write_wav(path, samples)
        t = unreal.AssetImportTask()
        t.filename = path
        t.destination_path = DIR
        t.destination_name = name
        t.replace_existing = True
        t.automated = True
        t.save = True
        tasks.append(t)
    at.import_asset_tasks(tasks)
    for name in wavs:
        p = f"{DIR}/{name}"
        assert eal.does_asset_exist(p), f"音效导入失败: {p}"
        eal.save_loaded_asset(unreal.load_asset(p), only_if_is_dirty=False)
        log.append(f"OK Sound: {p}")


try:
    if not eal.does_directory_exist(DIR):
        eal.make_directory(DIR)
    glyph_mat = build_glyph_material()
    build_sigil_material()
    build_pillar_material()
    import_glyph_meshes(glyph_mat)
    import_sounds()
    log.append("ALL_OK")
except Exception:
    log.append("FATAL:\n" + traceback.format_exc())
finally:
    with open(SAVED_OUT, "w", encoding="utf-8") as f:
        f.write("\n".join(log))
    for line in log:
        unreal.log("[LootGlyphSetup] " + line)
