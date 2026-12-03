#include "radar_data_adapter.h"

#include "radar_service.h"

#include <QDateTime>
#include <QThread>

namespace radar::ui {

TrackItem toTrackItem(const protocol::TrackData &data, const radar::network::FrameMeta &meta,
                      quint64 receivedWallMs) {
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
    item.receivedAtMs = static_cast<quint64>(meta.receivedAtMs);
    item.receivedWallMs = receivedWallMs;
    item.counter = meta.counter;
    item.sequence = meta.sequence;
    return item;
}

StatusItem toStatusItem(const protocol::StatusData &data, const radar::network::FrameMeta &meta,
                        quint64 receivedWallMs) {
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
    item.receivedAtMs = static_cast<quint64>(meta.receivedAtMs);
    item.receivedWallMs = receivedWallMs;
    item.counter = meta.counter;
    item.sequence = meta.sequence;
    return item;
}

RadarDataAdapter::RadarDataAdapter(QObject *parent) : QObject(parent) {
    qRegisterMetaType<radar::ui::TrackItem>("radar::ui::TrackItem");
    qRegisterMetaType<radar::ui::StatusItem>("radar::ui::StatusItem");
    // B 已在 RadarService 构造函数里注册协议元类型；这里不再重复依赖。
}

RadarDataAdapter::~RadarDataAdapter() {
    detach();
}

bool RadarDataAdapter::attached() const {
    return !service_.isNull();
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
    ++generation_;
    const quint64 token = generation_;

    // Qt::AutoConnection：服务在 worker 线程时自动转为排队投递；
    // 绑定编号守卫过滤"解绑前已排队、尚未投递"的旧消息（契约 T2）。
    trackConnection_ = QObject::connect(service, &radar::network::RadarService::trackReceived, this,
                     [this, token](const protocol::TrackData &data,
                                   const radar::network::FrameMeta &meta) {
                         if (token != generation_ || service_ == nullptr) {
                             return;
                         }
                         handleTrack(data, meta);
                     },
                     Qt::AutoConnection);

    statusConnection_ = QObject::connect(service, &radar::network::RadarService::statusReceived, this,
                     [this, token](const protocol::StatusData &data,
                                   const radar::network::FrameMeta &meta) {
                         if (token != generation_ || service_ == nullptr) {
                             return;
                         }
                         handleStatus(data, meta);
                     },
                     Qt::AutoConnection);

    errorConnection_ = QObject::connect(service, &radar::network::RadarService::errorOccurred, this,
                     [this, token](const QString &text) {
                         if (token != generation_ || service_ == nullptr) {
                             return;
                         }
                         handleError(text);
                     },
                     Qt::AutoConnection);
}

void RadarDataAdapter::detach() {
    if (service_ == nullptr) {
        return;
    }
    QObject::disconnect(trackConnection_);
    QObject::disconnect(statusConnection_);
    QObject::disconnect(errorConnection_);
    ++generation_;
    service_ = nullptr;
}

void RadarDataAdapter::handleTrack(const protocol::TrackData &data,
                                   const radar::network::FrameMeta &meta) {
    Q_ASSERT(QThread::currentThread() == thread());
    const quint64 wall = static_cast<quint64>(QDateTime::currentMSecsSinceEpoch());
    lastTrackAtMs_.store(static_cast<quint64>(meta.receivedAtMs));
    trackCount_.fetch_add(1);
    emit trackArrived(toTrackItem(data, meta, wall));
    if (degraded_) {
        degraded_ = false;
        emit linkRecovered();
    }
}

void RadarDataAdapter::handleStatus(const protocol::StatusData &data,
                                    const radar::network::FrameMeta &meta) {
    Q_ASSERT(QThread::currentThread() == thread());
    const quint64 wall = static_cast<quint64>(QDateTime::currentMSecsSinceEpoch());
    lastStatusAtMs_.store(static_cast<quint64>(meta.receivedAtMs));
    statusCount_.fetch_add(1);
    emit statusArrived(toStatusItem(data, meta, wall));
    if (degraded_) {
        degraded_ = false;
        emit linkRecovered();
    }
}

void RadarDataAdapter::handleError(const QString &text) {
    Q_ASSERT(QThread::currentThread() == thread());
    degraded_ = true;
    emit linkIssue(text);
}

} // namespace radar::ui
