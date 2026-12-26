#include "history_playback.h"
#include "history_heatmap_view.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QStackedWidget>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace radar::ui {
namespace {
QString number(double n) {
    return QString::number(n, 'f', 2);
}

QString value(const std::optional<double> &n) {
    return n ? number(*n) : QStringLiteral("—");
}
}

class HistoryCanvas final : public QWidget {
public:
    explicit HistoryCanvas(HistoryPlayback *owner) : QWidget(owner), owner_(owner) {
        setProperty("workspaceCanvas", true);
        setObjectName(QStringLiteral("historyPpi"));
        setMinimumSize(330, 300);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setAccessibleName(QStringLiteral("离线历史 PPI 水平投影"));
    }

private:
    QPointF center() const { return QPointF(width() / 2.0, (height() - 20) / 2.0); }
    double radius() const { return 0.44 * std::min(width(), height() - 24); }
    QPointF screen(qsizetype index) const {
        const auto point = owner_->position(index);
        return center() + QPointF(point.x(), -point.y()) * (radius() / owner_->data_.index.maxRangeM());
    }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), palette().base());
        p.setPen(palette().mid().color());
        const auto origin = center();
        const auto r = radius();
        for (int i = 1; i <= 4; ++i) p.drawEllipse(origin, r * i / 4, r * i / 4);
        p.drawLine(origin - QPointF(r, 0), origin + QPointF(r, 0));
        p.drawLine(origin - QPointF(0, r), origin + QPointF(0, r));
        p.setPen(palette().text().color());
        const auto kind = owner_->data_.dataset.mapping.coordinates;
        p.drawText(QRectF(0, 5, width(), 17), Qt::AlignHCenter, kind == history::Coordinates::Local
                       ? QStringLiteral("+Y（局部坐标）") : QStringLiteral("北 / +Y"));
        p.drawText(QRectF(0, height() - 23, width(), 20), Qt::AlignHCenter,
            QStringLiteral("水平环距 %1 m · %2")
                .arg(number(owner_->data_.index.maxRangeM() / 4))
                .arg(owner_->estimate_->isChecked() ? QStringLiteral("估计") : QStringLiteral("原始观测")));
        if (owner_->selected_ >= 0) {
            const auto tail = owner_->data_.index.tail(owner_->data_.dataset.rows, owner_->selected_);
            p.setPen(QPen(palette().accent().color(), 1.5));
            for (qsizetype i = 1; i < tail.size(); ++i) {
                const auto &data = owner_->data_.dataset.rows;
                if (data.at(tail[i]).timeMs < data.first().timeMs + owner_->firstMs_) break;
                p.drawLine(screen(tail[i - 1]), screen(tail[i]));
            }
        }
        for (const auto index : owner_->frame_.indices) {
            const auto pt = screen(index);
            const bool selected = index == owner_->selected_;
            const auto color = selected ? palette().accent().color() : palette().linkVisited().color();
            p.setPen(QPen(color, selected ? 2 : 1));
            p.setBrush(owner_->estimate_->isChecked() ? QBrush(Qt::NoBrush) : QBrush(color));
            const auto size = selected ? 6.0 : 3.5;
            p.drawEllipse(pt, size, size);
        }
        if (owner_->selected_ >= 0) {
            p.setPen(palette().text().color());
            p.drawText(screen(owner_->selected_) + QPointF(8, -7),
                       owner_->data_.dataset.rows.at(owner_->selected_).id.left(38));
        }
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() != Qt::LeftButton) return;
        qsizetype closest = -1;
        double best = 12.0;
        for (const auto index : owner_->frame_.indices) {
            const auto d = screen(index) - event->position();
            const double distance = std::hypot(d.x(), d.y());
            if (distance < best) {
                closest = index;
                best = distance;
            }
        }
        owner_->select(closest);
    }

    HistoryPlayback *owner_;
};

