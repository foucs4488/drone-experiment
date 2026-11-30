// 仿真数据发布器
//
// 把 C 的 TargetTrack / RadarStatus 转成 B 的线格式，并通过 RadarService 发送。
// 不复制任何协议打包：编码由 B 的 sendTrack / sendStatus 内部完成。
//
// 线程要求：RadarService 必须在拥有其 socket 的线程中调用；本类只做同步转发，
// 不创建线程、不启动定时器。定时器由调用方（apps/radar_simulator 或 B 的服务）负责。

#pragma once

#include "models/radar_state.h"
#include "models/target_track.h"
#include "network/radar_service.h"
#include "services/simulation_adapter.h"
#include "simulation/coordinates.h"

#include <QString>
#include <cstdint>
#include <vector>

namespace drone::services {

class SimulationPublisher {
public:
    SimulationPublisher(radar::network::RadarService& service, GeoPoint radar,
                        bool insValid = true);

    bool publishTrack(const TargetTrack& track, QString* error = nullptr);
    bool publishTracks(const std::vector<TargetTrack>& tracks, QString* error = nullptr);
    bool publishStatus(const RadarStatus& status, QString* error = nullptr);

    void setInsValid(bool value) { insValid_ = value; }
    std::uint64_t sentTracks() const { return sentTracks_; }
    std::uint64_t sentStatuses() const { return sentStatuses_; }
    void resetCounters();

private:
    radar::protocol::FrameHeader nextHeader(quint16 messageId);

    radar::network::RadarService& service_;
    GeoPoint radar_;
    bool insValid_ = true;
    quint8 sequence_ = 0;
    quint32 counter_ = 0;
    std::uint64_t sentTracks_ = 0;
    std::uint64_t sentStatuses_ = 0;
};

}  // namespace drone::services
