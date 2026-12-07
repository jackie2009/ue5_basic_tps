import unreal, os
out = []
for p in ("/Game/Input/IMC_Default", "/Game/Input/IMC_MouseLook"):
    imc = unreal.load_asset(p)
    out.append("== " + p)
    try:
        for m in imc.get_editor_property("default_key_mappings").get_editor_property("mappings"):
            out.append(f"  {m.action.get_name() if m.action else None} <- {m.key.get_editor_property('key_name')}")
    except Exception as e:
        out.append("  err1 " + str(e))
        try:
            for m in imc.get_editor_property("mappings"):
                out.append(f"  {m.action.get_name() if m.action else None} <- {m.key.get_editor_property('key_name')}")
        except Exception as e2:
            out.append("  err2 " + str(e2))
    out.append("  methods: " + ", ".join(x for x in dir(imc) if "map" in x.lower()))
open(os.path.join(unreal.Paths.project_saved_dir(), "ImcDump.txt"), "w").write("\n".join(out))
