# E02 配置命令与最小 UI 设计

> 状态：接口约定已确认，B 侧代码待实现；E 先实现 Mock 基线。
>
> 日期：2026-11-25。
>
> 基线：`develop@08614c5`；B-E 接口约定更新于 2026-11-25。

## 1. 目标与边界

E02 的第一个垂直切片只处理 0x1003 待机命令：

1. 用户在 Qt 配置窗口点击“待机”。
2. E 的控制器校验当前没有在途命令。
3. 控制器通过 `IConfigCommandService` 提交类型化命令。
4. 服务返回 requestId，并通过命令更新信号报告状态。
5. UI 区分“已收到”“成功”“失败”“超时”和“结果未确认”。
6. 操作历史保存命令、时间、尝试次数、ACK 和最终状态。

第一版使用与 B 接口语义一致的模拟服务，不依赖尚未实现的 B 代码。B 公开头文件落地后再增加适配器；UI 和控制器不得修改。

## 2. 方案选择

### 方案 A：E 定义窄接口，模拟服务先行（采用）

- 控制器依赖 `IConfigCommandService`。
- 第一版使用测试专用假服务验证状态机。
- B 公开实现后新增 `RadarConfigServiceAdapter`，并逐字段映射到 `radar::network`。

优点：不阻塞 UI 和测试，不接触协议字节，后续 B 接口变化仅影响适配器。

### 方案 B：直接调用 `RadarService::sendCommand(QByteArray)`

实现快，但 E 必须拼装协议，且现有回调缺少请求关联和错误信息，会破坏模块边界并带来返工。不采用。

### 方案 C：等待 B 完成全部接口

接口风险最低，但当前无法验证 UI 状态和历史。不采用。

## 3. 组件与依赖方向

```text
ConfigWindow
    |
    v
ConfigController -----> IConfigCommandService
    |                         ^
    |                         |
    +--> CommandRecord        +-- FakeCommandService（测试）
                              +-- RadarConfigServiceAdapter（B 确认后）
```

依赖规则：

- `ConfigWindow` 只调用控制器，不解析协议。
- `ConfigController` 管理 UI 状态、校验和操作历史。
- `IConfigCommandService` 定义命令提交和结果通知。
- B 的适配器负责把类型化命令映射到协议和 `RadarService`。
- 算法、协议和 UDP 均不得由 UI 直接调用。

## 4. 领域契约

第一版只开放待机命令：

```cpp
enum class ConfigCommandType {
    Standby
};

enum class SubmitRejection {
    None,
    Busy,
    ServiceUnavailable,
    QueueError
};

enum class ConfigCommandState {
    Sending,
    ReceivedByRadar,
    Succeeded,
    Failed,
    ResultUnconfirmed,
    Timeout,
    TransportError,
    Busy,
    Cancelled
};

struct ConfigResult {
    quint64 requestId = 0;
    ConfigCommandType command = ConfigCommandType::Standby;
    ConfigCommandState state = ConfigCommandState::Sending;
    std::optional<qint8> ackValue;
    int retryCount = 0;
    QString error;
};

struct SubmitResult {
    bool accepted = false;
    quint64 requestId = 0;
    SubmitRejection rejection = SubmitRejection::None;
    QString error;
};
```

`IConfigCommandService` 为 Qt 对象，使用信号跨线程交付更新：

```cpp
class IConfigCommandService : public QObject {
    Q_OBJECT
public:
    explicit IConfigCommandService(QObject *parent = nullptr);
    virtual SubmitResult sendStandby() = 0;
signals:
    void commandUpdated(ConfigResult result);
};
```

回调若来自网络线程，通过 Qt queued signal 投递到 UI 线程，禁止控制器直接跨线程修改控件。E 的配置类型需要 `Q_DECLARE_METATYPE`；B 负责注册其跨线程 `radar::network::CommandResult` 类型，E 不重复注册 B 的类型。

B 已确认的公开接口为：

```cpp
radar::network::RadarCommandClient::sendStandby()
radar::network::RadarCommandClient::commandUpdated(CommandResult)
```

E 的内部接口必须保持相同语义，便于适配器逐字段转换：

| B 类型/字段 | E 内部对应 |
|---|---|
| `SubmitRejection` | `SubmitRejection` |
| `CommandSubmission` | `SubmitResult` |
| `CommandType::Standby` | `ConfigCommandType::Standby` |
| `CommandState` | `ConfigCommandState` |
| `CommandResult.requestId` | `ConfigResult.requestId` |
| `CommandResult.ackValue` | `ConfigResult.ackValue` |
| `CommandResult.retryCount` | `ConfigResult.retryCount` |
| `CommandResult.error` | `ConfigResult.error` |

若双方枚举值出现差异，只允许适配器转换，不允许 UI 直接依赖 `radar::network` 类型。

## 5. 控制器状态机

控制器只有一个在途命令。

```text
Idle --click--> local validation --accepted--> Sending
local validation --rejected submission--> Idle + immediate error
Sending --ACK 0--> ReceivedByRadar
Sending --no ACK after retries--> Timeout
ReceivedByRadar --ACK 1--> Succeeded
ReceivedByRadar --ACK -1--> Failed
ReceivedByRadar --no final result--> ResultUnconfirmed
Sending --TCP/UDP failure--> TransportError
Queued --worker finds another in-flight--> Busy
Service stopping with request in flight--> Cancelled
```

