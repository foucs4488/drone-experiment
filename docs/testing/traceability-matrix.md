# 需求与测试追踪矩阵

## 1.3.0 复测索引

| 变动 | 手工编号 | 自动验证入口 |
| --- | --- | --- |
| 安装依赖与可选快捷方式 | APP-03、04 | verify_windows_install.ps1 |
| 快速跳转、文件分流、手册与进度 | UI-05 至 07 | workspace_tools、guide_progress、verify_week1.ps1 |
| 格式、行号、原件和历史预览 | FILE-01 至 04、HIS-04、05 | course_file_workflow、observation_csv、history_csv、history_replay、history_workspace、observation_workspace |
| 重新打开方案、调整与拒收 | PLAN-07、08 | course_plan_restore、observation_workspace、workspace_tools |

[功能清单](feature-inventory.md)和[测试手册](manual-test-cases.md)使用相同编号。打开 F1 填写个人结果，未实测的项目保留未测试。

## 当前课程核对

[课程原件与八项任务](../course-completion/course-audit.md)。FR-01 至 03 增验 NET-02 和 APP-02，FR-04 增验 HIS-04，FR-05 至 07 增验 FILE-01。编号和执行方法见[功能手册](manual-test-cases.md)。

## 工作台集成候选追踪

FR-05 → PLAN-05，FR-06 → PLAN-06，FR-07 → PLAN-04 至 06。热力图更新对应 HM-02，工作台主题和快捷键对应 UI-04。实际结果见[候选验收](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)。

进程管理、数据校验、双来源、历史热力图、合成观测评估和主题的入口、代码、自动测试与手工编号见 [工作台功能清单](feature-inventory.md)。

| 2026-12-14 新需求 | 验收入口 |
| --- | --- |
| OBS-01 | `course_recording_risk` 与 `recording_experiment` 排名结果 |
| OBS-02 | `course_recording_groups` 与 `recording_experiment` 成员明细 |
| OBS-03 | `recording_assessment_workspace`，Qt 原生执行可传截图目录 |
| OBS-04 | `uzh_leica_conversion` 与 `history_workspace` 的公开样本验证 |

本轮实际状态见 [续接记录](../course-completion/CODEX_CONTINUATION_STATE.md)。以下保留旧版测试追踪。

> 基线：`develop` 提交 `ed3e56f`。
>
> 状态说明：`Planned` 表示测试用例已定义但未执行；`Blocked` 表示受协议或接口问题阻塞；`Not Run` 表示尚无实际证据。
>
> 本文件只证明“存在验收用例”，不表示测试已经通过。

## 1. 编号冲突说明

当前仓库存在两套 `FR-xx` 编号：

- 早期 README 的 FR-01 至 FR-16，现已收录在 [早期需求索引](../requirements/legacy-readme-requirements.md)；
- `docs/requirements.md` 的 FR-01 至 FR-12。

两套编号中同一个 `FR-xx` 指向不同功能，例如 README 的 `FR-01` 是雷达仿真，而需求基线 V0.2 的 `FR-01` 是协议映射。为避免误关联，本矩阵使用来源限定编号：

- `R-FR-xx`：早期 README 中的需求；
- `B-FR-xx`：`docs/requirements.md` 中的需求基线。

该冲突需要在组会上确认唯一需求编号规则。确认前不得把两个 `FR-xx` 静默合并。

## 2. README 功能需求

