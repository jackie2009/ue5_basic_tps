# 盾牌冲锋（100001）表现接入，可重复执行：
#   MGEF_ShieldPush：冲锋粒子组件换成 NS_ShieldCharge 并放到英雄身前；撞击特效变量 ImpactVfx = NS_ShieldCharge_Impact；
#                    HitSounds 换成 SW_ShieldCharge_Impact_01~03；不再派生通用普攻命中子特效（NextEffect / ChildMode 清空）。
#   SSH_Shield_Push 蒙太奇：起手的 AnimNotify_PlaySound 换成 SW_ShieldCharge_Rush。
# OnValidHit 的蓝图逻辑（每个目标只播一次撞击音效 + 在命中点生成 ImpactVfx，然后对首个目标击退）不在本脚本里，
# 直接在 MGEF_ShieldPush 事件图里维护。
import json
PUSH = '/Game/CombatActors/MagicEffect/SheildPush/MGEF_ShieldPush'
MONTAGE = '/Game/EssentialSwordShieldAnimationPack/Animation/Sequence/SSH/Shield_Throw/SSH_Shield_Push'
NS_CHARGE = '/Game/VFX/ShieldCharge/NS_ShieldCharge'
NS_IMPACT = '/Game/VFX/ShieldCharge/NS_ShieldCharge_Impact'
AUDIO = '/Game/Audio/Skills/ShieldCharge/'
RUSH = AUDIO + 'SW_ShieldCharge_Rush'
IMPACTS = [AUDIO + 'SW_ShieldCharge_Impact_%02d' % i for i in (1, 2, 3)]
# MGEF_ShieldPush 挂在剑的 VFX_BaseAttack 插槽上，冲锋时约在英雄胶囊体中心前 170、右 17、下 17；
# 粒子组件放回英雄身前约 55cm、胶囊体中心高度
CHARGE_LOC = unreal.Vector(-115.0, -17.0, 17.0)
out = []
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)


def comps(bp):
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        d = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)
        o = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(d, bp)
        if o is not None:
            yield o


push = unreal.load_asset(PUSH)
for o in comps(push):
    if isinstance(o, unreal.NiagaraComponent):
        o.set_editor_property('asset', unreal.load_asset(NS_CHARGE))
        o.set_editor_property('relative_location', CHARGE_LOC)
        o.set_editor_property('relative_rotation', unreal.Rotator(0, 0, 0))
        out.append(['PUSH niagara', o.get_name(), str(o.get_editor_property('relative_location'))])
unreal.BlueprintEditorLibrary.compile_blueprint(push)
cdo = unreal.get_default_object(unreal.load_object(None, PUSH + '.MGEF_ShieldPush_C'))
cfg = cdo.get_editor_property('EffectConfig')
cfg.set_editor_property('NextEffect', None)
cdo.set_editor_property('EffectConfig', cfg)
cdo.set_editor_property('ImpactVfx', unreal.load_asset(NS_IMPACT))
cdo.set_editor_property('HitSounds', [unreal.load_asset(p) for p in IMPACTS])
unreal.EditorAssetLibrary.save_loaded_asset(push, only_if_is_dirty=False)
out.append(['PUSH cfg', cdo.get_editor_property('EffectConfig').export_text()])
out.append(['PUSH HitSounds', [s.get_name() for s in cdo.get_editor_property('HitSounds')]])

montage = unreal.load_asset(MONTAGE)
montage.modify()
for ev in unreal.AnimationLibrary.get_animation_notify_events(montage):
    n = ev.get_editor_property('notify')
    if isinstance(n, unreal.AnimNotify_PlaySound):
        n.modify()
        n.set_editor_property('sound', unreal.load_asset(RUSH))
        out.append(['montage notify', n.get_name(), n.get_editor_property('sound').get_name()])
unreal.EditorAssetLibrary.save_loaded_asset(montage, only_if_is_dirty=False)
json.dumps(out, ensure_ascii=False)
