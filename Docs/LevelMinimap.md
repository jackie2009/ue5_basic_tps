# 关卡小地图与大地图

烘焙从 Player Start 脚下的 Recast 导航多边形开始，沿导航连接查找可达地面。与出生点不连通的孤岛不会画入底图。运行时由战斗 HUD 读取关卡里的 `LevelMinimap`，裁取角色周围的正方形区域。角色始终居中，箭头表示角色朝向。没有 Actor、没有底图或角色离开覆盖盒的水平范围时自动隐藏。

按 **M** 打开大地图，游戏暂停。大地图按比例显示整个覆盖范围，并标出角色位置和朝向。按 **M** 或 **Esc** 关闭并继续游戏。背包、技能、商店或暂停菜单打开时不响应开图快捷键。

## 地图名称与战争迷雾

关卡名称、营地类型与战争迷雾探索半径统一配置在关卡表 `/Game/TableData/MapBaseVo`（源文件 `DataTableSrouce/MapBaseVo.csv`，结构 `FMapBaseVo`），由 `UTableDataManagerSubsystem` 启动时加载。

`MapType = Camp` 的营地关卡自动关闭战争迷雾。进入时小地图直接显示视野内的道路，按 M 可见完整营地。

冒险关卡的大小地图共享同一张迷雾。进入时只显示出生位置附近的道路，移动时按水平距离揭开，边缘渐隐，不做墙体遮挡检测。探索记录由当前 `LevelMinimap` 实例持有，打开或关闭地图不会清除。重新进入关卡从头探索，不读写存档，不改动烘焙底图。

- `MapName` 是按 M 打开大地图时的标题（同时也是传送门未单独填名称时的默认标题）。未填写或未在表中配置时显示关卡资产短名。
- `MinimapRevealRadius` 是探索半径，单位为厘米。安全区可填 `0` 关闭迷雾，营地（`MapType = Camp`）自动关闭。骷髅山谷三关使用 `1250`，未配置时默认 `1200`。修改后重新导入或保存 `MapBaseVo` 即可，无需重新 Bake。

## 给新关卡配置

1. 在持久关卡里放置一个 **Level Minimap**。世界分区关卡保持 **Is Spatially Loaded** 关闭，让它随关卡常驻。
2. 移动 Actor 到地图中心，选中 **Coverage** 组件修改 **Box Extent**。X、Y 是半长，Z 限定要投影的楼层。保持盒子水平，可用 Yaw 调整方向。盒子的本地 +X 朝图上方，+Y 朝右。
3. 确认出生点附近有导航网格。若有多个出生点，将目标出生点的 **Player Start Tag** 设置为 `MinimapStart`。未指定时按 Actor 内部名称排序取第一个。
4. 加载完整覆盖区，构建导航并按 P 检查可走区域。选中 **Level Minimap**，在详情面板点击 **Bake Minimap**，保存关卡、外部 Actor 和纹理。生成位置为关卡同级目录下的 `Minimaps/T_Minimap_<关卡名>`。
5. 在 `/Game/TableData/MapBaseVo`（及 `DataTableSrouce/MapBaseVo.csv`）中补充该关卡条目（名称、关卡类型与探索半径）。运行 PIE，检查出生点、路口和边界。改变出生点、导航、覆盖盒或 **Resolution** 后重新烘焙。导航未就绪或覆盖盒内没有可走区域时，烘焙会提示原因并保留原图。

## 调整显示

- **View Width** 设置屏幕上小地图一边对应的世界长度，单位厘米。值越小，局部越大。修改后无需重烘焙。大地图的显示范围由 Coverage 控制。
- **Map Texture** 可换成与覆盖盒对齐的自绘底图。将纹理 X/Y 寻址设为 Clamp，四周留一圈纯色背景。再次 Bake 会切回自动生成的纹理。
- 在 `/Game/UI/WBP_CombatCharater` 的 `MinimapPanel` 调整位置和方形尺寸。大地图是同一 HUD 中的独立弹层 `LevelMapOverlay`，展开后可在 `LevelMapCard` 中编辑版式。`LevelMapArea` 需保持正方形。两种地图共享底图。

一张图只表示一层平面投影。上下重叠的道路会叠在一起，动态开关门和临时障碍不会更新底图。
