# basic_tps 项目技术框架与协作规范

本文件是本项目所有 AI 助手与开发者的统一架构红线。开始任何新功能前必须先遵守本规范，**严禁另起炉灶或绕过项目既有技术框架**。

---

## 0. 首要规则：需要时直接关闭编辑器

本规则适用于本项目的所有 AI 助手和所有对话。执行任务时，如需关闭 Unreal Editor，直接关闭并继续工作，无需等待用户确认；无需保留或保存用户在编辑器中的任何未保存修改，必要时可丢弃这些修改。

---

## 1. 核心架构原则：C++ 极简通用底座 + 蓝图实现单机技能独特性

本项目是偏手动操作的单机动作游戏，**不是 MMO 模板化静态配表驱动**。每个技能都允许千差万别，复杂逻辑必须收敛在各自技能蓝图内部，**不能引起公共 C++ 框架膨胀**。

- **C++ 只负责与具体技能无关的通用底座**：
  - 技能 CD / 充能（`USkillComponent`）
  - 怒气基础读写与扣费（`AHeroCharacter`）
  - 通用伤害流水线与元素结算（`UCombatComponent`、`CombatCalculator`）
  - 通用 `GameplayTag` 定义（`CombatGameplayTags`）
  - 装备、词缀、掉落、背包等通用底层系统
- **新增独立复杂功能必须做成独立组件，最小化修改基础角色类**：
  - 无论是 `AHeroCharacter`、`AMonsterCharacter` 还是它们的基类 `ACombatCharacter`，都**严禁**持续把独立的新机制（如预警提示、过血线反击、独立子状态机、专项表现控制等）的大量成员变量与业务逻辑直接堆进角色基类；
  - 应新建独立的 `UActorComponent`（如 `UMonsterTelegraphComponent`、`ULootDropComponent`）封装该机制的配置、运行时状态与核心逻辑，角色类仅保留极简的组件挂载与少量生命周期/事件委托调用；
  - 灯光颜色、亮度、闪光/缩放曲线、粒子、音效和默认素材路径等表现层配置必须放在 `AMagicEffect` 蓝图子类或资产中调整，**禁止**在 C++ 中硬编码具体表现参数与 `/Game/...` 默认素材路径。
- **严禁以下导致框架污染与膨胀的做法**：
  1. **禁止**在 `HeroCharacter`、`SkillComponent`、`SkillLogicBase`、`CombatCalculator` 等核心 C++ 中硬编码任何具体技能 ID（如 `switch(SkillID)`、`if (SkillID == 100005)`）。
  2. **禁止**为单个技能新建专用 C++ 技能子类、专用 C++ Buff 类或专用 C++ `AnimNotifyState`（如 `ANS_SkillChannel`、`UBloodthirstRoarSkillLogic`）。
  3. **禁止**往 `USkillLogicBase` 基类塞特定流派/特定技能的参数结构体，污染所有其他技能面板。
  4. **禁止**因为离线不方便连蓝图，就在 C++ 里暴力硬写本该由蓝图完成的逻辑，或重复造事件桥接/胶水封装（如重复封装蓝图本来就自带的 `Cast`、`Montage_JumpToSection`、`Montage_Stop` 等节点）。
- **新增 C++ 接口前的强制流程**：
  - 先检查现有 C++ 与蓝图框架是否已能实现；
  - 若确实缺少通用基础能力，**先向用户列出最小缺口清单说明原因并征求确认**，再编写极简通用接口。

---

## 2. 既有技能与蓝图通讯框架（必须复用，不得绕过）

在制作新技能前，必须基于以下项目已有闭环，不要重新发明通讯机制：

1. **输入与槽位解耦**：
   - 玩家按键映射、按键按住状态查询、移动输入是否打断蒙太奇，统一由 `BP_Hero` 蓝图管理；
   - 槽位统一按数组下标（`EquippedSkillSlots[SlotIndex]` + `UseSkillSlot(SlotIndex, ...)`）访问；
   - **C++ 底层严禁硬编码具体按键或 `InputAction` 路径**（如 `IA_Skill1..4`、Q/E/C/右键等），也不应反向引入 `EnhancedInput` 轮询按键状态。
2. **技能逻辑载体（`BP_SKLG_*`）**：
   - 继承 `USkillLogicBase`（近战武器类技能优先继承 `BP_SKLG_Sword_Attack` 以复用武器元素与命中后处理）；
   - 每次施法都会独立实例化为 `SkillComp->ActiveSkillLogic`；
   - 具体技能专属参数（如转速、圈数、范围、触发条件等）直接定义在各自的 `BP_SKLG_*` 蓝图内，方便后续天赋/装备系统在运行时动态修改单次施法参数。
3. **动画通知与技能表现通讯**：
   - **瞬发动画事件**：复用 `Content/AnimNotifies/AN_SkillAnim` → `AMagicEffect::OnSkillAnimNotify(FGameplayTag)`；
   - **近战武器判定**：复用 `Content/AnimNotifies/ANS_WeaponTrace`；
   - **通用状态锁**：复用 `UANS_CombatActionLock` + `CombatGameplayTags`（`State.Busy.LockSkill`、`State.Busy.LockMove`、`State.Busy.NoMoveCancel`、`State.Invulnerable`）；
   - **持续计时 / 旋转 / 范围检测 / 弹道 / 复杂表现**：使用 `AMagicEffect` 蓝图子类（Actor，由 `BP_SKLG` 的 `MagicEffectEmitterClass` 生成），利用其自带的 `Tick` / Timer / `MainCollision` / `SphereOverlapActors` + `UCombatComponent::TryHurtTarget` 实现，并通过 `MyContext.SkillLogic` 读取对应 `BP_SKLG_*` 的专属参数。

