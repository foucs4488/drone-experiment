#include "services/simulation_adapter.h"

#include <cmath>

namespace drone::services {
namespace {

bool azimuthValid(double value) {
    return std::isfinite(value) && value >= 0.0 && value < 360.0;
}

bool tiltValid(double value) {
    return std::isfinite(value) && value >= -90.0 && value <= 90.0;
}

bool qualityValid(std::uint8_t value) {
    return value <= 100;
}

}  // namespace

std::optional<radar::protocol::TrackData> toTrackData(const TargetTrack& track,
                                                      const GeoPoint& radar, bool insValid) {
    if (!isValidGeoPoint(radar) || !isValidGeoPoint(GeoPoint{track.latitude, track.longitude,
                                                             track.altitude})) {
        return std::nullopt;
    }
    if (!azimuthValid(track.azimuth) || !azimuthValid(track.heading) ||
        !azimuthValid(track.rawAzimuth) || !tiltValid(track.elevation) ||
        !tiltValid(track.rawElevation) || !qualityValid(track.quality)) {
        return std::nullopt;
    }

    radar::protocol::TrackData data;
    data.insValid = insValid ? 1 : 0;
    data.radarLongitude = radar.longitudeDeg;
    data.radarLatitude = radar.latitudeDeg;
    data.radarAltitude = static_cast<float>(radar.altitudeM);

    data.trackId = track.trackId;
    data.longitude = track.longitude;
    data.latitude = track.latitude;
    data.altitude = track.altitude;

    data.distance = track.distance;
    data.azimuth = track.azimuth;
    data.elevation = track.elevation;
    data.speed = track.speed;
    data.heading = track.heading;
    data.intensity = track.intensity;

    data.targetType = static_cast<quint8>(track.targetType);
    data.targetSize = static_cast<quint8>(track.targetSize);
    data.pointType = static_cast<quint8>(track.trackPointType);
    data.trackType = static_cast<quint8>(track.trackType);
    data.lostCount = track.lostCount;
    data.quality = track.quality;

    data.rawDistance = track.rawDistance;
    data.rawAzimuth = track.rawAzimuth;
    data.rawElevation = track.rawElevation;

    return data;
}

std::optional<radar::protocol::StatusData> toStatusData(const RadarStatus& status) {    if (!isValidGeoPoint(GeoPoint{status.latitude, status.longitude, status.altitude}) ||
        !azimuthValid(status.yaw) || !tiltValid(status.pitch) || !tiltValid(status.roll) ||
        !std::isfinite(status.frequencyGhz) || !std::isfinite(status.altitude)) {
        return std::nullopt;
    }

    radar::protocol::StatusData data;
    data.faults = status.faultCode;
    data.state = static_cast<quint8>(status.workState);
    data.range = status.detectionRange;

    data.insValid = status.insValid ? 1 : 0;
    data.simulated = status.simulationEnabled ? 1 : 0;
    data.stowed = status.retracted ? 1 : 0;
    data.moving = status.driving ? 1 : 0;

    data.longitude = status.longitude;
    data.latitude = status.latitude;
    data.altitude = status.altitude;

    data.yaw = status.yaw;
    data.pitch = status.pitch;
    data.roll = status.roll;
    data.frequency = status.frequencyGhz;

    data.antennaPower = static_cast<quint8>(status.antennaPower);
    data.silentStart = status.silenceStart;
    data.silentEnd = status.silenceEnd;

    return data;
}

radar::protocol::FrameHeader makeHeader(quint16 messageId, quint8 sequence,
                                        quint32 counter, quint64 timestampMs) {
    radar::protocol::FrameHeader header;
    header.deviceModel = 6000;
    header.timestamp = timestampMs;
    header.messageId = messageId;
    header.sequence = sequence;
    header.counter = counter;
    return header;
}

}  // namespace drone::services
