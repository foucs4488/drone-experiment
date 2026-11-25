# E02 配置命令与最小 UI 设计

> 状态：待用户审查。
>
> 日期：2026-11-25。
>
> 基线：`develop@08614c5`。

## 1. 目标与边界

E02 的第一个垂直切片只处理 0x1003 待机命令：

1. 用户在 Qt 配置窗口点击“待机”。
2. E 的控制器校验当前没有在途命令。
3. 控制器通过 `IConfigCommandService` 提交类型化命令。
4. 服务返回 requestId，并通过命令更新信号报告状态。
5. UI 区分“已收到”“成功”“失败”“超时”和“结果未确认”。
6. 操作历史保存命令、时间、尝试次数、ACK 和最终状态。

第一版使用模拟服务，不依赖 B 的未确认接口。B API 确定后再增加适配器；UI 和控制器不得修改。

## 2. 方案选择

### 方案 A：E 定义领域接口，模拟服务先行（采用）

- 控制器依赖 `IConfigCommandService`。
- 第一版使用测试专用假服务验证状态机。
- B API 确认后新增 `RadarConfigServiceAdapter`。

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

enum class ConfigCommandState {
    Validating,
    Sending,
    ReceivedByRadar,
    Succeeded,
    Failed,
    ResultUnconfirmed,
    Timeout,
    TransportError,
    Rejected
};

struct ConfigCommand {
    ConfigCommandType type = ConfigCommandType::Standby;
};

struct CommandUpdate {
    quint64 requestId = 0;
    ConfigCommandType type = ConfigCommandType::Standby;
    ConfigCommandState state = ConfigCommandState::Sending;
    std::optional<qint8> ackResult;
    quint32 attempts = 0;
    QString message;
    qint64 occurredAtMs = 0;
};

struct SubmitResult {
    bool accepted = false;
    quint64 requestId = 0;
    QString error;
};
```

`IConfigCommandService` 为 Qt 对象，使用信号跨线程交付更新：

```cpp
class IConfigCommandService : public QObject {
    Q_OBJECT
public:
    explicit IConfigCommandService(QObject *parent = nullptr);
    virtual SubmitResult submit(const ConfigCommand &command) = 0;
signals:
    void commandUpdated(const CommandUpdate &update);
};
```

回调若来自网络线程，通过 Qt queued signal 投递到 UI 线程，禁止控制器直接跨线程修改控件。`ConfigCommandType`、`ConfigCommandState` 和 `CommandUpdate` 使用 `Q_DECLARE_METATYPE` 声明，并在服务创建时注册，保证 queued connection 可传递。

## 5. 控制器状态机

控制器只有一个在途命令。

```text
Idle --submit--> Validating --accepted--> Sending
Sending --ACK 0--> ReceivedByRadar
Sending --no ACK after retries--> Timeout
ReceivedByRadar --ACK 1--> Succeeded
ReceivedByRadar --ACK -1--> Failed
ReceivedByRadar --no final result--> ResultUnconfirmed
Sending --TCP/UDP failure--> TransportError
Validating --local rejection--> Rejected
```

规则：

- 在途期间收到第二次提交时，本地返回 `Rejected`，不调用服务。
- 未知 requestId 或与当前命令不匹配的更新被忽略并记录诊断信息。
- 状态只能按允许方向转换；终态后解除在途标记。
- ACK 0 绝不映射为成功。
- `Timeout` 表示从未收到 ACK；`ResultUnconfirmed` 表示收到 ACK 0 但最终结果未知。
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

待 B 确认后新增 `RadarConfigServiceAdapter`：

- `ConfigCommandType::Standby` 映射到 B 的类型化待机入口。
- B 的 ACK/状态/错误更新转换为 `CommandUpdate`。
- 适配器负责线程切换、请求关联和生命周期。
- 若 B 无法区分 ACK 0 后超时与完全无 ACK，适配器必须报告能力缺口，不得在 UI 层猜测。

本设计不修改 B 的协议、UDP 或根 CMake 接口；接入时由 B 协调。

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

UI 冒烟：

- 启动窗口显示模拟标识。
- 待机按钮可点击一次。
- 禁用配置项存在但不可发送。

集成测试在 B API 确认后增加，不伪造 B 已通过。

## 10. 文件计划

```text
src/config/
├─ config_command.h
├─ config_command_service.h
├─ config_controller.h
├─ config_controller.cpp
└─ CMakeLists.txt

apps/command_center/config/
├─ config_window.h
├─ config_window.cpp
└─ CMakeLists.txt

tests/unit/config/
├─ fake_config_command_service.h
└─ config_controller_test.cpp
```

根 `CMakeLists.txt` 由 B 协助接入，E 未经 B 同意不修改公共构建入口。

## 11. 验收

- 设计和接口中没有未说明的协议假设。
- 待机命令闭环在模拟服务下完整可测。
- 所有状态转换和错误路径有自动测试。
- UI 不拼装或解析协议字节。
- 未确认的配置功能保持禁用。
- B API 确认前，不宣称配置程序已经与仿真雷达联调。
- 完成实现后运行全量 CTest 并登记缺陷、回归和测试证据。
