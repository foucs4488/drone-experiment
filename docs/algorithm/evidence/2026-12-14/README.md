# 本机合成观测评估与性能实测

2026-12-14，Windows NT build 26300、Intel Core i5-14500HX、MSVC 19.41.34123.0、Qt 6.12.0，CMake Release。真实输入限于另一条历史页轨迹回放试验。下列录像风险与编组结果全部来自合成数据。

![默认排名与分组指标，以及优化前后的 K-Medoids P95](comparison.png)

## 排名与编组质量

质量实验使用 42、43、44 三个种子，每个固定基线 100 条输入。三种方法的平均 NDCG@10 为规则 0.8412、WSM 0.8878、TOPSIS 0.8859。权重、噪声、特征消融与原始逐条结果见 CSV。真值为随后 32 次合成写入实际失败数，来自独立随机流。[排名指标](current/ranking-summary.csv) · [评分明细](current/ranking-scores.csv) · [独立真值](current/scenario-truth.csv)

贪心、K-Means、K-Medoids 默认平均轮廓值分别为 -0.0805、0.2913、0.2834。贪心的默认成员数 CV 为 0，另外两种为 0.1560、0.1625。观察到相似度和负载均衡之间的差异。在这些固定实验中 K-Means 的平均轮廓值略高。69 组测试均满足容量、唯一性及分配完整性。[分组指标](current/grouping-summary.csv) · [逐组成员](current/grouping-members.csv)

## 性能

固定输入规模 32、100、500、1000、5000 和 10000，三种评估评分一起测量，各种聚类分开测量。修改将同组特征连续存放，仍逐对计算精确距离。前后输入 SHA-256、排名 CSV、分组成员和迭代次数一致，浮点指标比较容差为 2e-12。24 个算法与规模组合各运行 5 次。P95 按最近名次取值。

| 10,000 条 | 平均 ms，前 → 后 | P95 ms，前 → 后 |
| --- | ---: | ---: |
| 三种评分 | 10.85 → 11.86 | 11.26 → 12.38 |
| 贪心 | 543.23 → 446.32 | 591.62 → 875.59 |
| K-Means | 665.59 → 458.41 | 691.83 → 750.77 |
| K-Medoids | 734.23 → 454.04 | 804.38 → 497.03 |

本实验的进程累计峰值 RSS 为约 22.84 MiB（修改前）和 22.06 MiB（修改后）。单机顺序重复存在系统调度波动，小规模和部分 P95 未改善。原始逐次时序以 CSV 为准。[优化前](performance-runs-before.csv) · [优化后](current/performance-runs.csv) · [优化后汇总](current/performance-summary.csv)

Windows 原生历史导入实测 10,000/50,000/100,000 行的首帧分别为 233/377/528 ms，取消完成 14/30/30 ms。回放约 27.4/30.5/29.5 FPS，20 ms 心跳最大实测间隔 98/35/88 ms。既有索引与扫描对 301 个查询的观测数完全一致。当前观测评估 UI 的合成场景上限为 32 条，性能工具独立测量算法大批次。[导入性能原始记录](history-performance.csv)

```powershell
.\build\release\recording_experiment.exe build/recording-reproduction all 5
python scripts/plot_recording_experiment.py build/recording-before build/recording-reproduction build/recording-chart.png
```
