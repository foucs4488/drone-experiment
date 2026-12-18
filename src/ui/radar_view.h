#pragma once

#include "symbol_style.h"
#include "view_types.h"

#include <QColor>
#include <QHash>
#include <QPointF>
#include <QSet>
#include <QTimer>
#include <QVector>
#include <QWidget>
#include <optional>

class QPainter;

namespace radar::ui {

// S2：PPI 底图（圆形边界、距离环、方位刻度、量程、极坐标映射）。
// S3：目标符号层（批号、类型图标、实心/空心、质量弧、丢失渐隐、尾迹、选中高亮、扫描线）。
class RadarView : public QWidget {
    Q_OBJECT
public:
    explicit RadarView(QWidget *parent = nullptr);

    float maxRangeMeters() const { return maxRangeM_; }

    // 水平极坐标（米 / 度，0 度 = 正北，顺时针）→ 控件坐标
    QPointF mapToScreen(float distanceM, float azimuthDeg) const;
    // 航迹投影，位置非法或超出当前水平量程时返回空值。
    std::optional<QPointF> trackScreenPosition(const TrackItem &track) const;
    // 控件坐标 → 水平极坐标；圆外返回 false。
    bool polarAt(const QPointF &widgetPos, float *distanceM, float *azimuthDeg) const;

    // S2 自测：在指定 (距离 m, 方位 deg) 画十字标记
    void setProbes(const QVector<QPointF> &distanceAzimuth);
    void clearProbes();

    // S3：整体替换待显示目标（帧龄用 TrackItem::receivedAtMs 计算，0 视为"新鲜"）
    void setTracks(const QVector<TrackItem> &tracks);
    const QVector<TrackItem> &tracks() const { return tracks_; }

    // S3：扫描线方位（0~360，正北顺时针）；sweepVisible 控制显隐
    void setSweepAzimuth(float azimuthDeg);
    void setSweepVisible(bool visible);

    // S3：选中目标（trackId 0 表示无选中）
    void setSelectedTrack(quint16 trackId);
    quint16 selectedTrack() const { return selectedTrack_; }
    void setHighlightedTracks(const QSet<quint16> &ids);
    const QSet<quint16> &highlightedTracks() const { return highlightedTracks_; }
    void setObservationColors(const QHash<quint16, QColor> &colors);

public slots:
    void setMaxRangeMeters(float meters);
    void zoomRange(bool zoomIn);

signals:
    void maxRangeChanged(float meters);
    // S4：鼠标左键命中拾取；点在圆内无目标时发 0（清除选中），点在圆外不发
    void trackClicked(quint16 trackId);

protected:
    void paintEvent(QPaintEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    QPointF centerPoint() const;
    qreal circleRadius() const;
    float ringStep() const;

    void paintBase(QPainter &painter);
    void paintGrid(QPainter &painter);
    void paintTicks(QPainter &painter);
    void paintSweep(QPainter &painter);
    void paintTracks(QPainter &painter);
    void paintProbes(QPainter &painter);
    void paintRangeReadout(QPainter &painter);

    float maxRangeM_ = 5000.0f;
    QVector<QPointF> probes_;

    QVector<TrackItem> tracks_;
    QHash<quint16, SymbolStyle::TrailBuffer> trails_;
    QTimer agingTimer_;
    float sweepAzimuthDeg_ = 0.0f;
    bool sweepVisible_ = false;
    quint16 selectedTrack_ = 0;
    QSet<quint16> highlightedTracks_;
    QHash<quint16, QColor> observationColors_;
};

} // namespace radar::ui
