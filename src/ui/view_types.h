#pragma once

#include <QMetaType>
#include <QString>
#include <QtGlobal>
#include <array>

namespace radar::ui {

// D 侧显示 DTO：与 B 的 protocol::TrackData / StatusData 字段一一对应。
// 附加字段：receivedAtMs（B 的 FrameMeta 单调时钟，算帧龄用）、
// receivedWallMs（D 收到时补的墙钟，界面显示用）、counter/sequence（丢帧统计用）。
struct TrackItem {
    quint16 trackId = 0;
    quint8 insValid = 0;              // 0x00 时禁止用经纬度定位，只能走极坐标
    double longitude = 0.0;           // 目标经度
    double latitude = 0.0;            // 目标纬度
    float altitude = 0.0f;            // 目标海拔 m

    float distance = 0.0f;            // 距离 m
    float azimuth = 0.0f;             // 方位 0~360，正北顺时针
    float elevation = 0.0f;           // 俯仰 -90~90
    float speed = 0.0f;               // m/s
    float heading = 0.0f;             // 航向 0~360
    float intensity = 0.0f;           // dB

    quint8 targetType = 0;            // 0未知 1旋翼 2固定翼 3直升机 4民航 5车
    quint8 targetSize = 0;            // 0小 1中 2大 3特大
    quint8 pointType = 0;             // 0检测点 1外推点
    quint8 trackType = 0;             // 0模拟 1搜索 2跟踪
    quint8 lostCount = 0;             // 连续丢失次数
    quint8 quality = 0;               // 0~100

    float rawDistance = 0.0f;
    float rawAzimuth = 0.0f;
    float rawElevation = 0.0f;

    quint64 receivedAtMs = 0;         // B 的 FrameMeta 单调毫秒（帧龄），非墙钟
    quint64 receivedWallMs = 0;       // D 补的墙钟毫秒（界面"最后更新"用）
    quint32 counter = 0;              // 帧计数器（丢帧统计，规则待确认）
    quint8 sequence = 0;              // 8 bit 序号，仅顺序校验
};

struct StatusItem {
    std::array<quint8, 4> faults{};   // [0] bit0天线 bit1伺服 bit2惯导；[1:3] 软件故障位
    quint8 state = 0;                 // 0x11初始化 0x13待机 0x14搜索 0x15跟踪
    quint16 rangeM = 0;               // 探测范围 m
    quint8 insValid = 0;
    quint8 simulated = 0;
    quint8 stowed = 0;
    quint8 moving = 0;

    double longitude = 0.0;
    double latitude = 0.0;
    float altitude = 0.0f;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float roll = 0.0f;

    float frequencyGHz = 0.0f;        // 默认 15.80
    quint8 antennaPower = 0;          // 0待机 1只收 2只发 3收发
    quint16 silentStartHundredths = 0; // 0.01 度
    quint16 silentEndHundredths = 0;

    quint64 receivedAtMs = 0;         // 同 TrackItem：B 的单调毫秒
    quint64 receivedWallMs = 0;
    quint32 counter = 0;
    quint8 sequence = 0;
};

} // namespace radar::ui

Q_DECLARE_METATYPE(radar::ui::TrackItem)
Q_DECLARE_METATYPE(radar::ui::StatusItem)
