#pragma once

#include "models/target_track.h"
#include "ui/view_types.h"

namespace radar::app {

inline ui::TrackItem toCourseView(const drone::TargetTrack &track) {
    ui::TrackItem item;
    item.trackId = track.trackId;
    item.insValid = 1;
    item.longitude = track.longitude;
    item.latitude = track.latitude;
    item.altitude = track.altitude;
    item.distance = track.distance;
    item.azimuth = track.azimuth;
    item.elevation = track.elevation;
    item.speed = track.speed;
    item.heading = track.heading;
    item.intensity = track.intensity;
    item.targetType = quint8(track.targetType);
    item.targetSize = quint8(track.targetSize);
    item.pointType = quint8(track.trackPointType);
    item.trackType = quint8(track.trackType);
    item.lostCount = track.lostCount;
    item.quality = track.quality;
    item.rawDistance = track.rawDistance;
    item.rawAzimuth = track.rawAzimuth;
    item.rawElevation = track.rawElevation;
    // Snapshot age is available in the review table, in the scenario clock domain.
    // RadarView's live aging uses wall-session steady time and must not consume it.
    return item;
}

} // namespace radar::app
