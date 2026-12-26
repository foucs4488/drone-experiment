# 课程补齐迭代任务板

本次基线为 e6e575e。NET-02、APP-02、HIS-04、FILE-01 由集成分支 codex/course-audit22 处理。见[缺陷记录](../testing/defect-log.md)、[测试入口](../testing/manual-test-cases.md)、[教师原件核对](course-audit.md)。下方是早期迭代。

本轮由项目负责人使用 Codex 推进实现。来源是课程原文和负责人提供的本轮验收清单。基线为远端 main `920d78ca8a07a391b94286b597359bd0583177b0`。开发入口为 `codex/course-completion-v1.2.0`，原始工作树的本地修改独立保留。

| ID | 范围 | 依赖 | 验收 |
| --- | --- | --- | --- |
| V12-BASE | 核对 Git、课纲、提取文档与历史验收 | 已发布 v1.1.0 | 干净构建、60 项原有 CTest 和历史 A2 复现 |
| V12-01 | 合成 TargetTrack 质量排序 | 场景与生命周期 | 质量解释、时钟、非法字段、帧龄、重复 ID |
| V12-02 | 课堂复核组分配 | V12-01 | 确定性、容量拒绝、互斥、排除原因 |
| V12-03 | Qt 仿真复核页 | V12-01、02 | 导航、显示、选择、更新、UDP 数据隔离 |
| V12-DOC | 数据字典、接口、协议台账、历史归档和追踪 | 软件与实证 | 文档映射当前路径和实际执行状态 |
| V12-TEST | Windows、Linux、macOS 候选验证 | 可审查功能分支 | 旧测试保留，新增测试实际执行，各平台单独存证 |
| V12-MANUAL | 组员、教师确认与现场 | 真实人员 | 由真实人员补充记录 |

每项状态与证据由 [课程验收矩阵](task-coverage-matrix.md) 和 [本轮验收报告](../final-delivery/FINAL_ACCEPTANCE_REPORT.md) 记录。旧版需求编号、分工和日志仍用于历史追溯。
