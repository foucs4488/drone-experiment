// 待机（0x1003）及搜索（0x1004）的本机仿真反馈
//
// 把 B 收到的命令转成状态机动作，并按配置返回 0 / 1 / -1 的应答序列。
// 用于 E02 联调：既能演示“收到但不执行”，也能演示“收到并执行完成”。
//
// 不解析协议字节：命令合法性交给 B 的 isSupportedCommand；
// 本模块只读 messageId / sequence，并调用状态机。
//
// 线程要求：与 RadarService 相同，必须在拥有其 socket 的线程中调用。

#pragma once

#include "network/radar_service.h"
#include "protocol/radar_protocol.h"
#include "simulation/radar_state_machine.h"

#include <QString>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace drone::services {

enum class AckMode {
    AckZeroOnly,      // 只回 0，不执行状态机（收到但不执行）
    AckSuccess,       // 执行并回实际结果（1 或 -1）
    AckFailure,       // 强制回 -1，不执行（失败演示）
    ZeroThenSuccess,  // 先回 0，再执行并回 1/-1（收到后执行完成）
    ZeroThenFailure,  // 先回 0，再回 -1，不执行
    RetrySuccess,     // 首次不回，收到同一序号的第一次重发后执行并回 1/-1
    NoAck,            // 不回，用于超时/重发测试
};

struct ResponderConfig {
    AckMode mode = AckMode::AckSuccess;
    // 演示用：第一条 ACK 与最终 ACK 之间的延时。默认 0，表示立即发送。
    // 非 0 时在服务所属线程排队发送最终 ACK，停服时取消。
    int finalAckDelayMs = 0;
};

struct CommandFeedback {
    bool handled = false;             // 是否为本模块处理的命令
    bool executed = false;            // 是否执行了状态机
    std::vector<qint8> acks;          // 按顺序发送的 0xF000 结果
    drone::CommandResult result;      // 执行结果；未执行时为默认值
};

class SimulationCommandResponder {
public:
    explicit SimulationCommandResponder(drone::RadarStateMachine& machine,
                                        ResponderConfig config = {});

    // 纯逻辑：不发送、不依赖 socket，便于单测。
    CommandFeedback handle(const radar::protocol::Frame& frame);

    // 处理并发送 ACK。同步发送失败返回 false，延时发送失败会记录日志。
    bool handleAndSend(radar::network::RadarService& service,
                       const radar::protocol::Frame& frame, QString* error = nullptr);

    void setMode(AckMode mode) {
        config_.mode = mode;
        retryCommand_.reset();
    }
    AckMode mode() const { return config_.mode; }

private:
    drone::RadarStateMachine& machine_;
    ResponderConfig config_;
    std::optional<std::pair<quint16, quint8>> retryCommand_;
};

}  // namespace drone::services
