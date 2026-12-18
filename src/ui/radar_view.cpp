#include "radar_view.h"
#include <QSet>

#include "ppi_geometry.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QLineF>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QSizePolicy>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <limits>

namespace radar::ui {
namespace {

const QColor kBackground(12, 21, 39);
const QColor kDisc(15, 26, 47);
const QColor kRim(53, 93, 117);
const QColor kRing(42, 58, 82);
const QColor kTick(77, 112, 140);
const QColor kText(148, 171, 197);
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

std::optional<float> trackGroundRange(const TrackItem &track) {
    if (!std::isfinite(track.azimuth) || track.azimuth < 0.0f || track.azimuth > 360.0f) {
        return std::nullopt;
    }
    return PpiGeometry::horizontalRange(track.distance, track.elevation);
}

} // namespace

RadarView::RadarView(QWidget *parent) : QWidget(parent) {
    setProperty("workspaceCanvas", true);
    setMinimumSize(320, 320);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAutoFillBackground(false);
    setFocusPolicy(Qt::StrongFocus);
    agingTimer_.setInterval(100);
    connect(&agingTimer_, &QTimer::timeout, this, [this] {
        const quint64 now = SymbolStyle::monotonicNowMs();
        const bool stillChanging = std::any_of(tracks_.cbegin(), tracks_.cend(), [now](const TrackItem &track) {
            return track.receivedAtMs != 0 && track.receivedAtMs <= now &&
                   now - track.receivedAtMs < SymbolStyle::kStaleMs + SymbolStyle::kFadeMs;
        }) || std::any_of(trails_.cbegin(), trails_.cend(), [now](const auto &trail) {
            return !trail.empty() && now - trail.last().atMs <= SymbolStyle::kTrailMaxAgeMs;
        });
        update();
        if (!stillChanging) {
            agingTimer_.stop();
        }
    });
}

QPointF RadarView::centerPoint() const {
    return QPointF(width() / 2.0, height() / 2.0);
}

// 外圈刻度使用四边留白，底部另留量程读数的空间。
qreal RadarView::circleRadius() const {
    constexpr qreal tickMargin = 34.0;
    constexpr qreal readoutMargin = 16.0;
    return std::min(width() / 2.0 - tickMargin, height() / 2.0 - tickMargin - readoutMargin);
}

float RadarView::ringStep() const {
    return PpiGeometry::niceStep(maxRangeM_, 5);
}

QPointF RadarView::mapToScreen(float distanceM, float azimuthDeg) const {
    return PpiGeometry::toScreen(distanceM, azimuthDeg, centerPoint(), circleRadius(),
                                 maxRangeM_);
}

std::optional<QPointF> RadarView::trackScreenPosition(const TrackItem &track) const {
    const auto range = trackGroundRange(track);
    if (!range || *range > maxRangeM_) {
        return std::nullopt;
    }
    return mapToScreen(*range, track.azimuth);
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
    if (!std::isfinite(meters) || meters <= 0.0f || qFuzzyCompare(meters, maxRangeM_)) {
        return;
    }
    maxRangeM_ = meters;
    emit maxRangeChanged(maxRangeM_);
    update();
}

// --- S3：目标数据、扫描线、选中 ---

void RadarView::setTracks(const QVector<TrackItem> &tracks) {
    const quint64 now = SymbolStyle::monotonicNowMs();
    QSet<quint16> activeIds;
    for (const TrackItem &t : tracks) {
        const auto range = trackGroundRange(t);
        if (!range) {
            continue;
        }
        activeIds.insert(t.trackId);
        SymbolStyle::TrailBuffer &trail = trails_[t.trackId];
        if (!trail.empty() && now - trail.last().atMs > SymbolStyle::kTrailMaxAgeMs) {
            trail.clear();
        }
        if (t.lostCount == 0) {
            const QPointF current = PpiGeometry::planarOffset(*range, t.azimuth);
            if (trail.empty() || QLineF(current, PpiGeometry::planarOffset(
                    trail.last().distanceM, trail.last().azimuthDeg)).length() > 0.5) {
                trail.add(*range, t.azimuth, now);
            }
        }
    }
    for (auto it = trails_.begin(); it != trails_.end();) {
        it = activeIds.contains(it.key()) ? std::next(it) : trails_.erase(it);
    }
    tracks_ = tracks;
    if (!tracks_.isEmpty() && !agingTimer_.isActive()) {
        agingTimer_.start();
    }
    update();
}

void RadarView::setSweepAzimuth(float azimuthDeg) {
    sweepAzimuthDeg_ = PpiGeometry::normalizedAzimuth(azimuthDeg);
    update();
}

void RadarView::setSweepVisible(bool visible) {
    if (sweepVisible_ == visible) {
        return;
    }
    sweepVisible_ = visible;
    update();
}

void RadarView::setHighlightedTracks(const QSet<quint16> &ids) {
    if (highlightedTracks_ == ids) return;
    highlightedTracks_ = ids;
    update();
}

void RadarView::setSelectedTrack(quint16 trackId) {
    if (selectedTrack_ == trackId) {
        return;
    }
    selectedTrack_ = trackId;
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

// S4：左键命中拾取。命中阈值 18 px，取最近目标；圆内空白处清除选中并发 0；
// 圆外点击不改动当前选中（留给量程/平移等未来手势）。
void RadarView::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    if (!polarAt(event->position(), nullptr, nullptr)) {
        return; // 圆外：不改变选中
    }
    QVector<QPointF> positions;
    positions.reserve(tracks_.size());
    for (const TrackItem &t : tracks_) {
        positions.append(trackScreenPosition(t).value_or(QPointF(1e9, 1e9)));
    }
    const int hit = SymbolStyle::pickNearest(event->position(), positions, 18.0f);
    const quint16 hitId = hit >= 0 ? tracks_[hit].trackId : 0;
    setSelectedTrack(hitId);
    emit trackClicked(hitId);
    event->accept();
}

void RadarView::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const bool light = palette().base().color().lightness() > 160;
    painter.fillRect(rect(), light ? palette().window().color() : kBackground);

