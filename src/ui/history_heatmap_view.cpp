#include "history_heatmap_view.h"
#include <QFileInfo>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QSaveFile>
#include <QToolTip>
#include <algorithm>
#include <cmath>

namespace radar::ui {
namespace {
constexpr int captionFlags = Qt::AlignCenter | Qt::TextWordWrap;

QColor ramp(double t) {
    static const QColor stops[] = {QColor("#357be6"), QColor("#22ccdf"), QColor("#69e5a7"),
                                   QColor("#ffda65"), QColor("#ff614a")};
    const int i = std::min(3, int(t * 4));
    const double f = t * 4 - i;
    const auto &a = stops[i], &b = stops[i + 1];
    return QColor::fromRgbF(a.redF() + f * (b.redF() - a.redF()),
                            a.greenF() + f * (b.greenF() - a.greenF()),
                            a.blueF() + f * (b.blueF() - a.blueF()));
}
}

HistoryHeatmapView::HistoryHeatmapView(QWidget *parent) : QWidget(parent) {
    setProperty("workspaceCanvas", true);
    setObjectName(QStringLiteral("historyHeatmapView"));
    setMouseTracking(true);
    setAccessibleName(QStringLiteral("轨迹热力图，颜色表示每格采样点数"));
    setMinimumSize(330, 300);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void HistoryHeatmapView::reset(double rangeM, int side, qint64 start, const QString &id, const QString &category,
                               const QString &sourceName) {
    clearCellTip();
    grid_.reset(rangeM, side, start, id, category);
    sourceName_ = QFileInfo(sourceName).fileName();
    id_ = id;
    category_ = category;
    cumulative_ = false;
    startMs_ = start;
    image_ = {};
    caption_.clear();
    captionHeight_ = 24;
    setAccessibleDescription({});
    update();
}

void HistoryHeatmapView::showUntil(const QVector<history::Record> &rows, qint64 end,
                                   const history::ReplayIndex *estimates, bool cumulative) {
    if (rows.isEmpty()) {
        if (grid_.total() || !caption_.isEmpty())
            reset(grid_.cellM() * grid_.side() / 2., grid_.side(), startMs_, id_, category_, sourceName_);
        return;
    }
    cumulative_ = cumulative;
    const auto offset = [&](qint64 ms) { return QString::number((ms - rows.first().timeMs) / 1000.0, 'f', 3); };
    const auto caption = QStringLiteral("%1  ·  %2 – %3 s  ·  %4 m/格")
        .arg(estimates ? QStringLiteral("估计") : QStringLiteral("观测"), offset(startMs_), offset(end),
             QString::number(grid_.cellM(), 'g', 3));
    const int oldHeight = captionHeight_;
    const bool captionChanged = caption != caption_;
    if (captionChanged) {
        caption_ = caption;
        layoutCaption();
    }
    const bool changed = grid_.advance(rows, end, estimates);
    if (!changed && !captionChanged) return;
    if (changed) {
        const auto n = grid_.side();
        image_ = QImage(n, n, QImage::Format_ARGB32);
        image_.fill(Qt::transparent);
        const auto scale = std::log(std::max(2, grid_.peak()));
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                const auto count = grid_.count(x, y);
                if (count) image_.setPixelColor(x, y, ramp(std::log(count) / scale));
            }
        }
        setAccessibleDescription(QStringLiteral("采样点 %1，峰值 %2 点/格").arg(grid_.total()).arg(grid_.peak()));
    }
    // Windows reports isVisible() == false during the tooltip fade-in.
    if ((changed || oldHeight != captionHeight_) && !tipText_.isEmpty() && QToolTip::text() == tipText_)
        showCellTip(tipPosition_);
    update();
}

void HistoryHeatmapView::layoutCaption() {
    auto f = font();
    f.setPixelSize(13);
    const auto bounds = QFontMetrics(f, this).boundingRect(0, 0, width() - 20, height(), captionFlags, caption_);
    captionHeight_ = std::max(24, bounds.height());
}

QRect HistoryHeatmapView::plot() const {
    const int top = captionHeight_ + 9;
    const int available = height() - top - 59;
    const int size = std::max(1, std::min(width() - 20, available));
    return {(width() - size) / 2, top + (available - size) / 2, size, size};
}

void HistoryHeatmapView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), palette().base());
    const QRectF box(plot());
    p.setPen(palette().mid().color());
    for (int i = 0; i <= 8; ++i) {
        const double d = i * box.width() / 8;
        p.drawLine(box.topLeft() + QPointF(d, 0), box.bottomLeft() + QPointF(d, 0));
        p.drawLine(box.topLeft() + QPointF(0, d), box.topRight() + QPointF(0, d));
    }
    p.setPen(palette().mid().color());
    p.drawLine(QPointF(box.left(), box.center().y()), QPointF(box.right(), box.center().y()));
    p.drawLine(QPointF(box.center().x(), box.top()), QPointF(box.center().x(), box.bottom()));
    p.setPen(palette().text().color());
    auto font = p.font();
    font.setPixelSize(13);
    p.setFont(font);
    p.drawText(QRect(10, 4, width() - 20, captionHeight_), captionFlags, caption_);
    if (!grid_.total()) {
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("当前筛选范围内没有采样点"));
        return;
    }
    // A logical pixel u belongs to floor(u * n / size). The inverse cell
    // boundaries are ceil(i * size / n), independent of raster resampling.
    const auto area = plot();
    const int n = grid_.side();
    const auto edge = [n, size = area.width()](int i) { return (i * size + n - 1) / n; };
    p.setRenderHint(QPainter::Antialiasing, false);
    for (int y = 0; y < n; ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image_.constScanLine(y));
        for (int x = 0; x < n; ++x) {
            if (!qAlpha(line[x])) continue;
            p.fillRect(area.left() + edge(x), area.top() + edge(y),
                       edge(x + 1) - edge(x), edge(y + 1) - edge(y), QColor::fromRgb(line[x]));
        }
    }
    const auto legend = QRectF((width() - 180) / 2.0, height() - 45, 180, 10);
    QLinearGradient gradient(legend.topLeft(), legend.topRight());
    for (int i = 0; i <= 4; ++i) gradient.setColorAt(i / 4.0, ramp(i / 4.0));
    p.fillRect(legend, grid_.peak() == 1 ? QBrush(ramp(0)) : QBrush(gradient));
    p.drawText(QRectF(0, height() - 52, legend.left() - 8, 24), Qt::AlignRight | Qt::AlignVCenter, "1");
    p.drawText(QRectF(legend.right() + 8, height() - 52, legend.left() - 8, 24),
               Qt::AlignLeft | Qt::AlignVCenter, QString::number(grid_.peak()));
    p.drawText(QRect(0, height() - 30, width(), 25), Qt::AlignCenter,
               QStringLiteral("共 %1 点  ·  点/格（对数色阶）  ·  +Y ↑  +X →").arg(grid_.total()));
}

