# v1.2.0 候选软件验收

> 本页保留 1.2.0 的历史记录。1.3.0 软件请使用[版本复测步骤](v1.3/README.md)与[工作台测试手册](../testing/manual-test-cases.md)。

## 2026-12-22 石墨灰工作台与双源模拟

代码提交 1b9a940f2a90e47626de6fb97d86d3b926d18ffc，基线 f7415d2 已包含 #44、#45、#46。Windows MSVC 2022 x64、Qt 6.12、Release。早期并行开发中一次旧对象链接失败，随后一次新增热力图测试漏传父控件导致编译失败。补齐构造参数后重新使用全新目录完成下列验证，没有移除原测试。

- 运行 `powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module All -CleanBuild`。构建目录 build/clean-e09c9c99，证据目录 build/week1-verification/runs/20261221-235236-All-e09c9c99。四轮各 78/78 通过，耗时 63.62、65.71、66.07、67.33 秒。旧 A2 三份文件逐项复现，UDP 10/50 Hz、坐标、六档 PPI、需求文档检查通过。
- 另设 RADAR_TEST_DEFAULT_PORTS=1 单独运行 workbench_lifecycle。42032 被占时按钮禁用，仿真端 42031 保持可用。42031 被占时报告错误，释放后启动。20 次启停、关窗释放、READY 超时、提前退出、第二实例激活和独立端口通过。见本地 build/ports.log。
- #45 重新检查累计、回退、筛选和 PNG。空数据清图和统计元数据已加入 history_heatmap_ui。内置 NGSIM 全样本图共 6189 点，PNG 内记录的点数与视图一致。
- Windows 原生 Qt 后端 150% 缩放，1024×640 与 1280×800 逻辑窗口已运行。保留[实时页](graphite/live.png)、[模拟页](graphite/plan.png)、[浅色输入页](graphite/observation-light.png)。窗口抓图只含 Qt 客户区，不能据此确认所有系统版本的外框和多屏 DPI。系统边框、快捷键逐项体验等保留手测。
- 独立离屏逆序 500000 条 CSV，校验 1208 ms，应用至首次绘制 34 ms，进程峰值工作集 194170880 字节。50 次连续选中和换帧约 27.53 次绘制/秒，最长计时器间隔 87 ms。该工作负载依然有优化空间，不能当作显示器帧率或 IDE 等效性能。详见[可复现实验与限制](../algorithm/course-comparison.md)。
- Windows 安装包位于 build/packages/graphite，SHA-256 为 `7442D87AD37793B712791D82429FE5E171E28E1A87C3B62A78DC328BA6718538`。verification-54107d9c/summary.txt 记录实际隔离安装、开始菜单目标、连续运行、重启和卸载通过。两次状态帧跨度 119980 ms 与 2979 ms。未把静默安装记成中英文向导人工验收。

三个高级任务的课程模拟实现和集成测试见[矩阵](../course-completion/task-coverage-matrix.md)。仅进行离线课程模拟。等待教师和小组人工验收，无真实威胁标注，不作正式发版结论。历史交付和其平台证据仅适用于各自提交。

## 2026-12-18 同源课程模拟

代码提交 bca36206154c46addba7c727a1f92eadf5077715。Windows MSVC 2022 x64、Qt 6.12、Release 使用原配置目录 build/clean-8c379fbe **增量构建**，执行 `ctest --test-dir build/clean-8c379fbe --output-on-failure -j 2`，77/77 通过，70.31 秒。此前优化前的同规模一轮 77/77，90.96 秒。两次源码不同，不能当成同一提交的重复验收。

- C-05 软件路径已验证。course_plan 覆盖当前快照评分、同分、缺失趋势、非法参数和重复输入。没有独立威胁真值，未量化准确率。
- C-06 软件路径已验证。按目标而非历史点轮转分组，覆盖容量、唯一性、满组拒绝和手动调整。未做不同聚类算法的同数据对照。
- C-07 软件路径已验证。observation_workspace 在实际 Qt 组件中切换来源、拒收坏文件、换帧、取消、确认撤销、导出回读。workspace 与 workbench_lifecycle 验证完整应用的选择联动、筛选排序、双开、端口冲突与子进程。原生 Windows 后端运行两项界面程序通过，1024×640 逻辑窗口，150% 缩放。[模拟决策](2026-12-18/plan.png) · [实时列表](2026-12-18/live.png)
- #45 已在 45777d5 合并。本轮复核了分格、投影、筛选、回退与导出。减少峰值全网格重算，history_heatmap 和 history_heatmap_ui 均通过。

