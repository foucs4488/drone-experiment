# 无人机蜂群雷达监测与指挥仿真系统

中国海洋大学软件工程课程项目。两个独立进程在本机 UDP 上交换合成航迹、状态、配置命令与应答。仿真生成多目标运动，指挥中心提供实时 PPI、航迹列表、详情与配置历史。课程高阶任务完成情况见验收报告，A2 固定样本实验可独立复现。

## 安装和构建

1. 安装 Git、Visual Studio 2022 的「使用 C++ 的桌面开发」工作负载及 Windows SDK。确保包含 MSVC v143 x64。
2. 安装 Miniforge。在支持 Conda 的 PowerShell 中执行下面的命令。若已有 `drone-experiment` 环境，可以直接激活。

```powershell
conda env create -f environment.yml
conda activate drone-experiment
```

3. 打开 **Developer PowerShell for VS 2022**。进入仓库根目录，切到交付或审查指定的分支，在当前终端激活环境后执行：

```powershell
conda activate drone-experiment
chcp 65001
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "-DCMAKE_PREFIX_PATH=$env:CONDA_PREFIX/Library"
cmake --build build/release --parallel
```

配置成功会打印 `Configuring done` 和 `Generating done`。构建结束后，`build/release` 下应有 `RadarSimulator.exe` 和 `CommandCenter.exe`。依赖版本为 Qt 6.12.0、CMake 4.4.5、Ninja 1.13.2，代码使用 C++17。

## 首次演示

1. 在已激活 Conda 环境的 PowerShell 中启动仿真。控制台打印 `READY`、场景、种子及目标数，代表 UDP 端口已经绑定。

```powershell
.\build\release\RadarSimulator.exe --scene crossing --seed 42 --targets 8
```

2. 保持第一个窗口运行。在另一个已激活相同环境的 PowerShell 中启动指挥中心。

```powershell
.\build\release\CommandCenter.exe
```

3. 在「实时航迹」确认顶部显示本机 UDP 已收到状态、雷达处于搜索。PPI 上有扫描线和移动航迹，右侧同步更新。滚轮换量程，点列表行会高亮地图并显示详情，点图中符号会反选列表。
4. 切到「仿真配置」，点「待机」。历史应出现状态「执行成功」及 ACK `1`，顶部雷达变为待机。此时停止上报航迹，旧航迹会渐隐。点「搜索」，确认 ACK `1`、搜索状态和持续更新恢复。
5. 关指挥中心窗口，在仿真终端按 Ctrl+C 结束仿真。按同样顺序重新启动，两端以相同端口重新绑定。

| 参数或操作 | 预期结果 |
| --- | --- |
| `--scene straight-line` | 多目标匀速直线移动。 |
| `--scene crossing` | 成对目标从相对方位出发。 |
| `--scene in-out-range --scene-seconds 45` | 目标从探测范围外进入后离开。前几秒可能没有航迹，状态仍更新。 |
| `--ack received-only` | 点击待机后先见 ACK `0`，结果为已收到、执行未确认。 |
| `--ack failure` | 返回 ACK `-1`，操作历史为执行失败。 |
| `--ack retry-success` | 第一次不应答，第一次重发后执行并回最终 ACK。 |
| `--ack-delay-ms 300` | 演示 ACK `0` 与终态 ACK 间的 300 ms 间隔，界面和仿真定时器继续运行。 |
| `--ack silent` | 仍持续发布状态和航迹，命令无应答。默认约四秒后显示超时及三次重发。 |
| 结束仿真进程 | 指挥中心在约 1.5 秒后显示状态超时，旧航迹从最后一帧起约 13 秒移出，详情随之清空。 |

默认端口为雷达 `42031`、指挥中心 `42032`，地址为 `127.0.0.1`。端口被占用时，在两条启动命令都加 `--radar-port 42131 --center-port 42132`。仿真默认场景运行 300 秒，之后保持待机状态上报。可通过 `--scene-seconds` 调整。种子与场景参数一致时会生成相同初始目标。

## 测试和复现

