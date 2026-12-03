# 仿真模型说明

本文说明 C 角色实现的雷达仿真：坐标系、运动模型、场景生成、目标生命周期、
雷达状态机，以及哪些字段是仿真填充值。协议原文未规定的内容，一律标注为
「团队假设」或「待确认」，不把假设写成协议事实。

相关代码：

- `src/models/target_track.h`、`src/models/radar_state.h`
- `src/simulation/coordinates.*`
- `src/simulation/target_motion.*`
- `src/simulation/scenario.*`
- `src/simulation/target_lifecycle.*`
- `src/simulation/radar_state_machine.*`
- `src/services/simulation_adapter.*`、`src/services/simulation_publisher.*`

---

## 1. 坐标系与单位

### 1.1 三种坐标

| 坐标 | 用途 | 单位 |
|---|---|---|
| 地理坐标 `GeoPoint` | 目标/雷达的真实位置 | 度、米 |
| ENU `EnuPoint` | 以雷达为原点的东-北-天计算 | 米 |
| 极坐标 `PolarPoint` | 填 0x3001 的距离/方位/俯仰 | 米、度 |

转换链路：

```
GeoPoint -> ECEF -> ENU -> PolarPoint
                        <- PolarPoint <- ENU <- ECEF <- GeoPoint
```

内部经 ECEF（地心直角坐标），不使用平面近似。原因：平面近似在 50 km 处
误差约 200 m，会直接体现在雷达屏上。

### 1.2 角度基准

| 角度 | 基准 | 范围 |
|---|---|---|
| 方位 `azimuth` | 正北，顺时针 | [0, 360) |
| 航向 `heading` | 正北，顺时针 | [0, 360) |
| 俯仰 `elevation` | 相对水平面，向上为正 | [-90, 90] |
| 偏航/俯仰/滚转（雷达姿态） | 同协议 0x3002 | 见协议 |
| 静默区 | 0.01 度为单位的整数 | [0, 36000] |

### 1.3 单位

| 量 | 单位 |
|---|---|
| 经度 / 纬度 | 度 |
| 高度 / 距离 | 米 |
| 速度 | m/s |
| 目标强度 | dB |
| 频点 | GHz |
| 时间 | 秒（仿真时间）、毫秒（`receivedAtMs`） |

---

## 2. 运动模型

### 2.1 参数

`TargetSpec`：

| 字段 | 含义 |
|---|---|
| `start` | t = 0 时的地理位置 |
| `headingDeg` | 初始航向，正北顺时针 |
| `horizontalSpeedMps` | 水平速度，≥ 0 |
| `verticalSpeedMps` | 垂直速度，向上为正 |
| `turnRateDegPerSec` | 转弯率，> 0 右转（顺时针） |

### 2.2 直线

航向 `h` 的单位方向向量为 `(sin h, cos h)`。t 秒后：

```
east  = v · t · sin(h0)
north = v · t · cos(h0)
up    = vz · t
```

验证：正北 0° → `(0, 1)`；正东 90° → `(1, 0)`。

### 2.3 恒定转弯率

航向随时间线性变化：`h(s) = h0 + ω·s`。对速度向量积分：

```
east(t)  = (v/ω) · [cos(h0) − cos(h0+ωt)]
north(t) = (v/ω) · [sin(h0+ωt) − sin(h0)]
```

其中 `v/ω` 就是转弯半径。`ω → 0` 时退化为直线；
实现中 `|ω| < 1e-12 rad/s` 直接走直线分支，避免 `v/ω` 放大浮点误差。

### 2.4 为什么用解析式

实现提供 `positionAt(spec, t)`，每次从初值直接计算。

- 不用 `pos += v·dt`：50 Hz 跑 1 小时是 18 万次累加，误差累积，且结果依赖帧率。
- 解析式与调用次数、帧率无关，可随时复算任意时刻。

### 2.5 速率

协议 `speed` 是目标线速度。实现按三维合成：

```
speed = hypot(horizontalSpeedMps, verticalSpeedMps)
```

### 2.6 边界

| 输入 | 行为 |
|---|---|
| `t ≤ 0` 或 NaN | 返回起点 |
| 非法 spec（NaN、负水平速度、坏坐标） | 返回起点；`isValidSpec=false` |
| `v = 0`、`ω ≠ 0` | 原地转弯，位置不变 |
| 长时间运行 | 3600 s 直飞 36 km，误差 < 0.01 m |

---

## 3. 场景生成

### 3.1 三种场景（团队假设）

| 场景 | 行为 | 用途 |
|---|---|---|
| `StraightLine` | 目标在雷达周围随机方位匀速直线 | 多目标、正常航迹 |
| `Crossing` | 目标两两从相对方位飞向雷达 | 航路交叉、排序变化 |
| `InOutRange` | 起点 1.5R，正对雷达，中点穿过，终点再次出界 | 生命周期：进入→丢失→移除 |

