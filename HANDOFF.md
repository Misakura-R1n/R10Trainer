# R10 修改器开发交接

## 当前状态

| 项目 | 位置 |
|---|---|
| 源码 | 默认分支 `codex/initial-import`，版本 [v0.9.8](CHANGELOG.md#098--2026-12-12)。升级时先恢复旧组件，再安装新版配套的 `full` AIN 和 DLL，随后重启游戏。 |
| 本机 .NET SDK | 从仓库根目录运行构建脚本时，传入 `-DotNetPath '..\AliceInCradle\.tools\dotnet\dotnet.exe'` 可使用本机的 SDK 10.0.403。 |
| 本地玩家包 | `artifacts/R10Trainer-v0.9.8-win-x86.zip`。构建提交和配方指纹见包内 `build-info.json`。 |
| 共享物品★实机副本 | `artifacts/item-star-game`。游戏已退出，隔离存档路径见 `artifacts/live/item-star/bridge-sandbox.json`。 |
| 宝箱发现率实机副本 | `artifacts/treasure-find-game`。游戏和修改器已退出，副本已恢复为配套的新版 full AIN 和 DLL。隔离存档路径见副本的 `bridge-sandbox.json`。 |
| 资源实机副本 | `artifacts/live/resource-hud/game-bugfix`，已恢复为配套的 `full` 组件。游戏和修改器均已退出，隔离存档及文件校验见同目录的 `bridge-sandbox.json` 和上级目录的 `integrity.json`。 |
| 多版本构建输入 | `artifacts/patch-compatibility-inputs/<版本 ID>/Rance10.ain`。`bugfix` 和 `japanese-original` 目录含各自的 EXE 与 INI |
| 中文 BugFix 实机清单 | `artifacts/live/drop-dedup/identity.json` 记录隔离存档、组件指纹及源文件校验结果。 |

[安装、构建与 MCP](README.md) · [发布记录](https://github.com/Misakura-R1n/R10Trainer/releases) · [维护规范](AGENTS.md)

## 验证

| 范围 | 本地证据 |
|---|---|
| v0.9.8 | `artifacts/bridge/v0.9.8-package-build.log` 记录八版离线构建、临时副本安装还原与 x86 辅助进程检查。模拟回归包括拒绝命令后解除旧锁、重新采样前禁用旧输入、同 PID 重启、管道截断及卡片详情刷新。`v0.9.8-controls.log` 和 `v0.9.8-single.log` 分别对应开发组件和单独构建 40 级宝箱补丁。符号链接用例因 Windows 权限不足跳过。下列实机记录来自此前版本。 |
| 连接、编辑和恢复 | `artifacts/bridge/review-fixes-managed.log` 覆盖首次等待组件心跳、失联重选、PID 复用、读档时清除和拒绝旧草稿、八版资源脚本指纹以及组件副本损坏后的原件恢复。使用模拟连接和临时文件。 |
| 玩家包与战斗操作 | 单配方正式打包的拒绝记录见 `artifacts/bridge/review-fixes-partial-publish.log`，完整八版的隔离打包记录见 `artifacts/bridge/review-fixes-package.log`。`artifacts/bridge/review-fixes-full.log` 记录八版离线构建和安装还原，以及独立 x86 进程拒绝旧目标和旧选择中的指令。默认 MCP 输出目录在此次构建中被运行中的进程占用，独立输出的发布和冒烟记录见 `artifacts/bridge/review-fixes-controls-smoke.log`。 |
| 中文 BugFix 资源栏 | `artifacts/live/resource-hud/observations.jsonl` 记录桥接读数。使用 `full` 组件和修改器，第一部作战任务选择界面原地显示食券与勋章补满后的 3／2，关闭开关后分别改为 1／0。第二部普通隔离档在 `full` 组件下确认冒险页金块 3→1、友情 3→0、再次补满时均恢复 3，勋章也从手动设定的 3 枚清零。关闭修改器后补满开关复位。定向场景借用编制按钮调用原版勋章奖励，实测获奖弹窗在打开期间保持 3 枚，之后显示部队级别上升，部队等级 4→5，自动补回 2 枚。定向 AIN 也用于生成第二部普通读档种子。原档 70 个文件校验一致。 |
| 资源离线回归 | `artifacts/bridge/resource-hud-ain-regression.log` 检查 HUD 注册、释放、原地刷新与失效对象保护。`artifacts/bridge/resource-hud-build.log` 覆盖资源补充规则、x86 辅助进程、八版离线构建和逐字节恢复。符号链接用例因 Windows 权限不足跳过。 |
| 故障状态下关闭组件 | `artifacts/bridge/20261114-fix-runtime.log`。模拟验证外部内存连接报错时仍可关闭活动组件，同时拒绝启用、数值写入、失联/异进程组件以及两层排队期间更换的会话。同会话读档后仍可关闭。未启动游戏。 |
| MCP 取消与隔离路径 | `artifacts/bridge/20261114-fix-managed.log` 覆盖迟到取消后继续 ping、退出清理和正常在途取消。`artifacts/bridge/20261114-fix-sandbox.log` 覆盖旧版、版本化、预发布及嵌套玩家包路径。`artifacts/bridge/20261114-sandbox-alias.log` 验证包目录尚未创建时，尾随句点和空格的别名也会在创建前被拒绝。符号链接用例因 Windows 权限不足跳过。 |
| 共享物品★ | `artifacts/live/item-star/verification.json` 记录中文 BugFix 隔离实机。设为 ★40 后，魔剑 卡奥斯的 HP / AT 从 0 / 300 变为 1,350 / 4,050，队伍综合 HP / AT 从 2,250 / 2,525 变为 4,950 / 7,625。原档仍为 ★0，新档重载为 ★40，关闭修改器后回读一致。`artifacts/bridge/item-star-build.log` 记录模拟回归、172 项 x86 辅助进程检查及八版离线安装还原。符号链接用例因 Windows 权限不足跳过。 |
| 中文 BugFix 卡表读取 | `artifacts/live/optimization/cards.json`。同一隔离存档各测 5 次，1,134 张卡的完整读取从 36 次请求降至 12 次，中位耗时从 1.69 秒降至 0.57 秒。持有状态刷新用 5 次请求，中位耗时 0.52 秒。卡片资料和持有状态回读一致。`identity.json` 记录组件还原和源文件校验。 |
| 配方导出与安装器 | `artifacts/live/optimization/bench/recipe.json` 记录八版配方导出从 42.30 秒降至 11.80 秒，输出 SHA-256 一致。`managed.json` 记录 x86 下 BugFix AIN 应用配方的分配量中位数从 139.54 MiB 降至 105.18 MiB，编码字节一致。`artifacts/bridge/optimization-install.log` 记录八版逐字节还原和 162 项原生辅助进程检查。符号链接用例因 Windows 权限不足跳过。 |
| 界面、数据采样和 JSONL | `artifacts/bridge/optimization-final.log`。核心 78 项、桥接 90 项通过，覆盖四国兵力块读取、跨块 UTF-8 和 32 KiB 管道响应。`optimization-mcp.log` 记录 x86 MCP 初始化和工具清单冒烟测试。 |
| 随机宝箱候选性能 | `artifacts/live/optimization/reward/samples.json` 和 `reward-after/samples.json`。中文 BugFix 同一宝箱各取 2 个样本，每次枚举 141 个候选。将槽位读取提到抽取开头约省 0.1 毫秒，源码沿用 v0.9.3 的候选枚举。计时 DLL 只用于隔离副本。 |
| 中文 BugFix 第一部随机宝箱 | `artifacts/live/drop-dedup/live.jsonl`。原样 `full` 组件开出三个新候选，开启「＋1」后领取两张并回读卡表。定向实机用例固定出箱和候选池，在已持有 Lv40 卡拉、Lv30 赫尔曼骑士等八个版本时，开出 Lv35 卡拉、Lv33 赫尔曼骑士和餐券。两张新卡领取后均能回读，关闭连接后开关复位。同目录 `identity.json` 记录隔离存档、组件指纹、复用副本还原和源文件校验。 |
| 两部去重与八版安装恢复 | `artifacts/bridge/drop-dedup-build.log`。离线测试覆盖两部的权重、同箱占位、固定和消耗型奖励、空池补位及关闭开关。x86 辅助进程覆盖候选选择和读档清理。八版安装及逐字节恢复通过，符号链接用例因 Windows 权限不足跳过。 |
| 中文 BugFix 读档与排队 | `artifacts/live/v0.9.2-player-live.jsonl`。同进程读档后拒绝此前排队的回合写入和锁定，新档保持第 0 回合且未锁定。读档期间的普通和持续写入由 `artifacts/bridge/20261112-review-fixes-data-probe.log` 模拟覆盖。 |
| 中文 BugFix 战斗恢复 | `artifacts/live/v0.9.2-mcp.jsonl`、`v0.9.2-player-live.jsonl`。测试入口调用游戏引擎生成中断存档，原样 `full` 组件通过 `Reload.asd` 进入 `ResumeLoad`。实测 AP 全满、双方 HP、同回合重复行动、越界和旧目标拒绝。战斗与胜利结算中拒绝卡片请求，回到地图后可读取 1,134 张卡。存档指纹见 `v0.9.2-suspend-identity.json`。 |
| Resume 与八版安装恢复 | `artifacts/bridge/20261112-r2-validation.log`。AIN 离线测试覆盖恢复场景、战斗对象和选择器判定，x86 辅助进程覆盖战斗规则与 HP 编辑的重新就绪。八版逐字节恢复通过。符号链接用例因 Windows 权限不足跳过。 |
| MCP 独立进程 | `artifacts/bridge/20261112-review-fixes-mcp.log`。重复键返回解析错误，后续请求正常。 |
| v0.9.7 玩家包 | `artifacts/bridge/v0.9.7-package-build.log` 记录构建验证，`artifacts/bridge/v0.9.7-package-integrity.json` 记录 ZIP 和组件指纹，`artifacts/bridge/v0.9.7-release-check.json` 记录远端下载校验。 |
| AIN 离线校验 | `artifacts/bridge/full/` 和 `artifacts/bridge/full-compatibility/` 下的 `bridge-build.json` |
| AIN 与 DLL 配套检查 | `artifacts/bridge/20261114-mixed-components.log` 记录桥接回归、多版本组件构建及安装还原。`artifacts/bridge/20261114-mixed-components-offline.log` 验证新版 full AIN 配 v0.9.5 DLL 时，提前拒绝准备副本和导出配方，配套 DLL 可用。`artifacts/bridge/20261114-mixed-components-native.log` 记录实际 DLL 的 x86 辅助进程检查，两种新旧混用均禁用宝箱发现率，配套时能开启和关闭。`artifacts/live/treasure-find/verification.json` 记录中文 BugFix 实机读档后，新版 full AIN 配 v0.9.5 DLL 时游戏已就绪，宝箱开关禁用，点击未提交命令。 |
| 普通战斗与 AP | `artifacts/live/battle-features-gameplay.jsonl`。对应场景、附加测试条件和组件身份见 `battle-features-fixture.json`、`battle-features-integrity.json`。 |
| 地图、资源、HP 保护与宝箱 | `artifacts/live/feature-audit-gameplay.jsonl`、`feature-audit-published-map.log`、`feature-audit-published-resources.log` |
| 宝箱发现率重算冲突修复 | `artifacts/bridge/20261114-fix-treasure-full.log` 记录核心 81 项、桥接 102 项、x86 辅助进程 178 项、AIN 兼容 2 项及安装恢复 33 项通过，八版逐字节恢复一致。符号链接用例因 Windows 权限不足跳过。新版在游戏线程计算奖励时应用加成，Core 已移除该字段的写入入口。模拟重算期间不再引发暂停，其他数据事务的冲突保护仍保留。八版 full / controls 字节码回归覆盖自然值、开关恢复及字段不变。原故障复现见 Git 提交 `dc5918c` 与 `artifacts/bridge/v0.9.5-treasure-recalculation-test.log`。 |
| 中文 BugFix 宝箱发现率实机 | `artifacts/live/treasure-find/verification.json` 记录 `cc83434` 版修改器和配套 full 组件。开启后打开「部队编制」触发重算，队伍自然值仍为 0%，未出现写入暂停。同一隔离档的序曲普通战斗各测一次，均用修改器将敌方 HP 降至 1 并首轮击败。开启时结算的部队加成为 100%，总概率 115%，获得宝箱。关闭并重读同档后，部队加成为 0%，总概率 14%，本场无掉落。宝箱开关开启时难度可从 1 写为 2 再恢复为 1，关闭修改器后开关复位。 |
| 卡片获取、共享 ★ 和存读档 | `artifacts/live/card-access-live.jsonl`、`card-management-live.jsonl` |
| v0.9.0 战后卡片读取故障 | 中文 BugFix 运行中只读核对。桥接心跳正常，胜利结算已退出，`g_battleContext` 保留，`cardContext` 为 0。 |

## 待验证

- 用隔离存档实机核对 v0.9.8 的跨档锁定、重启后的排队开关、连续修改资源，以及批量调星后队伍 HP、AT 和卡片详情的刷新。当前批量调星只验证了离线字节码的调用顺序和缺少对象时的拒绝行为。
- 用中文 BugFix 隔离存档核对从结算或选卡场景直接恢复时的卡片管理限制及退出后的卡表读取。
- 用第二部隔离存档补测通用卡去重的实机表现。
- 核对「宝箱卡牌可获取＋1」在低阶宝箱、困难难度和已有周目奖励时的实机效果。
- 用各自的隔离存档核对中文 BugFix 之外七版的启动、连接、战斗写入和卡表读取。
- 补测完整食券重抽与自动战斗重配交互，以及致死、毒伤、反射和简易战斗的 HP 保护。
