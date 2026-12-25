#include "observation_page.h"
#include "plan_panel.h"
#include <QTabWidget>

#include <QAbstractTableModel>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QMessageBox>
#include <QProgressDialog>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QTableWidget>
#include <QTextDocument>
#include <QTimeZone>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace radar::app {
namespace {

using namespace observation;
constexpr int kPlotLimit = 10000;
constexpr std::array<Field, 6> Columns{Distance, Azimuth, Speed, Elevation, Quality, LostCount};

QString timeLabel(qint64 ms, Clock clock) {
    if (clock == Clock::VirtualMilliseconds) return QStringLiteral("仿真 T + %1 ms").arg(ms);
    return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::utc()).toString(Qt::ISODateWithMs);
}

std::pair<double, double> polar(const Observation &row) {
    const double elevation = row.value(Elevation).value_or(0);
    const double horizontal = *row.value(Distance) * std::cos(qDegreesToRadians(elevation));
    return {horizontal, qDegreesToRadians(*row.value(Azimuth))};
}

QPlainTextEdit *readOnlyText(QWidget *parent) {
    auto *text = new QPlainTextEdit(parent);
    text->setReadOnly(true);
    return text;
}

} // namespace

class ObservationTable final : public QAbstractTableModel {
public:
    using QAbstractTableModel::QAbstractTableModel;

    void reset(std::shared_ptr<const Dataset> dataset, int frame) {
        beginResetModel();
        dataset_ = std::move(dataset);
        span_ = dataset_ && frame >= 0 && frame < dataset_->snapshots.size()
            ? dataset_->snapshots.at(frame) : Snapshot{};
        endResetModel();
    }
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(span_.end - span_.begin); }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : 7; }
    const Observation &at(int row) const { return dataset_->observations.at(span_.begin + row); }
    QVariant headerData(int col, Qt::Orientation orientation, int role) const override {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
        static const QStringList names{QStringLiteral("批号"), QStringLiteral("斜距 m"), QStringLiteral("方位 °"),
            QStringLiteral("速度 m/s"), QStringLiteral("俯仰 °"), QStringLiteral("质量 %"), QStringLiteral("丢失次数")};
        return names.value(col);
    }
    QVariant data(const QModelIndex &index, int role) const override {
        if (!index.isValid()) return {};
        if (role == Qt::TextAlignmentRole) return int(Qt::AlignRight | Qt::AlignVCenter);
        if (role != Qt::DisplayRole && role != Qt::UserRole && role != Qt::ToolTipRole) return {};
        const auto &row = at(index.row());
        if (index.column() == 0) return int(row.trackId);
        const auto value = row.value(Columns[index.column() - 1]);
        if (!value) return role == Qt::DisplayRole ? QVariant(QStringLiteral("—")) : QVariant();
        if (role == Qt::UserRole) return *value;
        return QString::number(*value, 'g', role == Qt::DisplayRole ? 6 : 17);
    }
private:
    std::shared_ptr<const Dataset> dataset_;
    Snapshot span_{};
};

// Ingestion already orders each snapshot by batch number. Avoid repeating
// a QVariant comparison sort on every frame for the default view.
class ObservationProxy final : public QSortFilterProxyModel {
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;
    void sort(int col, Qt::SortOrder order) override {
        QSortFilterProxyModel::sort(col == 0 && order == Qt::AscendingOrder ? -1 : col, order);
    }
};

class ObservationPlot final : public QWidget {
public:
    explicit ObservationPlot(QWidget *parent) : QWidget(parent) {
        setProperty("workspaceCanvas", true);
        setMinimumSize(180, 156);
    }

