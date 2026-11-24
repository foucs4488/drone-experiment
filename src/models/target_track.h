// 雷达航迹（目标）内部数据模型
//
// 对应协议报文：0x3001 雷达航迹报文 / 航迹信息结构体（struct[1]，一包一条）。
// 本文件只定义内部数据对象，不做任何字节打包；协议编解码由 B 负责。

#pragma once

#include <cstdint>

namespace drone {

// 目标类型：协议 uint8，0x00~0x05
enum class TargetType : std::uint8_t {
    Unknown       = 0x00,  // 未知
    RotaryWingUav = 0x01,  // 旋翼无人机
    FixedWingUav  = 0x02,  // 固定翼无人机
    Helicopter    = 0x03,  // 直升机
    CivilAircraft = 0x04,  // 民航飞机
    Vehicle       = 0x05,  // 车
};

// 目标尺寸：协议 uint8，0x00~0x03
enum class TargetSize : std::uint8_t {
    Small      = 0x00,  // 小
    Medium     = 0x01,  // 中
    Large      = 0x02,  // 大
    ExtraLarge = 0x03,  // 特大
};

// 航迹点类型：协议 uint8
enum class TrackPointType : std::uint8_t {
    Detected     = 0x00,  // 检测点（本帧真实探测到）
    Extrapolated = 0x01,  // 外推点（本帧未探测到，按历史轨迹推算）
};

// 航迹类型：协议 uint8
enum class TrackType : std::uint8_t {
    Simulated = 0x00,  // 模拟航迹
    Search    = 0x01,  // 搜索航迹
    Tracking  = 0x02,  // 跟踪航迹
};

// 单条航迹。B 负责把每个实例编码成一条 0x3001 报文（struct[1]），
// 因此 C 侧接口统一返回 std::vector<TargetTrack>，由 B 循环打包。
struct TargetTrack {
    // ---- 协议字段（顺序与航迹信息结构体一致）----
    std::uint16_t trackId = 0;       // 航迹批号（uint16；跟踪命令中的批号为 uint32，见 P-07）

    double longitude = 0.0;          // 目标经度，度，[-180, 180]，东经为正
    double latitude  = 0.0;          // 目标纬度，度，[-90, 90]，北纬为正
    float  altitude  = 0.0f;         // 目标海拔，米

    float distance  = 0.0f;          // 雷达至目标直线距离，米
    float azimuth   = 0.0f;          // 方位角，度，相对正北顺时针，[0, 360)
    float elevation = 0.0f;          // 俯仰角，度，相对水平面，[-90, 90]

    float speed   = 0.0f;            // 目标线速度，m/s
    float heading = 0.0f;            // 目标航向，度，相对正北顺时针，[0, 360)
    float intensity = 0.0f;          // 目标强度，dB

    TargetType     targetType     = TargetType::Unknown;
    TargetSize     targetSize     = TargetSize::Small;
    TrackPointType trackPointType = TrackPointType::Detected;
    TrackType      trackType      = TrackType::Simulated;

    std::uint8_t lostCount = 0;      // 连续丢失探测次数
    std::uint8_t quality   = 100;    // 航迹质量，[0, 100] %

    // 未经误差补偿的原始测量值（与上面的补偿后值成对出现）
    float rawDistance  = 0.0f;       // 原始距离，米
    float rawAzimuth   = 0.0f;       // 原始方位角，度，[0, 360)
    float rawElevation = 0.0f;       // 原始俯仰角，度，[-90, 90]

    // ---- 内部元数据（不进入协议报文）----
    // 数据新鲜度：由数据层写入的单调时钟毫秒数（std::chrono::steady_clock），
    // 用于 A 的过期判断和 D 的显示策略，不映射到任何协议字段。
    std::int64_t receivedAtMs = 0;
};

}  // namespace drone
