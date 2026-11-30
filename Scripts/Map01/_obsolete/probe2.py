import unreal, os
dt = unreal.load_asset("/Game/TableData/MonsterBaseVo")
raw = unreal.DataTableFunctionLibrary.export_data_table_to_json_string(dt)
d = os.path.join(unreal.Paths.project_saved_dir(), "Map01Backup")
os.makedirs(d, exist_ok=True)
open(os.path.join(d, "MonsterBaseVo_before.json"), "w", encoding="utf-8").write(raw)
csv = unreal.DataTableFunctionLibrary.export_data_table_to_csv_string(dt) if hasattr(unreal.DataTableFunctionLibrary, "export_data_table_to_csv_string") else "n/a"
open(os.path.join(d, "MonsterBaseVo_before.csv"), "w", encoding="utf-8").write(csv)
names = [str(n) for n in unreal.DataTableFunctionLibrary.get_data_table_row_names(dt)]
# 直接读结构体里的 Name 字段
out = []
for n in names[:25]:
    try:
        row = unreal.DataTableFunctionLibrary.get_data_table_column_as_string(dt, "Name")
        out.append("col Name: " + str(row)); break
    except Exception as e:
        out.append("col err " + str(e)); break
open(os.path.join(d, "probe2.txt"), "w", encoding="utf-8").write("\n".join(out))
unreal.log("[Map01Probe2] done")