    void reset(const ObservationTable &model) {
        points_ = {};
        group_.clear();
        selected_.reset();
        range_ = 1;
        for (int i = 0; i < model.rowCount(); ++i)
            range_ = std::max(range_, polar(model.at(i)).first);
        const int stride = std::max(1, (model.rowCount() + kPlotLimit - 1) / kPlotLimit);
        for (int i = 0; i < model.rowCount(); i += stride)
            points_.append({model.at(i).trackId, project(model.at(i))});
        update();
    }
    void highlight(const course::Plan &plan, int index, const Dataset *data) {
        group_.clear();
        if (!data || index < 0 || index >= plan.rows.size()) {
            select(nullptr);
            return;
        }
        const auto &selected = plan.rows.at(index);
        for (const auto &r : plan.rows) {
            if (r.group == selected.group && group_.size() < kPlotLimit)
                group_.append(project(data->observations.at(r.index)));
        }
        select(&data->observations.at(selected.index));
    }
    void shareProjection(const ObservationPlot &other) {
        points_ = other.points_; // QVector shares immutable projected coordinates until next reset.
        range_ = other.range_;
        group_.clear();
        select(nullptr);
    }
    int pointsShown() const { return int(points_.size()); }
    void select(const Observation *row) {
        selected_ = row ? std::optional<QPointF>(project(*row)) : std::nullopt;
        update();
    }
    std::function<void(quint16)> picked;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), palette().window());
        const QPointF center = rect().center();
        const auto r = radius();
        painter.setPen(palette().mid().color());
        for (int i = 1; i <= 4; ++i) painter.drawEllipse(center, r * i / 4, r * i / 4);
        painter.drawLine(center + QPointF(-r, 0), center + QPointF(r, 0));
        painter.drawLine(center + QPointF(0, -r), center + QPointF(0, r));
        for (int angle = 0; angle < 360; angle += 15) {
            const double a = qDegreesToRadians(double(angle));
            const QPointF v(std::sin(a), std::cos(a));
            painter.drawLine(center + (r - 4) * v, center + r * v);
        }
        painter.setPen(palette().text().color());
        painter.drawText(QPointF(center.x() - 5, center.y() - r - 5), QStringLiteral("北"));
        painter.drawText(QPointF(9, height() - 7), QStringLiteral("%1 m").arg(range_, 0, 'g', 5));
        painter.setPen(QPen(palette().linkVisited().color(), 5, Qt::SolidLine, Qt::RoundCap));
        for (const auto &point : std::as_const(points_)) painter.drawPoint(center + r * point.second);
        painter.setPen(QPen(palette().link().color(), 2));
        for (const auto &point : group_) painter.drawEllipse(center + r * point, 4, 4);
        if (selected_) {
            painter.setPen(QPen(palette().text().color(), 2));
            painter.drawEllipse(center + r * *selected_, 6, 6);
        }
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() != Qt::LeftButton || !picked) return;
        std::optional<quint16> id;
        qreal best = 100;
        for (const auto &point : std::as_const(points_)) {
            const QPointF delta = rect().center() + radius() * point.second - event->position();
            const qreal d = QPointF::dotProduct(delta, delta);
            if (d < best) {
                best = d;
                id = point.first;
            }
        }
        if (id) picked(*id);
    }

private:
    qreal radius() const { return std::max(1.0, std::min(width(), height()) * 0.5 - 24); }
    QPointF project(const Observation &row) const {
        const auto [distance, azimuth] = polar(row);
        const double normalized = distance / range_;
        return QPointF(normalized * std::sin(azimuth), -normalized * std::cos(azimuth));
    }
    double range_ = 1;
    QVector<std::pair<quint16, QPointF>> points_;
    QVector<QPointF> group_;
    std::optional<QPointF> selected_;
};

