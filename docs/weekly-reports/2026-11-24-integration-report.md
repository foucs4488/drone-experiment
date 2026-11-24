# 2026-11-24 第一周集成周报

第一周的独立模块和测试资料已在 Windows x64 上统一构建和复验。首跑加三轮复跑均通过 25 项 CTest，合计 100 次通过、0 次失败或未运行。统一验收入口的 All、Env、A、B、C、D、E 七种模式均执行成功。完整仿真程序、指挥中心及 E 组织的系统验收仍待交付。

## 分支与审查

获取了 `origin` 的全部分支并核对其远端 SHA。`verify/week1` 从本地已有的七父提交 `8f7f208632ee5d092a2532aee03befebfa9c3b96` 验证。六个功能分支最新提交均为其父提交，和最近一次获取结果一致。逐分支比较各自相对 `develop` 修改的路径，候选整合差异限于 README、数据字典及根、D 的 CMake 整合文件。C01 与 C02 两段历史均保留。

| 成员 | 功能分支 | 候选合并的提交 |
|---|---|---|
| A | `feature/A/A2-threat-assessment` | `a61caf22beb447df523695fe3e9995c780d2e231` |
| B | `feature/B/7-protocol-udp-loopback` | `c0cb7a42ff892ef4575b7a0d7b1bd2fcadff7701` |
| C | `feature/C/C01-data-contract` | `faeaeecff1cf1e89376bc64bfc904dcf984732bf` |
| C | `feature/C/C02-coordinates` | `3ef600215df3c6665233ea9e32e0646914be91e5` |
| D | `feature/D` | `37fb860c1f7016507b3d652d616c3da636405778` |
| E | `feature/E/E01-config-foundation` | `41e0ce3c2e241e7ec801aae7ad55c57c0275ec85` |

回归期间 `origin/develop` 与 `origin/main` 均为 `ed3e56f28d6b0bb7eaf34491fe88592ff01b8de8`。本次通过单独的集成 PR 送审，由 A 或受影响模块负责人审查，E 核对证据，B 合并。发布 `main` 及清理旧功能分支须等组长现场验收确认。

## 完成情况和下周接口

| 成员 | 本周已完成且可展示 | 下一步 |
|---|---|---|
| A | 环境基线和 Qt 自检。离线合成场景的排序、部分数据诊断、可解释分值和两轮实验记录。18 项 CTest | 收集五人环境自检证据，与 C/D 对齐展示所需字段、时钟与缺值语义，保持当前实验独立离线 |
| B | 协议编解码、异步 UDP、ACK 关联和超时重发；两个本机模拟端完成数据与回执交换。5 项 CTest | 和 C 对齐 `TrackData`、`StatusData` 与内部 DTO 的适配，和 D/E 对齐回调生命周期及 ACK 状态；请老师确认协议疑点 |
| C | `TargetTrack`、`RadarStatus` 基础模型；WGS84、ENU 与极坐标转换。1 项 CTest、44 条断言 | 和 B/D 确认角度、斜距、无效值、接收时间和生命周期；完成固定场景的多目标仿真及既定状态转换 |
| D | 将 B 回调转换为 Qt 信号的适配器；PPI 底图、距离环、六档量程和固定探针。1 项几何 CTest | 和 B 定义绑定/解绑及线程边界，和 C 确认距离与超量程显示规则，再接目标符号、列表、详情和状态条 |
| E | 测试计划、两套需求编号追踪、35 个详细用例设计、缺陷与回归台账 | 和 B/C 确认配置入口、ACK 语义和可用状态，完成配置 UI，组织模块接口和系统回归，汇总五人证据 |

独立 `RadarSimulator` / `CommandCenter`、多目标生命周期与完整状态机、配置界面、实际航迹接入 PPI、排序结果展示及模拟分组均待交付。B 的 10/50 Hz 为两个本机测试配置。和校验、位置格式、反馈 ID 等继续按协议台账处理。协议文本已核对，仓库内未找到原始 DOCX，嵌入的流程图和状态图待原件复核。[协议台账](../protocol-issues.md)

## 环境及修复

本机为 Windows x64 25H2，系统构建 26200。使用 Visual Studio 2022 Community 17.11.5 中的 MSVC v143 x64（19.41.34123.0）、Windows SDK 10.0.22621.0，Miniforge 的 `drone-experiment` 中安装 Qt 6.12.0、CMake 4.4.5、Ninja 1.13.2。根工程以 C++17、Ninja、Release、`BUILD_TESTING=ON` 配置。