    if (circleRadius() <= 8.0) {
        return;
    }
    paintBase(painter);
    paintGrid(painter);
    paintTicks(painter);
    paintSweep(painter);
    paintTracks(painter);
    paintProbes(painter);
    paintRangeReadout(painter);
}

void RadarView::paintBase(QPainter &painter) {
    const QPointF center = centerPoint();
    const qreal radius = circleRadius();

    const bool light = palette().base().color().lightness() > 160;
    painter.setPen(QPen(light ? palette().link().color() : kRim, 2.0));
    painter.setBrush(light ? palette().base().color() : kDisc);
    painter.drawEllipse(center, radius, radius);

    // 十字基线：0/90/180/270，弱化显示，帮助判读方位
    painter.setPen(QPen(light ? palette().mid().color() : kRing, 1.0, Qt::DashLine));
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

    const bool light = palette().base().color().lightness() > 160;
    const auto ringColor = light ? palette().mid().color() : kRing;
    painter.setPen(QPen(ringColor, 1.0));
    painter.setFont(labelFont);
    const double labelRad = qDegreesToRadians(45.0);
    for (float distance = step; distance <= maxRangeM_ + 0.5f; distance += step) {
        const qreal ringRadius =
            radius * std::min(1.0, static_cast<double>(distance) / maxRangeM_);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(ringColor, 1.0));
        painter.drawEllipse(center, ringRadius, ringRadius);

        // 环标签沿 45° 方向放置：该方向没有 30° 整数刻度数字，冲突最少
        const QString text = formatDistance(distance);
        const QPointF anchor(center.x() + ringRadius * std::sin(labelRad),
                             center.y() - ringRadius * std::cos(labelRad));
        const QRectF box(anchor.x() + 6.0, anchor.y() - metrics.height() / 2.0,
                         metrics.horizontalAdvance(text) + 8.0, metrics.height());
        painter.fillRect(box.adjusted(-3.0, -1.0, 3.0, 1.0),
                         light ? palette().base().color() : QColor(11, 16, 18, 220));
        painter.setPen(light ? palette().text().color() : kText);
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
    const bool light = palette().base().color().lightness() > 160;

    for (int deg = 0; deg < 360; deg += 10) {
        const bool major = (deg % 30 == 0);
        const qreal inner = radius - (major ? 14.0 : 7.0);
        const QPointF outer = PpiGeometry::toScreen(
            maxRangeM_, static_cast<float>(deg), center, radius, maxRangeM_);
        const QPointF start = PpiGeometry::toScreen(
            maxRangeM_ * (inner / radius), static_cast<float>(deg), center, radius, maxRangeM_);

        painter.setPen(QPen(light ? palette().mid().color() : (major ? kTick : kRing), major ? 1.6 : 1.0));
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
            painter.setPen(light ? palette().link().color() : kAccent);
            painter.drawText(box, Qt::AlignCenter, QStringLiteral("N"));
        } else {
            painter.setFont(tickFont);
            painter.setPen(light ? palette().text().color() : kText);
            painter.drawText(box, Qt::AlignCenter, QString::number(deg));
        }
    }
}