### 3.2 固定种子

- 使用 `std::mt19937` + 手工映射到 `[0,1)`：
  `(engine() - min) / 2^32`
- 不使用 `std::uniform_real_distribution`：其映射方式不是标准规定的，
  不同标准库可能产生不同序列。
- 同一构建、同一平台、同一 seed，生成结果逐字段一致。

### 3.3 参数范围

| 参数 | `StraightLine` | `Crossing` | `InOutRange` |
|---|---|---|---|
| 方位 | 0–360° 随机 | 成对相差 180° | 0–360° 随机 |
| 距离 | 0.05R–0.80R | 0.50R–0.80R | 1.50R |
| 高度 | 50–500 m | 100–400 m | 100–500 m |
| 水平速度 | 10–80 m/s | 20–60 m/s | `3R/duration` |
| 航向 | 随机 | 指向雷达 | 指向雷达 |

默认 `R = 50 km`、`duration = 300 s`、`samplePeriod = 0.02 s`（50 Hz）。
这些是团队假设，可按演示需要调整。

### 3.4 非法配置

目标数 0 或 >1000、时长 ≤0、采样周期 ≤0、探测范围 ≤0、雷达坐标非法
均返回空场景，不抛异常。

---

## 4. 目标生命周期

协议未规定航迹何时丢失、何时移除。下表是团队假设，全部可配置。

### 4.1 事件

| 事件 | 触发条件 |
|---|---|
| `Added` | 目标首次进入探测范围且本帧被检测到 |
| `Updated` | 已有航迹再次被检测到 |
| `Lost` | 超出探测范围或本帧漏检，未达到丢失阈值 |
| `Expired` | 连续丢失次数达到 `lostThreshold` |
| `Removed` | 过期后持续 `removeAfterExpiredFrames` 帧 |

### 4.2 默认阈值

| 参数 | 默认值 | 依据 |
|---|---|---|
| `detectionRangeM` | 50 000 m | 团队假设 |
| `lostThreshold` | 3 帧 | 团队假设 |
| `removeAfterExpiredFrames` | 10 帧 | 团队假设 |
| `initialQuality` | 100 | 团队假设 |
| `qualityDecayPerLost` | 20 | 团队假设 |
| `qualityRecoverPerHit` | 10 | 团队假设 |
| `missProbability` | 0.0 | 默认不漏检 |

### 4.3 状态变化

| 情况 | `lostCount` | `quality` | `trackPointType` |
|---|---|---|---|
| 检测到 | 归零 | +10，上限 100 | `Detected` |
| 丢失 | +1 | -20，下限 0 | `Extrapolated` |
| 过期但未移除时重新出现 | 归零 | +10 | `Detected` |
| 移除后重新出现 | 0 | 初始 100 | `Detected`，作为新航迹 `Added` |

### 4.4 探测判定

- 用**水平距离**与 `detectionRangeM` 比较，不用三维斜距。
- 目标在正上方时水平距离接近 0，仍算在范围内。
- 漏检由 `missProbability` + 固定种子控制，可复现。

### 4.5 输出

`LifecycleUpdate`：

- `tracks`：当前快照，按 `trackId` 升序，不含已移除目标。
- `events`：本次更新产生的事件，顺序与快照一致。

---

## 5. 雷达状态机

### 5.1 转换表

| 当前 | 命令 | 结果 | 依据 |
|---|---|---|---|
| 初始化 0x11 | 搜索 / 跟踪 / 待机 | 拒绝 `InvalidTransition` | 初始化未完成 |
| 初始化 0x11 | 展开 / 撤收 | 允许 | 上下电后可先展开 |
| 初始化 0x11 | `completeInitialization()` | → 待机 0x13 | 协议：初始化完成后默认待机 |
| 待机 0x13 | 搜索 0x1004 | → 搜索 0x14 | 状态图双向箭头 |
| 搜索 0x14 | 跟踪 0x1005（批号 1–65535） | → 跟踪 0x15 | 跟踪命令定义 |
| 跟踪 0x15 | 取消跟踪 | → 搜索 0x14 | 协议：机扫取消后回搜索 |
| 待机 0x13 | 跟踪（批号有效） | → 跟踪 0x15 | 状态图有箭头，**语义待确认** |
| 任意（非初始化） | 待机 0x1003 | → 待机 0x13 | 状态图 |
| 任意 | 撤收 0x1008 类型 0 | → 待机，`retracted=true` | 协议：待机、归零、关锁 |
| 任意 | 展开 0x1008 类型 1 | 状态不变，`retracted=false` | 协议：解锁 |
| 撤收状态 | 搜索 / 跟踪 | 拒绝 | 必须先展开 |
| 任意 | 自校准 0x1002 | 拒绝 `Unsupported` | iEye100 不支持 |
| 任意 | 模拟 0x1006 | 拒绝 `Ignored` | 协议标注忽略 |

