# 2026-12-01 B+E02 分支预审

## 审查对象

| 内容 | 提交 |
|---|---|
| B 待机命令 API | `feature/B/15-be-standby-api@7f5e706` |
| B+E02 UDP 联调 | `feature/B/15-be-e02-udp-integration@063dc91` |
| 其中 E02 快照 | `feature/E/E02-config-command-ui@61adfe7` |

两个 B 分支均尚未创建 PR，也尚未进入 `develop`。

## 实测结果

在独立、短路径 worktree `C:\b-review` 中运行：

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\scripts\verify_week1.ps1 -Module All
```

结果：

- 配置构建和编译成功。
- CTest 共 36 项，首跑及三轮复跑均为 36/36。
- `config_command_integration` 通过。
- `config_udp_ack0` 通过。
- `config_udp_ack0-success` 通过。
- `config_udp_ack-fail` 通过。
- `config_udp_ack0-only` 通过。
- `config_udp_no-ack` 通过。
- `config_udp_retry-success` 通过。
- Qt、UDP、坐标、PPI、A 实验和 E 文档检查均通过。

测试证据目录：

```text
C:\b-review\build\week1-verification\runs\20261201-012143-All-7a3ece19
```

managed worktree 的长路径版本在 Qt MOC 编译阶段报 `path too long`。同一提交换到 `C:\b-review` 后完整通过，因此该失败属于 Windows 路径长度环境问题，不是 B 的源码失败。

## 通过项

- `RadarCommandClient::sendStandby()` 和 `CommandResult` 契约与 B-E 文档一致。
- GUI 调用、worker 发送、请求 ID、终态恢复和队列信号可工作。
- 原始 ACK、retryCount、Busy、Cancelled 和 TransportError 均有测试。
- `radar_config_fixture` 能实现六种约定场景。
- E 适配器 `RadarConfigCommandService` 能正确映射 B 状态和拒绝原因。
- 根 CMake 能构建 `radar_config_ui`、`radar_config_udp_demo` 和 fixture。

## 合并风险

- B 联调分支包含 E02 的旧快照 `61adfe7`，不包含当前 E02 的 detach、Busy 按钮、七列历史表和新测试。
- 不应直接合并整个 B+E 联调分支覆盖 E02；应由 B 先单独合并 Standby API PR，再由 E02 rebase/merge 后迁移适配器和 UDP 测试。
- B 的 `ConfigPanel::showUdpSimulationMode()` 属于 E 的 UI 代码，需要在 E02 上审查后保留。
- B 分支尚未提供 PR，当前审查不能替代正式代码审查和合并记录。
- 长路径 worktree 会触发 MSVC MOC 路径限制，构建目录应保持短路径。

## 建议

1. 要求 B 为 `feature/B/15-be-standby-api` 单独 rebase 并创建 PR。
2. API 合入 `develop` 后，E02 合并最新 `develop`。
3. 将 `radar_config_command_service.*`、`udp_main.cpp`、fixture 集成和六个真实 UDP 测试迁入 E02，保留当前 E02 修复。
4. E02 本地通过 36+ 项后，再把 PR #16 从 Draft 转为 Ready。
