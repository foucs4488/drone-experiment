#pragma once

#include <QPointF>
#include <QVector>
#include <QWidget>

class QPainter;

namespace radar::ui {

// S2：PPI 底图（圆形边界、距离环、方位刻度、量程、极坐标映射）。
// 目标符号层（S3）复用 mapToScreen / polarAt，不另写一套映射。
class RadarView : public QWidget {
    Q_OBJECT
public:
    explicit RadarView(QWidget *parent = nullptr);

    float maxRangeMeters() const { return maxRangeM_; }

    // 极坐标（米 / 度，0 度 = 正北，顺时针）→ 控件坐标
    QPointF mapToScreen(float distanceM, float azimuthDeg) const;
    // 控件坐标 → 极坐标；点在圆外时距离夹到量程上限
    bool polarAt(const QPointF &widgetPos, float *distanceM, float *azimuthDeg) const;

    // S2 自测：在指定 (距离 m, 方位 deg) 画十字标记
    void setProbes(const QVector<QPointF> &distanceAzimuth);
    void clearProbes();

public slots:
    void setMaxRangeMeters(float meters);
    void zoomRange(bool zoomIn);

signals:
    void maxRangeChanged(float meters);

protected:
    void paintEvent(QPaintEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    QPointF centerPoint() const;
    qreal circleRadius() const;
    float ringStep() const;

    void paintBase(QPainter &painter);
    void paintGrid(QPainter &painter);
    void paintTicks(QPainter &painter);
    void paintProbes(QPainter &painter);
    void paintRangeReadout(QPainter &painter);

    float maxRangeM_ = 5000.0f;
    QVector<QPointF> probes_;
};

} // namespace radar::ui