HistoryPlayback::HistoryPlayback(QWidget *parent, csv::InputFiles inputs)
    : QWidget(parent), inputs_(std::move(inputs)), timer_(new QTimer(this)), canvas_(new HistoryCanvas(this)),
      list_(new QTableWidget(this)), source_(new QLabel(this)), time_(new QLabel(this)),
      details_(new QLabel(this)), filter_(new QLineEdit(this)), speed_(new QComboBox(this)),
      category_(new QLineEdit(this)), start_(new QDoubleSpinBox(this)), end_(new QDoubleSpinBox(this)),
      estimate_(new QCheckBox(QStringLiteral("显示估计轨迹"), this)), play_(new QPushButton(this)),
      timeline_(new QSlider(Qt::Horizontal, this)) {
    auto *layout = new QVBoxLayout(this);
    source_->setTextFormat(Qt::PlainText);
    source_->setWordWrap(true);
    layout->addWidget(source_);
    auto *body = new QHBoxLayout;
    layout->addLayout(body, 1);
    views_ = new QStackedWidget(this);
    heatmap_ = new HistoryHeatmapView(this);
    views_->addWidget(canvas_);
    views_->addWidget(heatmap_);
    body->addWidget(views_, 3);
    auto *tracks = new QVBoxLayout;
    body->addLayout(tracks, 2);
    showHeat_ = new QCheckBox(QStringLiteral("轨迹热力图"), this);
    showHeat_->setObjectName(QStringLiteral("historyHeatmap"));
    showHeat_->setToolTip(QStringLiteral("每条采样记录计一次。采样频率会影响颜色，悬停查看本格点数。"));
    heatScope_ = new QComboBox(this);
    heatScope_->setObjectName(QStringLiteral("historyHeatScope"));
    heatScope_->setAccessibleName(QStringLiteral("热力图统计时段"));
    heatScope_->addItems({QStringLiteral("整个区间"), QStringLiteral("累计到当前")});
    heatGrid_ = new QComboBox(this);
    heatGrid_->setObjectName(QStringLiteral("historyHeatGrid"));
    heatGrid_->setAccessibleName(QStringLiteral("热力图网格"));
    for (int side : {32, 64, 128}) heatGrid_->addItem(QStringLiteral("%1 × %1").arg(side), side);
    heatGrid_->setCurrentIndex(1);
    exportHeat_ = new QPushButton(QStringLiteral("导出 PNG"), this);
    exportHeat_->setObjectName(QStringLiteral("historyHeatExport"));
    tracks->addWidget(showHeat_);
    auto *heatControls = new QHBoxLayout;
    heatControls->addWidget(heatScope_);
    heatControls->addWidget(heatGrid_);
    heatControls->addWidget(exportHeat_);
    tracks->addLayout(heatControls);
    connect(showHeat_, &QCheckBox::toggled, this, [this](bool enabled) {
        views_->setCurrentWidget(enabled ? static_cast<QWidget *>(heatmap_) : canvas_);
        resetHeatmap();
        renderFrame();
    });
    connect(heatGrid_, &QComboBox::currentIndexChanged, this, [this] {
        resetHeatmap();
        renderFrame();
    });
    connect(heatScope_, &QComboBox::currentIndexChanged, this, [this] { renderFrame(); });
    connect(exportHeat_, &QPushButton::clicked, this, [this] {
        suspend();
        QFileDialog dialog(this, QStringLiteral("导出轨迹热力图"), {}, QStringLiteral("PNG (*.png)"));
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setDefaultSuffix(QStringLiteral("png"));
        dialog.selectFile(QStringLiteral("history-heatmap.png"));
        while (dialog.exec() == QDialog::Accepted) {
            const auto path = dialog.selectedFiles().value(0);
            if (QFileInfo(path).suffix().compare(QStringLiteral("png"), Qt::CaseInsensitive) != 0) {
                QMessageBox::warning(this, QStringLiteral("文件格式不符"), QStringLiteral("请使用 .png 扩展名或直接输入文件名。"));
                continue;
            }
            if (inputs_->matches(path)) {
                QMessageBox::warning(this, "无法导出", "不能覆盖导入原件，请另选文件名。");
                continue;
            }
            if (!heatmap_->savePng(path))
                QMessageBox::warning(this, QStringLiteral("导出失败"), QStringLiteral("无法保存热力图，请检查输出路径。"));
            break;
        }
    });
    resetHeatmap();
    filter_->setObjectName(QStringLiteral("historyFilter"));
    filter_->setPlaceholderText(QStringLiteral("输入完整轨迹 ID 筛选"));
    filter_->setClearButtonEnabled(true);
    tracks->addWidget(filter_);
    category_->setObjectName(QStringLiteral("historyCategory"));
    category_->setPlaceholderText(QStringLiteral("类别代码（可选）"));
    category_->setClearButtonEnabled(true);
    tracks->addWidget(category_);
    list_->setObjectName(QStringLiteral("historyTracks"));
    list_->setColumnCount(3);
    list_->setHorizontalHeaderLabels({QStringLiteral("轨迹 ID"), QStringLiteral("X (m)"), QStringLiteral("Y (m)")});
    list_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    list_->verticalHeader()->hide();
    list_->setSelectionBehavior(QAbstractItemView::SelectRows);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tracks->addWidget(list_, 1);
    details_->setObjectName(QStringLiteral("historyDetails"));
    details_->setTextFormat(Qt::PlainText);
    details_->setWordWrap(true);
    details_->setMinimumHeight(54);
    tracks->addWidget(details_);

    auto *controls = new QHBoxLayout;
    play_->setObjectName(QStringLiteral("historyPlay"));
    play_->setMinimumWidth(74);
    controls->addWidget(play_);
    speed_->setObjectName(QStringLiteral("historySpeed"));
    speed_->setAccessibleName(QStringLiteral("回放倍速"));
    speed_->addItems({QStringLiteral("0.5×"), QStringLiteral("1×"), QStringLiteral("2×"), QStringLiteral("4×")});
    speed_->setCurrentIndex(std::clamp(QSettings().value(QStringLiteral("offline/replaySpeed"), 1).toInt(), 0, 3));
    controls->addWidget(speed_);
    estimate_->setObjectName(QStringLiteral("historyEstimate"));
    controls->addWidget(estimate_);
    start_->setObjectName(QStringLiteral("historyStart"));
    end_->setObjectName(QStringLiteral("historyEnd"));
    start_->setAccessibleName(QStringLiteral("回放起始秒"));
    end_->setAccessibleName(QStringLiteral("回放结束秒"));
    for (auto *spin : {start_, end_}) {
        spin->setDecimals(3);
        spin->setSingleStep(1);
        spin->setSuffix(QStringLiteral(" s"));
        spin->setKeyboardTracking(false);
    }
    controls->addWidget(new QLabel(QStringLiteral("区间"), this));
    controls->addWidget(start_);
    controls->addWidget(end_);
    controls->addStretch();
    time_->setObjectName(QStringLiteral("historyPosition"));
    time_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    time_->setWordWrap(true);
    layout->addLayout(controls);
    layout->addWidget(time_);
    timeline_->setObjectName(QStringLiteral("historyTimeline"));
    timeline_->setAccessibleName(QStringLiteral("历史回放时间轴"));
    timeline_->setRange(0, history::kTimelineSteps);
    layout->addWidget(timeline_);

    timer_->setInterval(33);
    timer_->setTimerType(Qt::PreciseTimer);
    connect(timer_, &QTimer::timeout, this, [this] {
        const double speeds[] = {0.5, 1, 2, 4};
        const auto ns = elapsed_.nsecsElapsed();
        elapsed_.restart();
        clock_.advance(double(ns) / 1e6, speeds[speed_->currentIndex()]);
        if (clock_.offset() >= lastMs_) clock_.seek(lastMs_);
        renderFrame();
    });
    connect(play_, &QPushButton::clicked, this, &HistoryPlayback::togglePlay);
    connect(speed_, &QComboBox::currentIndexChanged, this, [](int index) {
        QSettings().setValue(QStringLiteral("offline/replaySpeed"), index);
    });
    connect(timeline_, &QSlider::valueChanged, this, [this](int value) {
        clock_.seekSlider(value);
        clock_.seek(std::clamp(clock_.offset(), firstMs_, lastMs_));
        if (timer_->isActive()) elapsed_.restart();
        renderFrame();
    });
    connect(estimate_, &QCheckBox::toggled, this, [this] {
        frame_.indices.clear();
        resetHeatmap();
        renderFrame();
    });
    connect(filter_, &QLineEdit::textChanged, this, [this] {
        selection_.clear();
        resetHeatmap();
        renderFrame();
    });
    connect(category_, &QLineEdit::textChanged, this, [this] {
        selection_.clear();
        resetHeatmap();
        renderFrame();
    });
    connect(start_, &QDoubleSpinBox::valueChanged, this, [this] { changeWindow(); });
    connect(end_, &QDoubleSpinBox::valueChanged, this, [this] { changeWindow(); });
    connect(list_, &QTableWidget::cellClicked, this, [this](int row, int) {
        select(frame_.indices.at(row));
    });
}

