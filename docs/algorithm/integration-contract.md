# A2 课程仿真批量接口与展示契约

## 当前课程模拟接口

航迹校验与决策页使用独立的 EvaluationDataset。内置场景与严格 CSV、TSV 共用同一条评分、分组、交互和导出链路。A2 离线实验、航迹质量复核及合成录像设备指标继续使用各自的既有输入。[严格航迹表](../data/track-observation-csv.md)

重新打开 course-simulation-v2 时，以当前数据集和文件中的帧、参数重新计算。文件源额外核对原始字节指纹和格式。核对目标集合、源行、排序和分数后，允许保留合法的人工分组，逐组检查范围、重复和容量。拒绝不匹配输入及缺少指纹的旧表格方案，取消或拒绝时当前结果不变。成功后以待确认草案开始一次新操作，确认只影响本机结果。

课堂录像中断与容量复核是独立接口。Qt 页使用 `RecordingRiskInput` 和 `RecordingGroupingConfig`，独立真值传给排序评价。新字段和指标见 [观测评估契约](recording-assessment.md)。下列 A2 契约保留其历史版本语义。

## 候选工作台现行接口

新增 course::ReviewScenario 在 UI 进程内生成真实 TargetTrack 类型的合成快照。reviewObservations 读取原始字段做数据质量核对，groupReviewWork 分配复核工作量。仿真模式、UDP 实时遥测和 CSV 回放各有独立 PPI 及状态。场景的虚拟单调时钟与 Qt 视图的实时帧龄分开。

### C-05 模拟评分

当前只读当前精确毫秒快照，历史数据仅用于估计同一批号的趋势。向前取不超过 window_ms 的样本，默认 5000 ms，允许 1 至 600000 ms。默认取最近一次。回归模式把距当前的秒数作为自变量，斜距作因变量，包含当前点，最小二乘斜率即接近速度。没有窗内前值时样本数为 1。单帧重算选项默认关闭，开启时去除趋势项并将另外两项权重按比例归一化，拒绝两项同时为零。分档下限可在 1 到 100 内配置，要求严格递增。

每次计算三列。加权法见下文。规则法计算归一化指标大于或等于 0.5 的比例再乘 100，单帧重算时按两项，其他情况按三项。TOPSIS 使用固定端点，设加权后的归一化向量为 u，权重向量为 w，则分数为 100 × ‖u‖ / (‖u‖ + ‖w − u‖)，采用欧氏距离。最终按所选列排序。原始质量、连续丢失和点类型不进入模型。[同输入对照](course-comparison.md)

`course::evaluate` 读取唯一的当前快照。对斜距 d、速率 v、前一次同批号斜距 d0 和正时间差 t（秒），令 c = (d0 − d) / t。特征依次为 clamp(1 − d/D)、clamp(v/V)、clamp(c/C)，clamp 将数值限制在 0 到 1 之间。三项各乘以权重和 100 后相加。D、V、C 默认 1500 m、30 m/s、20 m/s，均须为有限正数。权重默认 0.45、0.20、0.35，非负、总和为 1。未取得前值时接近速度留空，趋势贡献 0，保留原权重。因此第一帧的默认最高分为 65，跨帧分数不宜直接比较。

总分降序，同分按无符号批号升序。沿用 A2 课堂展示的 30、55、75 三个分界，达到阈值进入更高一档。斜距差不依赖航向假设。质量、丢失等源字段只供核对。当前时刻不出现的批号不参评。相同批号复用或时间间隔过长会降低趋势的解释价值。没有独立标注，分数不代表真实概率。

### C-06 模拟目标编组

默认轮转，可指定组数覆盖自动值。两种算法均拒绝组数大于目标数或总容量不足的配置。末尾预留组不计入自动容量。确认会重新核对数据集标识、帧序号、排序、时间、行索引、批号覆盖和容量。

可选容量约束 K-Medoids，最多 2000 个目标。水平投影与本页雷达图一致，按斜距乘俯仰余弦得到水平距离，缺俯仰使用 0° 的二维近似。东向为水平距离乘方位正弦，北向为水平距离乘方位余弦。经纬度仅保留供核对。以最大水平距离与 1 m 的较大者为 R。代价为 w × 平面距离 / (2R) + (1 − w) × 得分绝对差 / 100，默认 w = 0.8。

从第一名出发，依次选离最近中心最远的未选目标。每个中心先占一个名额，按次优与最优代价的差值从大到小把其余成员放入尚未满的最近组。并列按排名或组序。每组选择组内代价和最小的实际成员作新中心，稳定或达到 20 轮后停止。手工调整只改组号。详情里展示的几何中心为组内位置均值，与算法所选的中心成员概念不同。方法可复现，不保证全局最优。

