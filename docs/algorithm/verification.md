# 成员 A 工程验收与复现

交付基线为 `origin/develop` 的 `8bdfd025d211e38de7c4cf15e82501db96924c2c`。本机的可复验代码提交为 `e780598b2eed533df28c434240e6330b18e0efbc`。2026-12-01 的留档运行 `20261201-170741-All-3411d9bc` 来自该提交的干净工作树。[汇总](evidence/2026-12-01/summary.md) · [完整清单](evidence/2026-12-01/manifest.json) · [统计图](evidence/2026-12-01/statistics.svg)

## 范围与验收方法

| 原任务 | 现有证据与限制 | 负责人 | 本轮状态与验收 |
|---|---|---|---|
| A1 本机开发环境 | 已有 Windows x64 依赖清单和 Qt 自检程序，团体验收脚本从根工程构建 | A | PASS。独立检查 VS/MSVC、SDK、Conda、版本和 Qt CMake 包，实际编译并运行 `qt_env_check`。 |
| A1 五人环境 | 组员各自提供环境证据 | A 汇总、各成员执行 | A 本机 PASS，B 至 E NOT_RUN。见[登记表](../environment/member-verification.md)。 |
| A2 既有离线实验 | C++17 独立入口、18 项 CTest、两轮历史 CSV | A | PASS。三轮独立测试和两次复产，核对历史第二轮、复产间一致性及五份历史文件哈希。 |
| A2 正式输入、候选特征研究及结果消费 | 现有样例使用合成快照和虚拟时钟。正式输入的单位、有效性、时钟和生命周期待确认 | A、B、C、D | NOT_RUN。依赖及未确认项见[接口契约](integration-contract.md)，本轮证据仅覆盖离线工程复现。 |
| 课程分组、实时指挥链和系统验收 | 团队需求与各成员工作包 | B/C/D/E | NOT_APPLICABLE。根工程回归作为基线检查保留本机日志。 |
| A3 会议与课程汇报 | 角色约定 | A | NOT_APPLICABLE。 |

已读取[课程原文提取](../source/software-engineering-course-spec.md)和[协议原文提取](../source/ieye-radar-command-center-protocol-v1.00.07.md)。项目目录中未发现原始 DOCX，因此嵌入的流程图和状态图为 NOT_RUN，涉及确认的协议事项沿用[协议台账](../protocol-issues.md)。

## 入口和产物

| 模式 | 独立源目录及目标 | 验收内容 |
|---|---|---|
| Env | `tools/qt_env_check` → `qt_env_check` | 工具链、Qt package、Windows 平台窗口冒烟。可加 `-ShowWindow`，手动关闭窗口结束。 |
| A2 | `tools/threat_assessment_check` → `a2_monitoring_demo`、`a2_tests`、`a2_experiments` | 工具链、18 项 CTest 三轮、复产两次、CSV 检查。该模式无需加载 Qt。 |
| All | 上述两套独立入口 | 一次工具链初始化，分别留下两套构建目录和阶段结果。默认自动退出。 |

入口从脚本所在目录定位仓库。每次新建 `build/a-verification/runs/<本次运行>/`，故连续运行会保留此前的构建和证据。日志记录命令、退出码和阶段状态，已知本机前缀用 `<repo>`、`<env>`、`<vs>` 等代称，Conda 环境列表和 VS 环境变量输出仅用于初始化。控制台使用 UTF-8 配置和编译，脚本结束恢复原代码页和进程环境。[主入口](../../scripts/verify_a.ps1)

- `summary.md` 和 `statistics.svg` 显示测试结果、文件行数和比较计数。统计图以同一份 `manifest.json` 为来源，CSV 计数按逻辑记录且排除表头。
- `ctest-list.log` 记录注册用例，`ctest-round-*.log` 和同名 XML 记录每轮执行。零注册、执行失败、跳过或未运行导致 A2 测试阶段失败。
- `manifest.json` 记录实际提交、工作树状态、工具版本、关键输入源码的 SHA-256，以及五份历史 CSV 的 Git blob、字节数、行数和 SHA-256。
- `repeat-1/` 和 `repeat-2/` 各含 `scores.csv`、`summary.csv`、`comparison.csv`。实验使用原有内置样例，复用原跨轮比较器。格式验收前保存在对应的 `repeat-*-incomplete` 目录。
- CSV 校验检查严格 UTF-8、空文件、引号、重复或空列名、重复表头、列数与必填字段。可空单元格分别统计单元格数和受影响记录数。比较将原始 SHA-256 相等记为 `BYTE_IDENTICAL`。仅 CSV 记录分隔符 CRLF/LF 不同记为 `LINE_ENDINGS_ONLY`。引号内换行属于数据。其他差异记录为 `DIFFERENT` 并返回非零。

## 本机验收记录

| 实际检查 | 结果 | 本地原始证据位置 |
|---|---|---|
| 基线独立构建 | Qt 冒烟 PASS，A2 18/18，退出码 0 | `build/a-baseline/retry-864a9bdd/` |
| 新入口 All 清洁复验 | Qt 冒烟 PASS，A2 18/18 × 3，54 次通过。失败、跳过、未运行均为 0。九组文件比较逐字节一致 | `build/a-verification/runs/20261201-170741-All-3411d9bc/` |
| 单项模式 | Env 与 A2 各退出 0，A2 再次 18/18 × 3 | `build/a-verification/runs/20261201-165711-Env-4909132e/`、`20261201-165712-A2-861dd53b/` |
| 交互窗口 | 打开 Qt 窗口后以窗口关闭消息正常结束，退出码 0 | `build/a-verification/runs/20261201-170207-Env-69447689/qt-window.log` |
| 路径含空格 | 在另一目录调用带空格路径的分离工作树，All 退出 0，A2 18/18 × 3 | 分离工作树的 `build/a-verification/runs/20261201-171018-All-b0f539a7/` |
| 通用验收工具 | 19 项检查全部通过，覆盖有效/损坏 CSV、缺文件、空值、行结束符差异、重复发布及 CTest 状态识别 | `build/a-verification/tool-tests/c525a46a62ff4df5a4b64d03266cce77/` |
| 错误入口与覆盖保护 | 无效模式、A2 加 `-ShowWindow`、显式 Conda 路径不存在均退出 1。把实验和对照输出指向已有文件也退出 1，原文件哈希匹配 | 错误日志和 `build/a-verification/runs/20261201-171422-Env-4f6bae5b/` |
| 根工程回归 | 现有 `verify_week1.ps1 -Module All` 两次实际执行，均为 26 项 CTest 各四轮通过，失败和跳过均为 0 | `build/week1-verification/runs/20261201-163912-All-9ab16d96/`、`20261201-170739-All-f3102090/` |

当前根工程注册 A 18、B 6、C 1、D 1 项。新增的 B 项为 `service_signal_lifecycle`，第一周 25 项是历史记录。当前 C 的运动、场景、目标生命周期及状态机测试源码没有在根 CTest 注册，本轮未执行。根工程回归的文档检查计数为 35 个用例设计。

新增工具回归使用通用表格样例。在仓库根目录执行以下命令，成功时打印 `PASS 19 verification tool checks`。

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\test_verify_a.ps1
```

团队 Done 还需 B/E 复核、PR 审查和集成证据。A2 的正式业务验收由相关负责人根据[角色约定](../roles/A.md)及[接口待确认项](integration-contract.md)推进。
