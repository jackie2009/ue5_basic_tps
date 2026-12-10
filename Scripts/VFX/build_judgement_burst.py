# 裁决律令 爆炸特效 NS_JudgementBurst —— 全新制作（不复用任何现有 hit 特效）
# 生成后运行 apply_judgement_burst_vfx.py 挂到 MGEF_JudgementBurst。
# 定位：这是一个“更重的 hit”（迫害效果），不做脚底光环/符阵——按暗黑系列习惯脚底光环是增益表现。
# 通过 unreal-mcp 的 PythonScriptingTools.execute_python 运行（脚本顶层使用 await call_tool）。
# 结构：Flash 中心闪光 / Flare 横向光芒 / Pillar 圣光柱 / Sparks 金色火花 / Embers 上升余烬
PATH = '/Game/VFX/JudgementBurst'
NAME = 'NS_JudgementBurst'
T = '/Niagara/DefaultAssets/Templates/Emitters/'
MI = '/Game/ARPGVFXPack02/Material_Inst/'
GROUND_Z = -100.0  # 特效挂在胸口插槽（组件再 +20），地面约在其下方 1m

TS = 'NiagaraToolsets.NiagaraToolset_System.'
S_F = '/Script/Niagara.NiagaraFloat'
S_I = '/Script/Niagara.NiagaraInt32'
S_B = '/Script/Niagara.NiagaraBool'
S_C = '/Script/CoreUObject.LinearColor'
S_V2 = '/Script/CoreUObject.Vector2f'
S_V3 = '/Script/CoreUObject.Vector3f'
S_P = '/Script/Niagara.NiagaraPosition'
S_H = '/Script/NiagaraEditor.NiagaraExt_StackInputData_HlslExpression'
import json

if unreal.EditorAssetLibrary.does_asset_exist(PATH + '/' + NAME):
    unreal.EditorAssetLibrary.delete_asset(PATH + '/' + NAME)
sysa = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.NiagaraSystem, unreal.NiagaraSystemFactoryNew())
log = []


def ref(en, script=None, module=None, stack=None):
    r = {'system': sysa, 'emitterName': en}
    if script: r['scriptName'] = script
    if module: r['moduleName'] = module
    if stack: r['inputNameStack'] = stack
    return r


def val(v):
    if isinstance(v, bool): return {'struct': {'refPath': S_B}, 'value': {'value': -1 if v else 0}}
    if isinstance(v, int): return {'struct': {'refPath': S_I}, 'value': {'value': v}}
    if isinstance(v, float): return {'struct': {'refPath': S_F}, 'value': {'value': v}}
    if isinstance(v, str): return {'struct': {'refPath': S_H}, 'value': {'hlslExpression': v}}
    k = v[0]
    if k == 'c': return {'struct': {'refPath': S_C}, 'value': dict(zip('rgba', v[1:]))}
    if k == 'v3': return {'struct': {'refPath': S_V3}, 'value': dict(zip('xyz', v[1:]))}
    raise ValueError(v)


async def si(en, script, module, stack, v):
    if isinstance(stack, str): stack = [stack]
    await call_tool(TS + 'SetStackInputData', stackInputRef=ref(en, script, module, stack), inputData=val(v))


async def off(en, script, module):
    await call_tool(TS + 'SetModuleEnabled', moduleRef=ref(en, script, module), bEnabled=False)


TYPES = {'Particles.SpriteSize': S_V2, 'Particles.Color': S_C, 'Particles.SpriteRotation': S_F,
         'Particles.SpriteFacing': S_V3, 'Particles.SpriteAlignment': S_V3, 'Particles.Position': S_P}
DEF = {S_V2: {'x': 1, 'y': 1}, S_C: {'r': 1, 'g': 1, 'b': 1, 'a': 1}, S_F: {'value': 0}, S_V3: {'x': 0, 'y': 0, 'z': 1}, S_P: {'x': 0, 'y': 0, 'z': 0}}


async def setp(en, script, params):
    """params: [(Particles.X, hlsl)] -> 一个 SetParameters 模块，每项用 HLSL 表达式赋值"""
    entries = [{'variable': {'name': n, 'type': {'classStructOrEnum': {'refPath': TYPES[n]}}},
                'defaultValue': {'struct': {'refPath': TYPES[n]}, 'value': DEF[TYPES[n]]}} for n, _ in params]
    t = await call_tool(TS + 'AddSetParametersModule', moduleLocationRef=ref(en, script), parameters=entries)
    for n, h in params:
        await si(en, script, t['moduleName'], n, h)


async def rend(en, props):
    await call_tool(TS + 'SetRendererData', rendererRef={'system': sysa, 'emitterName': en, 'rendererIndex': 0},
                    rendererData={'propertyValues': json.dumps(props)})


async def emitter(en, tpl):
    await call_tool(TS + 'AddEmitter', system=sysa, templateEmitter=unreal.load_asset(T + tpl), emitterName=en)
    log.append(en)


def mat(n):
    base = PATH + '/' if n.startswith('M_JB_') else MI
    return {'refPath': base + n + '.' + n}


PS, PU, EU = 'ParticleSpawnScript', 'ParticleUpdateScript', 'EmitterUpdateScript'
t = 'Particles.NormalizedAge'
ground = f'Particles.Position + float3(0,0,{GROUND_Z})'


