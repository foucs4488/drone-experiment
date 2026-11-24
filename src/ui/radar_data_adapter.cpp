#include "radar_data_adapter.h"

#include "radar_service.h"

#include <QMetaType>

namespace radar::ui {

TrackItem toTrackItem(const protocol::TrackData &data, quint64 receivedAtMs) {
    TrackItem item;
    item.trackId = data.trackId;
    item.insValid = data.insValid;
    item.longitude = data.longitude;
    item.latitude = data.latitude;
    item.altitude = data.altitude;
    item.distance = data.distance;
    item.azimuth = data.azimuth;
    item.elevation = data.elevation;
    item.speed = data.speed;
    item.heading = data.heading;
    item.intensity = data.intensity;
    item.targetType = data.targetType;
    item.targetSize = data.targetSize;
    item.pointType = data.pointType;
    item.trackType = data.trackType;
    item.lostCount = data.lostCount;
    item.quality = data.quality;
    item.rawDistance = data.rawDistance;
    item.rawAzimuth = data.rawAzimuth;
    item.rawElevation = data.rawElevation;
    item.receivedAtMs = receivedAtMs;
    return item;
}

StatusItem toStatusItem(const protocol::StatusData &data, quint64 receivedAtMs) {
    StatusItem item;
    item.faults = data.faults;
    item.state = data.state;
    item.rangeM = data.range;
    item.insValid = data.insValid;
    item.simulated = data.simulated;
    item.stowed = data.stowed;
    item.moving = data.moving;
    item.longitude = data.longitude;
    item.latitude = data.latitude;
    item.altitude = data.altitude;
    item.yaw = data.yaw;
    item.pitch = data.pitch;
    item.roll = data.roll;
    item.frequencyGHz = data.frequency;
    item.antennaPower = data.antennaPower;
    item.silentStartHundredths = data.silentStart;
    item.silentEndHundredths = data.silentEnd;
    item.receivedAtMs = receivedAtMs;
    return item;
}

RadarDataAdapter::RadarDataAdapter(QObject *parent) : QObject(parent) {
    qRegisterMetaType<radar::ui::TrackItem>("radar::ui::TrackItem");
    qRegisterMetaType<radar::ui::StatusItem>("radar::ui::StatusItem");
    clock_.start();
}

RadarDataAdapter::~RadarDataAdapter() {
    detach();
}

quint64 RadarDataAdapter::nowMs() const {
    return static_cast<quint64>(clock_.elapsed());
}

void RadarDataAdapter::attach(radar::network::RadarService *service) {
    if (service_ == service) {
        return;
    }
    detach();
    if (service == nullptr) {
        return;
    }
    service_ = service;

    // B 的回调在 RadarService 所属线程执行；这里只做映射和 emit，不做任何耗时工作。
    service->onTrack = [this](const protocol::TrackData &data) {
        const quint64 at = nowMs();
        lastTrackAtMs_.store(at);
        trackCount_.fetch_add(1);
        emit trackArrived(toTrackItem(data, at));
        if (degraded_) {
            degraded_ = false;
            emit linkRecovered();
        }
    };

    service->onStatus = [this](const protocol::StatusData &data) {
        const quint64 at = nowMs();
        lastStatusAtMs_.store(at);
        statusCount_.fetch_add(1);
        emit statusArrived(toStatusItem(data, at));
        if (degraded_) {
            degraded_ = false;
            emit linkRecovered();
        }
    };

    service->onError = [this](const QString &text) {
        degraded_ = true;
        emit linkIssue(text);
    };
}

void RadarDataAdapter::detach() {
    if (service_ == nullptr) {
        return;
    }
    // 只清掉本适配层挂上的三个回调，B 的 onCommand / onCommandState 保持原样。
    service_->onTrack = nullptr;
    service_->onStatus = nullptr;
    service_->onError = nullptr;
    service_ = nullptr;
}

} // namespace radar::ui