ObservationPage::ObservationPage(QWidget *parent, csv::InputFiles inputs)
    : QWidget(parent), inputs_(std::move(inputs)), builtIn_(builtInDataset()) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(6);
    auto *row = new QHBoxLayout;
    source_ = new QComboBox(this);
    source_->setObjectName(QStringLiteral("observationSource"));
    source_->addItems({QStringLiteral("内置仿真"), QStringLiteral("用户 CSV / TSV")});
    auto *sourceLabel = new QLabel(QStringLiteral("数据源"), this);
    sourceLabel->setBuddy(source_);
    open_ = new QPushButton(QStringLiteral("打开严格 CSV / TSV…"), this);
    open_->setObjectName("openObservationFile");
    open_->setToolTip("读取 UTF-8 逗号或制表符文件。先校验，确认才替换。");
    auto *save = new QPushButton(QStringLiteral("保存模板…"), this);
    save->setObjectName("saveObservationTemplate");
    row->addWidget(sourceLabel);
    row->addWidget(source_);
    scene_ = new QPushButton("场景设置…", this);
    scene_->setObjectName("configureObservationScene");
    row->addWidget(scene_);
    connect(scene_, &QPushButton::clicked, this, &ObservationPage::configureScene);
    row->addStretch();
    row->addWidget(open_);
    row->addWidget(save);
    layout->addLayout(row);
    metadata_ = new QLabel(this);
    metadata_->setObjectName(QStringLiteral("observationDataset"));
    metadata_->setTextFormat(Qt::PlainText);
    metadata_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    metadata_->setProperty("detailRole", "name");
    layout->addWidget(metadata_);
    auto *filters = new QHBoxLayout;
    frame_ = new QSpinBox(this);
    frame_->setObjectName(QStringLiteral("observationFrame"));
    auto *frameLabel = new QLabel(QStringLiteral("时刻"), this);
    frame_->setKeyboardTracking(false);
    frameLabel->setBuddy(frame_);
    time_ = new QLabel(this);
    auto *filter = new QLineEdit(this);
    filter->setObjectName("observationFilter");
    filter->setPlaceholderText(QStringLiteral("筛选批号"));
    filter->setAccessibleName(QStringLiteral("筛选批号"));
    filter->setMaximumWidth(132);
    play_ = new QPushButton("播放", this);
    step_ = new QPushButton("下一帧", this);
    rewind_ = new QPushButton("首帧", this);
    play_->setObjectName("observationPlay");
    step_->setObjectName("observationStep");
    rewind_->setObjectName("observationRewind");
    play_->setToolTip("每 0.5 秒前进一帧，切帧会清除当前方案。");
    filters->addWidget(rewind_);
    filters->addWidget(play_);
    filters->addWidget(step_);
    connect(rewind_, &QPushButton::clicked, this, [this] { pause(); frame_->setValue(1); });
    connect(step_, &QPushButton::clicked, this, [this] { pause(); frame_->stepUp(); });
    connect(play_, &QPushButton::clicked, this, [this] {
        if (playback_.isActive()) { pause(); return; }
        if (frame_->value() == frame_->maximum()) frame_->setValue(1);
        play_->setText("暂停");
        playback_.start(500);
    });
    connect(&playback_, &QTimer::timeout, this, [this] { frame_->stepUp(); });
    filters->addWidget(frameLabel);
    filters->addWidget(frame_);
    filters->addWidget(time_, 1);
    filters->addWidget(filter);
    auto *inspector = new QPushButton(QStringLiteral("字段详情"), this);
    inspector->setObjectName(QStringLiteral("toggleObservationInspector"));
    inspector->setCheckable(true);
    inspector->setChecked(true);
    filters->addWidget(inspector);
    layout->addLayout(filters);

    auto *split = new QSplitter(this);
    model_ = new ObservationTable(this);
    proxy_ = new ObservationProxy(this);
    proxy_->setSourceModel(model_);
    proxy_->setSortRole(Qt::UserRole);
    proxy_->setFilterKeyColumn(0);
    table_ = new QTableView(split);
    table_->setObjectName(QStringLiteral("observationTable"));
    table_->setModel(proxy_);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSortingEnabled(true);
    table_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    table_->sortByColumn(0, Qt::AscendingOrder);
    table_->setAlternatingRowColors(true);
    table_->setShowGrid(false);
    constexpr std::array<int, 7> widths{54, 72, 68, 80, 64, 62, 70};
    for (int col = 0; col < int(widths.size()); ++col) table_->setColumnWidth(col, widths.at(col));
    table_->verticalHeader()->setVisible(false);
    table_->verticalHeader()->setDefaultSectionSize(30);
    plot_ = new ObservationPlot(split);
    plot_->setObjectName(QStringLiteral("observationPpi"));
    reading_ = readOnlyText(split);
    reading_->setObjectName(QStringLiteral("observationReading"));
    reading_->setAccessibleName(QStringLiteral("航迹原始字段详情"));
    connect(inspector, &QPushButton::toggled, reading_, &QWidget::setVisible);
    split->addWidget(table_);
    split->addWidget(plot_);
    split->addWidget(reading_);
    split->setSizes({490, 250, 200});
    auto *tabs = new QTabWidget(this);
    tabs->setObjectName("evaluationTabs");
    plan_ = new PlanPanel(tabs, inputs_);
    connect(plan_->findChild<QPushButton *>("planRun"), &QPushButton::pressed, this, &ObservationPage::pause);
    connect(plan_->findChild<QPushButton *>("planSettings"), &QPushButton::pressed, this, &ObservationPage::pause);
    for (const auto *name : {"planReopen","planExport","planGroups","planHistory","planConfirm","planMove"})
        connect(plan_->findChild<QPushButton *>(name), &QPushButton::pressed, this, &ObservationPage::pause);
    plan_->selectFrame = [this](int index) { pause(); frame_->setValue(index + 1); };
    groupPlot_ = new ObservationPlot(plan_);
    groupPlot_->setObjectName("planPpi");
    groupPlot_->setToolTip("点选目标查看名次，大环表示当前目标，小环表示同组成员。");
    plan_->attachPlot(groupPlot_);
    groupPlot_->picked = [this](quint16 id) { plan_->pick(id); };
    plan_->highlight = [this](const course::Plan &plan, int index) {
        groupPlot_->highlight(plan, index, active_.get());
    };
    tabs->addTab(split, QStringLiteral("航迹与字段"));
    tabs->addTab(plan_, QStringLiteral("模拟决策"));
    layout->addWidget(tabs, 1);
    connect(tabs, &QTabWidget::currentChanged, this, [this, filter, inspector](int index) {
        pause();
        filter->setVisible(index == 0);
        inspector->setVisible(index == 0);
    });

    dialog_ = new QDialog(this);
    dialog_->setAttribute(Qt::WA_WindowPropagation);
    dialog_->setWindowTitle(QStringLiteral("航迹文件校验"));
    dialog_->resize(760, 500);
    auto *form = new QVBoxLayout(dialog_);
    file_ = new QLabel(dialog_);
    file_->setTextFormat(Qt::PlainText);
    file_->setWordWrap(true);
    form->addWidget(file_);
    progress_ = new QProgressBar(dialog_);
    form->addWidget(progress_);
    preview_ = new QTableWidget(dialog_);
    preview_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    preview_->setObjectName("observationPreview");
    preview_->verticalHeader()->setToolTip("原文件起始行号，包含表头和空行。最多预览前 10 条。");
    preview_->setSelectionBehavior(QAbstractItemView::SelectRows);
    form->addWidget(preview_, 1);
    report_ = readOnlyText(dialog_);
    report_->setObjectName(QStringLiteral("observationValidationReport"));
    form->addWidget(report_, 1);
    auto *buttons = new QHBoxLayout;
    auto *dismiss = new QPushButton(QStringLiteral("取消／关闭"), dialog_);
    apply_ = new QPushButton(QStringLiteral("确认替换"), dialog_);
    apply_->setObjectName(QStringLiteral("applyObservationCsv"));
    recheck_ = new QPushButton("重新校验", dialog_);
    recheck_->setObjectName("recheckObservationFile");
    recheck_->setToolTip("在外部修改并保存文件后，重新读取和校验。不会自动替换当前方案。");
    nextIssue_ = new QPushButton("下一处问题  F8", dialog_);
    nextIssue_->setObjectName("nextObservationIssue");
    buttons->addWidget(recheck_);
    buttons->addWidget(nextIssue_);
    buttons->addStretch();
    buttons->addWidget(dismiss);
    buttons->addWidget(apply_);
    form->addLayout(buttons);

    connect(filter, &QLineEdit::textChanged, proxy_, &QSortFilterProxyModel::setFilterFixedString);
    connect(table_->selectionModel(), &QItemSelectionModel::selectionChanged, this, &ObservationPage::showReading);
    plot_->picked = [this](quint16 id) {
        const auto results = proxy_->match(proxy_->index(0, 0), Qt::UserRole, int(id), 1, Qt::MatchExactly);
        if (!results.isEmpty()) {
            table_->selectRow(results.first().row());
            table_->scrollTo(results.first());
        }
    };
    connect(source_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index == 1 && !imported_) {
            const QSignalBlocker block(source_);
            source_->setCurrentIndex(0);
            open_->click();
            return;
        }
        activate(index == 0 ? builtIn_ : imported_);
    });
    connect(frame_, &QSpinBox::valueChanged, this, &ObservationPage::showSnapshot);
    connect(open_, &QPushButton::clicked, this, [this] {
        pause();
        const auto path = QFileDialog::getOpenFileName(this, QStringLiteral("读取严格航迹表"), {}, QStringLiteral("航迹表格 (*.csv *.tsv);;所有文件 (*)"));
        if (!path.isEmpty()) openCsv(path);
    });
    connect(save, &QPushButton::clicked, this, &ObservationPage::saveTemplate);
    connect(recheck_, &QPushButton::clicked, this, [this] {
        const QString path = inputs_->observationPreview.absolute;
        if (!job_ && !path.isEmpty()) validateFile(path);
    });
    connect(nextIssue_, &QPushButton::clicked, this, &ObservationPage::showNextIssue);
    connect(dismiss, &QPushButton::clicked, dialog_, &QDialog::reject);
    connect(dialog_, &QDialog::rejected, this, [this] {
        if (job_) job_->canceled = true;
        inputs_->observationPreview = {};
        pending_ = {};
    });
    connect(apply_, &QPushButton::clicked, this, [this] {
        if (!pending_.candidate) return;
        imported_ = std::move(pending_.candidate);
        inputs_->observations = imported_->inputFile;
        inputs_->observationPreview = {};
        const QSignalBlocker block(source_);
        source_->setCurrentIndex(1);
        activate(imported_);
        pending_ = {};
        dialog_->accept();
    });
    connect(&watcher_, &QFutureWatcher<Validation>::finished, this, &ObservationPage::finishValidation);
    connect(&progressTimer_, &QTimer::timeout, this, [this] {
        if (job_) progress_->setValue(job_->progress);
    });
    activate(builtIn_);
}

