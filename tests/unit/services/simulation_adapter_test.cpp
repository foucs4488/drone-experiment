// simulation_adapter 单元测试
//
// 验证 C 模型 -> B 的 protocol::TrackData / StatusData 的字段映射，
// 并用 B 的 encodeTrack / parseTrack 做编解码往返。

#include "services/simulation_adapter.h"

#include <cmath>
#include <cstdio>

namespace {

using drone::GeoPoint;
using drone::RadarStatus;
using drone::TargetTrack;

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

TargetTrack sampleTrack() {
    TargetTrack track;
    track.trackId = 42;
    track.longitude = 120.123456789;
    track.latitude = 30.987654321;
    track.altitude = 321.5f;
    track.distance = 1234.5f;
    track.azimuth = 45.25f;
    track.elevation = 12.5f;
    track.speed = 33.0f;
    track.heading = 90.5f;
    track.intensity = -12.0f;
    track.targetType = drone::TargetType::FixedWingUav;
    track.targetSize = drone::TargetSize::Medium;
    track.trackPointType = drone::TrackPointType::Detected;
    track.trackType = drone::TrackType::Search;
    track.lostCount = 0;
    track.quality = 87;
    track.rawDistance = 1240.0f;
    track.rawAzimuth = 45.0f;
    track.rawElevation = 12.0f;
    return track;
}

RadarStatus sampleStatus() {
    RadarStatus status;
    status.faultCode = {1, 0, 2, 0};
    status.workState = drone::RadarWorkState::Search;
    status.detectionRange = 50000;
    status.insValid = true;
    status.simulationEnabled = false;
    status.retracted = false;
    status.driving = true;
    status.longitude = 120.0;
    status.latitude = 30.0;
    status.altitude = 50.0f;
    status.yaw = 359.5f;
    status.pitch = -1.5f;
    status.roll = 2.5f;
    status.frequencyGhz = 15.8f;
    status.antennaPower = drone::AntennaPowerMode::ReceiveOnly;
    status.silenceStart = 1000;
    status.silenceEnd = 2000;
    return status;
}

}  // namespace

