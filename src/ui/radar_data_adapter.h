#pragma once

#include "radar_protocol.h"
#include "view_types.h"

#include <QObject>
#include <QPointer>
#include <QString>

#include <atomic>

namespace radar::network {
class RadarService;
struct FrameMeta;
} // namespace radar::network

namespace radar::ui {

// B 的 protocol::TrackData / StatusData 与 D 的显示 DTO 之间的一一映射。
// 除时间戳与帧计数外不做任何字段改写，也不做单位换算。
TrackItem toTrackItem(const protocol::TrackData &data, const radar::network::FrameMeta &meta,
                      quint64 receivedWallMs);
StatusItem toStatusItem(const protocol::StatusData &data, const radar::network::FrameMeta &meta,
                        quint64 receivedWallMs);

// S1.5：订阅 B 的 RadarService Qt 信号（不再覆盖 std::function 回调）。
// 线程约定：本对象在 GUI 线程创建；B 的服务在通信 worker 线程。
// Qt::AutoConnection 跨线程自动排队，槽里只做 O(1) 映射与 emit。
class RadarDataAdapter : public QObject {
    Q_OBJECT
public:
    explicit RadarDataAdapter(QObject *parent = nullptr);
    ~RadarDataAdapter() override;

    // 幂等：重复 attach 先 detach；传 nullptr 等价于 detach。
    void attach(radar::network::RadarService *service);
    void detach();
    bool attached() const;

    // 绑定编号：每次 attach/detach 递增。
    // 连接时捕获当时的编号，槽内先核对"捕获编号 == 当前编号"再更新界面，
    // 用于过滤解绑前已排队、尚未投递的旧消息（契约 T2）。
    quint64 bindGeneration() const { return generation_; }

    // 帧龄统一用 B 的 FrameMeta 单调毫秒；界面显示墙钟用 TrackItem.receivedWallMs。
    quint64 lastTrackAtMs() const { return lastTrackAtMs_.load(); }
    quint64 lastStatusAtMs() const { return lastStatusAtMs_.load(); }
    quint32 trackCount() const { return trackCount_.load(); }
    quint32 statusCount() const { return statusCount_.load(); }

signals:
    void trackArrived(const radar::ui::TrackItem &item);
    void statusArrived(const radar::ui::StatusItem &item);
    // 通信异常文本（来源 B 的 errorOccurred；LinkInfo 属第二批，暂用降级显示）
    void linkIssue(const QString &text);
    // 异常后重新收到数据时发一次，用于把指示从"异常"切回"正常"
    void linkRecovered();

private:
    void handleTrack(const protocol::TrackData &data, const radar::network::FrameMeta &meta);
    void handleStatus(const protocol::StatusData &data, const radar::network::FrameMeta &meta);
    void handleError(const QString &text);

    QPointer<radar::network::RadarService> service_;
    QMetaObject::Connection trackConnection_;
    QMetaObject::Connection statusConnection_;
    QMetaObject::Connection errorConnection_;
    quint64 generation_ = 0;
    std::atomic<quint64> lastTrackAtMs_{0};
    std::atomic<quint64> lastStatusAtMs_{0};
    std::atomic<quint32> trackCount_{0};
    std::atomic<quint32> statusCount_{0};
    bool degraded_ = false;
};

} // namespace radar::ui
