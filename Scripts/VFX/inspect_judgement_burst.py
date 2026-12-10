# 只读：看裁决律令引爆特效 MGEF_JudgementBurst 的组件，以及 NS_Impack / NS_SmiteImpact 的发射器和材质，
# 顺便列出 UE 5.9 Python 里和 Niagara 相关的接口。结果写 Saved/JudgementBurstInspect.txt
import unreal, os
out = []
def w(*a): out.append(" ".join(str(x) for x in a))
def pub(o): return [n for n in dir(o) if not n.startswith("_")]
try:
    names = [n for n in dir(unreal) if "Niagara" in n]
    w("NIAGARA_CLASSES", names)
    for c in ["NiagaraSystem", "NiagaraEmitter", "NiagaraEditorLibrary", "NiagaraSystemEditorLibrary", "NiagaraEmitterHandle",
              "NiagaraSpriteRendererProperties", "NiagaraMeshRendererProperties", "NiagaraFunctionLibrary"]:
        if hasattr(unreal, c):
            w("API", c, [n for n in pub(getattr(unreal, c)) if n not in pub(unreal.Object)])

    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for bp_path in ["/Game/CombatActors/MagicEffect/JudgementMark/MGEF_JudgementBurst", "/Game/CombatActors/MagicEffect/Smite/MGEF_Smite",
                    "/Game/CombatActors/MagicEffect/JudgementMark/MGEF_JudgementWave"]:
        bp = unreal.load_asset(bp_path)
        w("=== BP", bp_path)
        cdo = unreal.get_default_object(bp.generated_class())
        for p in ["initial_life_span", "effect_config"]:
            try: w("  CDO", p, cdo.get_editor_property(p))
            except Exception as ex: w("  CDO", p, "?", ex)
        for h in sds.k2_gather_subobject_data_for_blueprint(bp):
            d = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)
            obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(d, bp)
            if not obj: continue
            line = f"  COMP {obj.get_name()} <{obj.get_class().get_name()}>"
            if isinstance(obj, unreal.SceneComponent):
                line += f" loc={obj.get_editor_property('relative_location')} scale={obj.get_editor_property('relative_scale3d')}"
            if isinstance(obj, unreal.NiagaraComponent):
                a = obj.get_editor_property("asset")
                line += f" asset={a.get_path_name() if a else None} autoActivate={obj.get_editor_property('auto_activate')}"
            w(line)

    for ns_path in ["/Game/ARPGVFXPack02/NS/Impack/NS_Impack", "/Game/VFX/Smite/NS_SmiteImpact"]:
        ns = unreal.load_asset(ns_path)
        w("=== NS", ns_path, [n for n in pub(ns) if "emitter" in n.lower() or "user" in n.lower()][:40])
        for prop in ["emitter_handles", "exposed_parameters", "fixed_bounds", "warmup_time"]:
            try: w("  PROP", prop, ns.get_editor_property(prop))
            except Exception as ex: w("  PROP", prop, "?", ex)
except Exception:
    import traceback; w("ERROR", traceback.format_exc())
open(os.path.join(unreal.Paths.project_dir(), "Saved", "JudgementBurstInspect.txt"), "w", encoding="utf-8").write("\n".join(out))
