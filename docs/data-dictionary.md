# 项目数据字典 V0.1

## 1.3.0 文件与进度

| 对象 | 字段及约束 |
| --- | --- |
| 模拟决策输入 | 内部来源 UserCsvImport 包含 CSV 和 TSV。input_format 标记实际格式，input_sha256 是完整原始字节的 SHA-256 十六进制文本，包含文件头标记和换行。改名不改变指纹，另存为不同格式会改变指纹。内置场景无需输入文件 |
| 行号 | 从 1 开始的物理行，表头和空行计入。引号内换行时以记录开始行定位。预览行号与错误定位使用同一来源 |
| 已确认方案 | course-simulation-v2 的 confirmed 为真。导入表格生成的方案须有匹配的 input_sha256 和 input_format。读回成功只恢复可编辑草案，旧确认和操作记录不自动接续 |
| 测试进度 | .radartest 是不超过 256 KiB 的 UTF-8 JSON。schema 固定为 radar-tests-v1，version 为应用版本，cases 以当前全部测试编号为键。缺项、未知编号和不同版本均拒绝 |
| 单项进度 | result 仅取未测试、通过、失败、受阻。note 为最多 500 个 UTF-16 单元的单行文字。填写状态或备注时记录 system（系统和架构）与 updated_utc（UTC 最近编辑时间）。复原到未测试且备注为空时两字段清空 |

进度保存在用户选择的位置。分享前检查备注是否含个人信息，空白 Markdown 不携带已填记录。

## 严格航迹校验记录

Observation 以 uint16 批号、毫秒时间戳和可选数值字段保留观测，CSV 另保留物理源行号。字段存在性独立保存，缺失值与有效的 0 可区分。EvaluationDataset（兼容别名 Dataset）持有唯一标识、来源、时钟域、观测和不重叠的时刻区间索引。CSV 时间使用 UTC Unix 毫秒，内置仿真使用相对场景开始的虚拟毫秒。实时 UDP 的协议 UTC 与接收端单调时钟仍由 FrameMeta 管理。[完整字段表](data/track-observation-csv.md)

## 当前方案与导出

当前 JSON 标识为 course-simulation-v2。frame 从 1 起算，generated_utc 是创建方案时的系统 UTC。window_ms 为同批号回看上限，regression 控制趋势回归，normalize_single 控制单帧重算。cuts 是三项分档下限。scoring 可选 weighted、rules、topsis，三列分数同名。samples 含当前点。grouping 可选 round_robin、medoids。group_count 为请求组数，0 表示自动，不含预留组。spatial_weight 为位置比重，iterations 为聚类迭代次数。lost_count 和 point_type 缺失时省略。热力图 PNG 的 SampleCount 是当前筛选后的总点数，PeakCount 是单格峰值。

- `source` 为 BuiltInSimulation 或 UserCsvImport，`clock` 为 virtual_ms 或 unix_utc_ms。CSV 的 dataset 标识为每次载入生成的 UUID，不能用作原文件哈希。
- `track_id` 为当前帧的唯一批号，`source_line` 为 CSV 物理行号，内置为 0。`rank`、`group` 从 1 开始。score 为百分制模拟分，band 为 1–4 档。distance_points、speed_points、trend_points 为三项加权贡献。closing_mps 以接近为正，缺失时 JSON 为 null，结果 CSV 留空。quality 为原始质量百分数，缺失时 JSON 省略，CSV 留空。
- JSON 的 references_m_mps_mps 与 weights 均按距离、速率、接近趋势排列。capacity 为每组最大人数。targets 为排名数组，events 是按 UTC 记录的本方案操作，confirmed 为 true。结果文件不包含全部原始观测。

