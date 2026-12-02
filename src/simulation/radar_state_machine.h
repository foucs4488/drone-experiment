// 雷达状态机与命令执行
//
// 把内部命令变成状态变更，并返回三态结果（对应 0xF000 的 0/1/-1）。
//
// 状态转换（团队依据协议状态图与正文整理，待老师确认的项已标注）：
//  初始化 0x11 --completeInitialization--> 待机 0x13
//  待机 0x13   --Search--> 搜索 0x14
//  搜索 0x14   --Track(批号)--> 跟踪 0x15
//  跟踪 0x15   --CancelTrack--> 搜索 0x14
//  任意        --Standby--> 待机 0x13
//  任意        --Retract--> 待机 0x13 且 retracted = true
//  任意        --Deploy--> retracted = false，状态不变
//  待机        --Track(批号)--> 跟踪 0x15（状态图有双向箭头，语义待确认）
//
// 明确拒绝：
//  0x1002 自校准：iEye100 不支持 -> Unsupported
//  0x1006 模拟任务：协议标注忽略 -> Ignored
//  0x1001 / 0x1007 / 0x1009：无完整报文结构，不实现 -> Unsupported
//
// 纯 C++17，无 Qt 依赖；与协议字节的映射由 B 负责。

#pragma once

#include "models/radar_state.h"

#include <cstdint>

namespace drone {

enum class RadarCommandType {
    Standby,        // 0x1003
    Search,         // 0x1004
    Track,          // 0x1005，任务类型 1
    CancelTrack,    // 0x1005，任务类型 0
    Deploy,         // 0x1008，任务类型 1
    Retract,        // 0x1008，任务类型 0
    SelfCalibrate,  // 0x1002，iEye100 不支持
    Simulate,       // 0x1006，协议标注忽略
};

struct RadarCommand {
    RadarCommandType type = RadarCommandType::Standby;
    std::uint32_t targetBatch = 0;  // Track 使用；0 或 >65535 视为非法（P-07）
};

enum class CommandStatus {
    Received,  // 仅表示收到，对应 0xF000 的 0
    Success,   // 执行成功，对应 1
    Failed,    // 执行失败，对应 -1
};

enum class CommandError {
    None,
    InvalidTransition,  // 当前状态不允许该命令
    Unsupported,        // 设备/版本不支持
    Ignored,            // 协议明确标注忽略
    BadParameter,       // 批号非法等
};

struct CommandResult {
    CommandStatus status = CommandStatus::Failed;
    CommandError error = CommandError::None;
    RadarWorkState state = RadarWorkState::Initializing;
    bool retracted = false;
    bool simulationEnabled = false;
};

// 0xF000 的结果码：0 收到 / 1 成功 / -1 失败
int protocolResultCode(CommandStatus status);

class RadarStateMachine {
public:
    explicit RadarStateMachine(RadarWorkState initial = RadarWorkState::Initializing);

    // 执行命令；非法转换不改变状态，返回 Failed + 具体原因。
    CommandResult execute(const RadarCommand& command);

    // 初始化完成：0x11 -> 0x13。非初始化状态调用无效果。
    void completeInitialization();

    RadarWorkState state() const { return state_; }
    bool retracted() const { return retracted_; }
    bool simulationEnabled() const { return simulationEnabled_; }

private:
    CommandResult fail(CommandError error) const;

    RadarWorkState state_ = RadarWorkState::Initializing;
    bool retracted_ = false;
    bool simulationEnabled_ = false;
};

}  // namespace drone