---

## 3. 数值配置与复用既有语义

- **怒气消耗**：
  - 起手整数怒气门槛与扣除走 `SkillRageCostOverrides` / `DefaultSkillRageCost`；
  - 持续/小数怒气读写与扣除走 `AHeroCharacter` 的 `GetCurrentRage` / `SetCurrentRage` / `HasEnoughRageFloat` / `ConsumeRageFloat`。

---

## 4. UI 实现规范

- 正式 UI 必须使用 **UMG 蓝图资产（`WBP_*`）负责排版布局与视觉表现 + C++ `UUserWidget` 基类通过 `BindWidget` / `BindWidgetOptional` 绑定数据逻辑**。
- **禁止**在 C++ 中用 `WidgetTree->ConstructWidget` 批量拼装正式界面布局（`CodeLayout`），确保调 UI 样式无需改 C++ 代码。

---

## 5. 资产组织与战斗手感约定

- **美术和音频素材默认只保留 UE 资产**。AI 生成或从第三方下载的图片、音效、模型等，先放在临时目录，导入并确认 `Content/` 下的资产可用后清理临时文件。除非用户明确要求，不在项目中保留源文件或下载包，也不重建根目录 `SourceArt/`。后续编辑可从 UE 导出、重新生成或按来源重新下载。
- **第三方素材的署名和授权统一记在 `ThirdPartyNotices/CREDITS.md`**。清理源文件前记录作者、原始链接、许可、必要的修改说明及 UE 资产位置。该目录仅存放署名和许可文档，不放素材。按许可要求保留必要的声明和许可文本。
- **禁止技能蒙太奇命名为包含 `Dodge`**：`AHeroCharacter::IsDodgeMontage` 会将名称含 `Dodge` 的蒙太奇识别为闪避。
- **资产目录整洁**：项目新建的技能蓝图与蒙太奇统一放在 `Content/TableDataExtra/Skills/`（按职业分子目录），不要混放进第三方动作包的原始动画序列目录。
- **战斗设计基调**：本项目追求**偏手动操作的冷兵器近战体验（类似第一人称冷兵器手感 + 第三人称相机）**，避免强自动锁敌、强自动转向等过度辅助，突出手动瞄准、空间走位与攻防时机。

---

## 6. 自动化测试代码规则

- **默认不新增、不提交测试代码**：AI 在开发中为自我验证写的 C++ 自动化测试，视为一次性脚手架，任务完成后删除，不留在仓库里。验证优先用编译、进游戏实测或 PIE 观察。
- **只有用户明确要求“长期保留”时才提交测试**，且必须同时满足：
  1. 测的是 C++ 通用底座中**规则明确、很少变动**的逻辑（如伤害公式、抗性上限、元素结算、索敌条件），而不是表现或调参；
  2. 出错后**难以在游戏里肉眼发现**；
  3. 不依赖具体美术资产、特效尺寸、UI 比例、掉落数值或单个技能。
- **禁止**为测试方便而扩展或改动正式 C++ 框架，也不要为单个技能、特效、HUD 编写测试。
- 现有长期测试仅保留 `Source/basic_tps/Test/` 下的 `CombatAttributeTests.cpp`、`CombatTargetFinderTests.cpp`、`CombatTargetingTests.cpp`（及 `CombatTestSkillLogic.h`）。修改伤害流水线或索敌规则时应保证它们通过；规则本身被有意修改时同步更新断言，而不是删除或注释测试。
- 注意：同目录下的 `TestActorComponent` 被多个关卡引用、`eventtest/EventBusSubsystem` 不是测试代码，**不得**当作测试删除。

---

## 7. C++ 必须同时能在 Windows（MSVC）编过

本工程在 Mac（clang）和 Windows（MSVC）上都会编译。MSVC 把一些警告当错误，规则比 clang 严，**Mac 编过不代表 Windows 能过**。写 C++ 时：

- 局部变量、参数、lambda 参数**不能和类成员同名**，父类（引擎类）的成员也算（C4458）。常见坑：UWidget 子类里的 `Cursor`、`Slot`、`Visibility`、`ToolTip`、`Clipping`、`Navigation`；AActor / UActorComponent 子类里的 `Owner`、`Instigator`、`Tags`。
- 内层作用域**不能重复用外层的变量名或参数名**（C4456 / C4457），包括 if 初始化语句、for 循环变量、lambda 内部。
- 窄化转换写显式 cast（如 `UE_ARRAY_COUNT` 返回的 `size_t` → `int32`，`double` → `float`）。

---

## 8. 暂不考虑旧存档兼容（发布前临时规则）

项目尚未正式发布，开发人员每次都会用新号重新体验流程。**在正式发布前（用户明确移除本规则前），所有功能改动与开发都不需要考虑旧存档兼容，也不要为旧存档额外编写迁移、兜底或兼容代码。**