ObservationPage::~ObservationPage() {
    if (sceneJob_) *sceneJob_ = true;
    if (job_) job_->canceled = true;
}

void ObservationPage::pause() {
    playback_.stop();
    play_->setText("播放");
}

void ObservationPage::hideEvent(QHideEvent *event) {
    pause();
    QWidget::hideEvent(event);
}

void ObservationPage::configureScene() {
    pause();
    QDialog dialog(this);
    dialog.setWindowTitle("内置仿真 · 生成后替换当前场景");
    QFormLayout layout(&dialog);
    QComboBox kind;
    kind.setObjectName("observationKind");
    kind.addItems({"交叉航线", "直线航线", "进出范围"});
    kind.setCurrentIndex(kind_);
    QSpinBox seed, count;
    seed.setObjectName("observationSeed");
    seed.setRange(0, 2147483647);
    seed.setValue(seed_);
    count.setObjectName("observationCount");
    count.setRange(1, 1000);
    count.setValue(count_);
    layout.addRow("航线", &kind);
    layout.addRow("随机种子", &seed);
    layout.addRow("生成目标数", &count);
    layout.addRow(new QLabel("30 秒，间隔 500 ms。仅保留有观测的时刻。"));
    QDialogButtonBox buttons;
    buttons.addButton("生成", QDialogButtonBox::AcceptRole)->setObjectName("generateObservationScene");
    buttons.addButton("取消", QDialogButtonBox::RejectRole);
    layout.addRow(&buttons);
    connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return;
    auto *progress = new QProgressDialog("正在生成仿真场景…", "取消", 0, 0, this);
    progress->setWindowModality(Qt::WindowModal);
    progress->setMinimumDuration(0);
    const int k = kind.currentIndex(), s = seed.value(), n = count.value();
    sceneJob_ = std::make_shared<std::atomic_bool>(false);
    const auto token = sceneJob_;
    scene_->setEnabled(false);
    auto *watch = new QFutureWatcher<std::shared_ptr<const Dataset>>(this);
    connect(progress, &QProgressDialog::canceled, this, [token] { *token = true; });
    connect(watch, &QFutureWatcherBase::finished, this, [this, watch, progress, token, k, s, n] {
        progress->hide();
        progress->deleteLater();
        watch->deleteLater();
        sceneJob_.reset();
        scene_->setEnabled(source_->currentIndex() == 0);
        if (*token || source_->currentIndex() != 0) return;
        const auto result = watch->result();
        if (!result) {
            QMessageBox::warning(this, "未更换场景", "生成失败或无有效观测，保留当前数据。");
            return;
        }
        kind_ = k;
        seed_ = s;
        count_ = n;
        builtIn_ = result;
        activate(builtIn_);
    });
    progress->show();
    watch->setFuture(QtConcurrent::run([k, s, n, token] {
        try { return builtInDataset(k, s, n, token.get()); }
        catch (const std::bad_alloc &) { return std::shared_ptr<const Dataset>{}; }
    }));
}