void HistoryPlayback::load(PlaybackData data, const QString &source) {
    clear();
    data_ = std::move(data);
    const auto &rows = data_.dataset.rows;
    clock_.reset(rows.last().timeMs - rows.first().timeMs);
    firstMs_ = 0;
    lastMs_ = clock_.duration();
    const QSignalBlocker startSignals(start_);
    const QSignalBlocker endSignals(end_);
    start_->setRange(0, double(lastMs_) / 1000);
    end_->setRange(0, double(lastMs_) / 1000);
    start_->setValue(0);
    end_->setValue(double(lastMs_) / 1000);
    source_->setText(source);
    renderFrame();
}

void HistoryPlayback::clear() {
    timer_->stop();
    data_ = {};
    frame_ = {};
    clock_.reset(0);
    firstMs_ = lastMs_ = 0;
    play_->setText(QStringLiteral("播放"));
    play_->setEnabled(false);
    time_->clear();
    time_->setToolTip({});
    const QSignalBlocker timelineSignals(timeline_);
    timeline_->setValue(0);
    timeline_->setEnabled(false);
    selection_.clear();
    selected_ = -1;
    const QSignalBlocker filterSignals(filter_);
    const QSignalBlocker estimateSignals(estimate_);
    filter_->clear();
    const QSignalBlocker categorySignals(category_);
    category_->clear();
    estimate_->setChecked(false);
    showHeat_->setChecked(false);
    heatScope_->setCurrentIndex(0);
    resetHeatmap();
    list_->setRowCount(0);
    details_->clear();
    source_->clear();
    canvas_->update();
}

