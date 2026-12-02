# 仓库与成员分支审查

2026-12-02 拉取后的基线为 `origin/develop@a3d1ca9bfc77fd7c62877b79e5c353d6941bf6ec`，`origin/main@ed3e56f28d6b0bb7eaf34491fe88592ff01b8de8` 是其祖先。原工作树位于 `verify/week1`，`AGENTS.md` 有未提交改动，`AGENTS_A2.md`、`AGENTS_A_FINAL.md` 未跟踪。另建工作树，保留这三份文件。课程说明和 iEye V1.00.07 的文本提取可读，工作区无原始 DOCX，嵌入图无法逐项核对。

## 远端分支

用 `git merge-base`、`git log --right-only --cherry-mark`、三点 diff、提交文件和 PR 的目标分支交叉确认。表中是拉取时的状态。

| 成员分支 | HEAD | 相对 develop 的实际成果及处理 |
| --- | --- | --- |
| `feature/A/A2-threat-assessment` | `a61caf2` | 已纳入 #11，保留合成样本、纯 C++ 离线评分、边界测试和两轮 CSV。 |
| `feature/A/4-final-delivery` | `6c4d447` | #31 草稿。两条独立提交提供 A 环境自检脚本、验收清单、离线复现证据。README 有交叠，需协调最终入口。 |
| `feature/B/7-protocol-udp-loopback` | `c0cb7a4` | 已纳入 #11。协议编解码、UDP、定时重发及本机演示。 |
| `feature/B/15-be-standby-api` | `7f5e706` | 旧待机客户端、重发管理器与 fixture；网络和网络测试与 #30 留存内容相同。 |
| `feature/B/15-standby-api-review` | `354574f` | #30 合入，实际分支名省略 `be-`。保留命令队列、请求标识、服务会话和异步结果。 |
| `feature/B/15-be-e02-udp-integration` | `063dc91` | 旧版 B+E 联调，含 `7f5e706`。#16 已接收相同用途的适配器、UDP 演示及异常用例。部分消费代码被移到 `src/config`，整条合并会重复引入旧面板。 |
| `feature/B/18-bd-signal-lifecycle` | `46611c2` | #19 已合入。工作线程航迹、状态、异常与异步停止信号。 |
| `fix/B/27-c08-root-cmake` | `bad6c54` | #33 合入 C08，包含 `34affeb`，随 #28 一次引入。 |
| `docs/B/integration-handoff` | `7a35f0e` | #34 开放。协议待确认与 B–D 复核清单是独立材料。 |
| `docs/B/env-verification` | `efdd3b1` | #36 开放，基于 #31。独立差异是 B 的环境日志摘要和登记行。 |
| `feature/C/C01-data-contract` / `feature/C/C02-coordinates` | `faeaeec` / `3ef6002` | 已纳入 #11。业务对象和 WGS84 / ENU / 极坐标换算。 |
| `feature/C/C03-motion` | `6542929` | #17 已合入，解析运动与固定种子场景。根构建遗漏了场景和运动测试。 |
| `feature/C/C05-lifecycle` | `59a6643` | #24 已合入，提供丢失、过期、移除事件及状态机。源文件已入树，根 CTest 缺少相应入口。 |
| `feature/C/C08-udp-integration` | `ab56779` | #28 已获批准，连接 C 对象、B 协议及 UDP，带适配测试和回环测试。祖先是最新 develop，也包含 #33 的根 CMake 修复。 |
| `feature/C/E02-standby-feedback` | `3ffd719` | #35 请求修改。祖先 `59a6643` 已合入；`4350a70` 与 `34affeb` 的七个 C08 文件逐项无差异。只取 responder 及测试增量，解决根构建与启动方式问题。 |
| `feature/C/C09-C10-C11-grouping` | `76e5429` | #26 开放。独立的评分输入、容量分配和纯 C++ 测试，尚无根 CMake 接入。原课程打击分组交付停在成员分支。 |
| `feature/C/C12-C13-docs` | `78adbca` | #29 开放。在较早基线新增运动/生命周期与分组两份说明，无 #26 代码祖先。只纳入仿真说明，分组说明仍在成员分支。 |
| `feature/D/radar-display-S1.5` | `5113882` | #21 开放。Qt 排队信号、工作线程宿主及绑定代际测试。 |
| `fix/D/21-signal-shutdown` | `3444907` | #32 开放，目标为 S1.5，包含 `5113882`。保存快速关窗修复及 T2 测试。 |
| `feature/D/radar-display-S3` | `b0031d3` | #22 请求修改。有符号、扫描线、尾迹；单帧后断流时渐隐不触发重绘，批号重用会串尾迹。用包含它的 S4 一次引入并回归。 |
| `feature/D/radar-display-S4` | `b0feef2` | 在 S3 上增加列表、详情、鼠标拾取及选中同步。S1.5/关闭修复在另一条提交线上。共同修改 `src/ui/CMakeLists.txt` 和模块说明，需结合保留。 |
| `feature/E/E01-config-foundation` | `41e0ce3` | 已纳入 #11，配置要求、测试与追踪基础。 |
| `feature/E/E02-config-command-ui` | `ea998f3` | #16 已批准并合并。待机面板、操作历史、Mock 测试及六种本机 UDP 场景。UDP demo 使用测试 fixture，原来没有接完整仿真和 PPI。 |

## 整合顺序与风险

1. 以 #16 之后的 develop 为基线，保留 C 数据模型、坐标、B 网络和 E02。先测基线。再接 #28 及 #33，补 C03/C05 的根构建与 CTest。
2. 在同一 C08 基线上纳入 #35 的独立增量。状态机与 socket 归属于仿真进程的事件线程。避免重叠的 `src/services` 再次添加。
3. 合 S1.5 + #32，再整合 S3 + S4，修复断流渐隐和批号重用。保留根 CMake 中的 `radar_ui_adapter` 生命周期测试与独立 PPI 演示。
4. 将 C/B 模型发布、D 显示和 E 待机调用组装成两个本机应用。A2 仍运行离线固定样本。实时航迹的打击优先级、打击分组与相关交互未列入本候选。
5. 处理 #31/#36 的环境记录、#34 的交接材料及 #29 的仿真说明。团队批准、现场演示和贡献比例投票需要独立证据。

接口风险见 [接口审查](02-interface-review.md)。缺少状态图原件及协议冲突会影响外部互通和部分配置功能，待确认项目保留在 [协议台账](../protocol-issues.md)。

## 整合期间的远端更新

复拉后 `develop` 前进到 `215deace793616754dc0a6f7015d9dda37d6b410`。`994cdd9` 合入 #28，`af2f840` 合入重整理后的 #35，`215deac` 合入 E03 #38。`feature/C/E02-standby-feedback` 此时指向 `ca2737f`。`feature/E/E03-config-port-controls` 新增本机配置端口选项、回归及使用说明。

整合分支在 `38febc9` 合入新基线，保留 E03、#35 新增的 fixture、重发成功模式及单测。应答关联增加命令 ID，待机和搜索共用响应器。延时终态改由仿真线程定时器处理。D 的 `e843596` 添加成员原生证据，随 `f27f7d0` 保留。上述历史证据与本轮验收的日志分别记录。

再次复核时，`develop@6def798f32ddd5e03511cbb98bb78e0ccac66acc` 已合并 #21 和其包含的 #32 修复。整合分支合入后，提交树与完成干净验证的 `f27f7d0` 相同。随后根据用户提供的窗口截图单独修复 PPI 底部读数留白。