int main() {
    const GeoPoint radar{30.0, 120.0, 50.0};

    // 0. 帧头构造
    {
        const auto header = drone::services::makeHeader(0x3001, 7, 123, 1700000000000ULL);
        checkTrue("header: device model", header.deviceModel == 6000);
        checkTrue("header: message id", header.messageId == 0x3001);
        checkTrue("header: sequence", header.sequence == 7);
        checkTrue("header: counter", header.counter == 123);
        checkTrue("header: timestamp", header.timestamp == 1700000000000ULL);
        checkTrue("header: external ids zero",
                  header.externalMessageId == 0 && header.deviceId == 0 &&
                      header.externalDeviceId == 0);
    }

    // 1. 航迹字段映射
    {
        const TargetTrack track = sampleTrack();
        const auto data = drone::services::toTrackData(track, radar, true);
        checkTrue("track: converted", data.has_value());
        if (data) {
            checkTrue("track: ins valid", data->insValid == 1);
            checkTrue("track: radar lon", data->radarLongitude == radar.longitudeDeg);
            checkTrue("track: radar lat", data->radarLatitude == radar.latitudeDeg);
            checkTrue("track: trackId", data->trackId == 42);
            checkTrue("track: longitude", data->longitude == track.longitude);
            checkTrue("track: latitude", data->latitude == track.latitude);
            checkTrue("track: altitude", data->altitude == track.altitude);
            checkTrue("track: distance", data->distance == track.distance);
            checkTrue("track: azimuth", data->azimuth == track.azimuth);
            checkTrue("track: elevation", data->elevation == track.elevation);
            checkTrue("track: speed", data->speed == track.speed);
            checkTrue("track: heading", data->heading == track.heading);
            checkTrue("track: intensity", data->intensity == track.intensity);
            checkTrue("track: type", data->targetType == 2);
            checkTrue("track: size", data->targetSize == 1);
            checkTrue("track: point type", data->pointType == 0);
            checkTrue("track: track type", data->trackType == 1);
            checkTrue("track: quality", data->quality == 87);
            checkTrue("track: raw distance", data->rawDistance == track.rawDistance);
            checkTrue("track: raw azimuth", data->rawAzimuth == track.rawAzimuth);
            checkTrue("track: raw elevation", data->rawElevation == track.rawElevation);
        }
    }

    // 2. 航迹编码/解码往返
    {
        const TargetTrack track = sampleTrack();
        const auto data = drone::services::toTrackData(track, radar, false);
        checkTrue("track roundtrip: converted", data.has_value());
        if (data) {
            radar::protocol::FrameHeader header;
            header.sequence = 7;
            header.counter = 123;
            QString error;
            const QByteArray bytes = radar::protocol::encodeTrack(*data, header, &error);
            checkTrue("track roundtrip: encoded", !bytes.isEmpty());
            const auto frame = radar::protocol::decodeFrame(bytes, &error);
            checkTrue("track roundtrip: frame", frame.has_value());
            if (frame) {
                const auto parsed = radar::protocol::parseTrack(*frame, &error);
                checkTrue("track roundtrip: parsed", parsed.has_value());
                if (parsed) {
                    checkTrue("track roundtrip: id", parsed->trackId == track.trackId);
                    checkTrue("track roundtrip: lon", parsed->longitude == track.longitude);
                    checkTrue("track roundtrip: lat", parsed->latitude == track.latitude);
                    checkTrue("track roundtrip: distance",
                              parsed->distance == track.distance);
                    checkTrue("track roundtrip: azimuth", parsed->azimuth == track.azimuth);
                    checkTrue("track roundtrip: quality", parsed->quality == track.quality);
                    checkTrue("track roundtrip: ins valid", parsed->insValid == 0);
                }
            }
        }
    }

    // 3. 非法航迹字段
    {
        TargetTrack track = sampleTrack();
        track.azimuth = 360.0f;
        checkTrue("track: azimuth 360 rejected",
                  !drone::services::toTrackData(track, radar, true).has_value());

        track = sampleTrack();
        track.latitude = 91.0;
        checkTrue("track: latitude 91 rejected",
                  !drone::services::toTrackData(track, radar, true).has_value());

        track = sampleTrack();
        track.quality = 101;
        checkTrue("track: quality 101 rejected",
                  !drone::services::toTrackData(track, radar, true).has_value());

        track = sampleTrack();
        track.elevation = 91.0f;
        checkTrue("track: elevation 91 rejected",
                  !drone::services::toTrackData(track, radar, true).has_value());
    }

    // 4. 状态字段映射
    {
        const RadarStatus status = sampleStatus();
        const auto data = drone::services::toStatusData(status);
        checkTrue("status: converted", data.has_value());
        if (data) {
            checkTrue("status: fault 0", data->faults[0] == 1);
            checkTrue("status: fault 2", data->faults[2] == 2);
            checkTrue("status: state", data->state == 0x14);
            checkTrue("status: range", data->range == 50000);
            checkTrue("status: ins", data->insValid == 1);
            checkTrue("status: simulated", data->simulated == 0);
            checkTrue("status: stowed", data->stowed == 0);
            checkTrue("status: moving", data->moving == 1);
            checkTrue("status: yaw", data->yaw == status.yaw);
            checkTrue("status: pitch", data->pitch == status.pitch);
            checkTrue("status: roll", data->roll == status.roll);
            checkTrue("status: frequency", data->frequency == status.frequencyGhz);
            checkTrue("status: antenna", data->antennaPower == 1);
            checkTrue("status: silent start", data->silentStart == 1000);
            checkTrue("status: silent end", data->silentEnd == 2000);
        }
    }

    // 5. 状态编码/解码往返
    {
        const RadarStatus status = sampleStatus();
        const auto data = drone::services::toStatusData(status);
        checkTrue("status roundtrip: converted", data.has_value());
        if (data) {
            radar::protocol::FrameHeader header;
            header.sequence = 3;
            QString error;
            const QByteArray bytes = radar::protocol::encodeStatus(*data, header, &error);
            checkTrue("status roundtrip: encoded", !bytes.isEmpty());
            const auto frame = radar::protocol::decodeFrame(bytes, &error);
            checkTrue("status roundtrip: frame", frame.has_value());
            if (frame) {
                const auto parsed = radar::protocol::parseStatus(*frame, &error);
                checkTrue("status roundtrip: parsed", parsed.has_value());
                if (parsed) {
                    checkTrue("status roundtrip: state", parsed->state == 0x14);
                    checkTrue("status roundtrip: range", parsed->range == 50000);
                    checkTrue("status roundtrip: yaw", parsed->yaw == status.yaw);
                    checkTrue("status roundtrip: pitch", parsed->pitch == status.pitch);
                    checkTrue("status roundtrip: faults", parsed->faults == status.faultCode);
                }
            }
        }
    }

    // 6. 非法状态字段
    {
        RadarStatus status = sampleStatus();
        status.yaw = 360.0f;
        checkTrue("status: yaw 360 rejected",
                  !drone::services::toStatusData(status).has_value());

        status = sampleStatus();
        status.latitude = 91.0;
        checkTrue("status: latitude 91 rejected",
                  !drone::services::toStatusData(status).has_value());
    }

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
