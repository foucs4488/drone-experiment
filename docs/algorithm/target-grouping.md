# 目标分组算法说明

本文说明 C 角色实现的模拟目标分组。课程原文只要求“开发目标打击的分组算法”，
**未给出组数、容量、是否允许重复分配、是否按等级分层**。因此本文严格区分：

- **课程原文**：课程说明里明确写出的要求；
- **团队假设**：为实现和演示自行设定的参数，需老师/团队确认；
- **实验观察**：通过测试得到的行为，不代表真实作战结论。

本模块只对仿真数据做虚拟分组，不接真实设备，不执行真实打击。

相关代码：

- `src/decision/target_grouper.h`
- `src/decision/target_grouper.cpp`
- `tests/unit/decision/target_grouper_test.cpp`

---

## 1. 输入与输出

### 1.1 输入 `GroupingTarget`

| 字段 | 类型 | 说明 |
|---|---|---|
| `trackId` | uint16 | 协议航迹批号 |
| `riskScore` | double | [0,100]，来自 A 的评分 |
| `level` | enum | Unknown / Low / Medium / High / VeryHigh |
| `dataComplete` | bool | false 表示数据不足，不参与分组 |

### 1.2 输出 `GroupingResult`

| 字段 | 说明 |
|---|---|
| `groups` | 每组：组号、目标 ID 列表、分数范围、分配依据 |
| `unassigned` | 数据不足、重复批号、非法分数、超出容量的目标 |
| `checks` | 组数、每组容量、总数守恒的检查说明 |
| `algorithmVersion` | 算法版本 |
| `validConfig` | 配置是否合法 |

### 1.3 约束配置 `GroupingConfig`

| 参数 | 默认值 | 来源 |
|---|---|---|
| `maxGroups` | 3 | 团队假设 |
| `maxTargetsPerGroup` | 3 | 团队假设 |
| `allowDuplicateAssignment` | false | 第一版不支持 |
| `groupByLevel` | true | 团队假设 |
| `algorithmVersion` | `C-grouping-v1` | — |

---

## 2. 约束来源

| 约束 | 课程原文 | 团队假设 | 待确认 |
|---|---|---|---|
| 要有分组算法 | ✅ 任务 6 | | |
| 组数上限 | | 3 | ✅ |
| 每组容量 | | 3 | ✅ |
| 一个目标能否进多组 | | 第一版禁止 | ✅ |
| 是否按威胁等级分层 | | 开启 | ✅ |
| 是否结合地理位置 | | 第一版未做 | ✅ |
| 分组结果展示 | ✅ 任务 7（D 负责） | | |

**没有一条默认值是课程原文规定的。** 老师确认后只需改 `GroupingConfig`，
不需要改算法结构。

---

## 3. 算法

### 3.1 步骤

```
1. 校验配置
   maxGroups ≥ 1、maxTargetsPerGroup ≥ 1、allowDuplicateAssignment = false
   非法 → validConfig=false，全部 unassigned

2. 过滤
   dataComplete=false、riskScore 非有限或不在 [0,100]、重复 trackId
   → unassigned

3. 排序
   groupByLevel ? 等级降序 : 跳过
   → riskScore 降序
   → trackId 升序（同分兜底）

4. 贪心填充
   每组最多 maxTargetsPerGroup
   组满开新组；达到 maxGroups 后剩余 → unassigned

5. 记录
   每组 basis：排序规则 + 容量
   checks：组数、每组容量、assigned/unassigned/input 守恒
```

### 3.2 为什么先过滤再排序

数据不完整的目标参与排序会污染名次：一个 `dataComplete=false` 的高分目标
占掉容量，真正可用的目标反而进不了组。过滤放在最前，保证“每组里的目标
都是数据完整的”。

### 3.3 为什么用贪心

- 可解释：每一步只看“当前组还有没有空位、下一个目标分数是多少”。
- 可测试：同分按 `trackId` 兜底，结果稳定。
- 可替换：接口不变的情况下，后续可以换成聚类或整数规划。

贪心不保证全局最优（例如按地理聚集时可能拆分近邻），但课程验收关注
“满足约束、可解释、可复现”，不是最优性。