n 个目标，每组最多 k 个，先创建 g = ceil(n/k) 个组，第 r 名分配到 1 + (r − 1) mod g。每组最多 ceil(n/g) 个，因 g ≥ n/k，不会超过 k。另留 g+1 号空组供手动调整。此方法均衡人数并分散靠前名次，没有地理聚类或最优性保证。换组先检查目标存在、组号和剩余容量，确认和导出时再逐项验证快照覆盖、批号、唯一性和容量。

### C-07 交互

[五列验收文件](../../data/samples/course-check.csv)采用两帧三条观测。默认首帧模拟分 27.50、14.33，第二帧批号 1001 的斜距从 850 m 变成 844 m，间隔 0.5 s，贡献 19.68、8、21，合计 48.68。course_file_workflow 直接读取仓库文件，核对导出源行和撤销前的分组。结果不可覆盖本页导入的源文件。

`PlanPanel` 管理当前草案、最近 500 次移动和最近 1000 条操作。确认后锁定调整和重新评估，撤销先解锁再回退移动。撤销移动可重做，新的移动清空重做栈。JSON 保存配置和导出前的事件，CSV 保存各算法得分、方法、时钟与源行号。写入使用 QSaveFile。换源、换帧或改变参数清空方案并取消旧工作，完成回调仅处理当前任务。该链路不调用网络服务、设备命令或真实武器接口。手工核对见 [PLAN-01 至 06](../testing/manual-test-cases.md)。

## 历史算法接口

以下为 A2 离线实验契约，包括它的历史集成状态。新复核功能见 [分组接口](target-grouping.md) 和 [验收矩阵](../course-completion/task-coverage-matrix.md)。

A 模块已实现离线 `a2::demo::ThreatAssessmentBatchResult` 和 `ThreatAssessmentResult`。本契约适用于自带样本和独立课程仿真展示。项目中的正式 `TargetTrack`、`RadarStatus` 及 B/C/D 联调为 **`NOT DONE`**。架构中的模拟打击分组衔接未交付。[项目架构](../architecture.md)

本模块仅用于课程仿真展示，未经真实数据校准，不可作为真实打击决策依据。

## A 的课程样本适配入口

`assess(const std::vector<Sample>&, const Config&, Tick)` 是 A 所有的离线快照接口。C 的独立课程场景可以对照实际运行的合成样本，沿用同一场景的合成 ID、合成距离、合成速度、质量、连续缺测次数、点来源、生成模式及虚拟接收时刻。`Sample` 的字段语义见下表，C 仍持有其正式 `TargetTrack` 的定义权。A 每次接收一批完整快照，按显式评估时刻计算结果。

| 独立课程场景提供的值 | A 输入字段 | 类型与检查 |
|---|---|---|
| 当前场景内的样本编号 | `Sample.id` | `uint32_t`，在一次快照中应唯一 |
| 合成距离、运动幅度 | `distance`、`speed` | 可空 `double`，合成单位。两项都是完整排名的必需特征，值须有限且非负 |
| 合成质量、连续缺测次数 | `quality`、`lostCount` | 可空 `uint8_t`，质量 `0～100`、连续缺测次数 |
| 合成点来源与样本模式 | `pointKind`、`sourceMode` | 可空 `uint8_t`。点来源 `0` 观察、`1` 估计。样本模式 `0` 生成、`1` 回放，枚举仅用于课程样本 |
| 场景虚拟接收时刻与评估时刻 | `receivedAt`、评估时刻 `Tick` | 可空接收时刻与显式评估时刻，均为 `std::chrono::milliseconds`，从同一场景的虚拟原点计数 |

## 批量输出与消费

| 字段 | 含义 |
|---|---|
| `ranked` | 仅含完整且已评分的样本，顺序为名次，`rank` 从 1 连续递增 |
| `partial` | `PartialFeatures` 样本，按输入顺序保留，完整分和名次留空 |
| `invalid` | `DuplicateId`、`InvalidConfig` 或完整覆盖但无有效正权重的 `NoUsableFeatures`，按输入顺序保留 |
| `algorithmVersion`、`evaluatedAt` | 算法版本与虚拟评估时刻，批量和单条均携带 |
| `configuration`、`configErrors` | 本次配置快照与批量错误列表。参数用途为 `CourseSimulationDisplayUncalibrated` |

非法权重、非法等级阈值、`staleAt <= 0` 或 `lowQualityBelow > 100` 会拒绝整批评分。`ranked` 和 `partial` 均为空，全部输入进入 `invalid`。同一批次内重复 ID 的条目优先标为 `DuplicateId`，其余标为 `InvalidConfig`。批量错误仍保存在 `configErrors`。