void ObservationPage::activate(std::shared_ptr<const Dataset> dataset) {
    pause();
    if (sceneJob_) *sceneJob_ = true;
    scene_->setEnabled(!sceneJob_ && source_->currentIndex() == 0);
    findChild<QLineEdit *>("observationFilter")->clear();
    active_ = std::move(dataset);
    const QSignalBlocker block(frame_);
    frame_->setRange(active_ ? 1 : 0, active_ ? int(active_->snapshots.size()) : 0);
    frame_->setValue(frame_->minimum());
    frame_->setEnabled(active_ != nullptr);
    showSnapshot();
}

void ObservationPage::showSnapshot() {
    if (frame_->value() == frame_->maximum()) pause();
    step_->setEnabled(frame_->value() < frame_->maximum());
    rewind_->setEnabled(frame_->value() > 1);
    play_->setEnabled(frame_->maximum() > 1);
    plan_->reset(active_, frame_->value() - 1);
    table_->clearSelection();
    // A source or timestamp change replaces the whole view, including selection and plot points.
    model_->reset(active_, frame_->value() - 1);
    plot_->reset(*model_);
    groupPlot_->shareProjection(*plot_);
    showReading();
    time_->setText(active_ ? timeLabel(active_->snapshots.at(frame_->value() - 1).timestampMs, active_->clock) : QString());
    if (!active_) {
        metadata_->setText(QStringLiteral("用户文件尚未载入。"));
        return;
    }
    auto description = QStringLiteral("%1 条观测   /   %2 个批号   /   第 %3 帧，共 %4 帧   /   本帧 %5 条")
        .arg(active_->observations.size()).arg(active_->uniqueTracks).arg(frame_->value())
        .arg(active_->snapshots.size()).arg(model_->rowCount());
    if (plot_->pointsShown() < model_->rowCount())
        description += QStringLiteral(" · 图中抽样 %1 点").arg(plot_->pointsShown());
    metadata_->setToolTip(active_->inputSha256.isEmpty() ? active_->name :
        active_->name + "\nSHA-256  " + QString::fromLatin1(active_->inputSha256));
    metadata_->setText(description + "    ·    " + active_->name);
}

