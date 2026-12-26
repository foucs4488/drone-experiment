# 课程任务验收矩阵

## 1.3.0 软件范围

按[两份课程原件](course-audit.md)逐项核对。基础任务为本机单播、配置与显示。高级任务在 Ctrl+8 使用同一份数据完成课堂模拟排序、抽象容量编组和确认交互。新增 CSV 与 TSV、重新校验、JSON 方案复查、手工进度与安装验证，见[逐项测试](../testing/manual-test-cases.md)及[版本复测](../final-delivery/v1.3/README.md)。不涉及实际武器、真实设备或教师签字，后续历史记录仅适用于各自版本。

## 2026-12-22 当时结论

以下 PASS 限定为课程模拟软件的实现和集成测试。按[用户手册](../user-guide.md)操作，失效条件见[测试手册](../testing/manual-test-cases.md)。教师对原课程表述的认可、真实操作者验收和正式发布分别记录，均未代签。下方早期 PARTIAL 记录保留历史含义。

| 任务 | 软件结论 | 实际验证 |
| --- | --- | --- |
| C-01 至 04 | PASS | 固定协议向量、10/50 Hz、本机配置与回传、进程冲突、实时 / 历史 / 热力图，四轮全量回归及 Windows 安装验证 |
| C-05 课堂模拟排序 | PASS | Ctrl+8 同源加权、规则与 TOPSIS，趋势窗与分项、质量分离、同分和错误输入。course_plan、observation_workspace、course_comparison |
| C-06 抽象目标编组 | PASS | 唯一目标、完整覆盖、容量、轮转与确定性约束聚类、人工调整。course_plan、observation_workspace、course_comparison |
| C-07 本地模拟交互 | PASS | 场景生成与双源回放、严格替换、确认、撤销、重做、记录及导出回读。workspace、observation_workspace、PLAN-01 至 06 |
| C-08 | PASS | 需求、接口、字典、变更记录、测试追踪同步，保留既有实现与历史结果 |
| 教师及真实人员验收 | MANUAL_PENDING | 未提供教师对抽象编组口径的确认，未提供逐项人工签字 |
| 真实威胁有效性 | 无独立标注 | [受限对照](../algorithm/course-comparison.md)使用后续仿真距离，无法验证真实威胁。没有设备交战接口 |

当前安装证据与限制见[验收报告](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)。以下各节为历史快照。

2026-12-14 扩展增加合成录像中断排序、容量约束复核聚类、独立 Qt 工作台和 UZH-FPV 光学样本历史回放。下表保留上一轮原课纲口径，C-05 至 C-07 继续以 PARTIAL 记录。新增范围与本轮验证见 [续接记录](CODEX_CONTINUATION_STATE.md) 及 [算法说明](../algorithm/recording-assessment.md)。本轮已取得两份原始 DOCX 并核查协议的三张嵌入图。[原件核对](2026-12-14-BASELINE.md)

课程来源为[课纲文本](../source/software-engineering-course-spec.md)。本次入口、快照与实测命令见[候选验收报告](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)。历史基线与候选结果分别记录。固定报文向量为课程工程校验数据，真实设备和教师确认的证据另行登记。

## 2026-12-18 课程模拟范围

| 任务 | 可验证的软件行为 | 验证入口 |
| --- | --- | --- |
| C-05 | 同一快照的斜距、速率、同批号趋势加权，按分排序、分档、解释，质量独立 | course_plan、observation_workspace |
| C-06 | 按排名轮流编组，有限容量、目标唯一、覆盖检查、手动调组 | course_plan、observation_workspace |
| C-07 | 双源、目标查看、图表联动、确认、撤销、记录、CSV 与 JSON | observation_workspace、workspace、PLAN-01 至 03 |

[验收证据](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)区分软件测试、外部人工确认与扩展实验。未提供真实威胁真值，不能从规则分数推导有效性。旧录像实验的比较指标不能用在新排名上。原课纲中打击相关文字仅按课程模拟理解，未开放设备动作。下方为先前版本的冻结记录。

## 课程任务（历史）

本集成候选额外提供严格航迹数据检查、互斥双来源、进程回收与主题。C-05、C-06、C-07 保持 PARTIAL。已有复核页的用途和证据见 [功能清单](../testing/feature-inventory.md)。

| ID | 软件任务 | 状态 | 实现与证据 |
| --- | --- | --- | --- |
| C-01 | 协议理解、边界和映射 | PASS | 固定 32 字节帧头、显式字段读写、0x1004 固定向量、航迹/状态字段偏移与 ACK。基线 protocol_unit、network_integration 与 [协议映射](../protocol/protocol-mapping.md)。外部确认见下表。 |
| C-02 | 多目标仿真与本机 UDP | PASS | RadarSimulator、固定种子生命周期与配置化 10/50 Hz。基线 scenario_unit、target_lifecycle_unit、simulation_loopback、local_system。 |
| C-03 | Qt 配置 | PASS | 正式工作台的场景配置、待机/搜索、ACK 0/1/-1、重试、命令历史；workspace、local_system 与 config CTest。独立 EXE 口径见 P-08。 |
| C-04 | Qt 雷达显示 | PASS | 实时水平 PPI、选中联动、断流/过期、历史回放与正式样本。ppi_projection、track_aging、target_panel_sync、history_workspace。 |
| C-05 | 目标威胁排序 | PARTIAL | 已发布 A2 继续离线复现。候选增量把正式 TargetTrack 接到进程内仿真质量核对，按核对项排序、说明异常和原始单位。现行输出为质量复核名次。 |
| C-06 | 目标打击分组 | PARTIAL | Qt 调用纯 C++ 复核工作量分组，容量/唯一性/排除原因可查。实现范围为观测核对。 |
| C-07 | 目标打击界面与交互 | PARTIAL | 正式工作台仿真复核页、场景、表格、详情、分组和独立 PPI 联动，原课项的打击决策门禁保持未关闭。 |
| C-08 | 需求变更管理 | PASS | 保留 FR、V11 历史需求。新增 V12 来源、影响、验收和回归映射，见[任务板](task-board.md)和[测试追踪](../testing/traceability-matrix.md)。 |

