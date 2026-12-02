# 总体架构 V0.1

根工程生成 `RadarSimulator` 和 `CommandCenter`。仿真进程使用 C 的运动模型、生命周期及状态机，经 B 的服务发送。指挥中心内有 D 的航迹显示和 E 的仿真配置，共享 B 的 worker 和 UDP 端口。配置与显示是否必须拆成独立 EXE 仍见 P-08。

```mermaid
flowchart LR
  C[场景和航迹生命周期] --> P[SimulationPublisher]
  P --> B[本机 UDP]
  B --> D[PPI、列表和详情]
  E[仿真配置] --> R[RadarCommandClient]
  R --> S[仿真状态机]
  S -->|ACK| R
  R -->|结果| E
```

发布链路复用 `TargetTrack` / `RadarStatus`、C08 适配、B 编解码和 D 信号。配置链路覆盖待机和搜索。A2 使用内置合成样本，可独立复现实验。

模块边界：B协议/网络；C仿真/状态机/分组；A威胁评估；D显示/决策界面；E配置UI/测试/项目资料。UI不解析原始字节；算法不依赖Qt Widgets/Socket；网络收发不阻塞UI；长算法不在UI线程同步执行。

实现范围与接口见 [接口审查](final-delivery/02-interface-review.md)。