void ObservationPage::showReading() {
    const auto rows = table_->selectionModel()->selectedRows();
    const auto index = rows.isEmpty() ? QModelIndex() : proxy_->mapToSource(rows.first());
    if (!index.isValid()) {
        plot_->select(nullptr);
        reading_->setPlainText(QStringLiteral("选择一条观测查看字段。图为水平投影，俯仰缺失时采用二维近似。"));
        return;
    }
    const auto &row = model_->at(index.row());
    plot_->select(&row);
    QStringList lines{QStringLiteral("批号 %1").arg(row.trackId), timeLabel(row.timestampMs, active_->clock)};
    if (row.sourceLine) lines.append(QStringLiteral("%1 第 %2 行").arg(active_->inputFormat).arg(row.sourceLine));
    if (!row.value(Elevation)) lines.append(QStringLiteral("俯仰缺失，图中采用二维近似。"));
    const auto names = header();
    for (int i = 0; i < FieldCount; ++i) {
        const auto value = row.value(Field(i));
        lines.append(names.at(i + 2) + QStringLiteral("  ") +
            (value ? QString::number(*value, 'g', 17) : QStringLiteral("缺失")));
    }
    reading_->setPlainText(lines.join(u'\n'));
}

void ObservationPage::choosePlan() {
    pause();
    findChild<QTabWidget *>("evaluationTabs")->setCurrentWidget(plan_);
    plan_->findChild<QPushButton *>("planReopen")->click();
}

