# 无人机蜂群雷达监测与指挥仿真系统

> 中国海洋大学软件工程课程项目 · C++17 / Qt 6.12.0 / Windows x64
>
> **第一周模块集成已进入 develop（PR #11）；main 仍为初始基线。** 以下是独立课程仿真演示和验收成果，不代表完整系统已交付。

![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C) ![Qt](https://img.shields.io/badge/Qt-6.12.0-41CD52) ![Windows](https://img.shields.io/badge/Windows-x64-0078D4) ![Week 1](https://img.shields.io/badge/week%201-integrated%20on%20develop-3973ac) ![Local CTest](https://img.shields.io/badge/local%20CTest-25%2F25-2c8257)

[快速开始](#快速开始) · [成员 A 验收](#成员-a-环境与离线实验工程验收) · [本周成果](#第一周成果) · [界面展示](#界面展示) · [验收报告](docs/weekly-reports/2026-11-24-integration-report.md) · [成员报告索引](docs/weekly-reports/README.md) · [开发流程](docs/development-workflow.md)

## 快速开始

首次准备 Visual Studio 2022 x64 C++ 工具、Windows SDK、Miniforge/Conda，并在 Conda PowerShell 中创建环境（已有环境不必重复创建）：

```powershell
conda env create -f environment.yml
```

在普通 Windows PowerShell 的仓库根目录运行：

```powershell
git fetch origin
git switch develop
git pull --ff-only origin develop
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module All
```

脚本自动初始化工具链、构建、测试并生成报告。交互式窗口：

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module Env -ShowWindow
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module D -ShowWindow
```

## 成员 A 环境与离线实验工程验收

本功能分支交付 A1 工具链诊断与 A2 既有离线课堂实验的复现入口。新入口独立配置 Qt 自检与 C++17 实验，生成逐次日志、CTest 结果、CSV 哈希、文件一致性核验及统计图。所用环境为 Windows x64、VS 2022 MSVC、Windows SDK、Qt 6.12.0、CMake 和 CTest 4.4.5、Ninja 1.13.2。[安装、自检与排错](docs/environment/README.md)

在 Windows PowerShell 5.1 中进入本功能分支的仓库根目录运行。需要 Windows 桌面的模式会自动关闭 Qt 自检窗口。

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_a.ps1 -Module All
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_a.ps1 -Module Env
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_a.ps1 -Module A2
```

成功时退出码为 `0`，打印对应的 `PASS All`、`PASS Env` 或 `PASS A2`。每次运行输出到 `build/a-verification/runs/<本次运行>/`。先看 `summary.md`，需要核验版本、退出码、哈希和逐轮结果时打开 `manifest.json`。A2 的两份复产目录为 `repeat-1/` 和 `repeat-2/`。[验收入口和证据字段](docs/algorithm/verification.md)

2026-12-01 在 `e780598` 实测，Qt 自检通过，独立 A2 的 18 项 CTest 连续三轮全部通过，共 54 次执行，失败、跳过和未运行均为 0。两次复产各生成 219 行明细、31 行汇总和 219 行对照。三个文件分别与历史第二轮逐字节匹配，复产间也逐字节匹配。根工程现有验收入口另行通过 26 项 CTest 四轮回归。[本机汇总](docs/algorithm/evidence/2026-12-01/summary.md) · [清单](docs/algorithm/evidence/2026-12-01/manifest.json)

![本机 All 验收的 CTest 结果、两次 CSV 行数及文件一致性统计](docs/algorithm/evidence/2026-12-01/statistics.svg)

五人环境登记中 A 本机为 `PASS`，B 至 E 为 `NOT_RUN`，待各人提交日志。本轮 A2 使用已有离线合成样例，正式 `TargetTrack` 适配、实时数据接入、候选特征和正式排序研究、B/C/D 联调和分组/决策消费仍待课程任务验收。[五人环境登记](docs/environment/member-verification.md) · [历史实验](docs/algorithm/experiments.md) · [接口待确认项](docs/algorithm/integration-contract.md)

## 第一周成果

| 模块 | 已交付 | 本机记录 / 尚未完成 |
|---|---|---|
| A | 独立离线合成样本实验、CSV、算法说明 | 18 项 CTest；三份复产 CSV 内容与基线一致；保持离线 |
| B | 协议编解码及本机 UDP 回环 | 5 项 CTest；10/50 Hz 两种本机演示 |
| C | 业务数据模型和坐标转换 | 1 项 CTest、44 条断言；完整仿真尚未实现 |
| D | Qt PPI 底图及适配器 | 1 项 CTest；六档量程、六张本机 PNG；人工滚轮验收待记录 |
| E | 测试计划、需求追踪和缺陷/回归台账 | 35 个用例设计，非 35 个系统测试通过；配置 UI 尚未实现 |

2026-11-24 Codex 本机报告：25 项 CTest 首跑及三次复跑均通过（100 次执行），All、Env、A、B、C、D、E 七种验收模式均成功。该记录并非 GitHub CI。独立成员审查、组长现场验收和完整系统验收尚待记录。

```mermaid
flowchart TD
  S["PowerShell · verify_week1.ps1"] --> T["Conda / MSVC / Qt / CMake / Ninja"]
  T --> U["根工程构建"]
  U --> A["A · 独立实验 · 18 项"]
  U --> B["B · 本机通信 · 5 项"]
  U --> C["C · 坐标测试 · 1 项"]
  U --> D["D · PPI 几何 · 1 项"]
  A --> V["CTest 与本机演示证据"]
  B --> V
  C --> V
  D --> V
  S --> E["E · 35 个验收用例设计与追踪检查"]
  E --> V
  V --> R["summary.txt / CSV / PNG / 日志"]
```

## 界面展示

<p align="center"><img src="docs/screenshots/ppi-layout-schematic.svg" alt="PPI 固定探针演示的布局示意图" width="520"></p>

上图为根据 D 当前自测界面绘制的布局示意，**不是实际软件运行截图**。当前显示固定课程模拟探针、距离环、方向刻度和量程切换，并非完整应用或实时航迹界面。

实际验收截图由 `-Module D` 或 `-Module All` 自动生成在 `build/week1-verification/runs/<本次运行>/ppi/`，六档量程为 1、2、5、10、20、50 km。真实 PNG 尚未上传到远端；截图归档说明见 [docs/screenshots](docs/screenshots/README.md)，避免将示意图冒充实测证据。

## 文档导航

| 文档 | 内容 |
|---|---|
| [第一周集成周报](docs/weekly-reports/2026-11-24-integration-report.md) | 环境、测试记录、演示成果和限制 |
| [成员报告索引](docs/weekly-reports/README.md) | A–E 各模块贡献与原始记录入口 |
| [课程需求](docs/requirements.md) / [总体架构](docs/architecture.md) | 需求与设计 |
| [数据字典](docs/data-dictionary.md) / [协议待确认台账](docs/protocol-issues.md) | 字段与阻塞问题 |
| [测试计划](docs/testing/test-plan.md) / [需求追踪](docs/testing/traceability-matrix.md) | 验收依据 |
| [角色分工](docs/roles/README.md) / [开发流程](docs/development-workflow.md) | 责任与 PR 规则 |

---

## 1. 课程任务与项目边界
课程要求：阅读理解雷达通信协议；开发雷达仿真程序生成无人机/飞行目标报文并发送指定端口；开发配置程序并与仿真雷达交互；开发雷达显示程序，在圆形雷达扫描屏幕显示目标和相关信息；高级任务包括目标威胁排序、目标打击分组算法、目标打击界面和交互；课程中途会有需求变更。界面用 Qt，程序用 C++，使用 Git 和项目任务管理工具，维护数据字典和项目日志，采用敏捷开发。
本项目按软件仿真和决策辅助演示设计。高级任务只对仿真数据进行排序、虚拟分组和界面展示，不连接真实武器或执行真实打击。

## 2. 系统边界
建议两个可执行程序：RadarSimulator（模拟雷达）和 CommandCenter（指挥中心，内部含雷达显示模块与配置模块）。课程文件没有规定配置程序与显示程序必须是两个独立 EXE；同进程可共享网络服务，若老师要求独立进程，再由 B 拆分而不复制公共 API。

## 3. 功能需求和责任人
| ID | 功能 | 验收结果 | 主责 |
|---|---|---|---|
| FR-01 | 雷达仿真 | 多目标位置/速度/方向持续更新 | C |
| FR-02 | 雷达状态机 | 已确认控制命令改变仿真状态 | C；B传输 |
| FR-03 | 协议编解码 | 帧头、字段、长度、校验、异常处理正确 | B |
| FR-04 | UDP双向通信 | 航迹/状态/控制/应答可交换 | B |
| FR-05 | 圆形雷达显示 | 多目标位置显示正确 | D |
| FR-06 | 目标列表与详情 | 选择、列表、详情同步 | D |
| FR-07 | 雷达状态显示 | 显示协议提供的状态信息 | D |
| FR-08 | 配置程序 | 已确认命令可下发并显示应答 | E；B/C配合 |
| FR-09 | 数据字典 | 字段、类型、单位、来源、范围、映射完整 | B维护协议；各模块维护内部字段；E检查 |
| FR-10 | 项目日志 | 每人记录本人工作，E汇总 | 全员/E |
| FR-11 | 威胁排序 | 可解释评分、等级、排序 | A |
| FR-12 | 模拟分组 | 满足已确认约束的分组结果 | C |
| FR-13 | 决策界面 | 展示威胁排序和模拟分组 | D |
| FR-14 | 需求变更 | 每次变更有来源、影响分析、验收和回归 | E登记；模块负责人分析；B协调接口 |
| FR-15 | 任务管理/Git | Issue、PR、分支、审查、里程碑可追溯 | B代码集成；E任务看板 |
| FR-16 | 最终交付 | 需求、设计、代码配置说明、PPT、分工、总结 | E汇总；全员提供材料 |

## 4. 五人分工
以下比例为初始建议，须全组不少于2/3表决通过；五人组至少4人同意。
| 成员 | 初始比例 | 主责 |
|---|---:|---|
| A（组长） | 26% | 开发环境基线、威胁评估算法与实验 |
| B | 23% | 协议、UDP、命令管理、根CMake、系统集成 |
| C | 20% | 雷达仿真、目标模型、状态机、模拟分组 |
| D | 17% | 雷达显示、目标可视化、决策交互 |
| E | 14% | 配置UI、测试质量、需求变更/项目资料 |

详细任务：A [docs/roles/A.md](docs/roles/A.md)；B [docs/roles/B.md](docs/roles/B.md)；C [docs/roles/C.md](docs/roles/C.md)；D [docs/roles/D.md](docs/roles/D.md)；E [docs/roles/E.md](docs/roles/E.md)。

### 跨模块责任
- A：环境基线、威胁算法、算法实验；按课程要求主持每日组会并参加每周组长会。A不负责会议纪要、任务看板、变更台账、系统集成和最终验收。
- B：协议字段映射、序列化/反序列化、UDP、命令ACK/超时重发、根CMake、develop集成和发布。
- C：仿真目标、运动模型、雷达状态机、模拟分组算法。
- D：雷达PPI、目标列表/详情、威胁和分组结果展示。
- E：配置UI、测试计划/验收用例/缺陷回归、任务看板、会议纪要、变更台账、日志汇总、最终文档和PPT。
- 每个模块开发者必须写自己的单元测试；B执行通信集成测试；E组织系统/回归/验收测试。任何任务不得只有“全体负责”而无唯一最终责任人。

## 5. 模块接口
| 对象 | 生产者 | 消费者 |
|---|---|---|
| TargetTrack | C | B、A、D |
| RadarStatus | C | B、D |
| RadarCommand | E创建、B映射 | B、C |
| CommandAck | C仿真应答、B解析 | E |
| ThreatAssessmentResult | A | C、D |
| GroupingResult | C | D |
UI不解析UDP原始字节；仿真不复制协议编解码；算法不依赖Qt Widgets/Socket；UI不得阻塞网络线程。接口细节由负责人通过PR固化。

## 6. 敏捷流程和需求变更
E登记老师原话/来源并创建Issue；受影响模块负责人分析代码、接口、数据字典、测试、工期；B协调跨模块协议/API；全组确认优先级；E更新需求基线/看板/测试用例；开发通过短期分支和PR完成；B集成；E组织回归和验收。每项任务有编号、唯一负责人、依赖、输入输出和验收标准。

## 7. Git分支策略
- main：稳定可演示版本。
- develop：集成分支，由 B 维护。
- feature/<成员>/<issue>-<topic>：短期功能分支。
- fix/<成员>/<issue>-<topic>：短期修复分支。
不为每人建永久个人分支；角色说明统一放在 docs/roles/。不直接向 main/develop 推送功能代码。PR必须写关联Issue、修改范围、接口影响、测试命令/结果、截图或日志。作者不得自我批准；B集成，E核对验收证据。

## 8. 开发环境（Windows x64）
- Visual Studio Build Tools 2022，MSVC v143 x64，Windows SDK（需单独安装，Conda不包含MSVC本体）。
- Qt 6.12.0（Conda-forge qt6-main）。
- C++17、CMake 4.4.5、Ninja 1.13.2、Miniforge/Conda。
首次在 Conda PowerShell 中创建环境。验收脚本会在当前进程中自动激活环境并初始化 MSVC x64。

```powershell
conda env create -f environment.yml
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module Env -ShowWindow
```

自检显示 Qt 版本和 CPU 架构，关闭窗口即结束交互演示。五人均需各自通过自检；A 负责汇总环境验收和维护依赖锁。

### 8.1 A2 Threat Assessment（离线威胁评估）

A2 对课程合成快照归一化距离和速度，并输出可解释的监测排序。默认权重为 `1:1`，分数范围为 `0～100`，按 `30 / 55 / 75` 划分低、中、高、很高四个展示等级。

- `ranked` 要求距离和速度均可归一化，且评分可计算。按完整分降序排列，同分按样本 ID 升序，名次从 1 连续递增。
- `partial` 保留 `PartialFeatures` 的覆盖率、缺失原因及可选诊断分。完整分和名次留空，等级为 `Unclassified`。重复 ID 或批配置错误等情况记录在 `invalid`。
- 合法配置下，航迹质量、连续丢失、点类型和数据年龄只影响可靠性信息及告警。非法批配置会拒绝整批评分。

本模块仅用于课程仿真展示，未经真实数据校准，不可作为真实打击决策依据。正式 `TargetTrack` 适配、B/C/D 联调及模拟打击分组接口仍待完成。

在 VS 2022 x64 开发者命令提示符中进入仓库根目录，激活项目环境。复跑实验时请为 `A2_BUILD` 指定新的输出目录。

```bat
conda activate drone-experiment
set "A2_BUILD=build\threat-assessment-msvc-x64-r2-verify"
cmake -S tools/threat_assessment_check -B "%A2_BUILD%" -G Ninja -DCMAKE_CXX_COMPILER=cl.exe
cmake --build "%A2_BUILD%" --parallel
ctest --test-dir "%A2_BUILD%" --output-on-failure
"%A2_BUILD%\a2_experiments.exe" "%A2_BUILD%\run-1"
```

第二轮原有 **15/15** 项测试通过。最终整理新增 3 项回归用例，MSVC x64 构建后 **18/18** 项通过。两轮结果和完整复现命令见以下入口。

- [算法说明](docs/algorithm/threat-assessment.md) · [接口契约](docs/algorithm/integration-contract.md) · [数据字典](docs/data-dictionary.md)
- [实验与复现](docs/algorithm/experiments.md) · [两轮实验 CSV](docs/algorithm/results/)

## 9. 目录结构
```text
README.md
AGENTS.md
CODEX_FIRST_TASK.md
environment.yml
apps/radar_simulator/
apps/command_center/display/
apps/command_center/config/
src/common/ models/ protocol/ network/ simulation/ decision/ services/
tests/unit/ tests/integration/
tools/qt_env_check/
docs/source/ requirements/ architecture/ protocol/ roles/ algorithm/ testing/ meetings/ work-logs/ weekly-reports/ decisions/
```
上述 apps/ 等为计划目录；当前实际交付见 src/、tools/、tests/ 和 docs/，尚未实现两个完整应用程序。

## 10. 协议问题
详见 docs/protocol-issues.md。当前需确认：设备ID 80001与uint16不匹配；0x3002频率50Hz/10Hz冲突；通用校验算法细节；单播与IP配置广播；IP反馈ID冲突；静默区反馈ID冲突；航迹批号uint16与跟踪命令uint32；频点配置字段/ID不完整；杂波抑制定义不完整；0x1001/0x1002/0x1007/0x1009缺完整报文结构；误差补偿ID不清；配置/显示进程边界。
协议 0x1006 雷达模拟任务标注“忽略”，不等于课程要求开发雷达仿真程序。

## 11. 课程过程与交付
组长每天上课开始主持组会；每周第一节课参加组长会议汇报；最后两节课全员参加约10分钟演示；提交需求分析、总体设计、代码及配置说明、演示PPT、任务分工表、项目总结报告。成绩：演示50%、文档40%、出勤和平时表现10%。

## 12. 根目录构建入口

安装 VS 2022 x64 C++ 工具和 Windows SDK、创建 Conda 环境后，在仓库根目录的 **Windows PowerShell** 运行。

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module All
```

脚本通过 `vswhere` 定位 VS 2022 的 C++ 工具，导入 `vcvars64.bat` 的 x64 环境，核查 SDK、Conda 及版本。首次使用的工具链在 `build/week1-verification/msvc-x64-*` 配置 Ninja Release 构建，后续交给 CMake/Ninja 做增量构建。找不到 Conda 时，可在 Conda PowerShell 运行，或传入本机的 `-CondaExe`。

每次验收将日志、汇总和适用的产物放在 `build/week1-verification/runs/<本次运行>/`，具体目录会打印在终端。失败返回非零退出码，并在 `summary.txt` 指明出错步骤。PowerShell 中使用 `$env:CONDA_PREFIX`，CMD 使用 `%CONDA_PREFIX%`。手动配置时，应把编译器或依赖路径的整个 `-D变量=值` 写成一个参数，并在配置前初始化 MSVC x64。CMake 的配置必须成功生成 `build.ninja`，随后才能构建和执行注册的测试。

## 13. 第一周验收

| 模式 | 实际执行 |
|---|---|
| `All` | 完整构建，运行全部 CTest 一次并复跑三次。随后完成 Qt 冒烟、本机通信、坐标、PPI、离线实验和文档检查，无需手动关窗。 |
| `Env` | 检查工具链，构建并启动 Qt 自检。加 `-ShowWindow` 可保留自检窗口供人工查看。 |
| `A` | 离线 CTest、生成 `a2/scores.csv` 和 `a2/summary.csv`，复算 `a2/comparison.csv` 并核对第二轮记录。 |
| `B` | 协议和网络 CTest。本机两个演示端用两条合成航迹、状态和模拟待机回执验证 10 Hz 和 50 Hz。 |
| `C` | 坐标转换 CTest，并运行坐标程序打印断言总数。 |
| `D` | 几何 CTest，通过滚轮事件校验六档量程并保存 `ppi/ppi-<量程>km.png`。加 `-ShowWindow` 可手动滚动、观察固定探针。 |
| `E` | 检查两套需求编号、35 个详细用例设计、协议阻塞关联、测试计划及缺陷/回归台账。 |

将上面的 `-Module All` 替换为对应模块即可单独运行。E 的用例设计和系统验收状态见[测试用例](docs/testing/test-cases.md)与[回归记录](docs/testing/regression-log.md)。B 的无校验模式和两种状态频率用于本机课程演示，协议待确认项见[协议台账](docs/protocol-issues.md)。发布 `main` 前由 B/E 完成集成审查与证据核对，由组长实际演示验收。

2026-11-24 本机验证注册 25 项 CTest，首跑与三次复跑均为 25 项通过。各模块验收模式均已执行。[测试结果与产物](docs/weekly-reports/2026-11-24-integration-report.md)
