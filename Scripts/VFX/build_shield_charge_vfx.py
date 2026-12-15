# 盾牌冲锋（100001）Niagara 特效 —— 全新制作，替换原来借用的 NS_Blink_Fire（火焰闪现）。
#   NS_ShieldCharge        冲锋全程：挂在 MGEF_ShieldPush 上跟随英雄（组件放在英雄身前约 55cm、胸口高度）
#   NS_ShieldCharge_Impact 撞中敌人：MGEF_ShieldPush 的 OnValidHit 对每个目标在命中点生成一次（变量 ImpactVfx）
# 坐标约定：组件 X 轴 = 冲锋方向，组件原点约在胶囊体中心高度，地面在 Z≈-89。
# 先跑 make_shield_charge_materials.py；再通过 unreal-mcp 的 PythonScriptingTools.execute_python 运行本脚本。
import json
PATH = '/Game/VFX/ShieldCharge'
T = '/Niagara/DefaultAssets/Templates/Emitters/'
MI = '/Game/ARPGVFXPack02/Material_Inst/'
GROUND = -86.0

TS = 'NiagaraToolsets.NiagaraToolset_System.'
S_F = '/Script/Niagara.NiagaraFloat'
S_I = '/Script/Niagara.NiagaraInt32'
S_B = '/Script/Niagara.NiagaraBool'
S_C = '/Script/CoreUObject.LinearColor'
S_V2 = '/Script/CoreUObject.Vector2f'
S_V3 = '/Script/CoreUObject.Vector3f'
S_P = '/Script/Niagara.NiagaraPosition'
S_H = '/Script/NiagaraEditor.NiagaraExt_StackInputData_HlslExpression'
S_E = '/Script/NiagaraEditor.NiagaraExt_StackInputData_Enum'
E_STATE = '/Niagara/Enums/ENiagara_EmitterStateOptions.ENiagara_EmitterStateOptions'

TYPES = {'Particles.SpriteSize': S_V2, 'Particles.Color': S_C, 'Particles.SpriteRotation': S_F,
         'Particles.SpriteFacing': S_V3, 'Particles.SpriteAlignment': S_V3, 'Particles.Position': S_P,
         'Particles.Velocity': S_V3, 'Particles.SubImageIndex': S_F}
DEF = {S_V2: {'x': 1, 'y': 1}, S_C: {'r': 1, 'g': 1, 'b': 1, 'a': 1}, S_F: {'value': 0},
       S_V3: {'x': 0, 'y': 0, 'z': 1}, S_P: {'x': 0, 'y': 0, 'z': 0}}
PS, PU, EU = 'ParticleSpawnScript', 'ParticleUpdateScript', 'EmitterUpdateScript'
t = 'Particles.NormalizedAge'
# 每个粒子的几个独立随机数（InitializeParticle 会写 MaterialRandom）
R1 = 'Particles.MaterialRandom'
R2 = 'frac(Particles.MaterialRandom*91.173)'
R3 = 'frac(Particles.MaterialRandom*47.531)'
R4 = 'frac(Particles.MaterialRandom*13.717)'

sysa = None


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
    if k == 'e': return {'struct': {'refPath': S_E}, 'value': {'enum': {'refPath': v[1]}, 'enumName': v[2]}}
    raise ValueError(v)


async def si(en, script, module, stack, v):
    if isinstance(stack, str): stack = [stack]
    await call_tool(TS + 'SetStackInputData', stackInputRef=ref(en, script, module, stack), inputData=val(v))


async def off(en, script, module):
    await call_tool(TS + 'SetModuleEnabled', moduleRef=ref(en, script, module), bEnabled=False)


async def setp(en, script, params):
    entries = [{'variable': {'name': n, 'type': {'classStructOrEnum': {'refPath': TYPES[n]}}},
                'defaultValue': {'struct': {'refPath': TYPES[n]}, 'value': DEF[TYPES[n]]}} for n, _ in params]
    r = await call_tool(TS + 'AddSetParametersModule', moduleLocationRef=ref(en, script), parameters=entries)
    for n, h in params:
        await si(en, script, r['moduleName'], n, h)


async def rend(en, props):
    await call_tool(TS + 'SetRendererData', rendererRef={'system': sysa, 'emitterName': en, 'rendererIndex': 0},
                    rendererData={'propertyValues': json.dumps(props)})


async def emitter(en, tpl, local=False):
    await call_tool(TS + 'AddEmitter', system=sysa, templateEmitter=unreal.load_asset(T + tpl), emitterName=en)
    if local:
        await call_tool(TS + 'SetEmitterData', emitterRef=ref(en), emitterData={'propertyValues': json.dumps({'bLocalSpace': True})})


