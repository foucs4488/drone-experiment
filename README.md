# 雷达监测工作台

## 课程模拟快速入口

![石墨灰主题下的实时工作台](docs/final-delivery/graphite/live.png)

新安装默认使用石墨灰，右上角可切换浅色或深蓝。Ctrl+P 找页面，Ctrl+Tab 切换标签，Ctrl+W 关闭当前标签，Ctrl+J 展开日志。图标以四旋翼为主体，Windows 快捷方式和安装器使用多尺寸版本。

按 **Ctrl+8** 进入「航迹校验与决策」，可直接用内置场景，也可打开 [自己的严格 CSV](docs/data/track-observation-csv.md) 并确认替换。选「模拟决策 → 评估并编组」，查看解释、移动目标、检查并确认，导出 JSON 或 CSV。按 F1 查看快捷帮助。实时列表支持按批号或类型筛选、按列排序。

[从安装到逐项测试](docs/user-guide.md) · [对应预期结果](docs/testing/manual-test-cases.md) · [评分和分组依据](docs/algorithm/integration-contract.md)

Ctrl+8 的「场景设置」可调整航线、种子和目标数。「模拟参数」可比较加权、规则、TOPSIS，设置趋势窗口、组数、容量，选择轮转或容量约束 K-Medoids。查看[决策页实图](docs/final-delivery/graphite/plan.png)、[可直接导入的模板](data/samples/track-observation-template.csv)和[五组仿真对照及限制](docs/algorithm/course-comparison.md)。只做本地课程模拟，确认不会发出设备指令。

## 课程补齐分支

当前分支构建为 **1.2.0 候选**，正式安装版为 **v1.1.0**。新增「仿真复核」页使用进程内生成的航迹，提供观测质量排序、核对依据、容量受限的复核分组和 PPI 联动。课程状态、外部确认及候选安装验证见 [验收报告](docs/final-delivery/FINAL_ACCEPTANCE_REPORT.md)。

「观测评估」页提供虚构录像中断评分、容量受限的人工复核分组、算法比较与实验导出。「历史数据」新增 UZH-FPV Leica 光学样本，按常规预览、校验、确认和回放流程操作。[观测评估](docs/algorithm/recording-assessment.md) · [公开样本和许可](data/samples/uzh-fpv/README.md)

本集成候选新增「航迹校验与决策」，支持内置仿真、严格 CSV、按时刻浏览和确认后整批替换。默认实例先绑定接收端，再启动受管仿真进程。新版外壳采用分区导航、紧凑工具栏、底部状态栏和可收起检查器。顶部可切换深浅主题。[严格 CSV 格式与模板](docs/data/track-observation-csv.md) · [功能测试手册](docs/testing/manual-test-cases.md)

## v1.1.0 历史回放

打开「历史数据」，导入 UTF‑8 CSV 或点击「NGSIM 样本」「中心穿越示例」。检查预览与字段单位，校验后确认载入。新页提供播放、暂停、时间轴、0.5×/1×/2×/4×、完整轨迹 ID 筛选，以及 PPI、列表和详情联动。默认显示原始观测，可选估计轨迹。实时 PPI 的量程、拾取和尾迹使用水平投影，详情保留斜距、俯仰角与协议原始值。