`RecordingContext`、`RecordingRiskInput`、`RecordingTruth`、`RecordingRiskBatch` 和 `RecordingGrouping` 由合成观测评估模块独立维护。无量纲输入、数据可信度、百分制中断指数、真值计数和组指标见 [观测评估数据字典](algorithm/recording-assessment.md#数据与评分)。公开光学样本的仪器座标系、相对毫秒、区间速度和许可见 [UZH-FPV 来源](../data/samples/uzh-fpv/README.md)。

B维护协议字段映射；各模块负责人维护内部字段；E检查完整性。协议字段权威来源为 docs/source/ieye-radar-command-center-protocol-v1.00.07.md。

## TargetTrack
| 字段 | 建议类型 | 单位/范围 | 协议含义 |
|---|---|---|---|
| trackId | uint16_t | 航迹批号 | 航迹批号；跟踪命令目标批号另为uint32，见P-07 |
| longitude/latitude | double | 度；经度-180~180，纬度-90~90 | 目标经纬度 |
| altitude | float | 米 | 目标海拔 |
| distance | float | 米 | 雷达至目标直线距离 |
| azimuth | float | 0~360度，相对正北顺时针 | 方位角 |
| elevation | float | -90~90度，相对水平面 | 俯仰角 |
| speed | float | m/s | 目标速度 |
| heading | float | 0~360度 | 目标航向 |
| intensity | float | dB | 目标强度 |
| targetType | uint8_t | 0未知/1旋翼无人机/2固定翼/3直升机/4民航飞机/5车 | 目标类型 |
| targetSize | uint8_t | 0小/1中/2大/3特大 | 目标尺寸 |
| trackPointType | uint8_t | 0检测点/1外推点 | 航迹点类型 |
| trackType | uint8_t | 0模拟/1搜索/2跟踪 | 航迹类型 |
| lostCount | uint8_t | 次数 | 连续丢失次数 |
| quality | uint8_t | 0~100 | 航迹质量 |
| rawDistance | float | 米 | 原始距离 |
| rawAzimuth | float | 0~360度 | 原始方位角 |
| rawElevation | float | -90~90度 | 原始俯仰角 |
| receivedAt | 内部单调时间戳 | 本机时间 | 内部新鲜度元数据，不是协议字段 |

## RadarStatus
映射异常代码uint8[4]、工作状态uint8、探测范围uint16米、惯导有效标志、雷达模拟状态、撤收状态、行驶状态、经纬度double、海拔float、偏航/俯仰/滚转float、频点float GHz、天线上电模式uint8、静默区起止uint16（0.01度）。保留字段必须保留或明确忽略，不得挪用。

## RadarCommand / CommandAck
RadarCommand为内部命令对象，含命令类型、参数、请求序号和发起时间；E创建、B映射协议、C执行仿真行为。CommandAck含关联命令ID、报文序号、结果和接收时间。0xF000 的 int8 结果为 0 仅表示收到，正数成功，负数失败。重发递增序号并保持 requestId。控制与应答头带 UTC 毫秒，各自按发送尝试计数。

### B–E 待机命令

| 字段 | 类型 | 含义 |
|---|---|---|
| `CommandSubmission.requestId` / `CommandResult.requestId` | `quint64` | GUI 进程内的非零请求 ID，与报文序号独立。被拒绝的请求也分配 ID。 |
| `CommandSubmission.accepted` / `rejection` | `bool` / `SubmitRejection` | 是否已经入队，以及拒绝原因。入队后以结果信号为准。 |
| `CommandResult.command` / `state` | `CommandType` / `CommandState` | E02 只有 `Standby`。结果区分已收到、成功、失败、结果未确认、超时、传输失败、忙和取消。 |
| `CommandResult.ackValue` | `std::optional<qint8>` | 最近一次匹配的 ACK 原值，尚未收到匹配 ACK 时为空。 |
| `CommandResult.retryCount` | `int` | 已尝试的重发次数，不计首发。 |
| `error` | `QString` | 拒绝、传输失败或取消的诊断文本，界面按枚举决定展示状态。 |

完整接口、线程模型和验证场景见 [协议映射](protocol/protocol-mapping.md#b-e-待机命令入口)。

## 算法结果
ThreatAssessmentResult（A）：目标ID、评分、等级、排序、特征解释、算法版本、评估时间。
ReviewGrouping（课程复核）：复核组编号、成员批号、核对项数、配置、评估时间、排除理由和约束状态。

### A2 离线演示内部字段（A）

`a2::demo::Sample` 是课程仿真快照。`Sample.id` 是 `uint32_t` 合成样本编号，`distance` 与 `speed` 使用合成单位，`receivedAt` 与 `evaluatedAt` 使用同一虚拟时钟的毫秒数。

`a2::demo::ThreatAssessmentBatchResult` 保存 `ranked`、`partial`、`invalid` 三个列表，以及评估时间、算法版本、配置快照和 `configErrors`。非法批配置会拒绝整批评分，包括 `staleAt <= 0` 或 `lowQualityBelow > 100`。

每个 `ThreatAssessmentResult` 保留 `trackId`、输入位置、`status`、贡献、覆盖率和可靠性。单条 `status` 对应 CSV `status`，`warnings` 是独立于 `reliability` 的条目告警字段，记录可靠性与特征可用性。`riskScore` 为可空 `double`，`rank` 为可空 `uint64_t`，仅完整排名条目有值。完整分为 `0～100`，名次从 1 连续递增。`partialScore` 是可空诊断分。

参数用途标记为 `CourseSimulationDisplayUncalibrated`，仅用于课程仿真展示，未经真实数据校准，不可作为真实打击决策依据。字段与批配置错误的详细语义见 [接口契约](algorithm/integration-contract.md)。

## B 的协议层对象

`TrackData` 和 `StatusData` 是 B 的协议对象。C08 的 `toTrackData` 和 `toStatusData` 转换 C 快照，D 的 `RadarDataAdapter` 消费解码结果及帧元数据。字段和报文状态见 [协议映射](protocol/protocol-mapping.md)。

## B–D 帧元数据

航迹和状态信号携带 `radar::network::FrameMeta`，定义于 `src/network/frame_meta.h`。

| 字段 | 类型 | 含义 |
|---|---|---|
| `counter` | `quint32` | 报文计数器原值。计数范围及重置规则待确认。 |
| `sequence` | `quint8` | 报文序号原值，以 256 为周期回绕。 |
| `messageId` | `quint16` | 报文标识原值。 |
| `deviceTimestamp` | `quint64` | 设备时间戳原值，协议精度为 1 毫秒。 |
| `receivedAtMs` | `qint64` | B 收包时记录的单调时间，单位为毫秒。用同一进程的 `monotonicNowMs()` 计算帧龄。 |

界面展示的接收时刻使用本机墙钟，由 D 另行记录。接口及迁移顺序见 [协议映射](protocol/protocol-mapping.md)。

## C 模型与 D 显示对象

- `drone::TargetTrack` / `drone::RadarStatus` 定义于 `src/models/`。C08 发布航迹时从场景补雷达位置及惯导标志。`TargetTrack::receivedAtMs` 是内部元数据。
- `radar::ui::TrackItem` / `StatusItem` 由适配层转换 B 的字段。帧龄采用 `FrameMeta::receivedAtMs`。`receivedWallMs` 是 GUI 记录的墙钟，用于展示接收时刻。
- 方位以正北为零、顺时针。协议允许 360°，C 内部使用 `[0,360)`。协议 distance 是斜距；PPI 绘制、环距、尾迹和拾取依据水平投影。C 按水平距与探测范围比较。
- A2 的合成样本编号、来源枚举和虚拟时间是独立课堂实验契约，不是协议航迹字段的直接映射。

## 本机命令结果

`network::CommandSubmission` 持有本地排队状态、`requestId`、拒绝原因和错误文本。`network::CommandResult` 持有同一 `requestId`、`Standby` 或 `Search`、等待状态、可空 `ackValue`、重发数与说明。线格式以命令 ID 和 8 位序号匹配 ACK。E `CommandRecord::submittedAtMs` 为提交时的本机墙钟毫秒，操作历史随窗口存在。见 [接口审查](final-delivery/02-interface-review.md)。

## 工作台本地派生值

| 字段 | 类型与来源 | 含义 |
| --- | --- | --- |
| 状态帧、航迹帧累计数 | `quint32`；适配器收到并解析的帧 | 单个工作台会话累加，按无符号整数回绕 |
| 每秒帧数 | `double`；计数差除以单调时间差 | 为本机实际收到且解析的帧率 |
| 异常事件 | `quint32`；服务错误、绑定失败或被忽略的空批号 | 本机事件总数，未知协议丢包总数无值 |
| 过期移除 | `quint32`；工作台快照缓存移除 | 轨迹从最后接收起满 13 秒后移除的次数 |
| 复核状态 | 点型、连续丢失数及帧龄 | 3 秒起「停止更新」，此前外推点或连续丢失大于零为「外推／丢失」，其他为「检测点」 |
| 场景偏好 | QSettings 配置项 `scenario/kind`、`targets`、`seed`、`seconds` | 分别为场景枚举字符串、1–100、uint32、5–86400 秒；由子进程报告 READY 后记录 |
| 窗口偏好 | QSettings 字节数组 `window/geometry`、`ppiSplit`、`sidebarSplit` | 窗口几何与分隔条大小，由 Qt 保存 |

## v1.1.0 导入记录和实时 PPI

| 字段 | 单位和语义 |
| --- | --- |
| datasetId / name / 来源选择 | 每次导入标识、文件名、用户文件/公开样本/模拟示例 |
| id / location / category | 轨迹键、可选路段和类别。NGSIM 键为路段/车辆/连续片段 |
| timeMs / time format | Unix 或相对毫秒，源格式由列映射保存 |
| rawFirst / rawSecond / rawElevationDeg | 源列数值，依坐标类型为纬度经度、X/Y 或斜距方位与可空俯仰 |
| horizontal / origin | 平面 X/Y 米；局部参考原点保留源单位，地理参考为经纬度 |
| altitudeM / speedMps / headingDeg / sourceLine | 可选高度 m、速度 m/s、航向度及物理源行号 |
| 导入质量 | 拒收、重复、文件逆序、缺速度或高度、缺俯仰按零计数 |
| Estimate | 单独存放估计 X/Y 和速度，初始化/更新/间隔/时间/创新重置状态 |
| HistoryHeatmap | 离线派生网格。side 表示每边格数，cellM 表示格长（米），count(x,y) 为单格记录数，total 为筛选后记录数，peak 为最大单格记录数。左上角是第 0 列第 0 行，横轴向右、纵坐标正向朝上。 |
| 热力图 PNG 文本字段 | Source 为文件名，TrackId、Category 为空或缺省表示不限，Scope 为 interval（整个区间）或 cumulative（累计到当前），Grid 为每边格数，Caption 含观测或估计、相对秒区间和每格米数。 |
| 实时水平距离 | `distance * cos(elevation)`，俯仰 ±90° 的水平距离为 0；原始斜距、方位、俯仰值保留 |

NGSIM 的 0.3048 精确换算适用于英尺、ft/s 和 ft/s² 的空间单位。界面标示来源为公开车辆历史轨迹（视频提取）。

## 候选课程观测复核字段

| 字段 | 类型与单位 | 来源和有效性 |
| --- | --- | --- |
| SimulatedReviewFrame.tracks | vector of TargetTrack | 工作台进程内场景与生命周期，trackId 保留 uint16 |
| elapsedMs / evaluatedAtMs | int64，ms | 场景时间与虚拟单调时钟，时钟起点 1 |
| expiredIds | uint16 集合语义 | 生命周期进入过期至恢复或移除 |
| ObservationReview.rank / ageMs | 可空整型，ms | 名次仅合法条目有值；年龄要求同域有效时刻 |
| status | 枚举 | 可复核、过期、时间无效、字段无效或重复 |
| lowQuality / missingFrames / extrapolated | bool | 质量小于 50、连续丢失大于零、外推点 |
| reviewItems | 整数 1–4 | 基础核对一项及以上三项标志之和 |
| ReviewGrouping | 配置、组、排除列表、错误枚举 | 与同一帧评估时间关联，空组保留 |
| RadarView.highlightedTracks | Qt 集合，uint16 | 本页选中复核组的视图高亮，不写回数据 |
