#pragma once

#include "radar_protocol.h"
#include "view_types.h"

#include <QElapsedTimer>
#include <QObject>
#include <QString>

#include <atomic>

namespace radar::network {
class RadarService;
}

namespace radar::ui {

// B 的 protocol::TrackData / StatusData 与 D 的显示 DTO 之间的一一映射。
// 除 receivedAtMs 外不做任何字段改写，也不做单位换算。
TrackItem toTrackItem(const protocol::TrackData &data, quint64 receivedAtMs);
StatusItem toStatusItem(const protocol::StatusData &data, quint64 receivedAtMs);

// S1：把 B 的 std::function 回调转成 Qt 信号，并补上 receivedAt 时间戳。
// 只覆盖 onTrack / onStatus / onError 三个回调，不触碰 B 的 onCommand / onCommandState。
class RadarDataAdapter : public QObject {
    Q_OBJECT
public:
    explicit RadarDataAdapter(QObject *parent = nullptr);
    ~RadarDataAdapter() override;

    // 绑定 B 的服务对象；重复 attach 会先 detach。传 nullptr 等价于 detach。
    void attach(radar::network::RadarService *service);
    void detach();
    bool attached() const { return service_ != nullptr; }

    quint64 lastTrackAtMs() const { return lastTrackAtMs_.load(); }
    quint64 lastStatusAtMs() const { return lastStatusAtMs_.load(); }
    quint32 trackCount() const { return trackCount_.load(); }
    quint32 statusCount() const { return statusCount_.load(); }

signals:
    void trackArrived(const radar::ui::TrackItem &item);
    void statusArrived(const radar::ui::StatusItem &item);
    // 通信异常文本（来源 B 的 onError，D3 只能先做"最近错误"指示）
    void linkIssue(const QString &text);
    // 异常后重新收到数据时发一次，用于把指示从"异常"切回"正常"
    void linkRecovered();

private:
    quint64 nowMs() const;

    radar::network::RadarService *service_ = nullptr;
    QElapsedTimer clock_;
    std::atomic<quint64> lastTrackAtMs_{0};
    std::atomic<quint64> lastStatusAtMs_{0};
    std::atomic<quint32> trackCount_{0};
    std::atomic<quint32> statusCount_{0};
    bool degraded_ = false;
};

} // namespace radar::ui
