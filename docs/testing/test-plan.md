# 测试计划 V0.2

## 1.3.0 复测顺序

普通用户从[首次运行](first-run.md)开始，F1 对照[操作手册](manual-test-cases.md)逐项记录。建议两人分开保存进度，一人测试 Windows 安装、仿真、配置及显示，另一人测试历史、文件与决策。进度文件不自动合并。

开发者从[版本复测](../final-delivery/v1.3/README.md)执行完整 CTest、Qt 原生窗口和隔离安装。重点回归重发期间的旧应答、手动修改输入后的重新校验、错误 JSON 的原子拒收、未保存的手工进度以及长时间收帧。分开记录自动化、人工与设备联调的证据。

## 课堂软件发布检查

按[原件核对](../course-completion/course-audit.md)检查八项任务。NET-02 注入错误帧、过期序号和有符号 ACK。APP-02 先读就绪事件，随后验证端口独占和回收。FILE-01 在临时目录复现五列样例和已确认方案回读，HIS-04 检查筛选区间的坐标导出。运行记录单列失败与修正后结果。

## 本次集成候选验证

UI-04、PLAN-04 至 06、HM-02 由 workspace、observation_workspace、course_plan、course_comparison、history_heatmap_ui 覆盖，附[逐项手测](manual-test-cases.md)及[复现实验](../algorithm/course-comparison.md)。workbench_lifecycle 默认使用独立端口，另可在两默认端口空闲时设置环境变量 RADAR_TEST_DEFAULT_PORTS=1 复现 42032 绑定冲突。该变量只用于单独运行这项测试。

course_plan 覆盖贡献、权重、趋势缺失、重复批号、同分、容量和移动边界。observation_workspace 使用临时 CSV 真正切换数据、检查排名及组号、撤销确认、导出回读、验证失败、取消和换帧。workspace 核对实时排序与筛选。history_heatmap 检查正向峰值、回退触及最高格与非最高格。workbench_lifecycle 占用接收端检查中文提示和禁止启动。[手工用例](manual-test-cases.md)

保留既有 CTest。新增 WB 进程集成、严格 CSV 单测和双来源离线 UI 测试。按 1,000、10,000、100,000、500,000 条分别记录导入到报告耗时、应用到首次绘制、排序用时、试验进程峰值 RSS、Qt 定时器回调间隔和连续操作绘制速率。基准数据为逆序合成观测。自动化离屏结果、Windows 原生安装与 Linux/macOS 安装分别记录。

[功能清单](feature-inventory.md) · [手工测试](manual-test-cases.md)

2026-12-14 扩展新增 `course_recording_risk`、`course_recording_groups`、`recording_assessment_workspace`。`history_workspace` 增验 UZH-FPV Leica 样本的预览、拒收计数、来源标签和真实轨迹回放。Python 可用时运行 `uzh_leica_conversion` 复产公开数据并核对哈希。专项矩阵含空批次、非法值、并列、独立真值、容量、取消、联动、权重和导出。实测状态见 [续接记录](../course-completion/CODEX_CONTINUATION_STATE.md)。

每位开发者负责本模块单元测试和缺陷修复；B执行协议/UDP集成测试并维护可构建版本；E维护测试计划、验收用例、缺陷台账、回归记录并组织最终验收。A测威胁算法；C测仿真/状态机/分组；D测显示；E测配置。

## 1. 文档体系

| 文件 | 用途 | 当前状态 |
|---|---|---|
| `docs/testing/test-plan.md` | 测试范围、策略、职责、进入/退出条件 | 本文件 |
| `docs/testing/traceability-matrix.md` | 需求来源、测试用例、负责人和阻塞关系 | 本轮建立 |
| `docs/testing/test-cases.md` | 可执行详细验收用例 | 本轮建立 |
| `docs/testing/defect-log.md` | 缺陷复现、责任、修复和验证 | 本轮建立模板 |
| `docs/testing/regression-log.md` | 缺陷修复和接口合并后的回归证据 | 本轮建立模板 |

详细测试用例尚未执行；存在用例只表示覆盖已定义，不代表验收通过。

