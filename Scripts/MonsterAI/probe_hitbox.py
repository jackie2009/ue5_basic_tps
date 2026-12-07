import unreal, os
out=[]
bp = unreal.load_asset("/Game/Enemies/SkeletonLight/MGEF_SkeletonLightAttack")
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
for h in sds.k2_gather_subobject_data_for_blueprint(bp):
    d = sds.k2_find_subobject_data_from_handle(h)
    o = unreal.SubobjectDataBlueprintFunctionLibrary.get_associated_object(d)
    if not o: continue
    line = f"{o.get_name()} {o.get_class().get_name()}"
    try:
        line += f" loc={o.get_editor_property('relative_location')} scale={o.get_editor_property('relative_scale3d')}"
    except Exception: pass
    for p in ("box_extent", "sphere_radius", "static_mesh"):
        try: line += f" {p}={o.get_editor_property(p)}"
        except Exception: pass
    out.append(line)
cdo = unreal.get_default_object(bp.generated_class())
try: out.append("cfg " + str(cdo.get_editor_property("effect_config")))
except Exception as e: out.append(str(e))
open(os.path.join(unreal.Paths.project_saved_dir(),"HitboxProbe.txt"),"w").write("\n".join(out))