| ID | 需求摘要 | 测试用例 | 最终责任人 | 覆盖状态 | 阻塞/证据 |
|---|---|---|---|---|---|
| R-FR-01 | 雷达仿真生成多目标航迹 | SIM-001、SIM-002、SIM-004 | C | Planned | 等待 C 仿真分支进入 `develop` |
| R-FR-02 | 已确认控制命令改变仿真状态 | SIM-003、CFG-001、CFG-002、CFG-003、CFG-004 | C；B 传输 | Planned | P-09、P-12；等待状态转换确认 |
| R-FR-03 | 协议编解码正确 | PROT-001、PROT-002、PROT-003、PROT-004、PROT-005 | B | Planned | P-01、P-03、P-07；校验模式和批号映射待确认 |
| R-FR-04 | UDP 双向交换航迹、状态和控制 | NET-001、NET-002、NET-003 | B | Planned | P-02；频率待确认 |
| R-FR-05 | 圆形雷达显示目标位置 | UI-001 | D | Planned | 等待 D/C/B 联调 |
| R-FR-06 | 目标列表、详情与选择同步 | UI-002、UI-005 | D | Planned | 生命周期阈值待 C/E 确认 |
| R-FR-07 | 显示协议提供的雷达状态 | UI-003 | D | Planned | B 尚未提供完整链路信息 |
| R-FR-08 | 配置程序下发并显示应答 | CFG-001 至 CFG-010 | E；B/C 配合 | Planned/Blocked | P-05、P-06、P-09、P-10、P-11、P-12、P-13 |
| R-FR-09 | 数据字典完整 | QA-001 | B 维护；E 检查 | Planned | 需各模块提交内部字段 |
| R-FR-10 | 每人日志和 E 汇总 | QA-002 | 全员；E 汇总 | Planned | 尚无汇总记录 |
| R-FR-11 | 威胁排序可解释、可测 | ALG-001 | A | Planned | 等待正式 `TargetTrack` 适配 |
| R-FR-12 | 模拟分组满足确认约束 | GRP-001、GRP-002 | C | Planned | 分组约束尚未确认 |
| R-FR-13 | 展示威胁排序和模拟分组 | UI-004 | D | Planned | A/C 结果契约未合并 |
| R-FR-14 | 需求变更可追踪并回归 | QA-003 | E 登记；模块负责人分析 | Planned | 每次变更发生时补证据 |
| R-FR-15 | Issue、PR、分支和审查可追溯 | QA-004 | B 集成；E 看板 | Planned | 当前 `develop` 尚无功能合并 |
| R-FR-16 | 最终文档、PPT 和总结齐全 | QA-005 | E 汇总；全员提供材料 | Planned | 迭代末验收 |

## 3. 需求基线 V0.2

| ID | 需求摘要 | 测试用例 | 最终责任人 | 覆盖状态 | 阻塞/证据 |
|---|---|---|---|---|---|
| B-FR-01 | 阅读协议并建立协议映射 | PROT-001、PROT-002、PROT-003、PROT-004、PROT-005 | B | Planned | P-01 至 P-14 |
| B-FR-02 | 仿真生成目标报文并发送 | SIM-001、SIM-002、NET-001 | C/B | Planned | 等待 C/B 合并 |
| B-FR-03 | 配置程序与仿真雷达交互 | CFG-001 至 CFG-010 | E/B/C | Planned/Blocked | 命令 API 未进入 `develop` |
| B-FR-04 | 圆形屏幕显示目标和相关信息 | UI-001、UI-002、UI-003、UI-005 | D/B | Planned | 等待数据接口 |
| B-FR-05 | 目标威胁排序 | ALG-001 | A | Planned | 正式输入适配未完成 |
| B-FR-06 | 模拟分组算法 | GRP-001、GRP-002 | C | Planned | 约束待确认 |
| B-FR-07 | 目标打击界面和交互 | UI-004 | D | Planned | A/C 输出契约未合并 |
| B-FR-08 | 数据字典 | QA-001 | B/E | Planned | 模块字段待补齐 |
| B-FR-09 | 项目日志 | QA-002 | 全员/E | Planned | 尚无周期汇总 |
| B-FR-10 | Git 与项目任务管理 | QA-004 | B/E | Planned | 当前功能分支未合并 |
| B-FR-11 | 敏捷和需求变更 | QA-003 | E/模块负责人 | Planned | 需求变更尚未提供 |
| B-FR-12 | 项目文档、PPT、总结和演示 | QA-005 | E/全员 | Planned | 迭代末验收 |

## 4. 协议阻塞与测试覆盖

