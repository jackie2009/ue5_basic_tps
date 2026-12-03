# 样条线布局映射

把一条沿 +X 摆好的直线过道映射到任意样条线上。每个物体离直线中线有多远，到曲线上还是离对应点那么远，左右两侧各走一条等宽轨迹。物体自己的旋转叠在路的朝向上。模型不变形。

## 做一条模板

直线内容放在单独关卡里，自己摆。方块、球、圆柱可以交错，间距、旋转、缩放都可以不一样。工具按每个物体的实际位置来取，不会排成“每隔多少米一个”。

1. 打开 `/Game/SplineLayout/Maps/L_SplineLayout_StraightAuthor`。里面有起点 `SplineLayoutOrigin` 和结束点 `SplineLayoutEnd`。起点缩放保持 `(1,1,1)`。把结束点拖到这条直线的尽头。
2. 在两点之间沿起点的 +X 手动摆物体。+Y 是右侧，+Z 是上方。位置、旋转、间距都按你摆的来。
3. 保存这张关卡。
4. 在要铺路的关卡放 `Spline Layout Actor`，**Capture Source Level** 选这张直线关卡，点 **Capture From Level**。

模板长度是起点到结束点沿前方的距离，不用手填。落在这段里的物体按原位置捕获。起点前面或结束点以外的物体直接跳过，不摆到曲线上，也不夹到端点，不会因此让整次捕获失败。起点缩放不是 1，或父级非均匀缩放造成剪切时，捕获失败并列出问题，源关卡不会被改动。

要在正常光照下看素材，又不要把灯和天空摆到曲线上：做一张共享的光照关卡，放方向光、Sky Atmosphere、Sky Light 和雾。每张素材关卡在 Levels 里把它加为子关卡，勾选 Initially Loaded 和 Lighting Scenario。打开素材关卡时光照会一起出现。捕获只读素材关卡自己，不会打开或扫描它的子关卡。

同一张关卡里如果有只用于查看的地面或天空球，放进名为 `Donot_Layout` 的根下面，或者放进同名的大纲文件夹。这个根以及它下面的物体都不会被捕获。

隐藏、仅编辑器、没有网格的组件会跳过。灯光、骨骼网格、粒子这些不支持的组件会记在报告里，不影响别的静态网格。

## 映射到样条线

1. 把模板赋给 **Layout Template**。Auto Rebuild 打开时会直接生成。
2. 用视口里普通的样条线工具改控制点和切线。拖拽大约每 150 毫秒刷新一次，松开后立即刷新。
3. **Length Mode**
   - Repeat：按模板长度重复，走不完的最后一段只放还落在样条内的物件。
   - Fit：只用一次，纵向间距拉长或缩短，模型和左右偏移不变。
   - Once：只用一次，超出样条的物件不生成。
4. **Follow Rotation** 关闭时，位置仍沿路走，朝向保持模板里的世界朝向。
5. **Orientation Mode** 默认 Yaw Only，物件在坡道上保持原来的直立或倾斜。Full Spline 会跟着坡度翻滚。
6. 根缩放不是 1 时拒绝重建，并保留上一次结果。
7. 点 **Clear Generated** 会删掉生成结果，并暂停拖动样条时的自动更新。再点 **Capture From Level** 会按素材关卡直接摆出来。只想沿用当前模板时，点 **Rebuild Layout**。

生成的是挂在这个 Actor 上的 Instanced Static Mesh。网格、材质或碰撞不同会分成不同组。镜像缩放会各自变成普通 Static Mesh Component。保存关卡后，PIE 和打包都直接使用这些组件，运行时不会重算，也不会做贴地射线。

## 贴地和 Bake

**Snap To Ground** 默认关闭。打开后从算出的位置上下射线，命中地面时高度是地面高度加上模板里的 Z。打不中就留在样条高度，并在 Status 里计数。射线忽略布局 Actor 自己；模板 Actor 可以填进 **Ground Ignore Actor**。

**Bake To Static Mesh Actors** 把当前结果变成独立静态模型，放进 `Baked/SplineLayout_名称`。原来的生成组件会清掉，自动预览关闭。已经 Bake 过就不能再叠一层。带 Per Instance Custom Data 的实例会先警告，因为普通 Actor 留不住这份数据。Bake 出来的 Actor 之后不会被工具改掉。关卡里还有这些 Actor 时再点 Rebuild，会提示可能重复显示。

## 示例

控制台命令 `SplineLayout.CreateExampleContent` 会准备两张关卡：

- `/Game/SplineLayout/Maps/L_SplineLayout_StraightAuthor`：手工摆直线的关卡。里面有起点和结束点，物体由你自己放。关卡已经存在时，这条命令不会覆盖你摆的物体。
- `/Game/SplineLayout/Maps/L_SplineLayout_SCurveExample`：外部样条。**Capture Source Level** 已经指向直线关卡。摆完并保存后，点 **Capture From Level**。

`BP_SplineLayoutActor` 仍在 `/Game/SplineLayout`。
