# 雷达监测工作台

中国海洋大学软件工程课程项目。用一台电脑启动模拟器、接收 UDP 航迹、在圆形雷达屏上查看目标，也可在离线页导入自己的表格、回放轨迹、比较模拟评分和编组。

**[下载 v1.3.0](https://github.com/foucs4488/drone-experiment/releases/tag/v1.3.0)**　[快速上手](docs/testing/first-run.md)　[用户手册](docs/user-guide.md)　[43 项测试](docs/testing/manual-test-cases.md)　[课程八项核对](docs/course-completion/course-audit.md)

![工作台在 Windows 接收本地仿真航迹](docs/final-delivery/v1.3/live.png)

## 安装与首次运行

先登录有权访问本仓库的 GitHub 账号，在发布页的 **Assets** 中选择安装包。安装包包含主程序、模拟器和 Qt，无需安装开发工具。可用同一版本的 `SHA256SUMS.txt` 核对下载内容。

| 平台 | 安装包与使用方法 |
| --- | --- |
| Windows x64 | 运行 `OUC-Radar-Workbench-1.3.0-windows-x64-setup.exe`，从开始菜单打开“雷达监测工作台”。可勾选桌面快捷方式。包内带 VC++ 运行库，安装器未作商业代码签名 |
| macOS Apple Silicon | 打开 `OUC-Radar-Workbench-1.3.0-macos-arm64.dmg`，把应用拖入“应用程序”。仅有临时签名，未经 Apple 公证，系统策略可能限制打开 |
| Ubuntu 24.04 x64 | 下载 `OUC-Radar-Workbench-1.3.0-linux-x64.deb`，在下载目录执行下方命令，再从应用菜单打开 OUC Radar Workbench |

```bash
sudo apt install ./OUC-Radar-Workbench-1.3.0-linux-x64.deb
```

更新前退出旧程序并保存自己的数据。Windows 在“已安装的应用”中卸载，macOS 将应用移出“应用程序”，Ubuntu 使用 `sudo apt remove ouc-radar-workbench`。个人设置与会话日志可能保留。

### 第一次看实时航迹

1. 在 **仿真配置** 选择「交叉航线」，使用 8 个目标和种子 42，点击 **启动本地仿真**。
2. 打开 **实时态势**。等顶部出现雷达「搜索」状态，查看八条移动航迹。点击一个符号或列表行，航迹、列表高亮与详情会同步。滚轮调整 PPI 量程，拖动分隔条调整空间。
3. 打开 **航迹复核** 检查数据来源、质量、帧龄和连续丢失。选中航迹后回到实时态势查看对应详情。
4. 在 **仿真配置** 点 **待机**，确认操作历史先后显示收到和执行结果。ACK 为 0 只表示收到，正数表示执行成功，负数表示失败。点 **搜索** 恢复航迹更新。
5. 点 **停止本地仿真**，在 **运行监控** 查看超时与接收速率变化。旧航迹约 3 秒后开始渐隐，约 13 秒后移除。关闭窗口会停止它启动的仿真进程。

## 用自己的文件替换模拟数据

按 **Ctrl+O** 或拖入一个本地 CSV、TSV 文件，再选择用途。macOS 使用 Command 代替 Ctrl。Excel 工作簿请先另存为 UTF-8 的逗号或制表符文本，直接改扩展名不能转换内容。

| 想做什么 | 入口和规则 |
| --- | --- |
| 用文件代替内置数据，重新评估和编组 | **Ctrl+8** 先保存[航迹模板](data/samples/track-observation-template.csv)。至少填写 UTC 毫秒、批号、斜距、方位和速度。校验通过再点“确认替换”。坏行整批拒绝，旧结果保留。详见[字段和上限](docs/data/track-observation-csv.md) |
| 复查之前保存的分组 | 先选同一场景或载入内容一致的原表。到“模拟决策”点“读回方案”，选择确认后导出的 JSON。通过校验后点“打开为草案”。检查后重新确认并另存 |
| 历史回放、轨迹热力图与统计 | **Ctrl+5** 可映射不同列名和单位。核对拒收数再载入有效记录。Ctrl+2 导出的相对时间场景文件也用这个入口。可试用 [NGSIM](data/samples/ngsim/README.md) 和 [UZH-FPV](data/samples/uzh-fpv/README.md) |

这些操作只影响对应离线页。历史文件不会改变 UDP 实时画面。Ctrl+6、Ctrl+7 的质量复核和录像实验独立运行。

### 用两帧数据验证软件

1. 按 **Ctrl+Shift+P** 搜索“五列”，预览后点“确认替换”。进入“模拟决策”，点“评估并编组”。第一帧 1001、1002 分别为 27.50、14.33 分。
2. 点“下一帧”并重新评估，仅剩批号 1001，模拟分应为 **48.68**。检查并确认后导出 JSON。
3. 在命令面板打开“重复行”，检查第 5 行与第 4 行冲突。关闭后旧方案仍可导出。按 **F1** 查 FILE-01 或 PLAN-07，可导出一份默认全部未测试的记录。
4. 手册打开时可以继续操作主窗口。选中编号，记录实测结果，再点“保存进度”。下次在同版本打开 .radartest 文件继续。

也可以[下载离线测试包](https://github.com/foucs4488/drone-experiment/releases/download/v1.3.0/OUC-Radar-Workbench-1.3.0-test-kit.zip)。先完整解压，再双击 `index.html`，按编号搜索步骤或直接打印。表格、历史轨迹及来源说明放在 `samples` 中。

[五列 CSV](data/samples/course-check.csv)　[同数据 TSV](data/samples/course-check.tsv)　[重复行样例](data/samples/course-invalid-duplicate.csv)　[评分与分组依据](docs/algorithm/integration-contract.md)　[五组仿真对照](docs/algorithm/course-comparison.md)

## 工作台

新安装默认石墨灰，可切换浅色或深蓝。Ctrl+P 找页面，Ctrl+Tab 切换标签，Ctrl+W 关闭当前标签，Ctrl+J 展开日志。命令面板仅包含应用内操作。Ctrl+8 的确认只生成本地课程模拟结果，不发送设备命令。

![内置仿真的课堂模拟方案](docs/final-delivery/v1.3/plan.png)

| 页面 | 功能 |
| --- | --- |
| 实时态势 | PPI、扫描线、符号、尾迹、可调布局、同步航迹列表与详情 |
| 仿真配置 | 固定种子、场景、目标数、时长、启动与停止、待机和搜索、应答历史 |
| 航迹复核 | 检测点、外推／丢失和停止更新的统计与明细 |
| 运行监控 | 本机端口、状态与航迹收帧率、异常事件、过期移除和日志 |
| 历史数据 | CSV 与 TSV、字段映射、历史回放、轨迹热力图、按区间导出和统计 |
| 仿真复核 | 内置场景、观测排序、复核分组和 PPI 选择联动 |
| 观测评估 | 合成录像中断指数、独立可信度、组别颜色、时间轴和实验导出 |
| 航迹校验与决策 | 内置场景或用户文件、逐帧评分、编组、撤销重做、方案导出与读回 |

[仿真配置](docs/final-delivery/v1.3/configuration.png)　[运行监控](docs/final-delivery/v1.3/monitor.png)　[热力图](docs/user-guide.md#轨迹热力图)　[复测方法与限制](docs/final-delivery/v1.3/README.md)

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

输出目录包含安装 EXE、SHA-256 校验文件和本地安装载荷。脚本收集当前 Qt 运行库、插件、间接依赖及许可文件。卸载入口在 Windows「已安装的应用」，用户配置和会话日志按用户保留。安装包未签名。完整试装命令见[版本复测](docs/final-delivery/v1.3/README.md)。

## 常见问题与已知限制

- **打开后等不到状态**。在仿真配置启动本地进程，或检查外部仿真端口与 `READY` 输出。待机和目标在探测范围外时仍可能有状态帧。
- **应用未启动**　检查下载校验值和操作系统架构。若缺少运行库，先检查应用目录和安装完整性。使用源码时需将所用 Qt 的 DLL 目录放入 PATH。
- **构建找不到 Qt／MSVC**。从 VS 2022 Developer PowerShell 重新激活指定环境，使用新的构建目录。
- **部分配置项禁用**。跟踪、频点、IP 等接口的交付状态见 [协议台账](docs/protocol-issues.md)。
- **监控页没有 UDP 丢包率**。线协议没有给出可验证的独立丢包计数。界面提供实际收到帧、异常事件和过期移除计数。
- **课程范围**。观测复核用于课堂数据质量练习。高级课项按原课程名称逐条登记交付范围和门禁。[课程状态](docs/course-completion/task-coverage-matrix.md)

## 文档与分工

- [课程要求](docs/source/software-engineering-course-spec.md) · [需求基线](docs/requirements.md) · [需求追踪](docs/testing/traceability-matrix.md)
- [总体架构](docs/architecture.md) · [数据字典](docs/data-dictionary.md) · [协议映射](docs/protocol/protocol-mapping.md)
- [测试计划](docs/testing/test-plan.md) · [缺陷和回归](docs/testing/defect-log.md)
- [历次项目记录](docs/final-delivery/03-project-summary.md) · [工作日志](docs/work-logs/README.md) · [会议记录](docs/meetings/README.md)

| 历史角色 | 原模块职责 |
| --- | --- |
| [A](docs/roles/A.md) | 工具链基线、A2 实验与复现 |
| [B](docs/roles/B.md) | 协议、UDP、ACK、CMake 和系统集成 |
| [C](docs/roles/C.md) | 仿真模型、场景、航迹生命周期及状态机 |
| [D](docs/roles/D.md) | 雷达视图、航迹显示与交互 |
| [E](docs/roles/E.md) | 配置界面、质量验收、需求变更与交付资料 |

版本变更见 [CHANGELOG](CHANGELOG.md)。