### 性能取样

离屏测试使用逆序的 500,000 条观测，每帧 10,000 条，连续 50 次换帧与选择。最终 CTest 并行运行时校验 1916 ms，首次绘制 51 ms，峰值工作集 195,039,232 字节，最长计时器间隔 68 ms，绘制 20.47 次/秒。构建后另跑三次，校验 6019、1517、1833 ms，绘制 20.03、15.85、20.44 次/秒。优化前并行测试为 11.17 次/秒，两次单独运行约 42–43 次/秒。机器负载未受控，不能据此给出可靠的提速比例或与 IDE 等效的结论。离屏后端中文显示方框，排版检查采用上面的原生截图。

本轮范围是离线课程模拟，未涉及真实设备控制。人工逐项验收、课程教师认可和正式发版独立记录。下方各版 PARTIAL 及安装包数据为历史结论。

## 2026-12-16 工作区改版与暂停点

用户要求在本轮界面完成后暂停。最新工作区的应用提交为 dc8a9af8b5c909c022240a33feb42e5bb31fe388。保留展开文字导航及深浅主题，同时支持图标活动栏、可关闭和排序的标签、Ctrl+P 快速跳转与 Ctrl+J 全局日志。原生 Qt Windows 测试以 150% DPI 运行，核对 1280×800 和 1024×640 逻辑窗口尺寸。[深色 IDE 工作区](2026-12-16-workspace/ide-dark-1280.png) · [浅色展开导航](2026-12-16-workspace/expanded-light-1024.png) · [快速跳转](2026-12-16-workspace/page-jump.png)

Windows MSVC 2022 x64、Qt 6.12.0 干净构建 build/clean-8c379fbe。四轮 CTest 各 76/76。补充在 Windows 原生后端直接点击关闭标签、切换布局、打开日志和快速跳转，通过两种尺寸的复验。日志目录为 build/week1-verification/runs/20261216-192423-All-8c379fbe/。

最新版 Windows 安装包位于 build/packages/final-course-windows-workspace/，20,411,938 字节，SHA-256 为 E1D70EB56ED94A095A9250C4D16088C0CE8CD6EFB4735725DBB23B5AD34DA348。实测安装、启动、132.25 秒双进程运行、重启及卸载通过，连续运行中的 UDP 状态帧跨度为 119,981 ms，重启为 2,980 ms。约第 15 秒后的私有内存范围为工作台 54.75–54.89 MiB、仿真器 2.65–2.67 MiB。安装日志与资源采样位于 verification-769cb8d7/。

上一版的 Windows 安装包保留在 build/packages/final-course-windows-ide/。PR #46 上的上一版 d0d8618 在 Linux x64 和 macOS Apple Silicon 的重跑均通过 76 项 CTest 及实际安装、启动和卸载。macOS 从 DMG 复制到独立安装目录后运行并移除，状态帧跨度 3,865 ms。最新工作区版本待下一次推送至 PR #46 后复验 Linux 与 macOS。[上一版跨平台重跑](https://github.com/foucs4488/drone-experiment/actions/runs/49784005923)

## 2026-12-16 集成候选

独立分支 codex/final-course-completion 以主线 45777d5 为基线，双亲提交 3f8a851 纳入 PR #44 的四个提交。合并后的 Windows 基线四轮均 69/69。原来的工作树改动由独立工作树保留。

增量包括受管仿真启动门禁、独占 UDP 绑定、单实例激活、严格航迹数据检查与来源切换、深浅主题、重新排版的工作台。新版深色界面显式覆盖标题、导航、表格、日志和绘图前景色。Qt Windows 原生测试记录两种主题和 1280×800、1024×640 尺寸的窗口截图。确认替换、失败保留、同帧唯一性和时钟域隔离均有回归用例。

生命周期测试覆盖接收端冲突、仿真端冲突、成功收帧进入运行、重复启停 20 次、关窗端口释放、READY 超时、子进程提前退出、已有实例激活回执和独立端口对。实时回环、历史回放、PR #45 热力图和 A2 离线数据有各自的回归入口。[功能与测试对照](../testing/feature-inventory.md)