| 问题 | 受影响测试 | 当前测试约束 |
|---|---|---|
| P-01 设备 ID 超出 uint16 | PROT-001、PROT-002 | 不截断、不强制转换，固定测试向量待确认 |
| P-02 状态上报频率冲突 | NET-001 | 50 Hz 与 10 Hz 只作为隔离配置，不宣称协议最终频率 |
| P-03 通用校验算法不完整 | PROT-004、NET-001 | 只验证已明确选择的模式；暂不把 CRC16MODBUS 推广到通用报文 |
| P-04 IP 配置单播/广播冲突 | CFG-008 | 在确认前不提供可发送的 IP 配置 |
| P-05 IP 反馈 ID 冲突 | CFG-008 | IP 配置和反馈 UI 均禁用 |
| P-06 静默区反馈 ID 冲突 | CFG-008、CFG-009 | 可验证配置参数编码，不开启未确认反馈 |
| P-07 航迹批号和跟踪目标批号位宽不同 | PROT-005、CFG-003 | 明确边界值，禁止隐式截断或扩展 |
| P-08 配置与显示是否独立 EXE 未定 | CFG-010、UI-004 | 测试入口保持模块化，不固化进程边界 |
| P-09 配置参数验收范围未列明 | CFG-001 至 CFG-010 | 先覆盖报文结构完整的控制命令 |
| P-10 频点配置字段/ID 不完整 | CFG-008 | 频点配置 UI 禁用 |
| P-11 杂波抑制结构不完整 | CFG-008 | 杂波抑制 UI 禁用 |
| P-12 部分控制报文结构缺失或不支持 | SIM-003、CFG-008 | 0x1001、0x1002、0x1007、0x1009 暂不开放 |
| P-13 误差补偿报文 ID 不清 | CFG-008 | 误差补偿 UI 禁用 |
| P-14 位置报文结构不完整 | CFG-007、CFG-008 | 已登记于集成候选的协议台账；位置配置保持阻塞 |

## 5. 课程过程要求

| 课程要求 | 项目管理输出 | 状态 |
|---|---|---|
| 使用 Git 和任务工具 | QA-004 | Planned |
| 生成并管理数据字典 | QA-001 | Planned |
| 记录项目日志 | QA-002 | Planned |
| 使用敏捷开发 | QA-003 | Planned |
| 生成需求分析、总体设计、代码说明、PPT、分工和总结 | QA-005 | Planned |

## 6. 维护规则

- 需求变化时先更新来源、需求和版本，再更新测试用例。
- 测试实际执行后才可把状态改为 `Passed` 或 `Failed`。
- 失败必须建立缺陷编号并关联回归记录。
- 协议待确认项解除后，由 B 更新 `docs/protocol-issues.md`，E 同步解除或调整测试阻塞。
- 所有状态更新必须附证据位置，不能只写“已完成”。

## 最终候选实际执行索引

| 需求 | 证据入口 |
| --- | --- |
| R-FR-01 / R-FR-02 / B-FR-02 | `target_motion_unit`、`scenario_unit`、`target_lifecycle_unit`、`local_system` |
| R-FR-03 / R-FR-04 / B-FR-01 | `protocol_unit`、`network_integration`、`simulation_loopback` |
| R-FR-05 / R-FR-06 / R-FR-07 / B-FR-04 | `target_panel_sync`、`track_aging`、`local_system` |
| R-FR-08 / B-FR-03 | `config_command_integration`、`config_udp_*`、`local_system` |
| R-FR-11 / B-FR-05 | A2 固定样本离线复产，实时评估未交付 |
| R-FR-12 / R-FR-13 / B-FR-06 / B-FR-07 | 高级功能未交付 |

实际执行轮次及输出路径见 [最终验收](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)。上方历史测试设计保持来源和编号不变。

## v1.1.0 覆盖

| 需求 | CTest 或实测 |
| --- | --- |
| V11-01 | `ppi_geometry`、`ppi_projection`、中心穿越自带示例 |
| V11-02、03 | `history_csv`、`history_replay`、`history_workspace` |
| V11-04、05 | `history_workspace` 与 Windows 原生截图 |
| V11-06 | `history_replay`、`history_experiment` 生成的固定种子结果 |
| V11-07 | `history_replay`、三个规模基准、原生 Windows 与跨平台安装验证 |

## 候选课程跟踪

旧需求编号和旧执行状态用于历史追溯。V12-01、V12-02、V12-03 对应新增三个 CTest。全部课程条目、外部协议确认、人工项和安装门禁见 [当前课程矩阵](../course-completion/task-coverage-matrix.md)。