async def once(en, duration):
    await si(en, EU, 'EmitterState', 'Loop Behavior', ('e', E_STATE, 'ENiagara_EmitterStateOptions::NewEnumerator1'))
    await si(en, EU, 'EmitterState', 'Loop Duration', duration)


def mat(n):
    base = PATH + '/' if n.startswith('M_SC_') else MI
    return {'refPath': base + n + '.' + n}


async def burst(en, count, life, local=False, tpl='SimpleSpriteBurst'):
    await emitter(en, tpl, local)
    await si(en, EU, 'SpawnBurst_Instantaneous', 'Spawn Count', count)
    if isinstance(life, tuple):
        await si(en, PS, 'InitializeParticle', 'Lifetime Mode', ('e', '/Niagara/Enums/ENiagara_LifetimeMode.ENiagara_LifetimeMode', 'ENiagara_LifetimeMode::NewEnumerator1'))
        await si(en, PS, 'InitializeParticle', 'Lifetime Min', life[0])
        await si(en, PS, 'InitializeParticle', 'Lifetime Max', life[1])
    else:
        await si(en, PS, 'InitializeParticle', 'Lifetime', life)
    await off(en, PU, 'ScaleColor')


async def stream(en, rate, duration, life, local=False):
    await emitter(en, 'Fountain', local)
    await once(en, duration)
    await si(en, EU, 'SpawnRate', 'SpawnRate', rate)
    await si(en, PS, 'InitializeParticle', 'Lifetime Min', life[0])
    await si(en, PS, 'InitializeParticle', 'Lifetime Max', life[1])
    await off(en, PS, 'AddVelocity')
    await off(en, PU, 'GravityForce')
    await off(en, PU, 'ScaleColor')


def new_system(name):
    full = PATH + '/' + name
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        unreal.EditorAssetLibrary.delete_asset(full)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, PATH, unreal.NiagaraSystem, unreal.NiagaraSystemFactoryNew())


SMOKE = {'Material': mat('MI_SmokeN_0010'), 'SubImageSize': {'x': 8, 'y': 8}, 'bSubImageBlend': True, 'bCastShadows': False}
smoke_frame = f'{t}*63.0'
report = {}

# =========================== NS_ShieldCharge（冲锋全程） ===========================
sysa = new_system('NS_ShieldCharge')

# 1 盾面闪光：起手一瞬盾前亮起暖金色光团 + 横向光芒（守护系的一点圣光感，不抢画面）
await burst('ShieldFlash', 1, 0.22, local=True)
await setp('ShieldFlash', PS, [('Particles.Position', 'float3(18,0,8)')])
await setp('ShieldFlash', PU, [
    ('Particles.SpriteSize', f'float2(1,1)*lerp(90.0,240.0,sqrt({t}))'),
    ('Particles.Color', f'float4(5.0,4.0,2.6,pow(1.0-{t},2.0))')])
await rend('ShieldFlash', {'Material': mat('MI_GlowSimple2'), 'bCastShadows': False})

await burst('ShieldFlare', 1, 0.26, local=True)
await setp('ShieldFlare', PS, [('Particles.Position', 'float3(20,0,8)')])
await setp('ShieldFlare', PU, [
    ('Particles.SpriteSize', f'float2(lerp(260.0,460.0,{t}),lerp(60.0,14.0,{t}))'),
    ('Particles.Color', f'float4(3.6,2.5,1.0,pow(1.0-{t},1.6))')])
await rend('ShieldFlare', {'Material': mat('MI_Lensflare_Soft'), 'bCastShadows': False})

# 2 盾前气浪：一圈圈正对冲锋方向的压力环，从盾面往前推出去（第三人称从背后看像撞开空气）
await stream('BowShock', 16.0, 0.42, (0.2, 0.24), local=True)
await setp('BowShock', PS, [('Particles.SpriteFacing', 'float3(1,0,0)')])
await setp('BowShock', PU, [
    ('Particles.Position', f'float3(25.0+85.0*{t},0,6)'),
    ('Particles.SpriteSize', f'float2(1,1)*lerp(70.0,210.0,sqrt({t}))'),
    ('Particles.Color', f'float4(1.25,1.15,0.95,0.55*sin(3.14159*{t}))')])
await rend('BowShock', {'Material': mat('M_SC_Ring'), 'FacingMode': 'CustomFacingVector', 'bCastShadows': False})