```powershell
ctest --test-dir build/release --no-tests=error --output-on-failure
ctest --test-dir build/release --output-on-failure -R "local_system|ui_adapter_signals|track_aging|network_integration" --repeat until-fail:3
```

第一条运行根工程的全量测试。第二条复跑两个进程的 UDP 路径、窗口生命周期、断流渐隐与重发行为。自动验收也可在普通 Windows PowerShell 从仓库根目录运行：

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module All
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_a.ps1 -Module All
```

第一个脚本自动初始化工具链、构建和运行全量测试，输出目录见末尾 `Evidence`。第二个脚本是 A 的环境与离线合成数据复现入口，输出报告及 CSV。两者的证据都保存在本机 `build/`。A2 的分数、等级和样本说明见 [A2 实验](docs/algorithm/README.md)。

## 常见问题

- **CMake 找不到 cl 或 Qt6**。重开 VS 2022 的 Developer PowerShell，检查当前终端 `cl` 与 `cmake --version`，激活环境后重新配置。旧缓存仍指向不同编译器时，换一个新的构建目录。
- **窗口启动即退出或缺 Qt DLL**。在启动程序的终端激活环境，确认 Qt 的 `Library\bin` 在 PATH。分别运行两个 exe 的 `--help` 查看参数。
- **只显示等待状态**。看仿真是否已打印 `READY`，确认两端端口参数相同且两个端口不同。进入待机或目标尚在探测范围外时，可能只有状态没有航迹。
- **配置选项不可点**。完整应用的待机和搜索已接通；跟踪批号、位置、IP 等项目需要进一步确认，详见 [协议台账](docs/protocol-issues.md)。
- **验收要求独立的配置 EXE**。当前正式指挥中心在同一窗口提供显示、配置，E02 的独立配置联调入口和 fixture 仍保留。课程进程要求待 P-08 确认。

## 文档与目录

| 入口 | 内容 |
| --- | --- |
| [课程原文](docs/source/software-engineering-course-spec.md) / [需求基线](docs/requirements.md) | 课程目标和追踪编号 |
| [总体架构](docs/architecture.md) / [接口审查](docs/final-delivery/02-interface-review.md) | 两端进程、数据、时钟和线程 |
| [数据字典](docs/data-dictionary.md) / [协议映射](docs/protocol/protocol-mapping.md) | 内部类型、线格式和应答 |
| [仓库审查](docs/final-delivery/01-repository-audit.md) / [最终验收](docs/final-delivery/FINAL_ACCEPTANCE_REPORT.md) | 分支、功能、测试和剩余风险 |
| [测试计划](docs/testing/test-plan.md) / [追踪矩阵](docs/testing/traceability-matrix.md) | 计划用例与证据入口 |
| [周报](docs/weekly-reports/README.md) / [工作日志](docs/work-logs/README.md) / [会议记录](docs/meetings/README.md) | 过程与分工原始材料 |

`apps/` 是应用入口。实现位于 `src/`，模块及端到端测试位于 `tests/`，环境与回归脚本位于 `scripts/`。`docs/` 保存需求、分工和验收材料。

## 功能需求和责任人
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

## 五人分工
以下数字源于项目初始建议。最终贡献比例及投票结果待团队记录，五人组至少需要四人同意。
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

## 敏捷流程和需求变更
E登记老师原话/来源并创建Issue；受影响模块负责人分析代码、接口、数据字典、测试、工期；B协调跨模块协议/API；全组确认优先级；E更新需求基线/看板/测试用例；开发通过短期分支和PR完成；B集成；E组织回归和验收。每项任务有编号、唯一负责人、依赖、输入输出和验收标准。

## Git 分支策略
- main：稳定可演示版本。
- develop：集成分支，由 B 维护。
- feature/<成员>/<issue>-<topic>：短期功能分支。
- fix/<成员>/<issue>-<topic>：短期修复分支。
不为每人建永久个人分支；角色说明统一放在 docs/roles/。不直接向 main/develop 推送功能代码。PR必须写关联Issue、修改范围、接口影响、测试命令/结果、截图或日志。作者不得自我批准；B集成，E核对验收证据。
