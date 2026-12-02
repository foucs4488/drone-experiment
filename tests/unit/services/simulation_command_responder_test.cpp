// simulation_command_responder 单元测试
//
// 验证 0x1003 待机命令在 6 种 ACK 模式下的应答序列与状态变化。

#include "services/simulation_command_responder.h"

#include <cstdio>
#include <initializer_list>
#include <vector>

namespace {

using drone::CommandStatus;
using drone::RadarStateMachine;
using drone::RadarWorkState;
using drone::services::AckMode;
using drone::services::CommandFeedback;
using drone::services::ResponderConfig;
using drone::services::SimulationCommandResponder;

int g_checks = 0;
int g_failures = 0;

void checkTrue(const char* name, bool condition) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    } else {
        std::printf("ok   %s\n", name);
    }
}

bool acksEqual(const std::vector<qint8>& actual, std::initializer_list<qint8> expected) {
    return actual == std::vector<qint8>(expected);
}

radar::protocol::Frame standbyFrame(quint8 sequence = 1) {
    radar::protocol::Frame frame;
    frame.header.messageId = 0x1003;
    frame.header.sequence = sequence;
    frame.payload = QByteArray(17, '\0');  // taskType = 0 + 16 字节预留
    return frame;
}

ResponderConfig configOf(AckMode mode) {
    ResponderConfig config;
    config.mode = mode;
    return config;
}

}  // namespace

