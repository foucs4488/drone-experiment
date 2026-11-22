// 雷达状态内部数据模型
// 对应协议报文：0x3002 雷达状态报文。
// 只保留有语义的字段；协议中的各类“预留字节”不进入内部模型，
// 由 B 在编码时统一填 0（docs/data-dictionary.md：保留字段不得挪用）。


#pragma once

#include <array>
#include <cstdint>

namespace drone {

// 雷达工作状态：协议 uint8
enum class RadarWorkState : std::uint8_t {
    Initializing    = 0x11,  // 初始化
    SelfCalibrating = 0x12,  // 自校准（iEye100 标记不支持，不得作为有效状态）
    Standby         = 0x13,  // 待机
    Search          = 0x14,  // 搜索
    Tracking        = 0x15,  // 跟踪
};

// 天线上电模式：协议 uint8
enum class AntennaPowerMode : std::uint8_t {
    Off                = 0x00,  // 待机（不加电）
    ReceiveOnly        = 0x01,  // 只接收加电
    TransmitOnly       = 0x02,  // 只发射加电
    TransmitAndReceive = 0x03,  // 收发均加电
};

// 雷达状态快照。C 的仿真器按配置频率生成，B 编码为 0x3002。
struct RadarStatus {
    // 异常代码 uint8[4]：
    //   [0] 硬件故障：bit0 天线、bit1 伺服、bit2 惯导，1 表示异常
    //   [1..3] 软件故障：每个 bit 代表一个故障位
    std::array<std::uint8_t, 4> faultCode{0, 0, 0, 0};

    RadarWorkState workState = RadarWorkState::Initializing;

    std::uint16_t detectionRange = 0;   // 雷达探测范围，米，[0, 65535]

    bool insValid          = false;     // 惯导有效标志
    bool simulationEnabled = false;     // 雷达模拟状态
    bool retracted         = false;     // 雷达撤收状态
    bool driving           = false;     // 行驶状态（true=动态行车，false=静态驻车）

    double longitude = 0.0;             // 雷达经度，度，[-180, 180]
    double latitude  = 0.0;             // 雷达纬度，度，[-90, 90]
    float  altitude  = 0.0f;            // 雷达海拔，米

    float yaw   = 0.0f;                 // 偏航角（方位角），度，[0, 360)
    float pitch = 0.0f;                 // 俯仰角，度，[-90, 90]
    float roll  = 0.0f;                 // 滚转角，度，[-90, 90]

    float frequencyGhz = 15.80f;        // 频点，GHz（协议默认 15.80）

    AntennaPowerMode antennaPower = AntennaPowerMode::Off;

    // 静默区：[0, 36000]，单位 0.01 度，从起点顺时针至终点
    std::uint16_t silenceStart = 0;
    std::uint16_t silenceEnd   = 0;

    // 内部元数据，不进入协议报文（单调时钟毫秒）
    std::int64_t receivedAtMs = 0;
};

}  // namespace drone
