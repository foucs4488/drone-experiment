# 项目数据字典 V0.1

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
RadarCommand为内部命令对象，含命令类型、参数、请求序号和发起时间；E创建、B映射协议、C执行仿真行为。CommandAck含关联命令ID、报文序号、结果和接收时间。0xF000结果：0仅表示收到；1正常执行；-1失败。不能把“收到”显示为“执行成功”。

## 算法结果
ThreatAssessmentResult（A）：目标ID、评分、等级、排序、特征解释、算法版本、评估时间。
GroupingResult（C）：分组ID、目标ID列表、约束检查、分配依据、算法版本、生成时间。

## B 的协议层对象（暂定）

`TrackData` 和 `StatusData` 是协议编解码使用的暂定对象，与 C/D/E 的公共业务接口和时间戳语义尚需各负责人确认。字段及报文实现状态见 `docs/protocol/protocol-mapping.md`；不得将无校验联调视为完整协议兼容。
