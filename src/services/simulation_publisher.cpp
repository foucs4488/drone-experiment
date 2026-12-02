#include "services/simulation_publisher.h"

#include <chrono>

namespace drone::services {
namespace {

quint64 nowMs() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return static_cast<quint64>(
        std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

}  // namespace

SimulationPublisher::SimulationPublisher(radar::network::RadarService& service, GeoPoint radar,
                                         bool insValid)
    : service_(service), radar_(radar), insValid_(insValid) {}

radar::protocol::FrameHeader SimulationPublisher::nextHeader(quint16 messageId) {
    const radar::protocol::FrameHeader header =
        makeHeader(messageId, sequence_, counter_, nowMs());
    ++sequence_;
    ++counter_;
    return header;
}

void SimulationPublisher::resetCounters() {
    sequence_ = 0;
    counter_ = 0;
    sentTracks_ = 0;
    sentStatuses_ = 0;
}

bool SimulationPublisher::publishTrack(const TargetTrack& track, QString* error) {
    const auto data = toTrackData(track, radar_, insValid_);
    if (!data) {
        if (error) {
            *error = QStringLiteral("track %1 rejected by adapter").arg(track.trackId);
        }
        return false;
    }
    const radar::protocol::FrameHeader header = nextHeader(0x3001);
    if (!service_.sendTrack(*data, header, error)) {
        return false;
    }
    ++sentTracks_;
    return true;
}

bool SimulationPublisher::publishTracks(const std::vector<TargetTrack>& tracks,
                                        QString* error) {
    for (const TargetTrack& track : tracks) {
        if (!publishTrack(track, error)) {
            return false;
        }
    }
    return true;
}

bool SimulationPublisher::publishStatus(const RadarStatus& status, QString* error) {
    const auto data = toStatusData(status);
    if (!data) {
        if (error) {
            *error = QStringLiteral("status rejected by adapter");
        }
        return false;
    }
    const radar::protocol::FrameHeader header = nextHeader(0x3002);
    if (!service_.sendStatus(*data, header, error)) {
        return false;
    }
    ++sentStatuses_;
    return true;
}

}  // namespace drone::services