### 5.2 明确不实现

- `0x1001` 初始化、`0x1007` 上下电、`0x1009` 伺服转停：无完整报文结构（P-12）。
- `0x1002` 自校准：iEye100 标记不支持。
- `0x1006` 模拟：协议标注忽略，不是课程仿真开关。

### 5.3 三态结果

| 状态 | 0xF000 结果码 | 含义 |
|---|---|---|
| `Received` | 0 | 仅表示收到 |
| `Success` | 1 | 正常执行 |
| `Failed` | -1 | 执行失败 |

`execute()` 只返回 Success / Failed；Received 由 B 在收到命令时立即回 0。

### 5.4 批号

跟踪命令批号为 uint32，航迹批号为 uint16（P-07）。
实现中 `targetBatch == 0 || > 65535` 直接失败，不截断。

---

## 6. 仿真填充值

以下字段无法从仿真中真实测量，按固定值或默认值填充。
**不是实测数据**，仅用于联调与演示。

| 字段 | 填充值 | 说明 |
|---|---|---|
| `intensity` | 0 dB | 未建模 RCS |
| `faultCode` | 全 0 | 仿真无故障 |
| `frequencyGhz` | 15.80 | 协议默认值 |
| `antennaPower` | 可配，默认 `Off` | 不代表真实辐射 |
| `insValid` | 可配 | 由场景/调用方决定 |
| `simulationEnabled` | 默认 false | 0x1006 不实现 |
| `rawDistance/rawAzimuth/rawElevation` | 等于补偿后值 | 无误差模型 |
| `receivedAtMs` | 调用方时间戳 | 内部元数据，不进入报文 |

---

## 7. 数据到协议字段

`src/services/simulation_adapter.*` 负责转换，不复制打包。

| C 字段 | 协议字段 | 说明 |
|---|---|---|
| `trackId` | 0x3001 航迹批号 | uint16 |
| `longitude/latitude` | 目标经纬度 | double |
| `altitude` | 目标海拔 | float，米 |
| `distance/azimuth/elevation` | 距离/方位/俯仰 | float |
| `speed/heading/intensity` | 速度/航向/强度 | float |
| 四个枚举 | 类型/尺寸/点类型/航迹类型 | uint8 |
| `quality/lostCount` | 质量/丢失次数 | uint8 |
| `RadarStatus.faultCode` | 0x3002 异常代码 | uint8[4] |
| `RadarStatus.workState` | 工作状态 | uint8 |
| 其余状态字段 | 一一对应 | 见 `simulation_adapter.cpp` |

校验：方位 [0,360)、俯仰 [-90,90]、质量 ≤100、经纬度合法。
不合格返回 `nullopt`，不静默裁剪。

---

## 8. 测试与验证

| 模块 | 测试数 | 结果 |
|---|---:|---|
| 坐标换算 C-02 | 44 | 0 failures |
| 运动模型 C-03 | 31 | 0 failures |
| 场景生成 C-04 | 50 | 0 failures |
| 生命周期 C-05 | 38 | 0 failures |
| 状态机 C-06/C-07 | 39 | 0 failures |
| 适配层 C-08 | 70 | 0 failures |
| 本机回环 C-08 | 1 项集成 | 通过 |
| 分组 C-09/C-10/C-11（成员独立分支历史记录） | 33 | 原文记录 0 failures，当前正式工程未注册该测试 |

编译：MSVC 19.44，`/std:c++17 /W4 /utf-8`，无警告。

---

## 9. 假设与待确认

| 项 | 类型 | 当前处理 |
|---|---|---|
| 0x3002 频率 50/10 Hz（P-02） | 待确认 | 采样周期配置化，默认 50 Hz |
| 待机能否直接跟踪 | 待确认 | 允许，标注待确认 |
| 机扫 / 相扫 | 待确认 | 取消跟踪统一回搜索 |
| 生命周期阈值 | 团队假设 | 全部可配 |
| 场景参数范围 | 团队假设 | 可配 |
| 分组约束 | 团队假设 | 见成员 C 的独立历史设计分支 |

---

## 10. 已知限制

- 只支持恒定速度和恒定转弯率，不支持加速度、变转弯率。
- 运动学模型，不含风、机动过载。
- 大 t 时 ENU 直线是局部切平面直线，不是大圆航线；课程场景内差异可忽略。
- 探测模型简化为“范围内即检测”，未建模 RCS/信噪比。
- 雷达坐标为演示坐标（30°N, 120°E, 50 m），不是真实部署位置。
- 未接入真实设备，不执行真实打击。