| 单条字段 | CSV 或显示含义 |
|---|---|
| `trackId`、`inputIndex` | `sample_id`、`input_index`。合成编号与从 0 开始的输入位置 |
| `status` | CSV `status`。取值为 `Scored`、`PartialFeatures`、`NoUsableFeatures`、`DuplicateId` 或 `InvalidConfig`。CSV `result_list` 对应所属列表 |
| `riskScore`、`threatLevel`、`rank` | `risk_score`、`level`、`rank`。完整分为 `std::optional<double>`，有值时为 `0～100`。名次为 `std::optional<uint64_t>`。两者仅在 `ranked` 中有值，未排名条目等级为 `Unclassified` |
| `partialScore`、`coverage` | `partial_score` 和 `available_features`、`required_features`、`feature_coverage`。诊断分可空，覆盖率为可用项数除以 2。重复 ID 或非法配置使覆盖率留空 |
| `distance`、`speed` | 原值、可用状态、归一化值、配置权重、实际权重和贡献。`MissingValue`、`InvalidValue`、`MissingReference`、`InvalidReference` 指出确切原因 |
| `reliability` | 对应 `quality`、`lost_count`、`point_kind`、`source_mode`、`age_ms` |
| `warnings` | 独立条目告警字段，记录可靠性与特征可用性。CSV `warnings` 使用 `\|` 分隔多条告警 |
| `algorithmVersion`、`evaluatedAt` | 对应 `version`、`evaluated_at_ms` |

D 的离线展示从 `ranked` 读取完整列表，直接使用 `rank`。对 `partial` 显示可用项数、原因和可选诊断分，对 `invalid` 与 `configErrors` 展示错误。空值展示为空或「不可用」。展示文案应注明「仅用于课程仿真展示，未经真实数据校准」。C 可在独立实验时读取同一合成场景的 `ranked`，按现有顺序核对 `trackId` 和 `rank`。CSV 对应 `result_list=ranked`、`sample_id` 和 `rank`，使用 `scenario` 和 `run` 确定同一批。合成 ID 无协议航迹批号关联。[C++ 声明](../../src/decision/monitoring_demo.h) · [CSV 样例](results/round-2/scores.csv)

## 生命周期和时钟

- 年龄等于或超过 `staleAt` 时产生 `Stale` 告警。接收时间缺失时年龄留空并告警。接收时间为负、晚于评估时间，或评估时刻为负时，年龄留空并产生 `InvalidTime`。合法配置下，以上时间告警不改变评分与排名。
- 一个批次出现重复 ID 时，所有该 ID 的条目进入 `invalid`。批次级配置错误仍在 `configErrors` 保留。单批输入顺序可任意排列，A 不维护跨批次状态。
- 连续丢失、估计点和低质量只影响可靠性告警。字段确实缺失时用空值表示，距离或速度缺失会使覆盖不足。
- 探测先后次序、跨批次乱序、重复更新、重新出现与移除由 B/C 的数据层确认。接收时间只表示本机收到数据的时刻，不能单独推断源端先后。正式数据层拟使用同一进程的 `std::chrono::steady_clock::time_point` 表示 `receivedAt` 与评估时刻，状态为 **`PROVISIONAL / NEEDS CONFIRMATION`**。UTC 和报文时间戳保留各自语义。

## B/C 外部事项和协议边界

在 B 的一般遥测展示中，建议航迹质量以协议的 `0～100` 保留，连续丢失次数保留明确的次数，航迹点与航迹类型保留各自枚举。非法枚举和缺失值都需要可识别状态，避免与真实的零值或未知分类混淆。`receivedAt` 是数据层在同一时钟域标注的内部信息。以上为 **`PROVISIONAL / NEEDS CONFIRMATION`** 的展示语义，最终字段类型及有效性编码由 B/C 协商。

| 事项 | 文档依据与当前处理 |
|---|---|
| B 的内部遥测数据与 C 的 `TargetTrack` | 数据字典列出航迹批号、距离、速度、质量、点类型、航迹类型、丢失次数和本机接收时间。B 维护这些字段的原始语义与有效性并由 C 确认正式类型。课程样本当前使用独立的合成字段，外部 `TargetTrack` 适配未验证 |
| 字段有效性与来源 | `distance` 表示雷达到目标的直线距离，`speed` 表示线速度。协议台账 P-07 记录航迹批号与跟踪命令位宽不同。探测范围的协议值域包含 0。A 的离线参考值来自 `Config`，团队仍需确认正式有效值表示及其来源 |
| 航向基准 | 表 23 将方位写为正北顺时针，航向写为雷达 0 位或正北。第 4.1.3 节的真北表述属于另一报文。径向接近速度标为 `DisabledUnconfirmedHeadingReference`，等待 B/C 或老师确认 |
| 类型与尺寸 | 分类字段及其枚举不提供分值依据。两项均为 `DisabledUnconfiguredCategoryPrior`，等待协议及团队确认。A2 仅记录关闭状态 |
| B/C/D 联调 | 正式类型、时钟、缺失值、乱序和生命周期仍需 B/C 确认。D 的实际界面展示尚未验收 |

协议依据见 [V1.00.07 文本提取](../source/ieye-radar-command-center-protocol-v1.00.07.md)、[数据字典](../data-dictionary.md)和[协议待确认台账](../protocol-issues.md)。仓库内未发现原始 DOCX，嵌入的流程图与状态图未核验。
