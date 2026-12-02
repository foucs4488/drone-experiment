// C -> B 协议字段适配
//
// 把 C 的内部模型转成 B 的线格式模型（protocol::TrackData / StatusData）。
// 不做任何字节打包：编码由 B 的 encodeTrack / encodeStatus 负责。
//
// 校验策略：字段不在协议范围内（方位、俯仰、经纬度、质量）时返回 nullopt，
// 由调用方记录告警，而不是静默裁剪。
//
// 依赖 Qt Core（因为 B 的 protocol 头使用 QByteArray），
// 但本文件不含任何 socket / UI 代码。

#pragma once

#include "models/radar_state.h"
#include "models/target_track.h"
#include "protocol/radar_protocol.h"
#include "simulation/coordinates.h"

#include <optional>

namespace drone::services {

// radar 为雷达位置；insValid 为惯导有效标志（0x3001 的 insValid 字段）。
std::optional<radar::protocol::TrackData> toTrackData(const TargetTrack& track,
                                                      const GeoPoint& radar, bool insValid);

std::optional<radar::protocol::StatusData> toStatusData(const RadarStatus& status);

// 构造协议帧头：设备型号固定 6000，外部 ID / 设备 ID 留 0。
radar::protocol::FrameHeader makeHeader(quint16 messageId, quint8 sequence,
                                        quint32 counter, quint64 timestampMs);

}  // namespace drone::services
