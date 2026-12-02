# Emberfall｜余烬陨落

> Unreal Engine 5.8 · Gameplay Ability System · 暗黑奇幻第三人称 ARPG · 局域网双人合作

一个以 GAS 为核心骨架的动作 RPG 工程。项目基于开源项目 [GAS_Dura](https://github.com/hangge1/GAS_Dura) 改造，**保留其美术资产与技能框架骨架**，在其之上完成了 GAS 系统的缺陷修复与重构、引擎升级、联机改造、模块化拆分与一套自研编辑器工具。

[B 站项目演示](https://b23.tv/maaoAyq)

## 上游项目与本项目的边界

| 内容 | 来源 |
| --- | --- |
| 角色 / 怪物 / 场景美术资产 | 上游 GAS_Dura（MIT） |
| GAS 技能、属性与伤害结算骨架 | 上游 GAS_Dura（MIT） |
| **GAS 缺陷修复与重构、引擎升级、联机、数据驱动与 Game Feature、编辑器工具、界面本地化** | **本项目改造** |

## 我做了什么

### 1. GAS 系统：从「能跑」修到「能讲」

上游的 GAS 骨架足以跑通单人 demo，但在**重复初始化、联机复用、异常配置、蓝图契约**这四类真实场景下会出错。这一节是把它逐项挖出来修掉的记录，也是本项目技术含量最集中的部分。

#### 1.1 起始技能改为数据资产（AbilitySet）

上游把开局技能硬编码成蓝图里的 `TArray<TSubclassOf<UGameplayAbility>>`，槽位取自每个技能 CDO 上的 `StartupInputTag`，攻防与被动分成两条几乎重复的授予函数。

改为 `UDuraAbilitySet` 数据资产，条目为 `(Ability, Level, DefaultSlot)`：

| 改造点 | 上游做法 | 现在 |
| --- | --- | --- |
| 技能来源 | 蓝图里手填数组，改配置要动蓝图 | `DA_DuraStartupAbilities` 资产，与代码解耦 |
| 槽位分配 | 无条件写死 CDO 上的 `StartupInputTag` | 槽位为空才占用，已被占用则降级为 `UnLocked`，不覆盖玩家自己的配装 |
| 授予接口 | `AddCharacterAbilities` / `AddCharacterPassiveAbilities` 两套 | 统一 `InitializeStartupAbilities`，被动在服务端统一激活 |
| 回收 | 无（技能只进不出） | `GrantAbilitySet` 返回句柄，`RemoveAbilitySet` 按 `SourceObject` 精确回收 |
| 校验 | 无 | `IsDataValid` 检查空技能类、等级小于 1、非法槽位标签 |

`GrantAbilitySet` 的第四个参数 `Source` 写进 `FGameplayAbilitySpec`，回收时用它比对：

```cpp
for (const FGameplayAbilitySpecHandle Handle : Handles)
{
    if (const FGameplayAbilitySpec* Spec = FindAbilitySpecFromHandle(Handle);
        Spec && Spec->SourceObject.Get() == Source)
    {
        ClearAbility(Handle);
    }
}
```

这样插件授予的技能与玩家自己解锁的同名技能不会互相误删 —— 这是 Game Feature 可运行时启停的前提。

被动的激活与特效也补成了成对操作：`TryActivateAbility` 成功后才广播 `MultiCastActivatePassiveEffect(tag, true)`，回收时先广播 `false` 再 `ClearAbility`，避免光环类特效关不掉。读档路径同步归一：先全部 `GiveAbility`，再对已装备被动统一激活，不再混用 `GiveAbilityAndActivateOnce`。

#### 1.2 服务端权威：点数与装备状态机

这一组是**可以把点数刷成负数**的实际漏洞。

| 问题 | 原实现 | 修法 |
| --- | --- | --- |
| 属性点可白嫖 | 先发 GameplayEvent 扣属性，最后才扣点，且不校验余额 | 先校验 `Avatar` 有效、实现 `UPlayerInterface`、`AttributePoints > 0`、Tag 属于四个主属性之一，再扣点发事件 |
| 技能点可刷 | 同样是先改 Spec 再扣点 | 改为「校验余额 → 改 Spec → `MarkAbilitySpecDirty` → 扣点 → 回传客户端」，中途任何一步不满足直接 return |
| 负数存档 | `SetAttributePoints` 直接赋值 | `FMath::Max(0, ...)` 钳制，旧存档的负数不再污染新档 |
| 换下技能状态残留 | `ServerEquipAbility` 只 `ClearSlot` | 补 `RemoveTag(Equipped)` + `AddTag(UnLocked)` + `MarkAbilitySpecDirty` |

原实现在客户端连点时可以做到「一个点升两级」，或者在点数为 0 时继续触发属性事件。这类问题在单人 demo 里几乎测不出来，一旦开联机就是可复现的作弊路径。

对应的自动化测试 `Dura.Runtime.GAS.ProgressionPoints` 覆盖了这个矩阵：非法 Tag 不扣点、一个点只触发一次事件、点数不可为负、二次请求不给免费等级、新点才允许升二级。

#### 1.3 委托与对象生命周期

GAS 大量依赖委托，漏解绑是最容易埋雷的地方，这里修了三处性质不同的问题：

- **重复绑定**：`AbilityActorInfoSet` 无条件 `AddUObject(OnGameplayEffectAppliedDelegateToSelf)`。角色重生或重连时同一 ASC 会被重新初始化，UI 侧于是收到重复的效果通知，飘字和受击反馈叠加。修为 `IsBoundToObject` 守卫，并有测试 `Dura.Runtime.GAS.ReinitializingActorInfoNotifiesOnce` 锁定行为。
- **悬空 lambda**：`ExecCalc_Damage` 结算径向伤害时用 `AddLambda` 捕获**栈上**的 `DamageTypeValue` 引用，结算完从不解绑。受害者身上的委托会长期持有指向已销毁栈帧的 lambda，后续再结算还会累积多份绑定。修为记录 `FDelegateHandle`，`ApplyRadialDamageWithFalloff` 返回后立即 `Remove`。
- **漏解绑**：`UWaitCooldownChange::EndTask` 只解了 Tag 事件，漏掉 `OnActiveGameplayEffectAddedDelegateToSelf`；`DuraPassiveAbility` 重复激活前不解绑旧委托。两处都补齐。

#### 1.4 UE 5.8 语义变更暴露的实质错误

升级过程中最值得说的是：有几处代码在旧版本下「看起来正常」，到 5.8 才变成必然出错。

- **`TMap::operator[]` 缺键语义变更**。5.8 起对缺失键使用 `operator[]` 是断言而非插入默认值。伤害类型到 Debuff / 抗性的映射表查找全部改为 `FindRef` 并安全降级，否则遇到未配置的伤害类型就崩。
- **一处 `checkf` 条件写反且查错了键**。抵抗判定的断言拿 `DamageTypeTag` 去查本该由 `ResistanceTag` 索引的表，断言本身又写成了「存在则失败」，等于长期空转；改成 `FindRef` 之后才真正生效。
- **断言降级**。`CharacterClassInfo::GetClassDefaultInfo` 的 `FindChecked` 改为 `Find` + 告警回退 Warrior；`TravelToMap` 的 `Maps.FindChecked` 改为 `Find` + 提前返回。配置漏一项不再直接崩掉编辑器或运行时。
- 其余弃用 API 清理、const 约束与 `TMap` 迭代器适配散布在各模块，见提交历史。

#### 1.5 蓝图契约的隐式依赖

两个坑，性质相反但都只能靠「改完必须验资产」才发现：

- **缺 `UPARAM(ref)`**：`SetDeathImpulse`、`SetKnockbackForce`、`SetRadialDamageOrigin` 三个 Setter 的 `FGameplayEffectContextHandle&` 没标 `UPARAM(ref)`，UHT 会把它当**输出引脚**。蓝图里节点看着连上了，实际写不回去，击退和死亡冲量静默失效。
- **拼写「修正」踩坑**：把 `OutAddditionalTargets`、`AdditianalTargetDied` 改成正确拼写后，`GA_Electrocute` 的蓝图实现图表按 `FName` 绑定断掉，编译失败、事件静默失效。最终回退命名并加注释说明**此处不能改**。

后者是这一轮里唯一一次「改对了反而错」，验证手段是跑一遍全量蓝图编译（141/141 通过）才发现。

#### 1.6 概率与数组边界

- 掉落、格挡、暴击、击退的抗性判定原本统一是 `RandRange(1, 100) < Chance`，取值范围 1–100 永远取不到 0，因此 **100% 概率也不触发**。统一改 `<=`。
- `DuraSummonAbility::GetRandomMinionClass` 在 `MinionClasses` 为空时执行 `RandRange(0, -1)`，越界访问。补空数组早退。
- `PointCollection` 在循环内重复做 1500 半径查询，属无效开销，提到循环外；未命中阻挡面时不再写入无效 `ImpactPoint`。
- `DuraPlayerController::AbilityInputTagPressed` 缺 `Player_Block_InputPressed` 拦截，**眩晕期间按键仍能放技能**；`MouseTrace` 缺 `Player_Block_CursorTrace`，且会读到过期的命中缓存。两处补齐。

#### 1.7 HUD 经验条

`OnXPChanged` 的百分比算法把 `LevelUpInformation[Level]` 与 `[Level-1]` 当作当前等级的区间边界，实际语义错位一格：刚进游戏和满级时都会算错，满级后甚至溢出 1.0。

改为按 `[Level-1] → [Level]` 取区间、`Clamp(0, 1)`、满级直接返回 1.0；并在 `BroadcastInitialValue` 补发一次初始 XP，进游戏时经验条不再从 0 开始。测试 `Dura.Runtime.UI.InitialAndMaxLevelXP` 覆盖四个点：初始值 0.25、升级区间内 0.5、满级 1.0、满级后继续获得经验仍为 1.0。

### 2. 数据驱动与 Game Feature（参考 Lyra 思路的轻量实现）

上游把地牢与开局技能写死在代码里。本项目改为资产驱动：

- `UDuraLanMatchDefinition`：地图、显示名、人数上限、开怪人数与刷怪编排，全部落在数据资产
- `UDuraAbilitySet`：角色初始技能、等级与默认槽位（见 1.1）
- `UDuraLanMatchFeatureAction`：Game Feature Action，在插件内注册对局，并记录技能句柄做精确回收
- `Plugins/GameFeatures/DuraDungeon2`：完整插件化示例，运行时可启停，验证了「注册 → 激活 → 授予与复制 → 退出回收 → 停用清理 → 再激活」整条生命周期

> 说明：这里借鉴的是 Lyra 的**数据驱动 + Game Feature 模块化**思路，并非移植其 `ExperienceManagerComponent`。加载阶段、运行时切换与 `PawnData` 绑定未实现，激活时序由 `UDuraLanSubsystem` 显式驱动 —— 这是为了让联机流程可控而做的取舍。

### 3. 局域网双人联机（服务端权威）

- `UDuraLanSubsystem` 统一承载开房、发现、加入与离开，界面为 C++ Slate 自绘，不依赖 UMG 资产
- 房主以 **listen server** 开图，击杀与伤害在房主侧结算，客户端接收同步后的属性
- 房间发现走 **UDP 17777 广播**，同时保留手输 IPv4 直连入口，跨网段场景不依赖广播
- 容量校验放在 `PreLogin`，满员时返回明确失败原因
- 双开自测时发现前后台进程争用 GPU 导致移动队列积压，定位后为两端加 60 FPS 上限，退出时恢复原值

### 4. 引擎升级到 UE 5.8

上游工程停留在旧版本，本项目完整迁移到 **UE 5.8.3**：

- 清理已弃用 API，适配 `TMap` 语义变化与新增的 const 约束（由语义变更直接引发的功能缺陷见 1.4）
- 将历史断言降级为判空，补齐全链路空指针防护
- 接入 `ModelViewViewModel`、`GameFeatures`、`MotionWarping` 等插件
- 编译目标 `DuraEditor Win64 Development`，运行模块 `Dura`

### 5. 自研编辑器工具：GAS 配置校验器

新增独立编辑器模块 `DuraEditor`，解决「GAS 配置错误只能在运行时才暴露」的问题：

- 主工具栏按钮 + 可停靠 Nomad Tab 面板
- 基于 Asset Registry 递归扫描技能、效果与职业配置，检查缺失技能类、非法标签、等级表断档、技能 Tag 重复等
- 结果按严重度分级，支持筛选、搜索、双击定位资产，可导出报告到 `Saved/GASValidator/`
- 控制台入口：`Dura.GASValidate`、`Dura.GASValidatorOpen`、`Dura.GASValidatorExport`

源码：[扫描核心](Source/DuraEditor/GasValidatorCore.cpp) · [编辑器子系统](Source/DuraEditor/GasValidatorSubsystem.cpp) · [Slate 面板](Source/DuraEditor/SGasValidatorPanel.cpp)

### 6. 工程化收尾

- 全量 `LogTemp` 替换为项目日志通道 `LogDura`，便于过滤与定位
- 资产实现 `IsDataValid`，配置错误在保存与命令行校验阶段即报出
- 运行时自动化测试覆盖三类风险：进度点数分配（`Dura.Runtime.GAS.ProgressionPoints`）、ASC 重复初始化通知（`Dura.Runtime.GAS.ReinitializingActorInfoNotifiesOnce`）、HUD 经验条边界（`Dura.Runtime.UI.InitialAndMaxLevelXP`）
- UAT 完整 Cook 与打包流程可复现

### 7. 界面本地化

阅读上游工程源码时顺手把面向玩家的界面文本换成了中文：主菜单、读档界面、技能菜单、属性面板与 HUD 提示，技能描述也一并处理，包括未解锁状态和满级时的提示文案。另外配置了中文字体回退，避免缺字。

### 8. 性能优化

| 案例 | 改动 | 实测 |
| --- | --- | --- |
| **GAS 范围伤害** | 保留技能侧的范围候选。一次目标结算只检查该目标的碰撞组件、遮挡和距离，把衰减系数用于各伤害类型，移除逐目标重复的全场景伤害调用。 | 16 个目标的整批结算 P50 **23.11 → 2.04 ms**，下降约 91%。 |
| **伤害飘字** | 本地 PlayerController 回收播放结束的 WidgetComponent。复用时重设坐标和显示状态，沿用伤害、暴击与格挡的蓝图动画，最多保留 32 个空闲组件。 | 8 波共 192 条飘字使用的不同组件数 **192 → 24**。每波 24 条的发起耗时 P50 **1.67 → 0.36 ms**，下降约 78%。 |
| **敌人索敌** | 行为树从世界 Actor 标签扫描收窄到 Pawn，再筛 Player 标签。 | 单只萨满场景的候选查询 P50 **154.8 → 19.7 µs**，整帧 P50 两版均为 5.19 ms。 |
| **整帧渲染** | 调整 Lumen 间接光、反射和 TSR 历史缓存预算，测试固定 1920×1080 的实际渲染分辨率。涉及反射、间接光与运动细节的画质取舍。 | Dungeon1 定点整帧 P50 **10.15 → 8.10 ms**，按帧时间中位数换算约 **98.6 → 123.4 FPS**。 |

两项战斗优化使用 Win64 Development 打包版和相同脚本，交替前后各测三次。每轮 30 次 16 目标范围结算、8 波各 24 条飘字，以 UE CSV Profiler 的每轮 P50 再取三轮中位数。这些是两条战斗路径的游戏线程耗时。定点整帧数据来自另外的窗口化渲染测试。

[范围伤害执行](Source/Dura/Private/AbilitySystem/ExecCalc/ExecCalc_Damage.cpp) · [目标遮挡与衰减](Source/Dura/Private/AbilitySystem/DuraAbilitySystemLibrary.cpp) · [飘字复用](Source/Dura/Private/Player/DuraPlayerController.cpp) · [自动化验收](Source/Dura/Private/Tests/DuraCombatOptimizationTests.cpp)

## 玩法说明

核心是 GAS 战斗循环：**击杀 → 获得经验 → 升级 → 属性点与技能点 → 在技能菜单按等级解锁技能 → 更强的输出**。配套掉落拾取、消耗品、检查点与死亡重生。

需要说明的是，本项目**没有做关卡制的通关流程**：没有 Boss 结算，也没有胜利界面。地图之间通过 `AMapEntrance` 触发区切换，而联机模式下该入口被显式禁用（传送门只在单机生效），一局对局固定在一张地图内完成。

## 运行

### 直接试玩

打开 [GitHub 最新版本](https://github.com/pandaadsas/Emberfall-GAS/releases/latest)，在 Assets 中下载 `Emberfall-Win64-*.zip`。解压后运行 `Windows/Dura.exe`。首次联机时请允许 Windows 防火墙的专用网络访问。

### 从源码构建

1. 安装 **Unreal Engine 5.8** 与 **Visual Studio 2022**（组件清单见 `.vsconfig`）
2. 右键 `Dura.uproject` → Generate Visual Studio project files
3. 编译 `DuraEditor Win64 Development`，打开工程即可

### 双人联机

1. 房主在主菜单右上角面板点击「创建房间」，进入地牢后把面板显示的 IPv4 地址发给队友
2. 队友在主菜单输入该地址（可带端口，省略时用 UDP 7777）加入
3. 同机自测时两次启动 `Dura.exe`，客户端填 `127.0.0.1`

同一局域网内可直接互连；跨网络需要虚拟局域网工具或端口转发。工程未接入在线子系统，不含 NAT 穿透。

## 目录结构

```
Source/
  Dura/          运行时模块：GAS、角色、AI、UI、存档、联机
    Private/Tests/    GAS 与 HUD 的运行时自动化测试
  DuraEditor/    编辑器模块：GAS 配置校验器
Plugins/
  GameFeatures/DuraDungeon2/   插件化地牢示例
Content/         蓝图、地图、技能、特效、字体
Data/            升级经验与职业成长曲线
tools/           资产生成与构建脚本
Config/          引擎与项目配置
```

## 致谢与许可

上游项目：[GAS_Dura](https://github.com/hangge1/GAS_Dura)（MIT License，Copyright © 2024-2026 Zhihang Zhang）。本工程在其基础上完成上述改造，同样以 MIT 协议开源，详见 [LICENSE](LICENSE)。第三方素材与课程资料仍遵循其原始授权。

感谢 Epic Games 的 Gameplay Ability System，以及社区教程对 GAS 学习生态的贡献。