# 3 风压速度线：在身体周围、从前方向后掠过的细光条
await stream('SpeedLines', 95.0, 0.48, (0.13, 0.2), local=True)
await setp('SpeedLines', PS, [
    ('Particles.Position', f'float3(70.0+90.0*{R1}, cos({R2}*6.2832)*(60.0+55.0*{R3}), sin({R2}*6.2832)*(55.0+45.0*{R3})+5.0)'),
    ('Particles.Velocity', f'float3(-2300.0-900.0*{R4},0,0)')])
await setp('SpeedLines', PU, [
    ('Particles.SpriteSize', f'float2(2.6+2.0*{R3}, 70.0+80.0*{R2})'),
    ('Particles.Color', f'float4(1.7,1.65,1.5,0.6*sin(3.14159*{t}))')])
await rend('SpeedLines', {'Material': mat('M_SC_Streak'), 'Alignment': 'VelocityAligned', 'FacingMode': 'FaceCamera', 'bCastShadows': False})

# 4 脚下扬尘：沿冲锋路径留下的一溜尘土（世界空间，留在原地慢慢散开）
await stream('DustTrail', 48.0, 0.42, (0.5, 0.75))
await setp('DustTrail', PS, [
    ('Particles.Position', f'Engine.Owner.Position + float3(({R2}-0.5)*70.0, ({R3}-0.5)*70.0, {GROUND}+10.0)'),
    ('Particles.Velocity', f'float3(({R3}-0.5)*120.0, ({R4}-0.5)*120.0, 40.0+60.0*{R2})')])
await si('DustTrail', PU, 'Drag', 'Drag', 2.5)
await setp('DustTrail', PU, [
    ('Particles.SpriteSize', f'float2(1,1)*(60.0+40.0*{R1})*lerp(1.0,2.4,sqrt({t}))'),
    ('Particles.Color', f'float4(0.34,0.30,0.24,0.6*saturate({t}/0.12)*pow(1.0-{t},1.3))'),
    ('Particles.SubImageIndex', smoke_frame)])
await rend('DustTrail', SMOKE)

# 5 蹬地扬尘：起步那一下，脚下向后、向两侧炸开的尘土
await burst('KickDust', 10, (0.6, 0.85))
await setp('KickDust', PS, [
    ('Particles.Position', f'Engine.Owner.Position + float3(({R2}-0.5)*50.0, ({R3}-0.5)*50.0, {GROUND}+12.0)'),
    ('Particles.Velocity', f'float3(cos({R1}*6.2832)*(220.0+200.0*{R4}), sin({R1}*6.2832)*(220.0+200.0*{R4}), 50.0+70.0*{R2})')])
await setp('KickDust', PU, [
    ('Particles.Velocity', 'Particles.Velocity*(1.0-saturate(Engine.DeltaTime*3.5))'),
    ('Particles.SpriteSize', f'float2(1,1)*(80.0+50.0*{R3})*lerp(0.8,2.3,sqrt({t}))'),
    ('Particles.Color', f'float4(0.36,0.31,0.25,0.65*saturate({t}/0.08)*pow(1.0-{t},1.4))'),
    ('Particles.SubImageIndex', smoke_frame)])
await rend('KickDust', SMOKE)

# 6 碎石：起步时被蹬起的小石子，带重力落回地面
await burst('Pebbles', 14, (0.45, 0.7))
await setp('Pebbles', PS, [
    ('Particles.Position', f'Engine.Owner.Position + float3(({R2}-0.5)*40.0, ({R3}-0.5)*40.0, {GROUND}+6.0)'),
    ('Particles.Velocity', f'float3(cos({R1}*6.2832)*(120.0+200.0*{R4}), sin({R1}*6.2832)*(120.0+200.0*{R4}), 260.0+220.0*{R2})')])
await setp('Pebbles', PU, [
    ('Particles.Velocity', 'Particles.Velocity + float3(0,0,-1400.0)*Engine.DeltaTime'),
    ('Particles.SpriteSize', f'float2(1,1)*(3.5+4.0*{R3})'),
    ('Particles.Color', f'float4(0.07,0.06,0.05,saturate((1.0-{t})/0.2))')])
await rend('Pebbles', {'Material': mat('MI_GlowSimple2'), 'bCastShadows': False})

unreal.EditorAssetLibrary.save_loaded_asset(sysa)
cs = await call_tool(TS + 'GetSystemCompileState', system=sysa)
report['NS_ShieldCharge'] = {'status': cs['aggregateStatus'], 'errors': [s['emitterName'] + ':' + s['errorSummary'] for s in cs['scripts'] if s['errorSummary']]}

# =========================== NS_ShieldCharge_Impact（撞击） ===========================
sysa = new_system('NS_ShieldCharge_Impact')