[用户手册](docs/user-guide.md#v110-数据导入和历史回放) · [NGSIM 来源与 SHA](data/samples/ngsim/README.md) · [实测对比](docs/algorithm/trajectory-v1.1/README.md) · [技术交接与验收](docs/deliverables/report-ppt-handoff.md)

下方安装入口对应正式 v1.1.0，旧版界面截图保留为历史演示。

中国海洋大学软件工程课程项目。工作台在本机演示多航迹仿真、圆形雷达显示和雷达配置。打开一个窗口即可选择场景、启动仿真、查看实时航迹和检查通信。

## 安装与首次运行

安装包统一放在 [GitHub Releases](https://github.com/foucs4488/drone-experiment/releases)。从对应版本的 **Assets** 下载与你的系统匹配的文件。安装包内含两个应用和 Qt 运行库，日常运行无需 Conda 或 Visual Studio。

| 系统 | 文件与安装步骤 |
| --- | --- |
| Windows x64 | 下载 `OUC-Radar-Workbench-1.1.0-windows-x64-main-verified-setup.exe`。系统需有 [Microsoft Visual C++ Redistributable x64](https://aka.ms/vs/17/release/vc_redist.x64.exe)。运行安装程序后，从开始菜单打开 **雷达监测工作台**。 |
| macOS Apple Silicon | 下载 `OUC-Radar-Workbench-1.1.0-macos-arm64.dmg`。打开磁盘映像，把应用拖入 **Applications**，然后从「应用程序」启动。该构建使用临时签名，尚未 Apple 公证。 |
| Ubuntu 24.04 x64 | 下载 `OUC-Radar-Workbench-1.1.0-linux-x64.deb`，在下载目录执行下方命令。安装后从应用菜单打开 **OUC Radar Workbench**。 |

```bash
sudo apt install ./OUC-Radar-Workbench-1.1.0-linux-x64.deb
```

打开工作台后：

1. 在 **仿真配置** 选择「交叉航线」，使用 8 个目标和种子 42，点击 **启动本地仿真**。
2. 打开 **实时态势**。等顶部出现雷达「搜索」状态，查看八条移动航迹。点击一个符号或列表行，航迹、列表高亮与详情会同步。滚轮调整 PPI 量程，拖动分隔条调整空间。
3. 打开 **航迹复核** 检查数据来源、质量、帧龄和连续丢失。选中航迹后回到实时态势查看对应详情。
4. 在 **仿真配置** 点 **待机**，确认操作历史先后显示收到和执行结果。ACK `1` 表示执行成功。点 **搜索** 恢复航迹更新。
5. 点 **停止本地仿真**，在 **运行监控** 查看超时与接收速率变化。旧航迹约 3 秒后开始渐隐，约 13 秒后移除。关闭窗口会停止它启动的仿真进程。

## 工作台

**轨迹热力图（候选）**　进入「历史数据」，校验并载入 CSV 或内置样本，勾选「轨迹热力图」。可按筛选区间查看每格采样点数，也可边播放边累计，支持悬停读数及导出带文件名、筛选条件、统计模式和网格规格的 PNG。详见[热力图使用说明](docs/user-guide.md#轨迹热力图)。

![已安装的 Windows 工作台显示八条仿真航迹](docs/product-polish/screenshots/installed-live.png)

| 页面 | 功能 |
| --- | --- |
| 实时态势 | PPI、扫描线、符号、尾迹、可调布局、同步航迹列表与详情 |
| 仿真配置 | 固定种子、场景、目标数、时长、启动与停止、待机和搜索、应答历史 |
| 航迹复核 | 检测点、外推／丢失和停止更新的统计与明细 |
| 运行监控 | 本机端口、状态与航迹收帧率、异常事件、过期移除和日志 |
| 历史数据 | 用户 CSV 与 NGSIM 的离线校验、回放和统计 |
| 仿真复核（候选） | 内置场景、观测排序、复核分组和 PPI 选择联动 |
| 观测评估（候选） | 合成录像中断指数、独立可信度、组别颜色、时间轴和实验导出 |
| 航迹校验与决策（候选） | 内置仿真或用户 CSV、报告、确认替换、选时、字段详情、水平投影、模拟评分编组和确认撤销 |

[仿真配置](docs/product-polish/screenshots/configuration.png) · [航迹复核](docs/product-polish/screenshots/track-review.png) · [运行监控](docs/product-polish/screenshots/monitor.png) · [改版前界面](docs/product-polish/screenshots/baseline-live.png)

## 系统架构

```mermaid
flowchart LR
    C["RadarSimulator<br/>场景 · 状态机 · 航迹生命周期"]
    B["CommandCenter 的 UDP worker<br/>协议解析 · ACK · 重发"]
    D["Qt 工作台<br/>PPI · 航迹复核 · 运行监控"]
    E["仿真配置<br/>场景参数 · 命令历史"]
    A["A2<br/>离线实验与历史 CSV"]
    C -->|"本机 UDP：航迹、状态、ACK"| B
    B -->|"本机 UDP：待机、搜索"| C
    B -->|"已解析的数据与状态"| D
    E -->|"配置命令 API"| B
    E -->|"启动参数 · 本地进程生命周期"| C
```

**技术栈**　C++17 · Qt 6.12.0 Widgets / Network · iEye 教育协议 V1.00.07 · CMake 4.4.5 · Ninja 1.13.2 · Windows x64 / MSVC 2022。

| 路径 | 内容 |
| --- | --- |
| `apps/` | 正式仿真程序与 Qt 工作台 |
| `src/` | 数据模型、雷达协议、网络、仿真、UI 和配置逻辑 |
| `tests/` | 单元、UDP、UI 和进程集成回归 |
| `scripts/` · `packaging/windows/` | 工具链验收、安装包构建与安装脚本 |
| `docs/` | 课程要求、协议、接口、测试、成员历史与交付报告 |

## 源码构建与运行

安装 Git、VS 2022 的「使用 C++ 的桌面开发」工作负载及 Windows SDK，再安装 Miniforge。从仓库根目录创建环境。

```powershell
conda env create -f environment.yml
```

在 **Developer PowerShell for VS 2022** 中激活环境并运行。

```powershell
conda activate drone-experiment
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "-DCMAKE_PREFIX_PATH=$env:CONDA_PREFIX/Library"
cmake --build build/release --parallel
.\build\release\CommandCenter.exe
```

从配置页启动仿真，或在另一个已激活环境的终端启动外部仿真。

```powershell
.\build\release\RadarSimulator.exe --scene crossing --seed 42 --targets 8
```

两端只使用 `127.0.0.1`。默认雷达端口 `42031`，工作台端口 `42032`。端口冲突时给程序加 `--radar-port 42131 --center-port 42132`。若从工作台管理仿真，子进程自动使用这组端口。若独立启动，要给两个进程传入同一组参数。

## 场景和算法

- **场景**　直线、交叉、进出探测范围。相同场景、种子和数量生成相同初始航迹。建议用 `--scene in-out-range --scene-seconds 45` 检查目标出现和离开。
- **航迹复核**　通过协议点型、连续丢失数和本机单调帧龄区分检测点、外推／丢失和停止更新。工作台展示包内质量值，按批号提供可复核明细。
- **离线实验**　A2 基线、历史 CSV 和复现步骤见 [A2 实验](docs/algorithm/README.md)。

## 测试与故障演示

```powershell
ctest --test-dir build/release --no-tests=error --output-on-failure
ctest --test-dir build/release --output-on-failure -R "workspace|local_system|ui_adapter_signals|track_aging" --repeat until-fail:3
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module All -CleanBuild
```

| 外部仿真参数 | 工作台预期 |
| --- | --- |
| `--ack failure` | ACK `-1`，状态为执行失败。 |
| `--ack received-only` | ACK `0`，执行结果未确认。 |
| `--ack retry-success` | 首发无响应，重发后收到终态 ACK。 |
| `--ack silent` | 状态与航迹继续到达，命令达到重发上限后超时。 |
| 结束仿真进程 | 约 1.5 秒后显示雷达状态超时，约 13 秒后移除旧航迹。 |

## 制作安装包

准备 [NSIS](https://nsis.sourceforge.io/Download) 的 `makensis.exe` 并激活构建用 Conda 环境。构建后的 PowerShell 命令如下。

```powershell
.\scripts\package_windows.ps1 -BuildDir .\build\release -MakeNsis 'C:\Tools\NSIS\makensis.exe'
```

输出目录包含安装 EXE、SHA-256 校验文件和本地安装载荷。脚本收集当前 Qt 运行库、插件、间接依赖及许可文件。卸载入口在 Windows「已安装的应用」，用户配置和会话日志按用户保留。包是未签名的课程候选版本。

## 常见问题与已知限制

- **打开后等不到状态**。在仿真配置启动本地进程，或检查外部仿真端口与 `READY` 输出。待机和目标在探测范围外时仍可能有状态帧。
- **应用未启动**。确认 Microsoft VC++ x64 运行库可用。源码运行时确认 Conda 环境的 Qt DLL 在 PATH。[Microsoft VC++ 运行库](https://aka.ms/vs/17/release/vc_redist.x64.exe)
- **构建找不到 Qt／MSVC**。从 VS 2022 Developer PowerShell 重新激活指定环境，使用新的构建目录。
- **部分配置项禁用**。跟踪、频点、IP 等接口的交付状态见 [协议台账](docs/protocol-issues.md)。
- **监控页没有 UDP 丢包率**。线协议没有给出可验证的独立丢包计数。界面提供实际收到帧、异常事件和过期移除计数。
- **课程范围**。观测复核用于课堂数据质量练习。高级课项按原课程名称逐条登记交付范围和门禁。[课程状态](docs/course-completion/task-coverage-matrix.md)

## 文档与分工

- [课程要求](docs/source/software-engineering-course-spec.md) · [需求基线](docs/requirements.md) · [需求追踪](docs/testing/traceability-matrix.md)
- [总体架构](docs/architecture.md) · [数据字典](docs/data-dictionary.md) · [协议映射](docs/protocol/protocol-mapping.md)
- [测试计划](docs/testing/test-plan.md) · [缺陷和回归](docs/testing/defect-log.md)
- [项目总结](docs/final-delivery/03-project-summary.md) · [工作日志](docs/work-logs/README.md) · [会议记录](docs/meetings/README.md)

| 历史角色 | 原模块职责 |
| --- | --- |
| [A](docs/roles/A.md) | 工具链基线、A2 实验与复现 |
| [B](docs/roles/B.md) | 协议、UDP、ACK、CMake 和系统集成 |
| [C](docs/roles/C.md) | 仿真模型、场景、航迹生命周期及状态机 |
| [D](docs/roles/D.md) | 雷达视图、航迹显示与交互 |
| [E](docs/roles/E.md) | 配置界面、质量验收、需求变更与交付资料 |

版本变更见 [CHANGELOG](CHANGELOG.md)。
