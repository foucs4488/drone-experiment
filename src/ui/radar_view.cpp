#include "radar_view.h"

#include "ppi_geometry.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPaintEvent>
#include <QPainter>
#include <QPen>
#include <QSizePolicy>
#include <QWheelEvent>
#include <algorithm>
#include <limits>

namespace radar::ui {
namespace {

const QColor kBackground(11, 16, 18);
const QColor kDisc(16, 24, 26);
const QColor kRim(58, 110, 100);
const QColor kRing(44, 84, 78);
const QColor kTick(70, 120, 110);
const QColor kText(150, 206, 190);
const QColor kAccent(232, 186, 96);
const QColor kProbe(232, 120, 88);

const float kRangePresets[] = {1000.0f, 2000.0f, 5000.0f, 10000.0f,
                               20000.0f, 50000.0f};
const int kRangePresetCount = static_cast<int>(sizeof(kRangePresets) / sizeof(kRangePresets[0]));

QString formatDistance(float meters) {
    if (meters >= 1000.0f) {
        const double km = meters / 1000.0;
        return km >= 10.0 ? QStringLiteral("%1 km").arg(km, 0, 'f', 0)
                          : QStringLiteral("%1 km").arg(km, 0, 'f', 1);
    }
    return QStringLiteral("%1 m").arg(static_cast<int>(meters));
}

} // namespace

RadarView::RadarView(QWidget *parent) : QWidget(parent) {
    setMinimumSize(320, 320);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAutoFillBackground(false);
    setFocusPolicy(Qt::StrongFocus);
}

QPointF RadarView::centerPoint() const {
    return QPointF(width() / 2.0, height() / 2.0);
}

// 半径预留 34px：外圈刻度数字画在圆外，避免被窗口裁掉。
qreal RadarView::circleRadius() const {
    return std::min(width(), height()) / 2.0 - 34.0;
}

float RadarView::ringStep() const {
    return PpiGeometry::niceStep(maxRangeM_, 5);
}

QPointF RadarView::mapToScreen(float distanceM, float azimuthDeg) const {
    return PpiGeometry::toScreen(distanceM, azimuthDeg, centerPoint(), circleRadius(),
                                 maxRangeM_);
}

bool RadarView::polarAt(const QPointF &widgetPos, float *distanceM, float *azimuthDeg) const {
    const qreal radius = circleRadius();
    const QPointF center = centerPoint();
    const double offset =
        std::hypot(widgetPos.x() - center.x(), widgetPos.y() - center.y());
    if (radius <= 0.0 || offset > radius) {
        return false;
    }
    if (distanceM) {
        *distanceM = PpiGeometry::distanceFromScreen(widgetPos, center, radius, maxRangeM_);
    }
    if (azimuthDeg) {
        *azimuthDeg = PpiGeometry::azimuthFromScreen(widgetPos, center);
    }
    return true;
}

void RadarView::setProbes(const QVector<QPointF> &distanceAzimuth) {
    probes_ = distanceAzimuth;
    update();
}

void RadarView::clearProbes() {
    probes_.clear();
    update();
}

void RadarView::setMaxRangeMeters(float meters) {
    if (meters <= 0.0f || qFuzzyCompare(meters, maxRangeM_)) {
        return;
    }
    maxRangeM_ = meters;
    emit maxRangeChanged(maxRangeM_);
    update();
}

void RadarView::zoomRange(bool zoomIn) {
    int nearest = 0;
    float bestDiff = std::numeric_limits<float>::max();
    for (int i = 0; i < kRangePresetCount; ++i) {
        const float diff = std::abs(kRangePresets[i] - maxRangeM_);
        if (diff < bestDiff) {
            bestDiff = diff;
            nearest = i;
        }
    }
    int target = nearest + (zoomIn ? -1 : 1);
    target = std::clamp(target, 0, kRangePresetCount - 1);
    setMaxRangeMeters(kRangePresets[target]);
}

void RadarView::wheelEvent(QWheelEvent *event) {
    if (event->angleDelta().y() == 0) {
        QWidget::wheelEvent(event);
        return;
    }
    zoomRange(event->angleDelta().y() > 0);
    event->accept();
}

void RadarView::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(rect(), kBackground);

    if (circleRadius() <= 8.0) {
        return;
    }
    paintBase(painter);
    paintGrid(painter);
    paintTicks(painter);
    paintProbes(painter);
    paintRangeReadout(painter);
}

void RadarView::paintBase(QPainter &painter) {
    const QPointF center = centerPoint();
    const qreal radius = circleRadius();

    painter.setPen(QPen(kRim, 2.0));
    painter.setBrush(kDisc);
    painter.drawEllipse(center, radius, radius);

    // 十字基线：0/90/180/270，弱化显示，帮助判读方位
    painter.setPen(QPen(kRing, 1.0, Qt::DashLine));
    painter.drawLine(QPointF(center.x(), center.y() - radius),
                     QPointF(center.x(), center.y() + radius));
    painter.drawLine(QPointF(center.x() - radius, center.y()),
                     QPointF(center.x() + radius, center.y()));

    // 圆心本机标记
    painter.setPen(Qt::NoPen);
    painter.setBrush(kAccent);
    painter.drawEllipse(center, 3.0, 3.0);
}

