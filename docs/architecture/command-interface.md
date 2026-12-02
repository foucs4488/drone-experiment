# 命令接口与仿真反馈

本文面向 E02 配置程序联调，说明 C 侧对 0x1003 待机命令的状态行为、
ACK 模式与测试证据。协议未规定的部分标注为「团队假设」或「待确认」。

整合分支另将 `0x1004` 搜索接入同一响应器与客户端。两种命令均沿用应答逻辑，`RadarSimulator` 将常用方式对应到 `--ack` 参数。文中的表格保留原待机行为。场景结束后，新搜索命令在本机仿真返回失败，重启仿真可加载场景。

相关代码：

- `src/simulation/radar_state_machine.*`
- `src/services/simulation_command_responder.*`

---

## 1. 0x1003 待机命令

### 1.1 状态转换

| 当前状态 | 0x1003 结果 | 目标状态 | 返回 | 依据 |
|---|---|---|---|---|
| 初始化 0x11 | 拒绝 | 不变 | -1 `InvalidTransition` | 初始化未完成 |
| 待机 0x13 | 成功 | 待机 0x13 | 1 | 幂等 |
| 搜索 0x14 | 成功 | 待机 0x13 | 1 | 状态图 |
| 跟踪 0x15 | 成功 | 待机 0x13 | 1 | 状态图 |
| 撤收（`retracted=true`） | 成功 | 待机 0x13 | 1 | 幂等；撤收本身已在待机 |
| 初始化完成 | — | 初始化 → 待机 | — | `completeInitialization()` |

**非法转换不改变状态**，返回 `Failed` + `InvalidTransition`，对应 0xF000 的 `-1`。

### 1.2 关键结论（E02 可用）

- 待机命令**不能**在初始化期间执行，返回 `-1`。
- 待机命令在待机/搜索/跟踪下都返回 `1`，并进入待机。
- 撤收后再次收到待机，仍是 `1`（幂等），不会报错。
- 命令执行与 ACK 顺序由 C 的 responder 控制，见第 2 节。

### 1.3 测试证据

`tests/unit/simulation/radar_state_machine_test.cpp`：

- 初始化期间拒绝待机
- 待机 → 待机（幂等）
- 搜索 → 待机
- 跟踪 → 待机
- 撤收后待机
- 39 checks, 0 failures

---

## 2. ACK 模式

`SimulationCommandResponder` 支持 7 种模式，供 E02 复现不同联调场景。

| 模式 | ACK 序列 | 是否执行状态机 | 用途 |
|---|---|---|---|
| `AckZeroOnly` | `0` | 否 | 收到但不执行 |
| `AckSuccess` | `1` 或 `-1` | 是 | 正常执行，按状态返回 |
| `AckFailure` | `-1` | 否 | 强制失败演示 |
| `ZeroThenSuccess` | `0` → `1/-1` | 是 | 收到后执行完成 |
| `ZeroThenFailure` | `0` → `-1` | 否 | 收到但执行失败 |
| `RetrySuccess` | 首次无，重发后 `1/-1` | 重发时执行 | 重发一次后成功 |
| `NoAck` | 无 | 否 | 超时/重发测试 |

- `AckSuccess` / `ZeroThenSuccess` 的第二个值由状态机决定：
  初始化期间为 `-1`，其他状态为 `1`。
- `AckZeroOnly` 与 `AckFailure` 不改变状态。
- `NoAck` 不发送任何 0xF000，用于验证 B 的超时重发。

### 2.1 接入方式

B 的 `RadarService` 提供 `onCommand` 回调：

```cpp
RadarStateMachine machine;
machine.completeInitialization();

ResponderConfig config;
config.mode = AckMode::ZeroThenSuccess;

SimulationCommandResponder responder(machine, config);

service.onCommand = [&](const radar::protocol::Frame& frame) {
    QString error;
    if (!responder.handleAndSend(service, frame, &error)) {
        // 记录错误；非 0x1003 命令会返回 false
    }
};
```

