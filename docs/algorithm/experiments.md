# A2 离线实验与验收记录

本模块仅用于课程仿真展示，未经真实数据校准，不可作为真实打击决策依据。

## 2026-12-01 工程复验

Windows PowerShell 5.1 的 A2 模式重新编译独立 C++17 入口并运行 CTest。它执行两次现有实验，复用历史跨轮对照脚本，分别对照第二轮存档并检查两份复产之间的一致性。

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_a.ps1 -Module A2
```

每次验收在 `build/a-verification/runs/<本次运行>/` 写入两份新的复产目录，记录五份历史 CSV 的 Git blob、原始 SHA-256、长度和记录数。UTF-8、逻辑记录、列数、表头和必填字段校验通过后才列为复产文件。比较允许单独识别 CSV 记录分隔符的 CRLF 与 LF 差异。运行清单区分逐字节一致、仅换行差异和内容差异，后一类使验收返回非零。[复现方法及状态定义](verification.md)

本机 `All` 留档的三个 A2 测试轮次均为 18/18。每次复产的明细、汇总、对照各为 219、31、219 条数据记录。与历史第二轮的六组比较和复产之间的三组比较均逐字节一致。可空字段按文件统计并保留原值。[实测报告](evidence/2026-12-01/summary.md) · [清单](evidence/2026-12-01/manifest.json) · [统计图](evidence/2026-12-01/statistics.svg)

## 第二轮实测

本轮确认默认 `1:1` 权重、`30 / 55 / 75` 暂定等级，并新增完整排名资格。两项都能归一化时才有覆盖 `2/2`，配置有效且 ID 唯一时，两项中有任意一项不可用就进入 `partial`。缺测条目保留覆盖率、原因和可选诊断分。历史数据保留在原路径，第二轮另存于 `results/round-2/`。

从 VS 2022 x64 开发者命令提示符进入仓库根目录。原第二轮实测使用 MSVC 19.41.34123 x64、CMake 4.4.5、Ninja 1.13.2，构建三个目标，`/W4` 无编译警告。原有 CTest **15/15 通过**，耗时 **1.64 秒**。

最终整理在同一版本的工具链上干净构建三个目标，`/W4` 无编译警告。`ctest -N` 发现全部 18 项，CTest **18/18 通过**，耗时 **3.36 秒**。

以下命令可用于最终整理版本的复验。每次复验将 `A2_BUILD` 指向新的目录，实验和对比输出保存在该目录下。

```bat
conda activate drone-experiment
set "A2_BUILD=build\threat-assessment-msvc-x64-r2-verify"
cmake -S tools/threat_assessment_check -B "%A2_BUILD%" -G Ninja -DCMAKE_CXX_COMPILER=cl.exe
cmake --build "%A2_BUILD%" --parallel
ctest --test-dir "%A2_BUILD%" -N
ctest --test-dir "%A2_BUILD%" --output-on-failure
"%A2_BUILD%\a2_experiments.exe" "%A2_BUILD%\run-1"
"%A2_BUILD%\a2_experiments.exe" "%A2_BUILD%\run-2"
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File tools\threat_assessment_check\compare_rounds.ps1 -RoundOneScores docs\algorithm\results\scores.csv -RoundTwoScores "%A2_BUILD%\run-1\scores.csv" -OutputCsv "%A2_BUILD%\run-1\comparison.csv"
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File tools\threat_assessment_check\compare_rounds.ps1 -RoundOneScores docs\algorithm\results\scores.csv -RoundTwoScores "%A2_BUILD%\run-2\scores.csv" -OutputCsv "%A2_BUILD%\run-2\comparison.csv"
```

复用第一轮的常量样本和 31 组配置，保留同一虚拟评估时刻。用 `scenario`、`run`、`sample_id`、`input_index` 对齐逐行结果并核对原始值、权重和可靠性字段。两次执行生成的三个文件字节一致。另行复算了 31 组排名覆盖、Top-k、Spearman、最大位次差和完整及部分分数的贡献。向已有结果目录重复运行时，程序拒绝覆盖，经哈希确认现有文件未改变。

| 文件 | 数据行 | SHA-256 |
|---|---:|---|
| [第二轮逐样本](results/round-2/scores.csv) | 219 | `69301e53e097b43e2e5d71af623c4e30d0515e4fb80ef3106247374abbf3892f` |
| [第二轮参数与汇总](results/round-2/summary.csv) | 31 | `17a3f2376af872123d9eed71769f85b9c7d0df634a903fb9aa9934933d0a853a` |
| [逐行两轮对比](results/round-2/comparison.csv) | 219 | `a9e31a981ee9030d8f8f03cfb36f255bdc3682e62823b6689a185dfd95ea84d2` |

### 排名与覆盖变化

| 观察项 | 第一轮 | 第二轮 |
|---|---|---|
| 共 219 行的名次变化 | 176 行有名次 | 138 行保留名次、38 行移出排名、43 行两轮均无名次 |
| `missing_invalid` 等权 | 5 行有名次，`301` 为第 3 | `301` 为唯一完整样本，仍为 62.5 分，排名第 1。6 行归入部分列表，含 4 个诊断分。两个 `308` 归入无效列表 |
| `ablation` 缺速度的 `401` | 90 分，第 1 | `PartialFeatures`，诊断分 90，覆盖 `1/2`，完整分和名次留空 |
| `ablation` 距离与速度均缺 | 3 行无可用特征 | 3 行均为 `PartialFeatures`，覆盖 `0/2`，无诊断分，附 `NoUsableFeatures` |

逐行对比确认，138 个保留名次的样本在各自配置的分数和相对顺序均一致。样本 `301` 在缺失异常场景的 7 组双特征配置里从第 3 前移到第 1，因为两条原本排在前面的部分记录退出。第二轮共有 63 行 `partial`，其中 38 行保留诊断分，另有 18 行 `invalid`。部分结果可用于定位缺测原因。完整排名的覆盖率在缺失集下降，混合批次中多个完整样本的连续名次由 `a2.mixed_batch` 验证。

### 参数敏感性

- `distance_speed` 的距离单项、速度单项和等权首位分别仍为 `106`、`107`、`103`。与等权相比，`4:1`、`2:1`、`1:2` 的 Top-3 重合为 `2/3`，`1:4` 降至 `1/3`，对应 Spearman 为 `0.833`、`0.833`、`0.619`、`0.357`。首位一致无法反映其他样本的位次变化。
- 同一场景的阈值 `20/40/60`、`30/55/75`、`45/70/90` 分别给出 `1/0/5/2`、`1/5/1/1`、`1/6/1/0` 的低、中、高、很高计数。三个基线场景的阈值扫描均维持等权分数和名次。
- `missing_invalid` 的三种基线均只有 1 条具备完整排名资格，Top-1 重合为 `1/1`，Spearman 留空。其单项基线分别有 2 条部分诊断分，等权有 4 条。`ablation` 屏蔽一个字段后，所有 3 条均进入独立列表，仍有诊断分，排名指标留空。阈值和权重仅用于课程仿真展示，结果未做真实数据校准。
- 可靠性场景的六条等权仍为 62.5 分，告警和年龄可单独查看。径向接近速度、类型和尺寸均保持禁用，未运行其启用实验。

## 验收点与 CTest 用例

用例名与 `ctest -N` 一致。[单测源码](../../tests/unit/decision/test_monitoring_demo.cpp)

| 验收点 | 用例与证据 |
|---|---|
| 评分、原值与特征贡献 | `a2.scoring` 验证完整覆盖、贡献分和等级阈值边界 |
| 距离和速度的单调性及边界 | `a2.distances`、`a2.speeds` 验证零点、参考值、超参考值和排序前的分量变化 |
| 完整排名、同分和输入顺序 | `a2.sorting` 验证精确同分按 ID、相近分值保留顺序。`a2.large` 验证 50,000 条样本重复运行与输入反转 |
| 部分结果隔离 | `a2.partial_features`、`a2.mixed_batch` 验证缺任一项或全部缺失、覆盖率、状态和诊断权重。部分分即使高于完整分也无名次，完整名次连续 |
| 非法特征与参考值 | `a2.invalid_values`、`a2.references` 覆盖负值、NaN、正负无穷、缺参考值和非法参考值 |
| 配置与评分拒绝 | `a2.config` 覆盖非法权重和阈值、全零权重及配置错误。`a2.invalid_batch` 验证非法告警配置拒绝整批评分，重复 ID 的单条状态优先，批量错误继续保留 |
| 数据可靠性与相对名次 | `a2.reliability` 检查质量、丢失、点来源和非法元数据。`a2.reliability_batch` 改变同批样本的质量、丢失、点类型和接收时刻，验证完整分、等级、名次及同分先后保持一致 |
| 时间告警 | `a2.time` 覆盖新鲜、达到过期阈值、未来或负接收时间及极值。`a2.negative_evaluation_time` 验证负评估时刻告警、年龄留空且评分与排名保留 |
| 重复 ID 和空批次 | `a2.duplicate` 验证同 ID 的所有行均进入 `invalid` 并保留输入位置，`a2.empty` 验证空批次 |
| 可选特征关闭 | `a2.closing_disabled` 检查关闭状态常量，CSV 记录状态。航向启用公式与角度跨界、正式类别和尺寸适配仍未实现 |

A2 整体 **`NOT DONE`**。正式 `TargetTrack` 适配、B/C/D 联调、模拟打击分组接口及协议字段与生命周期确认见 [接口契约](integration-contract.md)。仓库级 PR 审查、`develop` 集成及 E 的验收记录仍待团队流程。

## 第一轮历史记录

以下命令和结果对应旧版源码的实测记录。[第一轮逐样本](results/scores.csv)与[第一轮汇总](results/summary.csv)保留原哈希。

### 目标与方法

比较同一批内置合成样本在距离单项 `(1,0)`、速度单项 `(0,1)` 和等权 `(1,1)` 下的排序。以等权为参照，分别扫描距离和速度权重，变更展示阈值，并在固定样本上屏蔽特征。样本由常量构造，无随机数生成，因此固定种子不适用。每批评估时刻固定为虚拟时间 `10000 ms`。[实验入口](../../tools/threat_assessment_check/main.cpp)

| 场景 | 行数 | 构造目的 |
|---|---:|---|
| `distance_speed` | 8 | 近远、快慢交叉组合，含同距离、同速度、零点、参考值及超参考值 |
| `reliability` | 6 | 合成运动特征相同，分别改变质量、丢失次数、点类型、年龄和样本模式 |
| `missing_invalid` | 9 | 缺值、负数、NaN、正无穷、无效可靠性数据和重复 ID |
| `ablation` | 3 | 同一批样本分别保留全量特征、去掉距离、去掉速度及去掉两项 |

- Top-k 重合率是两次评分前 `k` 名的 ID 交集大小除以 `k`，其中 `k = min(3, 两次各自有名次的条目数)`。`k = 0` 时留空。
- Spearman 仅使用双方均有名次的样本，将这些样本按各自的原顺序重新连续编号后计算。共同样本小于 2 时留空。同分样本先用固定 ID 规则落实顺序，因此该系数衡量展示顺序的一致性。
- 最大位次变化使用共同样本在两次结果中的原始名次差，保留无分数导致其他样本前移的影响。无共同样本时留空。
- 稳定性指标和等级计数只描述规则在给定数据上的变化，没有真实标签可用于评估识别精度。

### 当时的运行命令与实测环境

从 **VS 2022 x64 开发者命令提示符**进入仓库根目录后运行。实测使用 Visual Studio Developer Prompt 17.11.5、MSVC 19.41.34123 x64、CMake 4.4.5、Ninja 1.13.2，构建不使用 Qt。

```bat
conda activate drone-experiment
cmake -S tools/threat_assessment_check -B build/threat-assessment-msvc-x64 -G Ninja -DCMAKE_CXX_COMPILER=cl.exe
cmake --build build/threat-assessment-msvc-x64 --parallel
ctest --test-dir build/threat-assessment-msvc-x64 --output-on-failure
build\threat-assessment-msvc-x64\a2_experiments.exe build\threat-assessment-msvc-x64\experiment-run-1
build\threat-assessment-msvc-x64\a2_experiments.exe build\threat-assessment-msvc-x64\experiment-run-2
```

实测干净重编译完成，`/W4` 下无 MSVC 警告。CTest **13/13 通过**，记录总耗时 **1.22 秒**，含 50,000 条样本的排序与复跑检查。两次实验均以状态码 0 结束，两组文件分别得到相同的 SHA-256。通过独立读取 CSV 复算了贡献、等级与 31 组稳定性指标。

| 文件 | 数据行数 | SHA-256 |
|---|---:|---|
| [逐样本分值、名次和解释](results/scores.csv) | 219 | `aa82230caba03c2ff6c2a973dd9920a8fec6cd3799c6a5961d59fa17e90f2d04` |
| [配置、等级计数和稳定性](results/summary.csv) | 31 | `27f7d4722872bca9591805cfc83a037fc8c8694273033d4c3827c914e00d49d5` |

### 基线和权重结果

在 `distance_speed` 场景，距离单项全排名为 `106, 101, 103, 104, 105, 102, 107, 108`。速度单项为 `107, 108, 102, 103, 104, 101, 105, 106`。等权为 `103, 104, 101, 102, 106, 107, 108, 105`。速度饱和使样本 `107` 和 `108` 同分，按 ID 决定先后。等权时样本 `103` 由两个特征分别贡献 `45` 和 `40` 分，合计 `85` 分。

| 距离∶速度 | 首位 | 与等权 Top-3 重合 | Spearman | 最大位次变化 |
|---|---:|---:|---:|---:|
| 1∶0 | 106 | 2/3 | 0.524 | 4 |
| 0∶1 | 107 | 0/3 | −0.048 | 5 |
| 1∶1 | 103 | 3/3 | 1.000 | 0 |
| 4∶1 | 103 | 2/3 | 0.833 | 3 |
| 2∶1 | 103 | 2/3 | 0.833 | 3 |
| 1∶2 | 103 | 2/3 | 0.619 | 3 |
| 1∶4 | 103 | 1/3 | 0.357 | 4 |

四组非等权双特征配置保留了首位，前 3 名成员仍有变化。`missing_invalid` 场景中，距离和速度单项均为 3/9 行评分，等权为 5/9 行。等权下两个重复 ID 和两个无可用特征的条目保留且无名次。`reliability` 场景等权下六条均为 `62.5` 分，低质量、丢失、估计点和 `3600 ms` 过期分别产生告警。[逐样本结果](results/scores.csv)

### 阈值与缺失特征

阈值实验在 `distance_speed` 场景的等级计数如下。三个基线场景中，两组阈值扫描均保持等权分数与名次。

| 阈值 | Low | Medium | High | VeryHigh |
|---|---:|---:|---:|---:|
| 20 / 40 / 60 | 1 | 0 | 5 | 2 |
| 30 / 55 / 75 | 1 | 5 | 1 | 1 |
| 45 / 70 / 90 | 1 | 6 | 1 | 0 |

| 消融配置 | 401 分数 | 402 分数 | 403 分数 | 排名顺序 | Spearman |
|---|---:|---:|---:|---|---:|
| 完整 | 50 | 50 | 62.5 | 403, 401, 402 | 1.0 |
| 缺距离 | 10 | 80 | 50 | 402, 403, 401 | −0.5 |
| 缺速度 | 90 | 20 | 75 | 401, 403, 402 | 0.5 |
| 两项均缺 | 空 | 空 | 空 | 无有效名次 | 空 |

屏蔽一项后，剩余特征的实际权重为 `1.0`。例如样本 `401` 缺速度后由 `50` 升到 `90`，说明部分数据可能因权重重分配上移。只看三条样本的 Top-3 重合率会遗漏这种洗牌，因而需要同时看 Spearman、逐样本名次和特征覆盖。接近速度处于关闭状态，相关启用实验和角度公式测试为 `NOT DONE`。[配置与结果](results/summary.csv)

### 第一轮验收范围

首轮实测 13 个 CTest 用例，覆盖离线评分、排序、异常输入、数据可靠性及确定性。第一轮允许按剩余特征算分并纳入排序，第二轮将该数学结果限制在部分诊断中。正式航迹输入、跨模块接口与界面验收仍待完成。
