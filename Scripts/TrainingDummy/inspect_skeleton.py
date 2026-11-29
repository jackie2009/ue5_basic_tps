import unreal, os, traceback
out = []
try:
    bp = unreal.load_asset("/Game/Enemies/SkeletonLight/BP_SkeletonLight")
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        d = lib.get_data(h)
        o = lib.get_object(d)
        extra = ""
        try:
            if isinstance(o, unreal.StaticMeshComponent):
                extra = "mesh=%s socket=%s parent=%s" % (o.get_editor_property("static_mesh"), o.get_attach_socket_name(), o.get_attach_parent())
            elif isinstance(o, unreal.SkeletalMeshComponent):
                extra = "skel=%s" % o.get_editor_property("skeletal_mesh_asset")
            elif isinstance(o, unreal.WidgetComponent):
                extra = "widget=%s loc=%s space=%s" % (o.get_editor_property("widget_class"), o.get_editor_property("relative_location"), o.get_editor_property("space"))
        except Exception as e:
            extra = "err %s" % e
        out.append("%s | %s | %s" % (o.get_name() if o else None, o.get_class().get_name() if o else None, extra))
    cdo = unreal.get_default_object(bp.generated_class())
    out.append("AI=%s possess=%s" % (cdo.get_editor_property("ai_controller_class"), cdo.get_editor_property("auto_possess_ai")))
    out.append("SubobjectLib funcs: %s" % [n for n in dir(lib) if not n.startswith("_")])
except Exception:
    out.append(traceback.format_exc())
open(os.path.join(unreal.Paths.project_saved_dir(), "SkeletonInspect.txt"), "w", encoding="utf-8").write("\n".join(out))