自动化、原生运行与交付文件状态，以[验收报告](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)为准。

## 高级任务可核对细项

| 细项 | 状态 | 候选范围 |
| --- | --- | --- |
| C‑05 正式 TargetTrack、uint16 与原始斜距/速度 | PASS | 进程内生命周期直接产生，原字段按协议单位保留 |
| C‑05 同域时间、过期、无效、重复与同分规则 | PASS | 模拟时钟、明确排除和批号顺序 |
| C‑05 威胁分、等级、权重与贡献 | PARTIAL | 已有离线 A2 实验；候选显示质量核对项贡献 |
| C‑05 航向和分类先验 | BLOCKED | 权威语义和校准依据仍待确认 |
| C‑06 有效输入、容量、唯一性、确定性、排除 | PASS | 复核分组的单元和 Qt 功能范围 |
| C‑06 按威胁分进行仿真打击分组 | BLOCKED | 本次交付物为复核任务分配 |
| C‑07 正式工作台、数据源标识、播放/筛选/组配置/错误提示 | PASS | 复核页面独立处理内置场景，分组只读当前暂停批次 |
| C‑07 选中联动、旧批次失效、关闭和 UDP 隔离 | PASS | 本页 PPI 和观测详情联动，实时页使用自身缓存 |
| C‑07 打击交互 | BLOCKED | 课程复核页的交互范围为观察与分组 |

## 工程要求

| ID | 状态 | 证据 |
| --- | --- | --- |
| E-01 Qt | PASS | CommandCenter 正式导航及界面测试 |
| E-02 C++17 | PASS | CMake 构建与纯 C++ 复核库 |
| E-03 Git | PASS | 独立分支、可审查差异与迭代证据 |
| E-04 任务管理 | PASS | [任务板](task-board.md) |
| E-05 数据字典 | PASS | [模型与派生字段](../data-dictionary.md) |
| E-06 项目日志 | PARTIAL | Codex 执行记录见验收报告，成员个人记录见 H-06 |
| E-07 敏捷迭代 | PASS | 基线、开发回归、候选回归及实证反馈 |

## 外部协议确认

| ID | 状态 | 待确认 |
| --- | --- | --- |
| P-01 | BLOCKED | 设备 ID 80001 与 uint16 |
| P-02 | BLOCKED | 50 Hz／10 Hz 说明冲突 |
| P-03 | BLOCKED | 通用校验算法完整参数 |
| P-04 | BLOCKED | 单播和 IP 配置广播适用范围 |
| P-05 | BLOCKED | IP 反馈 ID |
| P-06 | BLOCKED | 静默区反馈 ID |
| P-07 | BLOCKED | uint16 航迹与 uint32 命令的跟踪映射 |
| P-08 | BLOCKED | 配置、显示是否必须独立 EXE |
| P-09 | BLOCKED | 配置参数最终验收范围 |
| P-10 | BLOCKED | 频点载荷与 ID |
| P-11 | BLOCKED | 杂波抑制结构 |
| P-12 | BLOCKED | 部分控制报文和 iEye100 支持 |
| P-13 | BLOCKED | 误差补偿 ID |
| P-14 | BLOCKED | 位置配置和反馈字段 |

[协议问题台账](../protocol-issues.md)保存每一项的出处和当前兼容边界。原始 DOCX 在仓库中未找到，嵌入图示未核验。

## 人工事项和发布

H-01 至 H-08 分别记录在[人工待办与证据模板](manual-checklist.md)，均为 MANUAL_PENDING。正式 Release 门禁为 BLOCKED，C‑05 至 C‑07 的原课程要求仍未全覆盖。候选平台验证独立记录，课程总结报告和答辩 PPT 由课程组成员另行完成。

## 候选交付门禁

| 门禁 | 状态 | 证据 |
| --- | --- | --- |
| 基线及原有功能回归 | PASS | 60/60 × 4，历史 A2 与 UDP/PPI 回归 |
| 候选新增用例与全量回归 | PASS | 63/63 × 4，原生仿真复核运行 |
| Windows 构建与安装验收 | PASS | 固定代码、NSIS、120 秒级本机闭环和卸载 |
| Linux 和 macOS 安装验收 | PASS | 双平台 63/63，真实包安装/挂载和运行 |
| 三平台包校验与独立源码/证据归档 | PASS | 本轮报告列有 SHA‑256，候选目录有分开的归档 |
| 协议和人工状态单独记录 | PASS | P‑01 至 P‑14 与 H‑01 至 H‑08 |
| 原课程多个高级打击相关条目 | BLOCKED | C‑05 至 C‑07 的观测复核实现及剩余范围见上表 |
| v1.2.0 正式版本发布 | BLOCKED | 完整软件门禁尚未关闭 |