void HistoryPlayback::suspend() {
    timer_->stop();
    renderFrame();
}

void HistoryPlayback::leave() {
    selection_.clear();
    suspend();
}

QString HistoryPlayback::filterId() const {
    return filter_->text().trimmed();
}

QString HistoryPlayback::filterCategory() const {
    return category_->text().trimmed();
}

std::optional<std::pair<qint64, qint64>> HistoryPlayback::filterTime() const {
    if (data_.dataset.rows.isEmpty()) return std::nullopt;
    const auto first = data_.dataset.rows.first().timeMs;
    return std::make_pair(first + firstMs_, first + lastMs_);
}

void HistoryPlayback::changeWindow() {
    firstMs_ = qint64(std::llround(start_->value() * 1000));
    lastMs_ = qint64(std::llround(end_->value() * 1000));
    if (firstMs_ > lastMs_) {
        const QSignalBlocker blocker(end_);
        lastMs_ = firstMs_;
        end_->setValue(start_->value());
    }
    clock_.seek(std::clamp(clock_.offset(), firstMs_, lastMs_));
    resetHeatmap();
    renderFrame();
}

void HistoryPlayback::resetHeatmap() {
    const bool enabled = showHeat_->isChecked();
    heatGrid_->setVisible(enabled);
    heatScope_->setVisible(enabled);
    exportHeat_->setVisible(enabled);
    exportHeat_->setEnabled(false);
    const auto window = filterTime();
    heatmap_->reset(data_.index.heatmapRangeM(), heatGrid_->currentData().toInt(),
                    window ? window->first : 0, filterId(), filterCategory(), data_.dataset.name);
}

void HistoryPlayback::togglePlay() {
    if (timer_->isActive()) {
        suspend();
    } else if (lastMs_ > firstMs_) {
        if (clock_.offset() >= lastMs_) clock_.seek(firstMs_);
        elapsed_.start();
        timer_->start();
        renderFrame();
    }
}

QPointF HistoryPlayback::position(qsizetype row) const {
    return estimate_->isChecked() ? data_.index.estimate(row).position : data_.dataset.rows.at(row).horizontal;
}

void HistoryPlayback::select(qsizetype index) {
    selection_ = index < 0 ? QString() : data_.dataset.rows.at(index).id;
    renderFrame();
}