void HistoryHeatmapView::clearCellTip() {
    if (!tipText_.isEmpty() && QToolTip::text() == tipText_) QToolTip::hideText();
    tipText_.clear();
}

void HistoryHeatmapView::showCellTip(QPoint pos) {
    const auto box = plot();
    if (!box.contains(pos) || !grid_.total()) {
        clearCellTip();
        return;
    }
    const int x = (pos.x() - box.left()) * grid_.side() / box.width();
    const int y = (pos.y() - box.top()) * grid_.side() / box.height();
    const auto text = QStringLiteral("本格 %1 点\n中心 X %2 m，Y %3 m")
        .arg(grid_.count(x, y)).arg((x + 0.5 - grid_.side() / 2.0) * grid_.cellM(), 0, 'g', 4)
        .arg((grid_.side() / 2.0 - y - 0.5) * grid_.cellM(), 0, 'g', 4);
    tipPosition_ = pos;
    if (tipText_ == text && QToolTip::text() == text) return;
    tipText_ = text;
    QToolTip::showText(mapToGlobal(pos), tipText_, this);
}

bool HistoryHeatmapView::event(QEvent *e) {
    if (e->type() == QEvent::ToolTip) {
        showCellTip(static_cast<QHelpEvent *>(e)->pos());
        return true;
    }
    const bool relayout = e->type() == QEvent::Resize || e->type() == QEvent::FontChange;
    if (relayout) layoutCaption();
    if (e->type() == QEvent::Leave || e->type() == QEvent::Hide || relayout)
        clearCellTip();
    if (e->type() == QEvent::MouseMove && !tipText_.isEmpty() && QToolTip::text() == tipText_)
        showCellTip(static_cast<QMouseEvent *>(e)->pos());
    return QWidget::event(e);
}

bool HistoryHeatmapView::savePng(const QString &fileName) {
    if (!grid_.total() || QFileInfo(fileName).suffix().compare(QStringLiteral("png"), Qt::CaseInsensitive) != 0)
        return false;
    const auto chart = grab();
    if (chart.isNull()) return false;
    const auto dpr = chart.devicePixelRatio();
    const int w = std::max(640, width());
    constexpr int header = 100;
    QImage output(qRound(w * dpr), qRound(header * dpr) + chart.height(), QImage::Format_RGB32);
    if (output.isNull()) return false;
    output.setDevicePixelRatio(dpr);
    output.fill(palette().base().color());
    QPainter painter(&output);
    painter.drawPixmap((w - width()) / 2, header, chart);
    auto labelFont = font();
    labelFont.setPixelSize(14);
    painter.setFont(labelFont);
    painter.setPen(palette().text().color());
    const auto line = [&](int i, const QString &text) {
        const auto visible = painter.fontMetrics().elidedText(text, Qt::ElideMiddle, w - 36);
        painter.drawText(QRect(16, 4 + i * 23, w - 32, 23), Qt::AlignCenter | Qt::TextSingleLine, visible);
    };
    line(0, QStringLiteral("轨迹热力图  ·  %1  ·  %2 × %2")
        .arg(cumulative_ ? QStringLiteral("累计到当前") : QStringLiteral("整个区间")).arg(grid_.side()));
    line(1, QStringLiteral("数据集  ") + (sourceName_.isEmpty() ? QStringLiteral("未命名") : sourceName_));
    const auto filter = [](const QString &s) {
        return s.isEmpty() ? QStringLiteral("全部") : QStringLiteral("「%1」").arg(s);
    };
    line(2, QStringLiteral("ID  ") + filter(id_));
    line(3, QStringLiteral("类别  ") + filter(category_));
    painter.end();
    // Keep full filter values even when a long label is elided in the image.
    output.setText("Source", sourceName_);
    output.setText("TrackId", id_);
    output.setText("Category", category_);
    output.setText("Scope", cumulative_ ? "cumulative" : "interval");
    output.setText("Grid", QString::number(grid_.side()));
    output.setText("SampleCount", QString::number(grid_.total()));
    output.setText("PeakCount", QString::number(grid_.peak()));
    output.setText("Caption", caption_);
    QSaveFile file(fileName);
    return file.open(QIODevice::WriteOnly) && output.save(&file, "PNG") && file.commit();
}

} // namespace radar::ui
