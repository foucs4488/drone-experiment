# 总体架构 V0.1

建议两个可执行程序：RadarSimulator由C负责目标运动和雷达状态机、B提供协议/UDP；CommandCenter由B提供网络协议服务，内部包含D的雷达显示模块和E的配置模块。课程要求两个功能程序，但未明确配置和显示必须独立EXE；如老师要求再由B拆分进程，保持API不复制。

数据流：C生成TargetTrack/RadarStatus -> B编码UDP发送 -> 指挥中心B接收解析 -> D显示；E创建RadarCommand -> B发送 -> C执行仿真状态变更 -> B解析CommandAck -> E展示；C的TargetTrack -> A威胁评估 -> ThreatAssessmentResult -> C分组/D展示；GroupingResult -> D展示。

模块边界：B协议/网络；C仿真/状态机/分组；A威胁评估；D显示/决策界面；E配置UI/测试/项目资料。UI不解析原始字节；算法不依赖Qt Widgets/Socket；网络收发不阻塞UI；长算法不在UI线程同步执行。

项目只对仿真数据做决策辅助展示，不连接真实武器或执行真实打击。