async def simple(en, count, life, material, spawn_params, update_params, renderer=None):
    await emitter(en, 'SimpleSpriteBurst')
    await si(en, EU, 'SpawnBurst_Instantaneous', 'Spawn Count', count)
    await si(en, PS, 'InitializeParticle', 'Lifetime', life)
    await off(en, PU, 'ScaleColor')
    if spawn_params: await setp(en, PS, spawn_params)
    await setp(en, PU, update_params)
    r = {'Material': mat(material), 'bCastShadows': False}
    r.update(renderer or {})
    await rend(en, r)


# 1 中心闪光：白金色高亮光团，0.22s 爆开后迅速消退
await simple('Flash', 1, 0.22, 'MI_GlowSimple2', None, [
    ('Particles.SpriteSize', f'float2(1,1)*lerp(140.0,560.0,sqrt({t}))'),
    ('Particles.Color', f'float4(9.0,7.2,4.0,pow(1.0-{t},2.0))')])

# 2 横向光芒：金色变形镜头光，0.3s
await simple('Flare', 1, 0.3, 'MI_Lensflare_Soft', None, [
    ('Particles.SpriteSize', f'float2(lerp(700.0,1100.0,{t}),lerp(150.0,40.0,{t}))'),
    ('Particles.Color', f'float4(7.0,4.4,1.4,pow(1.0-{t},1.5))')])

# 3 圣光柱：从地面竖直冲起的光柱，0.35s
await simple('Pillar', 1, 0.35, 'MI_GlowSimple2', [('Particles.Position', ground), ('Particles.SpriteAlignment', 'float3(0,0,1)')], [
    ('Particles.SpriteSize', f'float2(lerp(90.0,20.0,{t}),lerp(100.0,520.0,1.0-pow(1.0-{t},3.0)))'),
    ('Particles.Color', f'float4(7.5,5.6,2.4,pow(1.0-{t},1.5))')],
    {'Alignment': 'CustomAlignment', 'FacingMode': 'FaceCamera', 'PivotInUVSpace': {'x': 0.5, 'y': 1.0}})

# 4 金色火花：速度拉伸的亮金火星向四周迸射
en = 'Sparks'
await emitter(en, 'OmnidirectionalBurst')
await si(en, EU, 'SpawnBurst_Instantaneous', 'Spawn Count', 48)
await si(en, PS, 'InitializeParticle', 'Lifetime Min', 0.3)
await si(en, PS, 'InitializeParticle', 'Lifetime Max', 0.65)
await si(en, PS, 'InitializeParticle', 'Color', ('c', 10.0, 6.0, 1.8, 1.0))
await si(en, PS, 'InitializeParticle', 'Uniform Sprite Size Min', 7.0)
await si(en, PS, 'InitializeParticle', 'Uniform Sprite Size Max', 13.0)
await si(en, PS, 'AddVelocity', ['Velocity Speed', 'Minimum'], 800.0)
await si(en, PS, 'AddVelocity', ['Velocity Speed', 'Maximum'], 1700.0)
await si(en, PU, 'Drag', 'Drag', 3.0)
await off(en, PU, 'ScaleSpriteSize')
await setp(en, PU, [('Particles.SpriteSize', f'float2(9.0, 9.0 + length(Particles.Velocity)*0.07)*(1.0-{t})')])
await rend(en, {'Material': mat('MI_Spark_T_Nia_Inst'), 'Alignment': 'VelocityAligned', 'FacingMode': 'FaceCamera', 'bCastShadows': False})

# 5 上升余烬：缓慢上飘的金色光点，余韵 1.2s
en = 'Embers'
await emitter(en, 'OmnidirectionalBurst')
await si(en, EU, 'SpawnBurst_Instantaneous', 'Spawn Count', 26)
await si(en, PS, 'InitializeParticle', 'Lifetime Min', 0.7)
await si(en, PS, 'InitializeParticle', 'Lifetime Max', 1.3)
await si(en, PS, 'InitializeParticle', 'Color', ('c', 5.0, 3.0, 0.8, 1.0))
await si(en, PS, 'InitializeParticle', 'Uniform Sprite Size Min', 5.0)
await si(en, PS, 'InitializeParticle', 'Uniform Sprite Size Max', 10.0)
await si(en, PS, 'ShapeLocation', 'Sphere Radius', 110.0)
await si(en, PS, 'AddVelocity', ['Velocity Speed', 'Minimum'], 80.0)
await si(en, PS, 'AddVelocity', ['Velocity Speed', 'Maximum'], 260.0)
await si(en, PU, 'GravityForce', 'Gravity', ('v3', 0.0, 0.0, 140.0))
await si(en, PU, 'Drag', 'Drag', 1.5)
await rend(en, {'Material': mat('MI_GlowSimple2'), 'bCastShadows': False})

unreal.EditorAssetLibrary.save_loaded_asset(sysa)
cs = await call_tool(TS + 'GetSystemCompileState', system=sysa)
{'emitters': log, 'compile': {k: cs[k] for k in ('aggregateStatus', 'bHasErrors', 'bHasWarnings')},
 'errors': [s['emitterName'] + ':' + s['errorSummary'] for s in cs['scripts'] if s['errorSummary']]}
