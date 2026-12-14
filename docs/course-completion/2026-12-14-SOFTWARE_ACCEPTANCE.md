# 2026-12-14 课程软件验收

候选代码为 `44bc621f87092d4d355a246e63b343738847bc68`，开发分支 `codex/course-observation-v12`，远端基线 `9ef88eb5b0c8f83620a9813f7930ebb8e1fdb4ac`。当前交付为候选软件。[PR #44](https://github.com/foucs4488/drone-experiment/pull/44) · [基线材料](2026-12-14-BASELINE.md)

## 课程任务和实际调用链

| 课项 | 状态 | 正式入口与证据 |
| --- | --- | --- |
| C-01 | PASS（本机已知协议范围） | `radar_protocol` 从显式字段进入 `radar_network`，`protocol_unit` 与 `network_integration` 覆盖固定报文、失败输入与 ACK。两份 DOCX 和图示已查阅，外部语义见协议台账。 |
| C-02 | PASS（本机仿真范围） | `RadarSimulator` 调用 `Scenario`、`TargetLifecycle`、`SimulationPublisher`，固定种子、丢失恢复、状态切换和两档频率由 `scenario_unit`、`target_lifecycle_unit`、`simulation_loopback` 与两档回环验证。 |
| C-03 | PASS（本机待机与搜索） | `SimulationPanel` 和 `ConfigPanel` 经 `RadarCommandClient` 向仿真器发送操作，`local_system` 及 `config_udp_*` 覆盖执行成功、已收到、失败、超时、重试和端口。 |
| C-04 | PASS | `RadarDataAdapter`、`RadarView`、列表详情和 `HistoryPage`。横向投影、失效回收、NGSIM、Leica 和中心穿越由 `ppi_projection`、`track_aging`、`history_workspace` 和原生窗口验证。 |
| C-05 | PARTIAL | A2 历史实验保留。新增合成录像中断排序与独立真值比较，使用 WSM、TOPSIS、规则及单独可信度。原课纲的威胁排序仍未验收。 |
| C-06 | PARTIAL | 原复核分组基线继续使用。新增容量约束 K-Medoids／K-Means、指标和分组明细。原课纲的打击分组仍未验收。 |
| C-07 | PARTIAL | 正式 Qt「观测评估」页支持合成场景、回放、PPI、解释、编组、后台取消与导出。原课纲的打击交互仍未验收。 |
| C-08 | PASS（工程范围） | OBS-01 至 OBS-04 对应需求、接口、字典和测试。已有版本及验收报告保留，课程人员记录待真实成员提交。 |

基础范围中的协议争议继续由 P-01 至 P-14 追踪。团队会议、分工表、个人日志、投票、出勤、全员演示和教师验收为 MANUAL_PENDING。[协议台账](../protocol-issues.md) · [人工事项](manual-checklist.md) · [需求映射](../testing/traceability-matrix.md)

## 公开数据

FHWA NGSIM 维持原格式与来源，通过 `history_workspace` 核验 6,189 条。UZH-FPV 试验使用官方 Leica 原始采集文件，按 CC BY-NC-SA 3.0 保存原 ZIP、转换 CSV 和逐条拒收报告。Windows 原生 Qt 确认 1,545 条、8 段、页面拒收 0，PPI 尾迹、列表详情和时间轴完成回放验证。转换原始日志另含 117 条拒收测量，独立光学参考的插值 RMSE 为 0.1041 m。EuRoC 已核对 ETH Zurich 官方来源，含视觉、惯性与运动参考，ETH 存档授权为非商业使用。本轮以实际取得的 Leica 光学参考完成飞行轨迹导入验收。[NGSIM](../../data/samples/ngsim/README.md) · [UZH-FPV](../../data/samples/uzh-fpv/README.md) · [ETH 存档](https://doi.org/10.3929/ethz-b-000690084) · [原生回放](native-2026-12-14/uzh-leica-replay.png)

真实 CSV 可作为历史页 PPI 和回放的数据源，替换历史页此前载入的合成样本。高级观测评估页的排序与分组只接受由课堂场景产生的合成输入。真实公开轨迹作为高级评估输入这一功能尚未实现。

## 实验和缺陷

测量覆盖 32 至 10,000 条算法输入和 10,000 至 100,000 行历史导入，保存配置、哈希、原始记录、曲线及前后正确性对照。观测评估页面上限 32 条，命令行工具覆盖大批次。K-Medoids 10,000 条的均值从 734.23 ms 降到 454.04 ms，部分其他组合的 P95 有上升。[完整实验](../algorithm/evidence/2026-12-14/README.md)

开发中复现并修复了等距 Medoid 浮点舍入导致的并列规则偏差、Qt 信号宏与 C++ 字段同名导致的编译失败、共享 PPI 转换函数迁移后的旧调用，以及评估页文字裁切。通过专项单测、全量 CTest 和 Windows 原生窗口复验。原有断言全部保留，新增导航只同步调整总页数及新入口检查。[原生工作台](native-2026-12-14/recording-assessment.png)

## 平台与发布

| 平台 | 结果 | 候选包字节 | SHA-256 |
| --- | --- | ---: | --- |
| Windows x64 | 干净构建、67/67；安装、短时 UDP 运行、重启和卸载通过；120 秒持续验证 PARTIAL | 20,353,186 | `f9921121e4e5f2fe9d1a45986133c30a361c1a4beef861ed15b65919c0fd44dc` |
| Ubuntu 24.04 x64 | 干净构建、67/67；DEB 安装、运行冒烟、卸载和下载后校验通过 | 22,763,994 | `c9782b9d2f9d889b9ddd24dc777928a8be80d731df8e2bd3cf63dc7888757695` |
| macOS Apple Silicon | 原生构建、67/67；DMG 挂载、运行冒烟和下载后校验通过，采用 ad-hoc 签名 | 26,871,375 | `40a3fc7671e7191f3230a64b48dc58868e7cd6addab50544fcb225bcb1de801e` |

Windows 两次可见长测均在收到工作台定时回环凭据前结束，模拟器进程随后等待超时。后台 120 秒诊断捕获工作台 6.83 秒退出，20 秒可见诊断在 4.77 秒退出，两次的退出码均为 0 且缺少 UDP 凭据。增加了提前退出检查以保留原因，两种诊断都正确失败。同包两次 5 秒短测完成回环、重启和卸载。长测提前退出根因待复现，继续保留 PARTIAL。记录见 [Windows 检验](platform-2026-12-14/) 与 [续接状态](CODEX_CONTINUATION_STATE.md)。[Linux 作业](https://github.com/foucs4488/drone-experiment/actions/runs/49207664559/job/151379734162) · [macOS 作业](https://github.com/foucs4488/drone-experiment/actions/runs/49207664559/job/151379734341)