int main() {
    // 跟踪命令仍未接入本机配置链路。
    {
        RadarStateMachine machine;
        SimulationCommandResponder responder(machine);
        radar::protocol::Frame frame = standbyFrame();
        frame.header.messageId = 0x1005;
        const CommandFeedback feedback = responder.handle(frame);
        checkTrue("other command: not handled", !feedback.handled);
        checkTrue("other command: no acks", feedback.acks.empty());
    }

    {
        RadarStateMachine machine(RadarWorkState::Standby);
        SimulationCommandResponder responder(machine, configOf(AckMode::ZeroThenSuccess));
        auto frame = standbyFrame();
        frame.header.messageId = 0x1004;
        frame.payload[0] = char(1);
        const auto feedback = responder.handle(frame);
        checkTrue("search: accepted and executed", feedback.handled && feedback.executed);
        checkTrue("search: receipt and success ACK", acksEqual(feedback.acks, {0, 1}));
        checkTrue("search: state changed", machine.state() == RadarWorkState::Search);
    }

    // 2. AckSuccess：待机 -> 待机，回 1
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        SimulationCommandResponder responder(machine, configOf(AckMode::AckSuccess));
        const CommandFeedback feedback = responder.handle(standbyFrame());
        checkTrue("success: handled", feedback.handled);
        checkTrue("success: executed", feedback.executed);
        checkTrue("success: ack 1", acksEqual(feedback.acks, {1}));
        checkTrue("success: standby", machine.state() == RadarWorkState::Standby);
    }

    // 3. AckSuccess：初始化期间 -> 拒绝，回 -1，状态不变
    {
        RadarStateMachine machine;
        SimulationCommandResponder responder(machine, configOf(AckMode::AckSuccess));
        const CommandFeedback feedback = responder.handle(standbyFrame());
        checkTrue("init: ack -1", acksEqual(feedback.acks, {-1}));
        checkTrue("init: executed", feedback.executed);
        checkTrue("init: failed", feedback.result.status == CommandStatus::Failed);
        checkTrue("init: state unchanged",
                  machine.state() == RadarWorkState::Initializing);
    }

    // 4. AckZeroOnly：只回 0，不执行
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        machine.execute(drone::RadarCommand{drone::RadarCommandType::Search, 0});
        SimulationCommandResponder responder(machine, configOf(AckMode::AckZeroOnly));
        const CommandFeedback feedback = responder.handle(standbyFrame());
        checkTrue("zero only: ack 0", acksEqual(feedback.acks, {0}));
        checkTrue("zero only: not executed", !feedback.executed);
        checkTrue("zero only: state stays search",
                  machine.state() == RadarWorkState::Search);
    }

    // 5. AckFailure：强制 -1，不执行
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        SimulationCommandResponder responder(machine, configOf(AckMode::AckFailure));
        const CommandFeedback feedback = responder.handle(standbyFrame());
        checkTrue("failure: ack -1", acksEqual(feedback.acks, {-1}));
        checkTrue("failure: not executed", !feedback.executed);
        checkTrue("failure: state unchanged",
                  machine.state() == RadarWorkState::Standby);
    }

    // 6. ZeroThenSuccess：先 0，再 1
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        machine.execute(drone::RadarCommand{drone::RadarCommandType::Search, 0});
        SimulationCommandResponder responder(machine, configOf(AckMode::ZeroThenSuccess));
        const CommandFeedback feedback = responder.handle(standbyFrame());
        checkTrue("zero then success: acks", acksEqual(feedback.acks, {0, 1}));
        checkTrue("zero then success: executed", feedback.executed);
        checkTrue("zero then success: standby",
                  machine.state() == RadarWorkState::Standby);
    }

    // 7. ZeroThenFailure：先 0，再 -1，不执行
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        machine.execute(drone::RadarCommand{drone::RadarCommandType::Search, 0});
        SimulationCommandResponder responder(machine, configOf(AckMode::ZeroThenFailure));
        const CommandFeedback feedback = responder.handle(standbyFrame());
        checkTrue("zero then failure: acks", acksEqual(feedback.acks, {0, -1}));
        checkTrue("zero then failure: not executed", !feedback.executed);
        checkTrue("zero then failure: state stays search",
                  machine.state() == RadarWorkState::Search);
    }

    // 8. NoAck：不回应答
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        SimulationCommandResponder responder(machine, configOf(AckMode::NoAck));
        const CommandFeedback feedback = responder.handle(standbyFrame());
        checkTrue("no ack: handled", feedback.handled);
        checkTrue("no ack: empty", feedback.acks.empty());
        checkTrue("no ack: not executed", !feedback.executed);
    }

    // 9. 非法 payload：回 -1，不执行
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        SimulationCommandResponder responder(machine, configOf(AckMode::AckSuccess));
        radar::protocol::Frame frame = standbyFrame();
        frame.payload.clear();
        const CommandFeedback feedback = responder.handle(frame);
        checkTrue("invalid payload: ack -1", acksEqual(feedback.acks, {-1}));
        checkTrue("invalid payload: not executed", !feedback.executed);
        checkTrue("invalid payload: state unchanged",
                  machine.state() == RadarWorkState::Standby);
    }

    // 10. 跟踪状态下待机成功
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        machine.execute(drone::RadarCommand{drone::RadarCommandType::Track, 10});
        SimulationCommandResponder responder(machine, configOf(AckMode::AckSuccess));
        const CommandFeedback feedback = responder.handle(standbyFrame());
        checkTrue("tracking: ack 1", acksEqual(feedback.acks, {1}));
        checkTrue("tracking: standby", machine.state() == RadarWorkState::Standby);
    }

    // 11. RetrySuccess：首次不回，重发后成功
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        machine.execute(drone::RadarCommand{drone::RadarCommandType::Search, 0});
        SimulationCommandResponder responder(machine, configOf(AckMode::RetrySuccess));
        const radar::protocol::Frame frame = standbyFrame(11);

        const CommandFeedback first = responder.handle(frame);
        checkTrue("retry: first no ack", first.acks.empty());
        checkTrue("retry: first not executed", !first.executed);
        checkTrue("retry: stays search", machine.state() == RadarWorkState::Search);

        const CommandFeedback second = responder.handle(frame);
        checkTrue("retry: second ack 1", acksEqual(second.acks, {1}));
        checkTrue("retry: second executed", second.executed);
        checkTrue("retry: standby", machine.state() == RadarWorkState::Standby);
    }

    // 12. RetrySuccess：重发后仍拒绝（初始化）
    {
        RadarStateMachine machine;
        SimulationCommandResponder responder(machine, configOf(AckMode::RetrySuccess));
        const radar::protocol::Frame frame = standbyFrame(12);

        const CommandFeedback first = responder.handle(frame);
        checkTrue("retry init: first no ack", first.acks.empty());
        const CommandFeedback second = responder.handle(frame);
        checkTrue("retry init: second ack -1", acksEqual(second.acks, {-1}));
        checkTrue("retry init: state unchanged",
                  machine.state() == RadarWorkState::Initializing);
    }

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
