# v1.2.0 候选软件验收

以下为 2026-12-13 固定候选的历史报告。最新扩展见 [2026-12-14 软件验收](../course-completion/2026-12-14-SOFTWARE_ACCEPTANCE.md) 和 [续接记录](../course-completion/CODEX_CONTINUATION_STATE.md)。本轮仍使用候选版本号。

[2026-12-02 原始历史报告](2026-12-02-FINAL_ACCEPTANCE_REPORT.md) · [逐项课程矩阵](../course-completion/task-coverage-matrix.md) · [人工待办](../course-completion/manual-checklist.md)

## 基线

本次以远端 main `920d78ca8a07a391b94286b597359bd0583177b0` 开工。原目录的本地删除、替换文件、任务说明和图片保留，开发进入独立工作树 `build/course-v12` 与短期分支 `codex/course-completion-v1.2.0`。本地原始 DOCX 未在仓库检索中发现，嵌入图示未核验。

Windows x64 使用 MSVC 19.41.34123.0、Windows SDK 10.0.22621.0、Qt 6.12.0、CMake 4.4.5、Ninja 1.13.2。原有 60 项 CTest 连续四轮通过，历史 A2 三份产物匹配、10/50 Hz 回环及六档 PPI 原生检查通过。

- 命令为 `powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module All -CleanBuild`。
- 本机基线原始目录为 `build/week1-verification/runs/20261213-202923-All-174827ec/`。

## 候选实现

- 进程内场景直接向新的观测质量复核传入 `TargetTrack`，加上确定性核对规则和容量受限的复核分组。正式 Qt 页具备场景、播放、筛选、解释、组配置、选择与错误反馈。
- 保留协议核心与 v1.1.0 功能，包括本机 UDP 链路、PPI、稀疏与大文件历史回放。协议审查扩展关键固定测试向量。
- C‑05 至 C‑07 以 PARTIAL 记录。本次增量处理仿真观测质量，A2 历史离线实验独立复现。正式 v1.2.0 发布门禁保持阻塞。

## 执行说明

现有协议问题继续按 P‑01 至 P‑14 追踪。真实设备、教师协议判断和课程现场记录有各自的证据要求。候选构建与安装结果以本报告后续实测记录以及证据包为准。

## 固定候选实测

候选代码提交 8530355cc9aa2296ab9c5e8273dfe33cb7fdf827。工作台、协议、安装配置和测试均从该提交构建。后续验收文档提交只登记证据。集成状态见 [PR #43](https://github.com/foucs4488/drone-experiment/pull/43)。

| 平台 | 构建与自动化 | 安装运行 |
| --- | --- | --- |
| Windows x64 | MSVC 2022、Qt 6.12.0，干净构建，四轮均 63/63 | NSIS 1.2.0，安装登记、123.60 秒闭环、重启、卸载均通过。独立运行 Windows 原生仿真复核界面测试并保存窗口图。 |
| Ubuntu 24.04 x64 | 原生 CI 63/63 | DEB 实际安装和双进程冒烟，状态接收为 1。[Linux 作业](https://github.com/foucs4488/drone-experiment/actions/runs/49117910623/job/151092320090) |
| macOS Apple Silicon | 原生 CI 63/63 | DMG 实际挂载和双进程冒烟，状态接收为 1。包采用 ad-hoc 签名，未经过 Apple 公证。[macOS 作业](https://github.com/foucs4488/drone-experiment/actions/runs/49117910623/job/151092320406) |

| 候选安装包 | 字节 | SHA‑256 |
| --- | ---: | --- |
| OUC-Radar-Workbench-1.2.0-linux-x64.deb | 22,631,030 | d7639438dde15842d5ef6b64ee78383f623d71b9cc5017f36787e5a8b4ed7f22 |
| OUC-Radar-Workbench-1.2.0-macos-arm64.dmg | 26,724,818 | 5b9d402ec5e5efeea722338c2b7e7a7c2a8427c971cb0622cc7fe41e91ca9e47 |
| OUC-Radar-Workbench-1.2.0-windows-x64-setup.exe | 20,256,506 | 7fa5f90492e4d3ede754fc377f1e5aa15263a25d3195d11f556596e55ce34cfb |

Windows 复验使用上文完整 verify_week1.ps1 命令。原生日志和截图来自同一次固定代码构建。安装包使用 package_windows.ps1 生成，再以 verify_windows_install.ps1 -SoakSeconds 120 验证。A2 三份历史结果复产一致。候选实际证据目录为 build/week1-verification/runs/20261213-215229-All-82084e07/。

首次候选全量运行中，local_system 与 workspace 各有一项断言失败，原因是新增第二套 PPI 后测试的通用控件查找返回了复核页。按实时控件标识复验保留原断言，修复后相关开发回归 7/7，固定候选四轮全量均通过。包内保留原失败日志、通过轮次和原生截图。

## HM-01 轨迹热力图分支验证（2026-12-15）

基于 main `9ef88eb` 的独立增量。在 Windows x64、MSVC 2022、Qt 6.12、Ninja Release 下构建，`ctest --output-on-failure --no-tests=error` 通过 65/65（含两个新增测试）。在 Windows Qt 原生窗口复测，NGSIM 样本计入 6,189 点。另用本地 EuRoC V1_02_medium 片段转换的相对毫秒与局部 X/Y CSV 导入，45 秒、226 点、拒收 0 条。该片段仅用于本地验证。PNG 保存和回读由界面测试覆盖。

第二轮修复后，Windows 全量测试再次通过 65/65。三档网格逐像素对照各 43,264 个位置，差异均为 0。5,400 组筛选、时间和坐标组合与逐条重算一致。Qt 离屏界面测试覆盖 100%、125%、150%、175%、200% 缩放，原生窗口复测 NGSIM 和 EuRoC。PNG 回读覆盖数据集、筛选条件、模式、网格和长时间标题。

此处记录 Windows 源码构建与本机测试。Linux 和 macOS 结果见 PR #45 对应提交的 GitHub Actions。该增量未重打正式安装包。下方候选包记录对应原固定候选。

## 交付状态

候选安装包、SHA256SUMS.txt、源码 ZIP 和独立验证证据 ZIP 放在候选工作树 build/course-delivery/。源代码归档含当前验收文档，安装包的编译输入对应上表所列固定候选。

课程 1–4 和需求变更的软件范围有通过证据。C‑05、C‑06、C‑07 仍为 PARTIAL，工作台提供合成观测质量核对与复核工作量交互。作战目标排序和打击分配的课程门禁保持 BLOCKED。v1.2.0 保持候选状态，最新正式安装版为 v1.1.0。外部协议确认和人工事项见课程矩阵。
