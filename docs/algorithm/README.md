# 算法文档

A编写threat-assessment.md：特征、评分、阈值、实验、基线、局限。C编写target-grouping.md：分组输入、约束、算法、测试。区分课程原文、团队假设和实验观察。

## A2 离线教学演示 2.0

本模块仅用于课程仿真展示，未经真实数据校准，不可作为真实打击决策依据。

| 入口 | 内容 |
|---|---|
| [A 工程验收](verification.md) · [环境诊断](../environment/README.md) | 独立一键验收、复产完整性、实测图表与适用范围 |
| [算法说明](threat-assessment.md) | 特征归一化、完整排名、部分诊断分、可靠性与算法限制 |
| [接口契约](integration-contract.md) · [数据字典](../data-dictionary.md) | 离线输入输出、CSV 字段、时钟语义与跨模块待确认项 |
| [实验与复现](experiments.md) | MSVC x64 构建、CTest 验收、两轮基线及参数敏感性结果 |
| [算法实现](../../src/decision/monitoring_demo.cpp) · [接口声明](../../src/decision/monitoring_demo.h) | 独立 C++17 评估入口和批量结果类型 |
| [单元测试](../../tests/unit/decision/test_monitoring_demo.cpp) · [独立构建](../../tools/threat_assessment_check/CMakeLists.txt) | 回归断言、CTest 注册及实验目标 |
| [第一轮 CSV](results/) · [第二轮 CSV](results/round-2/) · [两轮逐行对照](results/round-2/comparison.csv) | 原始结果与名次变动 |

## v1.1.0 离线历史轨迹质量

[NGSIM 位置噪声、alpha-beta 与回放性能实验](trajectory-v1.1/README.md) 使用独立历史导入数据，估计不写回观测。既有 A2 评分、标记和实验数据仍适用原有课程仿真验证口径。
