# E02 跨成员协作需求

> 日期：2026-12-01
>
> 用途：明确 E02 配置程序从 Mock 进入真实联调前，需要 B 和 C 配合的事项。
>
> 当前状态：E02 Mock、UI 和测试已完成；PR #16 保持 Draft。

## 优先级

- **P0**：不完成则 E02 无法进入真实联调或无法转为 Ready。
- **P1**：不阻止 Mock 验收，但影响系统集成、验收证据或后续扩展。

## B — 通信接口、网络与集成

### B-1 单独提交 Standby API PR（P0）

需要：

- 将 `feature/B/15-be-standby-api` rebase 到最新 `develop`。
- PR 只包含 B 的 `RadarCommandClient`、`radar_command_types.h`、网络层调整、`radar_config_fixture` 和 B 侧集成测试。
- 不把整条 E02 分支或 E02 的 UI 历史混入该 PR。
- PR 关联 Issue #15。

验收：

- [x] PR 目标分支为 `develop`。
- [x] API 头文件和实现可以独立构建。
- [x] 六个 fixture 场景测试通过。
- [x] PR 编号和时间反馈给 E。

### B-2 冻结并确认 E 使用的公开接口（P0）

需要确认：

- `RadarCommandClient::sendStandby()` 完整签名。
- `CommandSubmission`、`CommandResult`、`SubmitRejection`、`CommandState` 不再发生无声变更。
- accepted=false 时没有后续结果信号。
- GUI 线程、queued signal 和对象销毁时的行为。

验收：

- [x] 公开头文件进入 `develop`。
- [x] E 可以只 include B 的公开头文件完成适配。

### B-3 提供可控 UDP 测试端（P0）

需要：

- 合入 `radar_config_fixture`。
- 支持 `ack0`、`ack0-success`、`ack-fail`、`ack0-only`、`no-ack`、`retry-success`。
- 启动时输出实际监听端口，支持 `--port 0`。

验收：

- [x] E 可直接启动测试端并用固定端口联调。
- [x] 每个场景有实际运行日志或 CTest。

### B-4 根 CMake 接入 `radar_config_ui`（P0）

需要：

- 在 B API 和 E02 适配器合并后，将 `radar_config_ui` 及其演示目标接入根 CMake。
- 保持 `radar_config_core`、`radar_config_ui`、`radar_network` 的目标边界。

验收：

- [x] 从仓库根目录配置和构建成功。
- [x] 配置 UDP 场景进入根 CTest。
- [x] 根工程测试数量和结果记录到回归台账。

### B-5 协调联调分支拆分（P0）

当前 `feature/B/15-be-e02-udp-integration` 同时包含 B API、E02 快照、适配器和联调测试。需要：

- 先合入独立的 B Standby API PR。
- B+E 联调内容再由 E02 更新并通过正式 PR 审查。
- 不直接用 B 联调分支覆盖 E02 当前修复。

## C — 仿真、状态机与命令行为

### C-1 确认待机命令状态行为（P0）

需要明确：

- 0x1003 待机命令允许从哪些状态进入。
- 初始化、待机、搜索、跟踪状态下发送待机的区别。
- 非法状态转换时仿真的返回结果。

验收：

- [ ] 提供状态转换表及测试用例。
- [ ] 与 `docs/data-dictionary.md` 中的状态定义一致。

### C-2 提供待机命令仿真反馈（P0）

需要：

- 仿真雷达接收 0x1003 后产生 ACK 0、ACK 1 或 ACK -1 的可控行为。
- 支持“收到但不执行”和“收到后执行完成”两种演示。
- 提供固定场景启动方式，或与 B 的 fixture 明确分工。

验收：

- [ ] E 能用仿真端复现成功、失败和结果未确认。
- [ ] 仿真状态变化与命令回执一致。

### C-3 补充状态机接口文档（P1）

需要：

- 将命令 ID、允许状态、目标状态、失败返回和测试证据写入状态机或数据字典。
- 标注尚未确认的转换，不用默认值绕过。

## 建议处理顺序

1. B 创建独立 Standby API PR。
2. C 确认 0x1003 的状态行为并给出仿真反馈。
3. B API 合入后，E02 合并最新 `develop`，迁入适配器和 fixture。
4. B 完成根 CMake 接入。
5. E 运行真实 UDP 场景、更新回归记录，将 PR #16 转 Ready。

## 回复格式

每位成员回复时只需说明：

```text
姓名/角色：
完成项：
负责提交或 PR：
未完成原因/解除条件：
需要 E 配合的事项：
```

所有“已完成”必须附提交、PR、测试或文档证据。
