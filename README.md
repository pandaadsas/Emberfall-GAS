# Emberfall｜余烬陨落

> Unreal Engine 5.8 · Gameplay Ability System · 暗黑奇幻第三人称 ARPG · 局域网双人合作

一个以 GAS 为核心骨架的动作 RPG 工程。项目基于开源项目 [GAS_Dura](https://github.com/hangge1/GAS_Dura) 改造，**保留其美术资产与技能框架骨架**，在其之上完成了引擎版本升级、全量汉化、联机改造、模块化重构与一套自研编辑器工具。

## 上游项目与本项目的边界

| 内容 | 来源 |
| --- | --- |
| 角色 / 怪物 / 场景美术资产 | 上游 GAS_Dura（MIT） |
| GAS 技能、属性与伤害结算骨架 | 上游 GAS_Dura（MIT） |
| **引擎升级、汉化、编辑器工具、联机、数据驱动与 Game Feature** | **本项目改造** |

## 我做了什么

### 1. 引擎升级到 UE 5.8

上游工程停留在旧版本，本项目完整迁移到 **UE 5.8.3**：

- 清理已弃用 API，适配 `TMap` 语义变化与新增的 const 约束
- 将历史断言降级为判空，补齐全链路空指针防护
- 接入 `ModelViewViewModel`、`GameFeatures`、`MotionWarping` 等插件
- 编译目标 `DuraEditor Win64 Development`，运行模块 `Dura`

### 2. 全量汉化

- C++ 注释与日志文本全量中文
- 游戏内文本通过 `LOCTEXT` 与富文本样式表汉化
- 蓝图内的按钮、提示与技能描述汉化
- 汉化过程以词表驱动，工具链位于 `tools/l10n_*.py` 与 `tools/message_table.csv`，可重复执行

### 3. 自研编辑器工具：GAS 配置校验器

新增独立编辑器模块 `DuraEditor`，解决「GAS 配置错误只能在运行时才暴露」的问题：

- 主工具栏按钮 + 可停靠 Nomad Tab 面板
- 基于 Asset Registry 递归扫描技能、效果与职业配置，检查缺失技能类、非法标签、等级表断档、技能 Tag 重复等
- 结果按严重度分级，支持筛选、搜索、双击定位资产，可导出报告到 `Saved/GASValidator/`
- 控制台入口：`Dura.GASValidate`、`Dura.GASValidatorOpen`、`Dura.GASValidatorExport`

源码：[扫描核心](Source/DuraEditor/GasValidatorCore.cpp) · [编辑器子系统](Source/DuraEditor/GasValidatorSubsystem.cpp) · [Slate 面板](Source/DuraEditor/SGasValidatorPanel.cpp)

### 4. 局域网双人联机（服务端权威）

- `UDuraLanSubsystem` 统一承载开房、发现、加入与离开，界面为 C++ Slate 自绘，不依赖 UMG 资产
- 房主以 **listen server** 开图，击杀与伤害在房主侧结算，客户端接收同步后的属性
- 房间发现走 **UDP 17777 广播**，同时保留手输 IPv4 直连入口，跨网段场景不依赖广播
- 容量校验放在 `PreLogin`，满员时返回明确失败原因
- 双开自测时发现前后台进程争用 GPU 导致移动队列积压，定位后为两端加 60 FPS 上限，退出时恢复原值

### 5. 数据驱动与 Game Feature（参考 Lyra 思路的轻量实现）

上游把地牢与开局技能写死在代码里。本项目改为资产驱动：

- `UDuraLanMatchDefinition`：地图、显示名、人数上限、开怪人数与刷怪编排，全部落在数据资产
- `UDuraAbilitySet`：角色初始技能、等级与默认槽位，服务端授予、客户端初始化
- `UDuraLanMatchFeatureAction`：Game Feature Action，在插件内注册对局，并记录技能句柄做精确回收
- `Plugins/GameFeatures/DuraDungeon2`：完整插件化示例，运行时可启停，验证了「注册 → 激活 → 授予与复制 → 退出回收 → 停用清理 → 再激活」整条生命周期

> 说明：这里借鉴的是 Lyra 的**数据驱动 + Game Feature 模块化**思路，并非移植其 `ExperienceManagerComponent`。加载阶段、运行时切换与 `PawnData` 绑定未实现，激活时序由 `UDuraLanSubsystem` 显式驱动 —— 这是为了让联机流程可控而做的取舍。

### 6. 工程化收尾

- 全量 `LogTemp` 替换为项目日志通道 `LogDura`，便于过滤与定位
- 资产实现 `IsDataValid`，配置错误在保存与命令行校验阶段即报出
- 运行时自动化测试覆盖经验条、属性点与技能点分配
- UAT 完整 Cook 与打包流程可复现

## 玩法说明

核心是 GAS 战斗循环：**击杀 → 获得经验 → 升级 → 属性点与技能点 → 在技能菜单按等级解锁技能 → 更强的输出**。配套掉落拾取、消耗品、检查点与死亡重生。

需要说明的是，本项目**没有做关卡制的通关流程**：没有 Boss 结算，也没有胜利界面。地图之间通过 `AMapEntrance` 触发区切换，而联机模式下该入口被显式禁用（传送门只在单机生效），一局对局固定在一张地图内完成。

## 运行

### 直接试玩

在 [Releases](https://github.com/pandaadsas/Emberfall-GAS/releases/latest) 下载 Win64 包，解压后运行 `Windows/Dura.exe`。首次运行需要允许 Windows 防火墙的专用网络访问。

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
  DuraEditor/    编辑器模块：GAS 配置校验器
Plugins/
  GameFeatures/DuraDungeon2/   插件化地牢示例
Content/         蓝图、地图、技能、特效、字体
Data/            升级经验与职业成长曲线
tools/           资产生成、汉化与构建脚本
Config/          引擎与项目配置
```

## 致谢与许可

上游项目：[GAS_Dura](https://github.com/hangge1/GAS_Dura)（MIT License，Copyright © 2024-2026 Zhihang Zhang）。本工程在其基础上完成上述改造，同样以 MIT 协议开源，详见 [LICENSE](LICENSE)。第三方素材与课程资料仍遵循其原始授权。

感谢 Epic Games 的 Gameplay Ability System，以及社区教程对 GAS 学习生态的贡献。
