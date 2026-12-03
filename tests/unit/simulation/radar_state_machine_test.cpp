// radar_state_machine 单元测试（零依赖，待 B 统一测试框架后迁移）

#include "simulation/radar_state_machine.h"

#include <cstdio>

namespace {

using drone::CommandError;
using drone::CommandResult;
using drone::CommandStatus;
using drone::RadarCommand;
using drone::RadarCommandType;
using drone::RadarStateMachine;
using drone::RadarWorkState;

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

CommandResult run(RadarStateMachine& machine, RadarCommandType type,
                  std::uint32_t batch = 0) {
    RadarCommand command;
    command.type = type;
    command.targetBatch = batch;
    return machine.execute(command);
}

}  // namespace

int main() {
    // 1. 初始状态
    {
        RadarStateMachine machine;
        checkTrue("initial state", machine.state() == RadarWorkState::Initializing);
        checkTrue("initial not retracted", !machine.retracted());
    }

    // 2. 初始化期间拒绝搜索/待机
    {
        RadarStateMachine machine;
        const CommandResult search = run(machine, RadarCommandType::Search);
        checkTrue("init: search rejected",
                  search.status == CommandStatus::Failed &&
                      search.error == CommandError::InvalidTransition);
        checkTrue("init: state unchanged",
                  machine.state() == RadarWorkState::Initializing);

        const CommandResult standby = run(machine, RadarCommandType::Standby);
        checkTrue("init: standby rejected", standby.status == CommandStatus::Failed);
    }

    // 3. 初始化期间允许展开/撤收
    {
        RadarStateMachine machine;
        const CommandResult retract = run(machine, RadarCommandType::Retract);
        checkTrue("init: retract allowed", retract.status == CommandStatus::Success);
        checkTrue("init: retract state", machine.state() == RadarWorkState::Standby);
        checkTrue("init: retracted flag", machine.retracted());

        const CommandResult deploy = run(machine, RadarCommandType::Deploy);
        checkTrue("init: deploy allowed", deploy.status == CommandStatus::Success);
        checkTrue("init: deploy clears flag", !machine.retracted());
    }

    // 4. 初始化完成 -> 待机
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        checkTrue("init done: standby", machine.state() == RadarWorkState::Standby);
        machine.completeInitialization();
        checkTrue("init done: idempotent", machine.state() == RadarWorkState::Standby);
    }

    // 5. 待机 -> 搜索 -> 跟踪 -> 取消
    {
        RadarStateMachine machine;
        machine.completeInitialization();

        const CommandResult search = run(machine, RadarCommandType::Search);
        checkTrue("search success", search.status == CommandStatus::Success);
        checkTrue("search state", machine.state() == RadarWorkState::Search);

        const CommandResult track = run(machine, RadarCommandType::Track, 10);
        checkTrue("track success", track.status == CommandStatus::Success);
        checkTrue("track state", machine.state() == RadarWorkState::Tracking);

        const CommandResult cancel = run(machine, RadarCommandType::CancelTrack);
        checkTrue("cancel success", cancel.status == CommandStatus::Success);
        checkTrue("cancel returns search", machine.state() == RadarWorkState::Search);
    }

    // 6. 批号非法
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        run(machine, RadarCommandType::Search);

        const CommandResult zero = run(machine, RadarCommandType::Track, 0);
        checkTrue("batch zero rejected", zero.status == CommandStatus::Failed &&
                                             zero.error == CommandError::BadParameter);
        checkTrue("batch zero state unchanged",
                  machine.state() == RadarWorkState::Search);

        const CommandResult tooLarge = run(machine, RadarCommandType::Track, 70000);
        checkTrue("batch >65535 rejected",
                  tooLarge.status == CommandStatus::Failed &&
                      tooLarge.error == CommandError::BadParameter);
        checkTrue("batch overflow state unchanged",
                  machine.state() == RadarWorkState::Search);
    }

    // 7. 待机直接跟踪（状态图有箭头，语义待确认）
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        const CommandResult track = run(machine, RadarCommandType::Track, 5);
        checkTrue("standby to track allowed", track.status == CommandStatus::Success);
        checkTrue("standby to track state", machine.state() == RadarWorkState::Tracking);
    }

    // 8. 任意状态可待机
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        run(machine, RadarCommandType::Search);
        run(machine, RadarCommandType::Track, 3);
        const CommandResult standby = run(machine, RadarCommandType::Standby);
        checkTrue("tracking to standby", standby.status == CommandStatus::Success);
        checkTrue("tracking to standby state", machine.state() == RadarWorkState::Standby);
    }

    // 9. 撤收后不能搜索，展开后恢复
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        run(machine, RadarCommandType::Retract);

        const CommandResult blocked = run(machine, RadarCommandType::Search);
        checkTrue("retracted: search rejected",
                  blocked.status == CommandStatus::Failed &&
                      blocked.error == CommandError::InvalidTransition);

        run(machine, RadarCommandType::Deploy);
        const CommandResult allowed = run(machine, RadarCommandType::Search);
        checkTrue("deployed: search allowed", allowed.status == CommandStatus::Success);
    }

    // 10. 自校准明确拒绝
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        const CommandResult result = run(machine, RadarCommandType::SelfCalibrate);
        checkTrue("self-calibrate unsupported",
                  result.status == CommandStatus::Failed &&
                      result.error == CommandError::Unsupported);
        checkTrue("self-calibrate state unchanged",
                  machine.state() == RadarWorkState::Standby);
    }

    // 11. 模拟任务被忽略
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        const CommandResult result = run(machine, RadarCommandType::Simulate);
        checkTrue("simulate ignored", result.status == CommandStatus::Failed &&
                                          result.error == CommandError::Ignored);
        checkTrue("simulate state unchanged", machine.state() == RadarWorkState::Standby);
        checkTrue("simulate flag unchanged", !machine.simulationEnabled());
    }

    // 12. 幂等命令
    {
        RadarStateMachine machine;
        machine.completeInitialization();
        run(machine, RadarCommandType::Search);
        const CommandResult again = run(machine, RadarCommandType::Search);
        checkTrue("search idempotent", again.status == CommandStatus::Success);

        run(machine, RadarCommandType::Retract);
        const CommandResult retractAgain = run(machine, RadarCommandType::Retract);
        checkTrue("retract idempotent", retractAgain.status == CommandStatus::Success);
        checkTrue("retract idempotent state", machine.state() == RadarWorkState::Standby);
    }

    // 13. 协议结果码
    {
        checkTrue("code received", drone::protocolResultCode(CommandStatus::Received) == 0);
        checkTrue("code success", drone::protocolResultCode(CommandStatus::Success) == 1);
        checkTrue("code failed", drone::protocolResultCode(CommandStatus::Failed) == -1);
    }

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