规则：

- 在途期间收到第二次提交时，本地返回 `SubmitRejection::Busy`，不调用服务。
- `accepted = false` 表示请求没有排队，因此不会收到后续结果；按 `SubmitRejection` 立即提示并恢复按钮。
- `accepted = true` 后必须先保存 requestId，再开始接受结果信号。
- 队列已接受但 worker 发现另一条命令在途时，以同一 requestId 异步发出终态 `Busy`。
- 服务停止时未完成请求以 `Cancelled` 结束。
- 未知 requestId 或与当前命令不匹配的更新被忽略并记录诊断信息。
- 状态只能按允许方向转换；终态后解除在途标记。
- ACK 0 绝不映射为成功。
- `Timeout` 表示从未收到 ACK；`ResultUnconfirmed` 表示收到 ACK 0 但最终结果未知。
- `retryCount` 从 0 开始，失败的重发也计数；收到 ACK 0 后不再重发，最终结果等待约 1 秒。
- 第一版待机命令没有参数，因此参数校验只检查命令类型和重复提交。

## 6. 操作历史

每条 `CommandRecord` 保存：

- requestId；
- 命令类型；
- 提交时间；
- 当前状态；
- 最近一次 ACK；
- 尝试次数；
- 错误或结果说明。

历史只追加，不随后续命令覆盖前一条记录。保存到磁盘或跨会话持久化不在第一版范围。

## 7. UI

窗口包含：

- 顶部连接/模拟标识；
- 当前命令状态；
- “待机”按钮；
- 被禁用的后续配置按钮及“协议待确认”说明；
- 操作历史表；
- 最近错误或结果说明。

第一版必须明显标记为模拟模式，不能让人误认为已经与仿真雷达通信。UI 不显示原始报文十六进制。

## 8. B 适配器

已确认但尚未实现的 B 接口如下；只有公开头文件落地并编译通过后才能创建适配器：

- E 在 GUI 线程调用 `RadarCommandClient::sendStandby()`。
- B 分配非零 requestId；accepted 请求只通过 `commandUpdated` 报告结果。
- B 保证结果在 `sendStandby()` 返回后排队送达。
- E 保存 `QMetaObject::Connection` 和绑定代数；`detach()` 后旧排队结果必须被忽略。
- E 页面关闭时只解除订阅，不销毁共享 `RadarCommandClient`。
- E 的目标名建议为 `radar_config_ui`，依赖 Qt Widgets 和 B 的公开 `radar_network`。
- 由 B 在根 CMake 接入目标并验证根构建。

在 B 头文件和实现不存在时，E 不创建一个同名的临时 B 类，也不合并 Mock 与真实网络实现。

## 9. 测试策略

采用 TDD，先写失败测试，再实现最小代码。

控制器测试：

1. 空闲时提交待机命令，服务被调用一次，状态进入 Sending。
2. 在途重复提交被拒绝，服务调用次数不增加。
3. ACK 0 进入 ReceivedByRadar，不进入 Succeeded。
4. ACK 1 进入 Succeeded。
5. ACK -1 进入 Failed。
6. 无 ACK 超时进入 Timeout。
7. ACK 0 后无最终结果进入 ResultUnconfirmed。
8. 传输错误进入 TransportError。
9. 不匹配 requestId 的更新不改变当前状态。
10. 操作历史包含 requestId、ACK、尝试次数和终态。
11. `accepted = false` 的不同拒绝原因立即显示且不产生结果等待。
12. 队列接受后异步 `Busy` 和停服 `Cancelled` 能正确结束原记录。
13. 旧绑定代数的排队结果不会更新重新绑定后的界面。

UI 冒烟：

- 启动窗口显示模拟标识。
- 待机按钮可点击一次。
- 禁用配置项存在但不可发送。

Mock 测试覆盖语义，不替代 B 联调。B 的 `radar_config_fixture` 实现后，使用以下场景补充真实集成测试：

- `ack0`
- `ack0-success`
- `ack-fail`
- `ack0-only`
- `no-ack`
- `retry-success`

B 代码和测试端未合入前，不伪造 B 已通过。

## 10. 文件计划

```text
src/config/
├─ config_command.h
├─ config_command_service.h
├─ config_controller.h
├─ config_controller.cpp
├─ radar_config_service_adapter.h  # B 头文件落地后实现
├─ radar_config_service_adapter.cpp
└─ CMakeLists.txt

apps/command_center/config/
├─ config_window.h
├─ config_window.cpp
└─ CMakeLists.txt

tests/unit/config/
├─ fake_config_command_service.h
└─ config_controller_test.cpp
```

E 的库目标名为 `radar_config_ui`，依赖 Qt Widgets 和 B 的公开 `radar_network` 目标。根 `CMakeLists.txt` 由 B 接入；E 不在 B 未提供实现时修改公共构建入口。

## 11. 验收

- 设计和接口中没有未说明的协议假设。
- 待机命令闭环在模拟服务下完整可测。
- 所有状态转换和错误路径有自动测试。
- UI 不拼装或解析协议字节。
- 未确认的配置功能保持禁用。
- B API 已确认，但 B 代码和 `radar_config_fixture` 未实现前，不宣称配置程序已经与仿真雷达联调。
- 完成实现后运行全量 CTest 并登记缺陷、回归和测试证据。
