#include "simulation/radar_state_machine.h"

namespace drone {

int protocolResultCode(CommandStatus status) {
    switch (status) {
    case CommandStatus::Received:
        return 0;
    case CommandStatus::Success:
        return 1;
    case CommandStatus::Failed:
        return -1;
    }
    return -1;
}

RadarStateMachine::RadarStateMachine(RadarWorkState initial) : state_(initial) {}

CommandResult RadarStateMachine::fail(CommandError error) const {
    CommandResult result;
    result.status = CommandStatus::Failed;
    result.error = error;
    result.state = state_;
    result.retracted = retracted_;
    result.simulationEnabled = simulationEnabled_;
    return result;
}

void RadarStateMachine::completeInitialization() {
    if (state_ == RadarWorkState::Initializing) {
        state_ = RadarWorkState::Standby;
    }
}

CommandResult RadarStateMachine::execute(const RadarCommand& command) {
    switch (command.type) {
    case RadarCommandType::SelfCalibrate:
        // iEye100 标记不支持
        return fail(CommandError::Unsupported);

    case RadarCommandType::Simulate:
        // 协议 0x1006 标注“忽略”，不改变状态
        return fail(CommandError::Ignored);

    case RadarCommandType::Deploy:
        retracted_ = false;
        return CommandResult{CommandStatus::Success, CommandError::None, state_, retracted_,
                             simulationEnabled_};

    case RadarCommandType::Retract:
        // 撤收：待机、回转零位、关电子锁
        state_ = RadarWorkState::Standby;
        retracted_ = true;
        return CommandResult{CommandStatus::Success, CommandError::None, state_, retracted_,
                             simulationEnabled_};

    case RadarCommandType::Standby:
        if (state_ == RadarWorkState::Initializing) {
            return fail(CommandError::InvalidTransition);
        }
        state_ = RadarWorkState::Standby;
        return CommandResult{CommandStatus::Success, CommandError::None, state_, retracted_,
                             simulationEnabled_};

    case RadarCommandType::Search:
        if (state_ == RadarWorkState::Initializing || retracted_) {
            return fail(CommandError::InvalidTransition);
        }
        state_ = RadarWorkState::Search;
        return CommandResult{CommandStatus::Success, CommandError::None, state_, retracted_,
                             simulationEnabled_};

    case RadarCommandType::Track:
        if (state_ == RadarWorkState::Initializing || retracted_) {
            return fail(CommandError::InvalidTransition);
        }
        // 协议跟踪命令的批号是 uint32，航迹批号是 uint16（P-07）：越界不截断
        if (command.targetBatch == 0 || command.targetBatch > 0xFFFFu) {
            return fail(CommandError::BadParameter);
        }
        state_ = RadarWorkState::Tracking;
        return CommandResult{CommandStatus::Success, CommandError::None, state_, retracted_,
                             simulationEnabled_};

    case RadarCommandType::CancelTrack:
        if (state_ != RadarWorkState::Tracking) {
            return fail(CommandError::InvalidTransition);
        }
        // 机扫雷达取消跟踪后回搜索；相扫行为待确认，当前统一回搜索
        state_ = RadarWorkState::Search;
        return CommandResult{CommandStatus::Success, CommandError::None, state_, retracted_,
                             simulationEnabled_};
    }

    return fail(CommandError::Unsupported);
}

}  // namespace drone
