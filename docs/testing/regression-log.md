# 回归记录

> 每次修复缺陷、合并跨模块接口或处理需求变更后，必须记录回归范围和结果。
>
> 本文件不替代模块测试报告，只记录“改了什么、复测了什么、证据在哪里”。

## 1. 回归模板

| 字段 | 内容 |
|---|---|
| 回归 ID | REG-YYYYMMDD-NNN |
| 触发原因 | 缺陷、PR、需求变更或集成 |
| 基线提交 | 合并前后 Git 提交 |
| 变更范围 | 文件、接口和数据字段 |
| 回归用例 | TC ID 列表 |
| 构建命令 | 实际执行命令 |
| 测试命令 | 实际执行命令 |
| 结果 | Passed/Failed/Blocked |
| 未覆盖风险 | 无法验证的部分和原因 |
| 证据 | 日志、截图、CTest 或报文文件 |

## 2. 当前记录

| 回归 ID | 触发原因 | 基线 | 范围 | 用例 | 结果 | 证据 |
|---|---|---|---|---|---|---|
| REG-20261124-001 | E 本机开发环境基线首次验证 | `feature/E/E01-config-foundation`（未提交） | Qt/CMake/Ninja/MSVC 工具链 | 环境启动冒烟 | Passed | Qt 自检窗口成功启动；进程保持运行且标题为 `Drone Experiment - Qt Environment Check` |
| REG-20261124-002 | 第一周集成及 DEF-20261124-001/002 | `8f7f208` 及集成修复 | 根构建、模块演示、验收脚本和文档一致性 | 25 项 CTest、Qt 冒烟、两种本机 UDP 配置、坐标、PPI 六档、A CSV、E 文档 | Passed | [命令、结果与产物](../weekly-reports/2026-11-24-integration-report.md) |
| REG-20261125-003 | E02 Mock 控制器、配置面板和模拟演示 | `e237e16` | `src/config`、`apps/command_center/config`、配置单测 | 控制器状态机、UI 离屏交互、模拟入口 | Passed（Mock） | 初始 E02 CTest 3/3 |
| REG-20261201-001 | 同步 develop、detach 生命周期、模拟场景和 Busy UI 修复 | `a79873b` + `cfeb466` | 配置控制器、配置面板、模拟服务 | detach/服务销毁取消、六种模拟场景、Busy 按钮状态 | Passed（Mock） | E02 CTest 4/4；根工程 CTest 首跑及三轮复跑均 26/26 |
| REG-20261201-002 | 六种模拟场景 UI 全链路验收 | 待提交 | 配置面板与模拟服务 | CFG-001/005/006/010 的 Mock 路径 | Passed（Mock） | E02 CTest 5/5；历史表包含命令、请求、状态、ACK、重发和说明 |
| REG-20261201-003 | B API 与 B+E02 UDP 联调分支预审 | `7f5e706`、`063dc91` | B 网络/API、E 适配器、fixture、根 CMake | 36 项 CTest 和六个配置 UDP 场景 | Passed | 短路径 worktree 首跑及三轮复跑均 36/36；见 B+E02 预审日志 |
| REG-20261202-001 | E02 真实适配器、根 CMake 与六个 UDP 场景集成 | B API `f4a7e5f` + E02 集成提交 | `radar_config_ui`、适配器、fixture、根构建 | 38 项 CTest、六种配置 UDP 场景 | Passed | 根工程 CTest 38/38；配置 UI 全链路通过 |
| REG-20261202-002 | E02 本地端口固定与输出 | E02 真实集成基线 | `radar_config_udp_demo` 启动参数 | `config_udp_local_port` | Passed | 指定空闲本地端口启动成功，标准输出包含 `LOCAL_PORT <指定端口>` |
| REG-20261202-003 | C PR #35 合入后与 E03 端口控制集成 | `af2f840` + E03 本地端口分支 | C 仿真反馈、E03 端口控制、根构建 | 42 项 CTest 与九种 C 仿真场景 | Passed（构建） | 根工程 CTest 42/42，首跑及三轮复跑通过；E-C 界面联合演示仍待执行 |