| 文件 | 问题和处理 |
|---|---|
| `scripts/verify_week1.ps1` | 普通 PowerShell 没有 Conda 命令和 MSVC 开发环境。脚本查找已有 Conda 环境，用 vswhere 定位 VS，导入 `vcvars64.bat` 的 x64 设置，核查并补齐 SDK 的路径、头文件和库。CMake 接收独立参数，避免含空格路径或 `-D` 值拆分。跳过旧缓存，根配置成功再构建及运行 CTest |
| `scripts/verify_week1.ps1` | 本机代码页 936 下 CMake 生成的中文包含文件前缀乱码，Ninja 对坐标测试对象记录 0 个头文件依赖。配置与构建统一代码页 65001 后，新缓存中记录了 `coordinates.h`；后续模式做增量构建 |
| `tools/qt_env_check/main.cpp` | `--check` 用 Windows Qt 平台显示自检窗口，验证运行时 Qt 版本、架构及窗口曝光，自动返回状态。交互模式保留 |
| `src/ui/demo/ppi_demo.cpp` | `--render` 的保存失败改为返回非零。新增 `--check-ranges` 发送滚轮事件，检查六档、探针映射并保存各档 PNG。新输出路径保护已有截图 |
| `docs/testing/` | 对齐协议编解码、仿真复现和配置状态对两套需求的双向引用，补记 P-14，登记缺陷及回归证据 |
| `README.md` | 固化普通 PowerShell 的根构建入口、模块命令及交互演示入口 |

构建过程中 Qt 配置报告未找到可选 Vulkan 头文件，当前 Widgets 和 Network 目标均完成编译、链接及运行。

## 实际执行

从仓库根目录运行：

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module All
foreach ($part in 'Env','A','B','C','D','E') {
    powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module $part
}
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module D -ShowWindow
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module Env -ShowWindow
```

脚本执行 `cmake -S <仓库> -B <新构建目录> -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON`，显式传入 `CMAKE_CXX_COMPILER`、`CMAKE_MAKE_PROGRAM` 和 `CMAKE_PREFIX_PATH`，再执行 `cmake --build <构建目录> --parallel`。各模式的具体构建目标、完整命令和模组筛选记录在本机日志第一行。CTest 用 `ctest --test-dir <构建目录> -N` 枚举，执行时带 `--no-tests=error --timeout 60 --output-on-failure`。全量有 25 项，A 18、B 5、C 1、D 1。

| 批次 | CTest 实测 |
|---|---|
| UTF-8 干净构建后首跑及三次复跑 | 每轮 25/25，用时 5.12、3.77、3.37、5.99 秒 |
| 单模块模式复验 | A 18/18，B 5/5，C 1/1，D 1/1，Env 与 E 分别通过 Qt 冒烟和文档检查 |
| 最终脚本 All 首跑及三次复跑 | 每轮 25/25，用时 1.73、1.81、2.13、1.98 秒 |

- Env 的 `qt_env_check --check -platform windows` 输出 `Qt 6.12.0 | x86_64 | platform=windows | exposed=yes | PASS`。交互版本也启动并以 0 退出。
- B 的 `radar_loopback_demo --status-hz 10` 与 `--status-hz 50` 均输出 PASS。每次接收两条合成航迹及五次搜索状态样本，并收到模拟待机确认和完成回执。
- C 的 `coordinates_test` 报告 `44 checks, 0 failures`。
- D 的 `ppi_demo --check-ranges <目录> -platform windows` 输出 `MAPPING PASS`，通过滚轮事件依次核对 1、2、5、10、20、50 km，检查量程内固定探针往返映射，保存六张 1230×1290 PNG。查看了 5 km 图中的八个探针、正北、刻度和环距。交互 PPI 窗口已打开并以 0 退出，桌面自动化获取前台窗口进程 ID 失败，因此现场人工滚轮验收留给组长。
- D 的 `ppi_demo --render <png> -platform offscreen` 首次退出 0。再次输入同一路径，退出 1，原 PNG 的 SHA-256 一致。
- A 的 `a2_experiments <新目录>` 生成 219 行 `scores.csv` 和 31 行 `summary.csv`。以第一轮样本通过 `compare_rounds.ps1` 复算得 219 行 `comparison.csv`。三份复产结果的 SHA-256 均与已提交的第二轮记录一致，两轮原始记录保留。
- E 核对 README 的 16 条需求、基线的 12 条需求、35 个设计用例的双向追踪、测试计划和协议阻塞关联，并检查缺陷与回归台账。35 个完整验收用例尚未按系统验收步骤执行。

## 本机证据

以下目录位于仓库根的 `build/week1-verification/runs/`，新运行自动生成独立目录。

| 目录 | 证据 |
|---|---|
| `20261124-173001-All-3837f54d/` | UTF-8 干净构建的 `configure.log`、`build.log`、`ctest-list.log` 和四轮 CTest |
| `20261124-173409-All-1c58b403/` | 最终 `summary.txt`、四轮回归、两份 UDP 日志、`coordinates.log`、`qt-check.log`、`ppi/ppi-<量程>km.png` 和 `a2/{scores,summary,comparison}.csv` |
| `20261124-173315-Env-b9a4b805/`、`20261124-173336-A-09c3843a/`、`20261124-173345-B-14f52054/`、`20261124-173354-C-a2f45357/`、`20261124-173400-D-ee79ea44/`、`20261124-173408-E-21c117c2/` | 六个单模块入口的独立日志和适用产物 |
| `20261124-174111-D-8c053c90/`、`20261124-174136-Env-5d76267c/` | 交互入口日志；D 目录另有 `ppi-render-exit-codes.log` |