void RadarView::paintGrid(QPainter &painter) {
    const QPointF center = centerPoint();
    const qreal radius = circleRadius();
    const float step = ringStep();
    if (step <= 0.0f) {
        return;
    }

    QFont labelFont = painter.font();
    labelFont.setPixelSize(11);
    const QFontMetricsF metrics(labelFont);

    painter.setPen(QPen(kRing, 1.0));
    painter.setFont(labelFont);
    const double labelRad = qDegreesToRadians(45.0);
    for (float distance = step; distance <= maxRangeM_ + 0.5f; distance += step) {
        const qreal ringRadius =
            radius * std::min(1.0, static_cast<double>(distance) / maxRangeM_);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(kRing, 1.0));
        painter.drawEllipse(center, ringRadius, ringRadius);

        // 环标签沿 45° 方向放置：该方向没有 30° 整数刻度数字，冲突最少
        const QString text = formatDistance(distance);
        const QPointF anchor(center.x() + ringRadius * std::sin(labelRad),
                             center.y() - ringRadius * std::cos(labelRad));
        const QRectF box(anchor.x() + 6.0, anchor.y() - metrics.height() / 2.0,
                         metrics.horizontalAdvance(text) + 8.0, metrics.height());
        painter.fillRect(box.adjusted(-3.0, -1.0, 3.0, 1.0), QColor(11, 16, 18, 220));
        painter.setPen(kText);
        painter.drawText(box, Qt::AlignLeft | Qt::AlignVCenter, text);
    }
}

void RadarView::paintTicks(QPainter &painter) {
    const QPointF center = centerPoint();
    const qreal radius = circleRadius();

    QFont tickFont = painter.font();
    tickFont.setPixelSize(11);
    QFont northFont = tickFont;
    northFont.setBold(true);
    northFont.setPixelSize(13);

    for (int deg = 0; deg < 360; deg += 10) {
        const bool major = (deg % 30 == 0);
        const qreal inner = radius - (major ? 14.0 : 7.0);
        const QPointF outer = PpiGeometry::toScreen(
            maxRangeM_, static_cast<float>(deg), center, radius, maxRangeM_);
        const QPointF start = PpiGeometry::toScreen(
            maxRangeM_ * (inner / radius), static_cast<float>(deg), center, radius, maxRangeM_);

        painter.setPen(QPen(major ? kTick : kRing, major ? 1.6 : 1.0));
        painter.drawLine(start, outer);

        if (!major) {
            continue;
        }
        // 刻度数字放在圆外：直接用半径 + 16 的极坐标，避免 toScreen 的 0~1 夹取
        const double rad = qDegreesToRadians(static_cast<double>(deg));
        const qreal labelR = radius + 16.0;
        const QPointF labelPos(center.x() + labelR * std::sin(rad),
                               center.y() - labelR * std::cos(rad));
        const QRectF box(labelPos.x() - 16.0, labelPos.y() - 8.0, 32.0, 16.0);
        if (deg == 0) {
            painter.setFont(northFont);
            painter.setPen(kAccent);
            painter.drawText(box, Qt::AlignCenter, QStringLiteral("N"));
        } else {
            painter.setFont(tickFont);
            painter.setPen(kText);
            painter.drawText(box, Qt::AlignCenter, QString::number(deg));
        }
    }
}

void RadarView::paintProbes(QPainter &painter) {
    if (probes_.isEmpty()) {
        return;
    }
    QFont probeFont = painter.font();
    probeFont.setPixelSize(10);

    for (const QPointF &probe : probes_) {
        const QPointF pos = mapToScreen(static_cast<float>(probe.x()),
                                        static_cast<float>(probe.y()));
        painter.setPen(QPen(kProbe, 1.4));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(pos, 6.0, 6.0);
        painter.drawLine(QPointF(pos.x() - 8.0, pos.y()), QPointF(pos.x() + 8.0, pos.y()));
        painter.drawLine(QPointF(pos.x(), pos.y() - 8.0), QPointF(pos.x(), pos.y() + 8.0));

        painter.setFont(probeFont);
        painter.setPen(kProbe);
        const QString text = QStringLiteral("%1°").arg(static_cast<int>(probe.y()));
        painter.drawText(QRectF(pos.x() + 9.0, pos.y() - 12.0, 40.0, 14.0),
                         Qt::AlignLeft | Qt::AlignVCenter, text);
    }
}

void RadarView::paintRangeReadout(QPainter &painter) {
    QFont readoutFont = painter.font();
    readoutFont.setPixelSize(11);
    painter.setFont(readoutFont);
    painter.setPen(kText);
    const QString text = QStringLiteral("量程 %1  ·  环距 %2  ·  滚轮切换量程")
                             .arg(formatDistance(maxRangeM_), formatDistance(ringStep()));
    painter.drawText(QRectF(0.0, height() - 22.0, width(), 18.0),
                     Qt::AlignHCenter | Qt::AlignVCenter, text);
}

} // namespace radar::ui