- `handle()` 是纯逻辑，可在单测中直接调用。
- `handleAndSend()` 调用 B 的 `sendAck`，不复制协议打包。
- 只处理 `0x1003`；其他命令返回 `handled=false`。

### 2.2 与 B fixture 的分工

| 事项 | 负责 |
|---|---|
| UDP 测试端、端口分配、六个 fixture 场景 | B（`radar_config_fixture`） |
| 0x1003 状态行为、ACK 序列、模式切换 | C（本模块） |
| 在 fixture 中挂接 responder | B / E 联调时接入 |

这样避免 C 重复实现 B 的 UDP 测试端，也避免 B 猜状态机行为。

### 2.3 仿真端启动参数

`tools/simulation_radar_fixture` 提供可直接启动的本机 UDP 仿真端。

| 参数 | 默认 | 说明 |
|---|---|---|
| `--port` | `0` | 仿真端本地端口；0 自动分配并打印 |
| `--peer-port` | `0` | 兼容旧启动脚本；ACK 直接发回命令来源端口 |
| `--ack-mode` | `success` | 见 2 节模式表，含 `retry-success` |
| `--ack-delay-ms` | `0` | 第一条与最终 ACK 的延时；仅演示用 |
| `--initial-state` | `standby` | `initializing` / `standby` / `search` / `tracking` |

示例：

```bat
simulation_radar_fixture --port 16280 --peer-port 16281 ^
  --ack-mode retry-success --initial-state search
```

`--ack-delay-ms` 非 0 时，仿真端用定时器延后发送终态 ACK，服务停止会取消该定时器。

### 2.4 测试证据

`tests/unit/services/simulation_command_responder_test.cpp`：

- 处理 0x1003 和 0x1004，其他命令保持未接入
- `AckSuccess` 正常 / 初始化拒绝
- `AckZeroOnly` 不改变状态
- `AckFailure` 不执行
- `ZeroThenSuccess` / `ZeroThenFailure` 序列正确
- `NoAck` 无应答
- 非法 payload 回 `-1`
- 跟踪状态待机成功
- 30 checks, 0 failures

---

## 3. 与 E02 的验收对应

| E02 要求 | C 侧实现 | 证据 |
|---|---|---|
| C-1 状态行为 | 第 1 节转换表 | 状态机 39 checks |
| C-2 ACK 0/1/-1 可控 | 第 2 节七种模式 | responder 单测 |
| C-2 收到但不执行 | `AckZeroOnly` | 测试：状态保持 Search |
| C-2 收到后执行完成 | `ZeroThenSuccess` | 测试：`[0, 1]` + 状态待机 |
| 重发一次后成功 | `RetrySuccess` | 测试：首次无 ACK，重发后 `[1]` |
| 搜索/跟踪转待机 | `--initial-state search/tracking` | 测试：ACK `1`，转待机 |
| C-3 接口文档 | 本文 | — |

---

## 4. 待确认

| 问题 | 影响 | 当前处理 |
|---|---|---|
| 0x1003 的 `taskType` 是否只允许 0 | 命令合法性 | 交给 B 的 `isSupportedCommand` 校验 |
| `ZeroThenSuccess` 的两条 ACK 间隔 | E 的时序验收 | 当前立即发送；如需延迟可加配置 |
| 撤收后待机是否应额外提示 | UI 文案 | C 返回 `1`，由 E 决定提示 |
| 0x1004/0x1008 是否也需要仿真反馈 | E02 后续 | 当前只实现 0x1003，可按同样模式扩展 |

---

## 5. 结论

- 0x1003 的状态行为、ACK 序列和失败返回均有实现与测试。
- E02 可以用 `AckZeroOnly` / `AckSuccess` / `AckFailure` / `ZeroThenSuccess` /
  `ZeroThenFailure` / `NoAck` 复现六种联调场景。
- 本模块只依赖 B 的 `isSupportedCommand` 与 `sendAck`，不复制协议编码。