// S3：扫描线。亮线 + 两条渐弱的扫过尾迹；方位角 0 = 正北、顺时针。
void RadarView::paintSweep(QPainter &painter) {
    if (!sweepVisible_) {
        return;
    }
    const QPointF center = centerPoint();
    const auto sweep = palette().linkVisited().color();
    painter.setPen(QPen(sweep, 2.0));
    painter.drawLine(center, mapToScreen(maxRangeM_, sweepAzimuthDeg_));
    for (int i = 0; i < 2; ++i) {
        QColor ghost = sweep;
        ghost.setAlpha(i == 0 ? 80 : 40);
        painter.setPen(QPen(ghost, i == 0 ? 1.6 : 1.2));
        painter.drawLine(center, mapToScreen(maxRangeM_, sweepAzimuthDeg_ - 2.0f * (i + 1)));
    }
}

// S3：目标符号层。先画尾迹（在下层），再画符号 + 质量弧 + 选中圈 + 批号。
// 帧龄 = 单调时钟 - receivedAtMs；receivedAtMs 为 0 视为新鲜（不渐隐）。
void RadarView::setObservationColors(const QHash<quint16, QColor> &colors) {
    if (observationColors_ == colors) return;
    observationColors_ = colors;
    update();
}

void RadarView::paintTracks(QPainter &painter) {
    if (tracks_.isEmpty()) {
        return;
    }
    const quint64 now = SymbolStyle::monotonicNowMs();

    // 尾迹：超龄点由 TrailBuffer 过滤，颜色随帧龄整体变淡
    for (const TrackItem &t : tracks_) {
        if (!trackScreenPosition(t)) {
            continue;
        }
        const quint64 age = (t.receivedAtMs != 0 && now > t.receivedAtMs) ? now - t.receivedAtMs : 0;
        const float alpha =
            SymbolStyle::fadeFactor(age, SymbolStyle::kStaleMs, SymbolStyle::kFadeMs);
        if (alpha <= 0.0f) {
            continue;
        }
        const QVector<SymbolStyle::TrailPoint> live = trails_.value(t.trackId).points(now);
        if (live.size() < 2) {
            continue;
        }
        QColor trailColor = observationColors_.value(t.trackId, SymbolStyle::colorForType(t.targetType));
        trailColor.setAlpha(static_cast<int>(110 * alpha));
        painter.setPen(QPen(trailColor, 1.4));
        QPainterPath line;
        bool connectPoint = false;
        for (const SymbolStyle::TrailPoint &p : live) {
            if (p.distanceM > maxRangeM_) {
                connectPoint = false;
                continue;
            }
            const QPointF point = mapToScreen(p.distanceM, p.azimuthDeg);
            if (connectPoint) {
                line.lineTo(point);
            } else {
                line.moveTo(point);
                connectPoint = true;
            }
        }
        painter.drawPath(line);
    }

    QFont labelFont = painter.font();
    labelFont.setPixelSize(10);
    painter.setFont(labelFont);

    for (const TrackItem &t : tracks_) {
        const auto projected = trackScreenPosition(t);
        if (!projected) {
            continue;
        }
        const quint64 age = (t.receivedAtMs != 0 && now > t.receivedAtMs) ? now - t.receivedAtMs : 0;
        const float alpha =
            SymbolStyle::fadeFactor(age, SymbolStyle::kStaleMs, SymbolStyle::kFadeMs);
        if (alpha <= 0.0f) {
            continue; // 13 s 无更新后不再绘制
        }

        const QPointF pos = *projected;
        const float radius = SymbolStyle::symbolRadiusPx(t.targetSize);
        const SymbolStyle::Shape shape = SymbolStyle::shapeForType(t.targetType);
        const QColor base = observationColors_.value(t.trackId, SymbolStyle::colorForType(t.targetType));

        QColor stroke = base;
        stroke.setAlpha(static_cast<int>(230 * alpha));
        QColor fill = base;
        fill.setAlpha(static_cast<int>(210 * alpha));

        // 三角与固定翼按航向旋转（0 度 = 正北，顺时针）
        painter.save();
        painter.translate(pos);
        if (t.heading > 0.0f &&
            (shape == SymbolStyle::Shape::Triangle || shape == SymbolStyle::Shape::Dart)) {
            painter.rotate(t.heading);
        }

        QPainterPath path;
        switch (shape) {
        case SymbolStyle::Shape::Triangle:
            path.moveTo(0.0, -radius);
            path.lineTo(radius * 0.9, radius * 0.8);
            path.lineTo(-radius * 0.9, radius * 0.8);
            path.closeSubpath();
            break;
        case SymbolStyle::Shape::Dart:
            path.moveTo(0.0, -radius * 1.15);
            path.lineTo(radius * 0.9, 0.0);
            path.lineTo(0.0, radius * 0.85);
            path.lineTo(-radius * 0.9, 0.0);
            path.closeSubpath();
            break;
        case SymbolStyle::Shape::Square:
            path.addRect(QRectF(-radius, -radius, 2.0 * radius, 2.0 * radius));
            break;
        case SymbolStyle::Shape::Diamond:
            path.moveTo(0.0, -radius * 1.2);
            path.lineTo(radius * 1.2, 0.0);
            path.lineTo(0.0, radius * 1.2);
            path.lineTo(-radius * 1.2, 0.0);
            path.closeSubpath();
            break;
        case SymbolStyle::Shape::Rect:
            path.addRect(QRectF(-radius * 0.9, -radius * 0.7, radius * 1.8, radius * 1.4));
            break;
        case SymbolStyle::Shape::Circle:
        default:
            path.addEllipse(QPointF(0.0, 0.0), radius, radius);
            break;
        }
        painter.setPen(QPen(stroke, 1.4));
        painter.setBrush(SymbolStyle::isFilled(t.trackType, t.pointType) ? QBrush(fill)
                                                                          : Qt::NoBrush);
        painter.drawPath(path);
        painter.restore();

        // 质量弧：屏幕坐标（不随航向旋转），跨度 = quality × 3.6°
        if (t.quality > 0) {
            const float span = SymbolStyle::qualityArcSpanDeg(t.quality);
            QColor arcColor = SymbolStyle::qualityColor(t.quality);
            arcColor.setAlpha(static_cast<int>(200 * alpha));
            painter.setPen(QPen(arcColor, 1.6));
            painter.setBrush(Qt::NoBrush);
            const qreal arcRadius = radius + 4.5;
            const QRectF arcRect(pos.x() - arcRadius, pos.y() - arcRadius, 2.0 * arcRadius,
                                 2.0 * arcRadius);
            // 质量弧以顶部为中心，方位角在圆心的变化不影响质量标记。
            const float start = 90.0f - span * 0.5f;
            painter.drawArc(arcRect, static_cast<int>(start * 16.0f),
                            static_cast<int>(span * 16.0f));
        }

        if (highlightedTracks_.contains(t.trackId)) {
            painter.setPen(QPen(QColor(255, 196, 98), 1.6, Qt::DashLine));
            painter.setBrush(Qt::NoBrush);
            const qreal groupRadius = radius + 12.0;
            painter.drawEllipse(pos, groupRadius, groupRadius);
        }

        // 选中高亮：白色双圈
        const bool selected = selectedTrack_ != 0 && t.trackId == selectedTrack_;
        if (selected) {
            painter.setPen(QPen(QColor(255, 255, 255, 220), 1.6));
            painter.setBrush(Qt::NoBrush);
            const qreal selR = radius + 7.0;
            painter.drawEllipse(pos, selR, selR);
            painter.setPen(QPen(QColor(255, 255, 255, 120), 1.0));
            painter.drawEllipse(pos, selR + 3.0, selR + 3.0);
        }

        // 批号
        QFont tagFont = painter.font();
        tagFont.setPixelSize(10);
        tagFont.setBold(selected);
        painter.setFont(tagFont);
        const bool light = palette().base().color().lightness() > 160;
        QColor tagColor = light ? palette().text().color()
                                : (selected ? QColor(255, 255, 255) : kText);
        tagColor.setAlpha(static_cast<int>(230 * alpha));
        painter.setPen(tagColor);
        painter.drawText(QRectF(pos.x() + radius + 6.0, pos.y() - radius - 6.0, 44.0, 14.0),
                         Qt::AlignLeft | Qt::AlignVCenter, QString::number(t.trackId));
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
    painter.setPen(palette().base().color().lightness() > 160 ? palette().text().color() : kText);
    const QString text = QStringLiteral("水平量程 %1  ·  环距 %2  ·  滚轮切换量程")
                             .arg(formatDistance(maxRangeM_), formatDistance(ringStep()));
    painter.drawText(QRectF(0.0, height() - 22.0, width(), 18.0),
                     Qt::AlignHCenter | Qt::AlignVCenter, text);
}

} // namespace radar::ui