void ObservationPage::openCsv(const QString &path) {
    pause();
    if (job_ || sceneJob_ || dialog_->isVisible() || path.isEmpty()) return;
    validateFile(path);
    dialog_->open();
}

void ObservationPage::validateFile(const QString &path) {
    inputs_->observationPreview = csv::SourceFile::fromPath(path);
    pending_ = {};
    issueIndex_ = -1;
    recheck_->setVisible(!inputs_->observationPreview.absolute.isEmpty());
    recheck_->setEnabled(false);
    nextIssue_->hide();
    open_->setEnabled(false);
    apply_->setEnabled(false);
    file_->setText(QFileInfo(path).fileName() + QStringLiteral(" · 校验 UTF-8"));
    preview_->clear();
    preview_->setRowCount(0);
    preview_->setColumnCount(0);
    report_->setPlainText(QStringLiteral("正在读取并完整校验文件…"));
    progress_->setValue(0);
    job_ = std::make_shared<csv::ImportControl>();
    progressTimer_.start(80);
    watcher_.setFuture(QtConcurrent::run([path, job = job_] {
        try {
            return validateCsv(path, job.get());
        } catch (const std::bad_alloc &) {
            Validation result;
            result.fileName = QFileInfo(path).fileName();
            result.error = QStringLiteral("内存不足，无法完成校验");
            return result;
        }
    }));
}

void ObservationPage::finishValidation() {
    progressTimer_.stop();
    const bool canceled = job_->canceled;
    progress_->setValue(job_->progress);
    job_.reset();
    open_->setEnabled(true);
    if (canceled) return;
    pending_ = watcher_.result();
    recheck_->setEnabled(!inputs_->observationPreview.absolute.isEmpty());
    file_->setText(QStringLiteral("%1 · %2 字节 · %3").arg(pending_.fileName).arg(pending_.fileBytes)
        .arg(pending_.encoding.isEmpty() ? QStringLiteral("需要有效的 UTF-8") : pending_.encoding));
    preview_->setColumnCount(int(pending_.header.size()));
    preview_->setHorizontalHeaderLabels(pending_.header);
    preview_->setRowCount(int(pending_.preview.size()));
    for (int row = 0; row < pending_.preview.size(); ++row) {
        const auto line = pending_.previewLines.at(row);
        preview_->setVerticalHeaderItem(row, new QTableWidgetItem(QStringLiteral("行 %1").arg(line)));
        const auto &cells = pending_.preview.at(row);
        for (int col = 0; col < std::min(cells.size(), pending_.header.size()); ++col)
            preview_->setItem(row, col, new QTableWidgetItem(cells.at(col)));
    }
    QStringList lines;
    if (!pending_.error.isEmpty()) lines.append(pending_.error);
    lines.append(QStringLiteral("已读 %1 条 · 通过 %2 条 · 拒收 %3 条 · 唯一批号 %4")
        .arg(pending_.total).arg(pending_.passed).arg(pending_.rejected).arg(pending_.uniqueTracks));
    if (pending_.candidate) {
        const auto &d = *pending_.candidate;
        lines.append(QStringLiteral("%1 · %2 帧 · 同一毫秒最多 %3 个目标 · 确认后旧方案会清空")
            .arg(d.inputFormat).arg(d.snapshots.size()).arg(pending_.largestSnapshot));
        if (pending_.largestSnapshot == 1 && pending_.uniqueTracks > 1)
            lines.append(QStringLiteral("提示：各批号时间不同，每帧仅 1 个目标。程序不会自动合并时间。"));
    }
    if (pending_.firstMs && pending_.lastMs) {
        lines.append(QStringLiteral("UTC 范围  %1 — %2")
            .arg(timeLabel(*pending_.firstMs, Clock::UnixUtcMilliseconds),
                 timeLabel(*pending_.lastMs, Clock::UnixUtcMilliseconds)));
    }
    if (pending_.reordered) lines.append(QStringLiteral("记录按时刻及批号稳定排序 · %1 μs").arg(pending_.sortUs));
    for (const auto &required : requiredColumns()) {
        const auto col = pending_.header.indexOf(required);
        lines.append(col < 0 ? QStringLiteral("%1  缺失").arg(required)
                             : QStringLiteral("%1  → 第 %2 列").arg(required).arg(col + 1));
    }
    for (const auto &issue : pending_.issues)
        lines.append(QStringLiteral("第 %1 行  %2").arg(issue.line).arg(issue.reason));
    if (pending_.rejected > pending_.issues.size())
        lines.append(QStringLiteral("报告显示前 %1 条错误。").arg(pending_.issues.size()));
    if (pending_.candidate)
        lines.append("SHA-256  " + QString::fromLatin1(pending_.candidate->inputSha256));
    report_->setPlainText(lines.join(u'\n'));
    nextIssue_->setVisible(!pending_.issues.isEmpty());
    nextIssue_->setEnabled(pending_.issues.size() > 1);
    if (!pending_.issues.isEmpty()) showNextIssue();
    apply_->setEnabled(pending_.candidate != nullptr);
}

