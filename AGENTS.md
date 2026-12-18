# AGENTS.md — OUC 软件工程课程项目

由项目负责人使用 Codex 统一实施、测试和集成。旧 A–E 角色、分支、周报和验收记录是历史依据。工程用短期独立分支及可审查 PR，保护原工作树的未提交内容。

## 工作入口

- 先核对远端 main、工作树和历史交付，阅读 [课程原文](docs/source/software-engineering-course-spec.md)、[协议文本](docs/source/ieye-radar-command-center-protocol-v1.00.07.md)、[需求](docs/requirements.md)、[数据字典](docs/data-dictionary.md)、[架构](docs/architecture.md)、[算法契约](docs/algorithm/integration-contract.md)、[协议问题](docs/protocol-issues.md)及[测试计划](docs/testing/test-plan.md)。
- 对照当前 CMake、源代码和测试，保留历史证据。课程与协议 DOCX 可用时检查嵌入图示，缺失时记录来源边界。
- [课程验收矩阵](docs/course-completion/task-coverage-matrix.md)区分代码证据、待教师确认和真实人员需要完成的事项。

## 协议与数据

C++17、Qt 6.12、CMake/Ninja。Windows 验收基线是 MSVC 2022 x64。协议为 32 字节帧头、1 字节对齐、默认小端及发送前清零，必须显式读写字段。保留原始数据。未确认的 ID、字段、校验参数、反馈和频率继续由协议问题台账追踪。0x1006 保持忽略。

UDP 实时遥测、CSV 历史回放、工作台进程内的课程仿真复核分别使用独立数据。仿真复核只解释数据质量并分配复核工作量。真实武器、火控、制导、发射、拦截和交战接口均在项目范围之外。A2 历史离线实验继续按原配置复现。PPI 使用水平投影，详情保留斜距与俯仰。

## 工程与验收

航迹数据校验页使用独立、不可变的数据集快照。仿真虚拟毫秒和用户 CSV 的 Unix UTC 毫秒分别标记。严格校验在后台完成，只有用户确认后发布数据集。历史 CSV 仍使用原来的导入契约。[严格 CSV 契约](docs/data/track-observation-csv.md)

接收端绑定成功后才允许启动受管仿真。进程、控制通道、READY 和实际 UDP 状态共同决定运行状态。新增界面操作时更新 [功能清单](docs/testing/feature-inventory.md) 和 [手工用例](docs/testing/manual-test-cases.md)。

使用 RAII、固定宽度类型和明确的时钟域。算法核心独立于 Qt 界面和 UDP。运行中保持界面响应。保留现有 CTest，新增功能有单元、集成和界面证据，所有失败可查。版本候选与正式标签分开，正式发版需要全部软件验收门禁和实际安装冒烟通过。

同步更新 README、数据字典、接口、需求、测试、变更记录和验收报告。保留原始报告、CSV、角色和旧日志。团队会议、教师确认、贡献、出勤和现场演示只采用真实记录。课程总结和 PPT 由真实组员另行完成。

观测评估使用进程内课堂场景及虚构录像信号，独立真值来自后续录像写入事件。公开 Leica 样本通过历史页导入。当前复验见 [算法说明](docs/algorithm/recording-assessment.md) 与 [续接记录](docs/course-completion/CODEX_CONTINUATION_STATE.md)。


## 2026-12-18 同源模拟决策

Ctrl+8 航迹校验与决策使用同一 EvaluationDataset，读取内置仿真或用户严格 CSV。旧复核与录像实验继续独立保留。当前接口和验收证据见 docs/algorithm/integration-contract.md 与 docs/final-delivery/FINAL_ACCEPTANCE_REPORT.md。下方为历史快照。

## 2026-12-16 暂停与续接

- 用户要求本轮界面完成、记录进度后停止。原工作目录是 D:/drone-experiment，开发工作树是 D:/drone-experiment/build/final-course-completion，分支是 codex/final-course-completion。原工作树的其他未提交文件仍保留。
- PR #45 的合并提交 45777d5 已是集成基线，PR #44 的四个提交已通过 3f8a851 纳入新分支。草稿 PR #46 保持打开，当前远端头是 d0d8618c9a723d6e5481ef5bf889413949febf18。原 PR #44 保留为草稿。
- 最新界面应用提交 dc8a9af8b5c909c022240a33feb42e5bb31fe388。活动栏和展开文字导航均保留，深浅主题可切换。已实现工作区标签、Ctrl+P 快速跳转、Ctrl+J 全局日志。此前完成了 UDP 绑定、READY 与帧状态门禁、默认单实例、严格 CSV 原子替换、独立双数据源，以及 PR #44/#45 功能回归。
- 最新 Windows 干净构建 build/clean-8c379fbe，四轮 CTest 各 76/76。原生 Windows 150% DPI 验证 1280×800 与 1024×640。日志在开发工作树的 build/week1-verification/runs/20261216-192423-All-8c379fbe/，界面截图在 docs/final-delivery/2026-12-16-workspace/。50 万条 CSV 的离屏基准已记录，实测详情见 docs/final-delivery/FINAL_ACCEPTANCE_REPORT.md。
- 最新 Windows 包位于开发工作树 build/packages/final-course-windows-workspace/，实际安装、长测、重启、卸载均通过。状态帧跨度 119,981 ms。安装验证记录在该目录的 verification-769cb8d7/。上一版 Windows 包保留于 build/packages/final-course-windows-ide/。
- 上一版 d0d8618 的 Linux x64 与 macOS Apple Silicon 重跑均通过 76/76、实际安装、运行和卸载，Actions run 49784005923。最新版留在本地，下次从核对 HEAD 和 git status 开始，再按需要推送到现有 PR #46 并检查这次提交的 Linux/macOS 安装作业。
- 正式课程 C-05、C-06、C-07 仍为 PARTIAL，当前严格航迹页用途为校验和查看，合成录像评估和复核分组保留原用途。正式 v1.2.0 发布和外部人工验收未关闭。
