# -*- coding: utf-8 -*-
"""
营地商人交易界面：生成 /Game/UI/Inventory/WBP_ShopPanel，复制 WBP_InventoryScreen 为 WBP_ShopScreen
（左边属性面板换成商人栏，父类改成 UShopScreenWidget）。可重复执行。要先编译 C++。
结果写 Saved/ShopBuild.txt
"""
import unreal, os, traceback

OUT = os.path.join(unreal.Paths.project_saved_dir(), "ShopBuild.txt")
log = []
try:
    ok = unreal.ItemSystemWBPBuilder.build_shop_widget_blueprints()
    log.append("build_shop_widget_blueprints: %s" % ok)
    for p in ["/Game/UI/Inventory/WBP_ShopPanel", "/Game/UI/Inventory/WBP_ShopScreen"]:
        log.append("%s exists: %s" % (p, unreal.EditorAssetLibrary.does_asset_exist(p)))
except Exception:
    log.append(traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log) + "\n")
unreal.log("\n".join(log))