### Windows 原生界面与安装

两种主题内置于同一个新版候选，共用保存的布局。原生 Qt 截图使用 150% DPI，标注的是逻辑窗口尺寸。[1280×800 深色实时态势](2026-12-16-ui/live-dark-1280.png) · [1024×640 浅色实时态势](2026-12-16-ui/live-light-1024.png) · [1024×640 严格航迹校验](2026-12-16-ui/csv-dark-1024.png)

最终工作台二进制的源码提交为 9edbf0f189094c67c4d7893105b2030cbf3fe5c8。Windows 干净构建为 build/clean-3e9f58f6。新版安装包 20,400,828 字节，SHA-256 为 6C039718BE3D206907BB9CB12279CA13F8F09102005B5FEB8DC94835CAB0752B，使用 NSIS 与 Qt 部署工具生成。

- 新包位于 build/packages/final-course-windows-ide/。实际安装登记通过，132.56 秒的原生双进程闭环中状态帧跨度为 119,980 ms。重启状态帧跨度 2,979 ms。两个应用正常退出，卸载检查通过。日志位于该目录下的 verification-4acbb45c/。
- 改版前候选保存在 build/packages/final-course-windows/，工作台代码对应 acdd11b。其安装和卸载检查通过，旧安装测试曾在固定休眠后启动外部仿真并产生 UDP Connection reset by peer，长测未计通过。新版安装验证改用 RECEIVER_READY 握手。
- 资源复测目录 verification-2846ecbb/。同包安装、119,979 ms 状态帧跨度、重启及卸载通过。约第 15 秒后，工作台私有内存 54.20–54.35 MiB，句柄 1,261–1,267。仿真器为 2.65–2.77 MiB，句柄 222–223。该记录仅覆盖本次短时长测。
- Windows 回归日志 build/week1-verification/runs/20261216-172857-All-e11e0d10/ 记录四轮各 76/76。之前并行执行中发现生命周期测试偶发失败。给测试保留端口、串行运行并放宽替身进程启动时间后完成四轮复验。A2 原始结果、10/50 Hz 本机回环和六档 PPI 附加自检均通过。

### Linux 与 macOS

Linux x64 在 Ubuntu 上以 de08f18 构建，76/76 CTest 通过。DEB 实际安装、X11 冒烟和卸载通过，收帧跨度 3,880 ms。下载的 DEB 大小为 22,833,136 字节，按本地独立复算核对 SHA-256 为 EB966890C5EE84F7EEF8C6049B75C1435A6EB284FBCF0DCB34EDC1E698086490。包在 build/packages/final-course-linux/。[Linux 作业](https://github.com/foucs4488/drone-experiment/actions/runs/49763253245/job/153303187508)

第一轮 macOS 作业在启动约 15 分钟后由服务端取消，API 未返回任何步骤，下载日志也返回不存在。后续作业由 [PR #46](https://github.com/foucs4488/drone-experiment/pull/46) 追踪。

### 严格导入性能基线

Windows x64，Core i5-14500HX、MSVC 19.41、Qt 6.12.0 Release。使用逆序合成 CSV，每个时刻最多 10,000 条。下表记录一次离屏基准，验证时间覆盖预览、解码、校验和排序。绘制频率为程序化连续 50 次操作中的重绘频率，桌面帧率和长期内存趋势需独立测量。

| 记录数 | 校验至报告 ms | 排序 ms | 确认至首次绘制 ms | 进程峰值 MiB | 20 ms 定时器最大回调间隔 ms | 操作重绘 次/秒 |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1,000 | 21 | 0.170 | 6 | 27.5 | 22 | 198.4 |
| 10,000 | 27 | 1.978 | 25 | 29.8 | 36 | 45.7 |
| 100,000 | 287 | 40.557 | 26 | 64.7 | 36 | 36.8 |
| 500,000 | 814 | 227.843 | 31 | 184.8 | 32 | 37.0 |

复验使用 CTest 的 observation_benchmark 系列。该数据页只执行航迹数据校验与查看。既有合成录像评估使用虚构的调度压力、缓冲占用和重试压力，复核组的容量指标仍可复验。[合成录像评估](../algorithm/recording-assessment.md)

C-05、C-06、C-07 仍为 PARTIAL。课程正式版发布仍待原课纲门禁和人工事项核验。以下保留旧候选的固定历史记录。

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
