# 编译后执行一次：原来配了 tick（每几秒作用）的 Buff 蓝图，改成勾选“周期作用（每 0.5 秒）”
import unreal

OUT = unreal.Paths.project_saved_dir() + "SetIntervalTick.txt"
PATHS = [
    "/Game/TableDataExtra/Buffs/BP_BFLG_AddHp",
    "/Game/TableDataExtra/Buffs/BP_BFLG_Poision",
]
lines = []
try:
    for path in PATHS:
        bp = unreal.EditorAssetLibrary.load_asset(path)
        if not bp:
            lines.append(f"{path}: 找不到")
            continue
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("interval_tick", True)
        bp.modify()
        ok = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
        lines.append(f"{path}: bIntervalTick={cdo.get_editor_property('interval_tick')} saved={ok}")
except Exception as e:
    import traceback
    lines.append("ERROR " + traceback.format_exc())
with open(OUT, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