void ObservationPage::showNextIssue() {
    if (pending_.issues.isEmpty()) return;
    issueIndex_ = (issueIndex_ + 1) % int(pending_.issues.size());
    const auto &issue = pending_.issues.at(issueIndex_);
    nextIssue_->setText(QStringLiteral("问题 %1/%2  F8").arg(issueIndex_ + 1).arg(pending_.issues.size()));
    nextIssue_->setShortcut(QKeySequence(Qt::Key_F8));
    nextIssue_->setToolTip("按 F8 定位下一个问题。行号包含表头和空行。仅显示前 10 条原始记录。");
    const auto cursor = report_->document()->find(QStringLiteral("第 %1 行  %2").arg(issue.line).arg(issue.reason));
    if (!cursor.isNull()) {
        report_->setTextCursor(cursor);
        report_->ensureCursorVisible();
    }
    const auto row = pending_.previewLines.indexOf(issue.line);
    preview_->clearSelection();
    if (row >= 0) {
        preview_->setCurrentCell(int(row), 0);
        preview_->selectRow(int(row));
        preview_->scrollToItem(preview_->item(int(row), 0));
    } else {
        preview_->setCurrentCell(-1, -1);
    }
}

void ObservationPage::saveTemplate() {
    pause();
    QFileDialog dialog(this, "保存航迹模板", {}, "CSV (*.csv);;TSV (*.tsv)");
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix("csv");
    dialog.selectFile("track-observation-template");
    connect(&dialog, &QFileDialog::filterSelected, &dialog, [&](const QString &filter) {
        dialog.setDefaultSuffix(filter.startsWith("TSV") ? "tsv" : "csv");
    });
    if (dialog.exec() != QDialog::Accepted) return;
    const auto path = dialog.selectedFiles().value(0);
    const bool tsv = path.endsWith(".tsv", Qt::CaseInsensitive);
    if (!tsv && !path.endsWith(".csv", Qt::CaseInsensitive)) {
        QMessageBox::warning(this, "无法保存模板", "请使用 .csv 或 .tsv 文件名。");
        return;
    }
    if (inputs_->matches(path)) {
        QMessageBox::warning(this, "无法保存模板", "不能覆盖导入原件，请另选文件名。");
        return;
    }
    QFile input(QStringLiteral(":/history/track-observation-template.csv"));
    QSaveFile output(path);
    if (input.open(QIODevice::ReadOnly) && output.open(QIODevice::WriteOnly)) {
        auto bytes = input.readAll();
        // The bundled template contains only canonical identifiers and numeric values.
        if (tsv) bytes.replace(',', '\t');
        if (!bytes.isEmpty() && output.write(bytes) == bytes.size() && output.commit()) {
            auto text = metadata_->text().section(" · 已保存", 0, 0);
            metadata_->setText(text + (tsv ? " · 已保存 TSV 模板" : " · 已保存 CSV 模板"));
            return;
        }
    }
    QMessageBox::warning(this, "无法保存模板", "请检查目标目录权限和剩余空间。");
}

} // namespace radar::app