## 3. 说明

- REG-20261124-001 记录 E 的电脑，使用 MSVC 19.41.34120 x64、Qt 6.12.0、CMake 4.4.5、Ninja 1.13.2。
- REG-20261124-002 记录集成验证机器，使用 MSVC 19.41.34123 x64。Qt 自动冒烟用 `--check`，交互模式由窗口关闭退出。
- REG-20261125-003 只记录 E02 Mock 行为。B 的 `RadarCommandClient`、worker UDP 和 `radar_config_fixture` 尚未实现，不能据此宣称真实配置联调通过。
- REG-20261201-001 仍只验证 Mock 和仓库既有模块。B 的待机 API 与 E02 UDP 联调分支尚未合入 `develop`，真实配置联调仍未执行。
- REG-20261201-002 是 UI 全链路 Mock 验证，仍不替代 B 的真实 UDP fixture 场景。
- REG-20261201-003 来自未合并的 B 分支，仅证明候选代码可构建和测试，不代表已进入 `develop` 或通过正式 PR 审查。
- REG-20261202-001 记录 B Standby API 合入后的 E02 真实本机 UDP 集成结果，不等同于完整系统或真实设备验收。
- REG-20261202-002 验证端口参数和实际端口输出；尚未执行 C 独立仿真端联调。
- REG-20261202-003 证明 C PR #35 与 E03 合并后可构建和通过自动化测试，不等同于 E 的配置窗口与 C 仿真端的现场联合验收。
- 五位成员的独立环境确认及 E 组织的详细系统验收待团队执行。

## 最终整合回归

| 回归 ID | 触发 | 验收范围 | 结果与证据 |
| --- | --- | --- | --- |
| REG-20261202-002 | C08 根构建、C03/C05 测试注册、C 应答 | 两类发布、运动、生命周期、命令反馈 | 复跑通过。UDP 40 ms 测试波动与修正保留在验收记录。 |
| REG-20261202-003 | D 线程、符号、列表及断流衰减 | 双向选中、渐隐、快速关闭、端口重复绑定 | `ui_adapter_signals`、`track_aging`、`target_panel_sync` 通过。 |
| REG-20261202-004 | 两个正式应用及 E03 后独立构建 | 双向 UDP、待机和搜索、ACK 0 到终态、超时、航迹过期、原生与离屏运行 | [最终验收记录](../final-delivery/FINAL_ACCEPTANCE_REPORT.md) |

## v1.1.0 回归记录

基线 `804e248d7084e3bb1da3f6ea547210a634942a1b` 在 Windows x64/MSVC 19.41.34123.0/Qt 6.12.0 干净构建，原 53 项连续四轮通过。固定高差 600 m、中心两侧 1 m 的回归计算将旧斜距引起的约 252 像素左右翻转，改为 0.42 像素水平位移（测试逻辑分辨率 520×520、量程 1,000 m）。旧实现复现与历史证据见 [缺陷记录](defect-log.md)。

## 本轮 v1.1.0 基线

远端快照 920d78ca8a07a391b94286b597359bd0583177b0 的 Windows 干净构建通过。原 60 项 CTest 连续四轮通过，历史 A2 复现、10/50 Hz 本机回环和六档 PPI 原生检查通过。本机原始目录为 build/week1-verification/runs/20261213-202923-All-174827ec/。候选执行情况见 [本轮验收报告](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)。

## v1.2.0 固定候选回归

候选 8530355cc9aa2296ab9c5e8273dfe33cb7fdf827 的 Windows CTest 63/63 连续四轮，A2、UDP 回环和 PPI 验证通过。首次候选的 live 控件选错失败及修复保留在独立证据包。三平台原生包及其 SHA‑256 见 [实测验收报告](../final-delivery/FINAL_ACCEPTANCE_REPORT.md)。