### 3.4 复杂度

- 过滤：O(n)
- 排序：O(n log n)
- 填充：O(n)
- 总计：O(n log n)，n 为目标数

课程场景 n ≤ 数十，性能不是瓶颈。

---

## 4. 可解释性

每组输出 `basis`，例如：

```
sorted by level desc, risk desc, trackId asc; capacity=3
```

配合 `minRiskScore` / `maxRiskScore`，可以回答：

- 这一组为什么是这几个目标？（等级优先 + 分数降序）
- 为什么某个目标没进组？（超出组数/容量、数据不足、重复批号）
- 同分为什么这个在前？（`trackId` 升序）

`checks` 同时给出约束核验：

```
groups=2 <= maxGroups=3
group 1 size=3 <= capacity=3
group 2 size=1 <= capacity=3
assigned=7, unassigned=2, input=9
```

---

## 5. 测试与结果

测试文件：`tests/unit/decision/target_grouper_test.cpp`
编译：MSVC 19.44 `/std:c++17 /W4 /utf-8`，无警告。

结果：**33 checks, 0 failures**。

| 用例 | 验证点 |
|---|---|
| 空集 | 无组、无未分配、checks 非空 |
| 单目标 | 1 组 1 个 |
| 恰好容量 | 1 组 3 个 |
| 容量溢出 | 自动开新组 |
| 组数上限 | 超出部分进 unassigned |
| 同分 | 按 trackId 升序 |
| 数据不完整 | 进 unassigned |
| 重复批号 | 后一条进 unassigned |
| 非法分数 | 负数 / >100 / NaN 全部进 unassigned |
| 非法配置 | validConfig=false，全部 unassigned |
| 等级优先 | VeryHigh 低分排在 Low 高分之前 |
| 关闭分层 | 纯按分数排序 |
| 确定性 | 同输入两次结果一致 |
| 总数守恒 | assigned + unassigned = input |

### 实验观察

- 关闭 `groupByLevel` 后，低等级但高分的目标会排到高等级低分目标之前。
  这不是“错误”，而是两种策略的差异，需老师确认哪种符合课程要求。
- 当目标数超过 `maxGroups × maxTargetsPerGroup` 时，未分配数量随超出线性增长。
- 贪心在“同分且容量边界”时依赖 `trackId` 排序，结果稳定但不代表优劣。

---

## 6. 与 A 的接口

A 的离线结果在 `src/decision/monitoring_demo.h`（`a2::demo`）：

| A 字段 | C 的 `GroupingTarget` | 转换注意 |
|---|---|---|
| `ThreatAssessmentResult.trackId` | `trackId` | A 是 uint32，协议是 uint16；越界必须拒绝（P-07） |
| `riskScore` | `riskScore` | 只有 `status == Scored` 才有值 |
| `threatLevel` | `level` | 枚举名不同，需显式映射 |
| `status == PartialFeatures` | `dataComplete=false` | 不参与分组 |
| `ranked` 列表 | 输入顺序 | C 会重新排序，不依赖 A 的顺序 |

**转换由上层（D/E 或集成层）完成**，C 的分组模块不直接 include A 的头文件，
避免 `a2::demo` 与 `drone` 命名空间耦合。

---

## 7. 局限与改进

| 局限 | 影响 | 可能的改进 |
|---|---|---|
| 贪心非全局最优 | 可能拆分地理近邻 | 聚类 / 整数规划 |
| 未结合地理位置 | 组内目标可能相距很远 | 加入距离约束 |
| 不支持重复分配 | 一个目标只能进一组 | 老师确认后实现 |
| 默认参数是假设 | 验收需确认 | 全部配置化，已做到 |
| 未接 A 的正式接口 | 需上层适配 | 等 A 的 `TargetTrack` 适配完成 |
| 未接真实设备 | 仅课程演示 | 明确边界，不扩展 |

---

## 8. 结论

- 算法满足课程任务 6 的“有分组算法、可解释、可测试”。
- 所有约束可配，需求变更时只改 `GroupingConfig`。
- 边界情况（空集、单目标、容量、同分、缺失、异常）均有测试。
- 结论仅适用于仿真数据，不作为真实打击依据。