## 最终候选执行入口

使用根工程 CTest 编译和执行已注册用例。`local_system` 启动独立仿真进程，验证正式窗口的移动航迹、双向选中、待机与搜索、断流和重启。`ui_adapter_signals` 提供快速关闭窗口和重新绑定的回归。`track_aging` 验证没有输入和扫描线时的渐隐。`config_udp_local_port` 验证 E03 的端口选项。实际结果见 [最终验收](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)。

团队现场操作、演示时间、独立审查和协议确认使用实际记录，自动化不代替这些记录。

## 2. 测试层级

| 层级 | 范围 | 责任人 | 通过条件 |
|---|---|---|---|
| 单元测试 | 协议字段、坐标、仿真、状态机、算法、几何映射 | 各模块开发者 | 模块自动测试通过，边界和异常输入覆盖 |
| 集成测试 | 协议与 UDP、命令 ACK、仿真与显示、配置与通信 | B 组织，模块负责人协作 | 数据契约一致，本机回环闭环可重复通过 |
| 系统验收 | 仿真、通信、显示、配置和决策结果 | E 组织，全员参与 | 每条需求至少一个详细用例通过并记录证据 |
| 回归测试 | 修复、合并和需求变更影响的范围 | E 记录，模块负责人执行 | 原缺陷关闭，相关用例通过，无新增高风险失败 |

## 3. 环境基线

- Windows x64；
- MSVC 2022 v143 x64；
- Qt 6.12.0；
- C++17；
- CMake 4.4.5；
- Ninja 1.13.2。

A 维护统一基线；每名成员必须亲自完成 Qt 自检。E 本机已经完成编译和运行冒烟，但不把个人结果当作全组通过。

## 4. 测试进入条件

- 被测代码有明确 Git 提交和可复现构建命令；
- 需求 ID、接口和预期结果已经记录；
- 协议字段、ID、校验和单位没有未说明的猜测；
- 测试环境和依赖版本已记录；
- 测试数据、固定随机种子或报文测试向量已提供；
- 对阻塞项明确标为 `Blocked`，而不是用默认值绕过。

## 5. 测试退出条件

- 适用测试实际执行，结果不是估算或推测；
- 所有需求至少关联一个验收用例；
- P0 用例通过，P1 用例的失败有明确缺陷和风险接受记录；
- 缺陷有复现步骤、证据、负责人和回归结果；
- 接口、数据字典、说明文档与实现一致；
- 测试记录包含环境、命令、提交和证据位置。

## 6. 配置命令语义

配置测试必须区分以下状态：

| 状态 | 含义 |
|---|---|
| Validating | 正在检查输入，不得发送非法参数 |
| Sending | 正在发送或等待 ACK |
| ReceivedByRadar | 收到 0xF000 结果 0，仅表示雷达已收到 |
| Succeeded | 收到 0xF000 结果 1 |
| Failed | 收到 0xF000 结果 -1，或最终执行失败 |
| TimedOut | 完成约定重发后仍无应答 |

默认超时 1 秒、最多重发 3 次是当前协议基线；如双方确认不同值，必须从测试配置读取，不能散落在 UI 或网络代码中。

## 7. 协议阻塞

协议待确认项以 `docs/protocol-issues.md` 为准。以下范围在确认前只能执行单元验证或保持禁用：

- IP 配置及反馈 ID 冲突；
- 静默区反馈 ID 冲突；
- 位置配置完整报文结构；
- 频点配置字段和 ID；
- 杂波抑制完整结构；
- 误差补偿报文 ID；
- 通用校验模式 1/2；
- 0x3002 状态上报最终频率；
- 0x1001、0x1002、0x1007、0x1009 等缺完整结构的控制命令。

禁止通过修改地址、截断整型、默认成功、伪造 ACK 或自定义未登记报文绕过阻塞。