# 1 撞击闪光
await burst('Flash', 1, 0.16)
await setp('Flash', PU, [
    ('Particles.SpriteSize', f'float2(1,1)*lerp(120.0,290.0,sqrt({t}))'),
    ('Particles.Color', f'float4(7.0,5.6,3.6,pow(1.0-{t},2.0))')])
await rend('Flash', {'Material': mat('MI_GlowSimple2'), 'bCastShadows': False})

# 2 横向光芒
await burst('Flare', 1, 0.22)
await setp('Flare', PU, [
    ('Particles.SpriteSize', f'float2(lerp(420.0,720.0,{t}),lerp(90.0,20.0,{t}))'),
    ('Particles.Color', f'float4(5.0,3.4,1.3,pow(1.0-{t},1.5))')])
await rend('Flare', {'Material': mat('MI_Lensflare_Soft'), 'bCastShadows': False})

# 3 冲击波环：面向镜头快速扩散的气浪环
await burst('ShockRing', 1, 0.26)
await setp('ShockRing', PU, [
    ('Particles.SpriteSize', f'float2(1,1)*lerp(50.0,300.0,1.0-pow(1.0-{t},2.5))'),
    ('Particles.Color', f'float4(2.4,2.0,1.4,pow(1.0-{t},1.4))')])
await rend('ShockRing', {'Material': mat('M_SC_Ring'), 'bCastShadows': False})

# 4 地面尘环：贴地扩散的一圈淡尘光
await burst('GroundRing', 1, 0.4)
await setp('GroundRing', PS, [('Particles.Position', f'Engine.Owner.Position + float3(0,0,{GROUND}+4.0)'),
                              ('Particles.SpriteFacing', 'float3(0,0,1)')])
await setp('GroundRing', PU, [
    ('Particles.SpriteSize', f'float2(1,1)*lerp(80.0,460.0,1.0-pow(1.0-{t},2.0))'),
    ('Particles.Color', f'float4(0.9,0.72,0.45,0.8*pow(1.0-{t},1.6))')])
await rend('GroundRing', {'Material': mat('M_SC_Ring'), 'FacingMode': 'CustomFacingVector', 'bCastShadows': False})

# 5 金属火花：盾面撞击迸出的火星
await burst('Sparks', 34, (0.22, 0.5), tpl='OmnidirectionalBurst')
await si('Sparks', PS, 'InitializeParticle', 'Color', ('c', 9.0, 5.2, 1.8, 1.0))
await si('Sparks', PS, 'AddVelocity', ['Velocity Speed', 'Minimum'], 650.0)
await si('Sparks', PS, 'AddVelocity', ['Velocity Speed', 'Maximum'], 1500.0)
await si('Sparks', PU, 'Drag', 'Drag', 2.5)
await si('Sparks', PU, 'GravityForce', 'Gravity', ('v3', 0.0, 0.0, -900.0))
await off('Sparks', PU, 'ScaleSpriteSize')
await setp('Sparks', PU, [('Particles.SpriteSize', f'float2(5.0, 5.0 + length(Particles.Velocity)*0.06)*(1.0-{t})')])
await rend('Sparks', {'Material': mat('MI_Spark_T_Nia_Inst'), 'Alignment': 'VelocityAligned', 'FacingMode': 'FaceCamera', 'bCastShadows': False})

# 6 撞击尘雾
await burst('Dust', 9, (0.55, 0.8))
await setp('Dust', PS, [
    ('Particles.Position', f'Engine.Owner.Position + float3(({R2}-0.5)*50.0, ({R3}-0.5)*50.0, ({R4}-0.6)*80.0)'),
    ('Particles.Velocity', f'float3(cos({R1}*6.2832)*(160.0+180.0*{R4}), sin({R1}*6.2832)*(160.0+180.0*{R4}), 30.0+90.0*{R2})')])
await setp('Dust', PU, [
    ('Particles.Velocity', 'Particles.Velocity*(1.0-saturate(Engine.DeltaTime*3.0))'),
    ('Particles.SpriteSize', f'float2(1,1)*(70.0+40.0*{R3})*lerp(0.8,2.2,sqrt({t}))'),
    ('Particles.Color', f'float4(0.38,0.33,0.27,0.55*saturate({t}/0.08)*pow(1.0-{t},1.4))'),
    ('Particles.SubImageIndex', smoke_frame)])
await rend('Dust', SMOKE)

unreal.EditorAssetLibrary.save_loaded_asset(sysa)
cs = await call_tool(TS + 'GetSystemCompileState', system=sysa)
report['NS_ShieldCharge_Impact'] = {'status': cs['aggregateStatus'], 'errors': [s['emitterName'] + ':' + s['errorSummary'] for s in cs['scripts'] if s['errorSummary']]}
report