void HistoryPlayback::renderFrame() {
    const auto &dataset = data_.dataset;
    if (dataset.rows.isEmpty()) return;
    // Time ticks, seeks and changes to the playback window can all reach the end.
    if (clock_.offset() >= lastMs_) timer_->stop();
    const auto at = dataset.rows.first().timeMs + clock_.offset();
    if (showHeat_->isChecked()) {
        const bool cumulative = heatScope_->currentIndex() == 1;
        const auto end = cumulative ? at : dataset.rows.first().timeMs + lastMs_;
        heatmap_->showUntil(dataset.rows, end, estimate_->isChecked() ? &data_.index : nullptr, cumulative);
        exportHeat_->setEnabled(heatmap_->total() > 0);
    }
    auto next = data_.index.frame(dataset.rows, at, filterId(), filterCategory(), dataset.rows.first().timeMs + firstMs_);
    if (next.indices != frame_.indices || list_->rowCount() != next.indices.size()) {
        list_->setUpdatesEnabled(false);
        list_->clearContents();
        list_->setRowCount(int(next.indices.size()));
        for (int row = 0; row < next.indices.size(); ++row) {
            const auto index = next.indices.at(row);
            const auto point = position(index);
            list_->setItem(row, 0, new QTableWidgetItem(dataset.rows.at(index).id));
            list_->setItem(row, 1, new QTableWidgetItem(number(point.x())));
            list_->setItem(row, 2, new QTableWidgetItem(number(point.y())));
        }
        list_->setUpdatesEnabled(true);
    }
    frame_ = std::move(next);
    selected_ = -1;
    list_->clearSelection();
    for (int row = 0; row < frame_.indices.size(); ++row) {
        const auto index = frame_.indices.at(row);
        if (dataset.rows.at(index).id == selection_) {
            selected_ = index;
            list_->selectRow(row);
            break;
        }
    }
    if (selected_ >= 0) {
        const auto &item = dataset.rows.at(selected_);
        const auto pos = position(selected_);
        const QString raw = dataset.mapping.coordinates == history::Coordinates::Polar
            ? QStringLiteral("原始斜距 %1 · 方位 %2° · 俯仰 %3°")
                .arg(number(item.rawFirst), number(item.rawSecond),
                     item.rawElevationDeg ? value(item.rawElevationDeg) : QStringLiteral("缺失（按 0）"))
            : QStringLiteral("原始位置 %1 / %2").arg(number(item.rawFirst), number(item.rawSecond));
        const auto estimate = data_.index.estimate(selected_);
        const auto estimateText = estimate.status == history::EstimateStatus::Updated
            ? QStringLiteral("估计位置") : QStringLiteral("估计初始化/重置");
        details_->setText(QStringLiteral("%1 · 第 %2 行 · %3 X %4 / Y %5 m\n%6\n高度 %7 m · 观测速度 %8 m/s · 航向 %9° · 类别 %10")
            .arg(item.id).arg(item.sourceLine)
            .arg(estimate_->isChecked() ? estimateText : QStringLiteral("观测位置"), number(pos.x()), number(pos.y()), raw)
            .arg(value(item.altitudeM), value(item.speedMps), value(item.headingDeg),
                 item.category.isEmpty() ? QStringLiteral("—") : item.category));
    } else {
        details_->setText(showHeat_->isChecked()
            ? QStringLiteral("悬停查看网格点数。列表显示当前帧，按 ID 或类别筛选热力图。")
            : QStringLiteral("在列表或 PPI 中选择轨迹。"));
    }

    const QSignalBlocker block(timeline_);
    timeline_->setValue(clock_.slider());
    timeline_->setEnabled(clock_.duration() > 0);
    play_->setEnabled(lastMs_ > firstMs_);
    const bool inProgress = clock_.offset() > firstMs_ && clock_.offset() < lastMs_;
    play_->setText(timer_->isActive() ? QStringLiteral("暂停")
        : inProgress ? QStringLiteral("继续") : QStringLiteral("播放"));
    const QString state = clock_.duration() == 0 ? QStringLiteral("单时刻")
        : clock_.offset() == lastMs_ ? QStringLiteral("已结束")
        : timer_->isActive() ? QStringLiteral("播放中") : QStringLiteral("已暂停");
    const auto timestamp = dataset.time == history::TimeFormat::ElapsedMilliseconds
        ? QString() : QDateTime::fromMSecsSinceEpoch(at, Qt::UTC).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz 'UTC'")) + QStringLiteral(" · ");
    time_->setText(QStringLiteral("%1%2 / %3 秒 · %4%5 条 · %6")
        .arg(timestamp, QString::number(clock_.offset() / 1000.0, 'f', 3),
             QString::number(clock_.duration() / 1000.0, 'f', 3))
        .arg(frame_.indices.size()).arg(frame_.truncated ? QStringLiteral("+") : QString(), state));
    time_->setToolTip(frame_.truncated ? QStringLiteral("帧显示已达处理上限。可输入完整 ID 查找任意轨迹。") : QString());
    canvas_->update();
}

} // namespace radar::ui