| ID | 场景 | 预期 | 责任 |
|---|---|---|---|
| T-01 | 合法0x3001 | 字段与测试向量一致 | B/C |
| T-02 | 错帧头/短包/长度错误/未知ID | 拒绝且不崩溃 | B |
| T-03 | 多目标UDP连续发送 | 目标正确更新 | B/C |
| T-04 | 0x3002状态频率 | 采用确认值或隔离配置 | B/C |
| T-05 | ACK 符号及边界 −128、−2、−1、0、1、2、127 | 区分收到/成功/失败 | B/C/E |
| T-06 | 无应答 | 超时重发并报告失败 | B/E |
| T-07 | 状态切换 | 仅允许已确认转换 | C |
| T-08 | 目标新增/更新/丢失/过期 | 画面与列表同步 | C/D |
| T-09 | 威胁算法同分/边界/异常 | 稳定且可解释 | A |
| T-10 | 分组空集/单目标/容量边界 | 满足已确认约束 | C |
| T-11 | 配置非法参数/未确认命令 | 阻止发送并说明 | E |
| T-12 | IP/静默区/频点/杂波/误差补偿未确认 | UI禁用，不发送猜测报文 | B/E |
| T-13 | 长时间运行/缩放/退出重启 | 无崩溃、冻结或持续资源增长 | 全体/E记录 |

缺陷记录复现步骤、预期/实际、日志截图、严重程度、负责人、修复PR和回归结果。

## 8. 详细用例索引

| 原计划 | 详细用例 |
|---|---|
| T-01 | PROT-001 |
| T-02 | PROT-002 |
| T-03 | NET-001 |
| T-04 | NET-001 |
| T-05 | PROT-003、CFG-005 |
| T-06 | NET-002、CFG-006 |
| T-07 | SIM-003 |
| T-08 | SIM-002、UI-002、UI-005 |
| T-09 | ALG-001 |
| T-10 | GRP-001、GRP-002 |
| T-11 | CFG-007、CFG-008 |
| T-12 | CFG-008、CFG-009 |
| T-13 | UI-005、CFG-010 |

## v1.1.0 实施检验

使用 `powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module All -CleanBuild` 干净配置并连续四轮运行全量 CTest。新注册回归覆盖投影、解析、源间隔和过滤、回放时钟、导出和工作台入口。另用 Qt Windows 平台运行 `history_workspace_test.exe SCREENSHOT_DIR` 抓取真实运行窗口内容、以 `history_benchmark.exe ROWS` 记录 1 万、5 万和 10 万行。Linux 与 macOS 证据取原生安装包工作流。

## HM-01 历史轨迹热力图

第二轮回归覆盖两组经纬度在默认及自定义原点下的纯高度变化、四个正方向、网格边界舍入及真实相邻点。界面测试检查暂停返回、替换数据、调整终点及毫秒读数。用相同热区对比筛选和统计模式不同的 PNG，回读中文、长 ID 与不含目录的文件名。在 330 × 300 小窗口检查长标题换行、留白和悬停位置。

边界回归覆盖极坐标 0° 与 360° 同格且保留原始角度、最小窗口三档网格的像素与悬停读数一致、鼠标不动时累计与回退更新读数、拒绝非 PNG 后缀。保存对话框手测应检查无后缀自动补全、错误后缀重选和取消时原文件不变。

执行 `ctest --test-dir build/release -R history_heatmap --output-on-failure`。单元测试覆盖坐标边界、同时间戳、筛选交集、回退和 50 万点。界面测试通过工作台加载本地 CSV 和 NGSIM，验证切换、筛选、空结果、替换、清空、PNG 解码和热区像素。可用 `history_heatmap_ui_test.exe preview.png` 截取 NGSIM，或追加一个能自动映射的本地 CSV 路径截取自选数据。

## 候选回归入口

保留原有 CTest。course_simulation_review、course_review_grouping、course_review_workspace 分别覆盖纯算法、分组契约和正式 Qt 入口。Windows 使用 verify_week1.ps1 -Module All -CleanBuild，对固定候选文件树连续执行四轮。以 Windows Qt 平台另跑 course_review_workspace_test.exe SCREENSHOT_DIR 验证真实窗口。Linux 与 macOS 分别从 CI 取构建、CTest、安装和双进程冒烟证据。
