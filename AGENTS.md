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
