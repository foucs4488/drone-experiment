# Codex 首轮执行指令

> 历史首轮指令，保留为前期实施记录。当前规范见 [AGENTS.md](AGENTS.md) 与 [课程追踪矩阵](docs/course-completion/task-coverage-matrix.md)。

> 历史首轮入口。v1.1.0 已采用负责人提供的 `CODEX_IMPLEMENTATION_TASK.md` 单负责人连续实施流程。当前执行和证据入口见 [v1.1.0 实施计划](docs/implementation/v1.1.0-plan.md)。

在读完资料并检查仓库前，不得开始业务编码。

必须先读：
1. docs/source/software-engineering-course-spec.md
2. docs/source/ieye-radar-command-center-protocol-v1.00.07.md
3. docs/requirements/user-request.md
4. README.md
5. AGENTS.md
6. docs/requirements.md
7. docs/data-dictionary.md
8. docs/protocol-issues.md
9. docs/development-workflow.md
10. docs/roles/A.md 至 E.md

如原文提取缺失，停止并报告；不可用摘要替代。若本地有原始DOCX，检查其中流程图/状态图。

先检查Git状态、分支、已有文件、CMake/Qt环境、目录冲突和协议假设；不得删除覆盖既有成果。检查environment.yml与Qt自检程序，给出Windows/MSVC实际构建命令；只有实际成功才能报告环境通过。

然后输出五人任务映射、依赖关系、第一轮最小通信闭环任务、每个Issue验收标准和协议待确认问题。首轮只提交分析报告和拟修改清单，等待用户确认，不开始业务实现。
