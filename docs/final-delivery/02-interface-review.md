# 接口与架构审查

两个应用使用 `127.0.0.1`。仿真在自己的 Qt 事件线程推进场景、维护航迹和处理命令。指挥中心的 socket 在 worker 内构造和销毁，GUI 订阅排队信号。配置和显示复用同一个服务对象及 UDP 端口。

| 接口 | 整合结果 | 对应测试 |
| --- | --- | --- |
| `TargetTrack` → `TrackData` | 批号保留 `uint16`，仿真使用非零批号，GUI 把 `0` 用于取消选中。重复收到的同批号更新同一行。经纬度用度，速度用 m/s，斜距用米。方位正北为零、顺时针，C 范围为 `[0,360)`。探测范围使用水平距，PPI 沿用报文斜距。 | `scenario_unit`、`target_lifecycle_unit`、`simulation_adapter`、`local_system` |
| `RadarStatus` → `StatusData` | 保留故障字节和工作状态，内部布尔量映射 `0/1`。两种本机频率可选，外部验收频率仍见 P-02。 | `simulation_loopback`、`loopback_demo_10hz`、`loopback_demo_50hz` |
| 帧头 → `FrameMeta` → D | 发布器用墙钟填报文时间，B 按 `steady_clock` 标记收包时刻，D 用同一单调时钟算帧龄。界面显示时间另外记录为本机墙钟。计数保留原值，仿真进程重启会归零。 | `service_signal_lifecycle`、`ui_adapter_signals`、`track_aging` |
| `SimulationPublisher` | 复用 B 的编解码和 UDP，在 socket 所在的事件线程调用，service 生命周期覆盖发布器。逐条发送失败记录原因，已经发送的帧保留。单次场景每 100 ms 更新航迹，状态走独立定时器。 | `simulation_adapter`、`simulation_loopback`、`local_system` |
| `drone::RadarCommand` / `drone::CommandResult` | C 只在仿真端执行状态变更。待机和搜索使用已确认报文。C 单测中的内部跟踪转换保留，跨进程的跟踪编号仍待 P-07 确认。 | `radar_state_machine_unit`、`simulation_command_responder` |
| `network::CommandSubmission` / `network::CommandResult` | 提交成功表示在本地排队。结果携带 64 位请求标识、操作类型、可空 ACK、重发数和错误。待机保留原入口，搜索复用相同队列。服务会话到期和配置解除绑定会取消本地等待，防止旧结果进入新会话。 | `config_command_integration`、`config_udp_*`、`local_system` |
| `protocol::CommandAck` | B 先检查来源，再以命令 ID、8 位序号匹配。仅 `0`、`1`、`-1` 改变命令状态。`0` 等待执行结果，未收到首次应答才重发，默认每次 1 秒，最多 3 次。 | `protocol_unit`、`network_integration`、`config_command_integration` |
| `RadarService` / Qt signals/slots | worker 执行 UDP 及重发。GUI 在就绪时注册客户端和适配器，关窗时解绑并排队停止。worker 收到停止确认后退出，不依赖 GUI 再派发通知。D 用绑定代数过滤已排队的旧信号。 | `service_signal_lifecycle`、`ui_adapter_signals`、`local_system` |
| `ThreatAssessmentResult` | A2 保留 `uint32` 合成编号、合成单位、虚拟毫秒和离线配置。重复编号、部分特征及无效输入由原有用例覆盖。 | `a2.*`、离线 CSV 内容比对 |
| `GroupingTarget` / `GroupingResult` | #26 的代码与 #29 对应说明保存在成员分支。交付分支没有接入实时打击分组和优先级。 | 无本候选运行证据。 |

## 丢失与异常

- 仿真端发布连续丢失样本和最后一次过期样本。随后停发该航迹，客户端按收包帧龄渐隐，13 秒后在 PPI 和列表移除，详情同步清空。
- 断流或停止扫描后，D 使用自己的定时器驱动渐隐。批号离开快照时清理尾迹。
- 状态超过 1.5 秒未更新后显示超时，收到新状态可恢复。非法包由协议层拒绝，异常文本通过 Qt 信号传到界面。
- 字段、对齐、零填充、校验与阻塞保留在 [协议映射](../protocol/protocol-mapping.md) 及 [协议问题](../protocol-issues.md)。
