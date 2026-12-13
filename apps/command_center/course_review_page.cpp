#include "course_review_page.h"

#include "ui/radar_view.h"
#include "ui/target_detail.h"

#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <limits>

namespace radar::app {
namespace {

using course::ObservationReview;
using course::ObservationStatus;

QString statusText(ObservationStatus status) {
    switch (status) {
    case ObservationStatus::Valid: return QStringLiteral("可复核");
    case ObservationStatus::Expired: return QStringLiteral("已过期");
    case ObservationStatus::InvalidTime: return QStringLiteral("时间无效");
    case ObservationStatus::InvalidFields: return QStringLiteral("字段无效或无名次");
    case ObservationStatus::DuplicateId: return QStringLiteral("重复批号");
    }
    return {};
}

QTableWidget *table(QWidget *parent, const QString &name, const QStringList &labels) {
    auto *result = new QTableWidget(0, int(labels.size()), parent);
    result->setObjectName(name);
    result->setHorizontalHeaderLabels(labels);
    result->setSelectionBehavior(QAbstractItemView::SelectRows);
    result->setSelectionMode(QAbstractItemView::SingleSelection);
    result->setEditTriggers(QAbstractItemView::NoEditTriggers);
    result->verticalHeader()->hide();
    result->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    result->horizontalHeader()->setStretchLastSection(true);
    return result;
}

QLabel *plain(QWidget *parent, const char *name, const QString &text = {}) {
    auto *label = new QLabel(text, parent);
    label->setObjectName(QString::fromLatin1(name));
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

void putRow(QTableWidget *table, int row, const QStringList &values) {
    for (int column = 0; column < values.size(); ++column)
        table->setItem(row, column, new QTableWidgetItem(values.at(column)));
}

ui::TrackItem toView(const drone::TargetTrack &track) {
    ui::TrackItem item;
    item.trackId = track.trackId;
    item.insValid = 1;
    item.longitude = track.longitude;
    item.latitude = track.latitude;
    item.altitude = track.altitude;
    item.distance = track.distance;
    item.azimuth = track.azimuth;
    item.elevation = track.elevation;
    item.speed = track.speed;
    item.heading = track.heading;
    item.intensity = track.intensity;
    item.targetType = quint8(track.targetType);
    item.targetSize = quint8(track.targetSize);
    item.pointType = quint8(track.trackPointType);
    item.trackType = quint8(track.trackType);
    item.lostCount = track.lostCount;
    item.quality = track.quality;
    item.rawDistance = track.rawDistance;
    item.rawAzimuth = track.rawAzimuth;
    item.rawElevation = track.rawElevation;
    // Snapshot age is available in the review table, in the scenario clock domain.
    // RadarView's live aging uses wall-session steady time and must not consume it.
    return item;
}

} // namespace

CourseReviewPage::CourseReviewPage(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("courseReviewPage"));
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(plain(this, "courseBoundary",
        QStringLiteral("仅用于课程仿真展示，未经真实数据校准。此页只处理进程内生成的观测数据。")));
    auto *controls = new QHBoxLayout;
    scenario_ = new QComboBox(this);
    scenario_->setAccessibleName(QStringLiteral("仿真场景"));
    scenario_->addItems({QStringLiteral("直线"), QStringLiteral("交叉"), QStringLiteral("进出范围")});
    scenario_->setCurrentIndex(1);
    controls->addWidget(scenario_);
    seed_ = new QSpinBox(this);
    seed_->setObjectName(QStringLiteral("courseSeed"));
    seed_->setAccessibleName(QStringLiteral("种子"));
    seed_->setRange(0, std::numeric_limits<int>::max());
    seed_->setValue(42);
    controls->addWidget(new QLabel(QStringLiteral("种子"), this));
    controls->addWidget(seed_);
    count_ = new QSpinBox(this);
    count_->setAccessibleName(QStringLiteral("目标数"));
    count_->setRange(1, course::kMaxReviewTargets);
    count_->setValue(8);
    controls->addWidget(new QLabel(QStringLiteral("目标数"), this));
    controls->addWidget(count_);
    auto *reset = new QPushButton(QStringLiteral("初始化场景"), this);
    reset->setObjectName(QStringLiteral("courseReset"));
    step_ = new QPushButton(QStringLiteral("下一帧"), this);
    step_->setObjectName(QStringLiteral("courseStep"));
    play_ = new QPushButton(QStringLiteral("播放"), this);
    play_->setObjectName(QStringLiteral("coursePlay"));
    controls->addWidget(reset);
    controls->addWidget(step_);
    controls->addWidget(play_);
    controls->addStretch();
    layout->addLayout(controls);
    summary_ = plain(this, "courseSummary", QStringLiteral("初始化场景后可复核观测。"));
    layout->addWidget(summary_);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);
    radar_ = new ui::RadarView(splitter);
    radar_->setObjectName(QStringLiteral("courseRadar"));
    auto *panels = new QTabWidget(splitter);
    panels->setStyleSheet(QStringLiteral(R"(
        QTabWidget::pane {
            background-color: #101b25;
            border: 1px solid #2b4457;
        }
        QWidget#courseObservationsPanel, QWidget#courseGroupPanel, QWidget#courseDetail {
            background-color: #101b25;
        }
        QTabBar::tab {
            background-color: #172a39;
            color: #d7ebf5;
            border: 1px solid #2b4457;
            padding: 7px 13px;
        }
        QTabBar::tab:selected {
            background-color: #214642;
            border-color: #4b8279;
        }
    )"));
    splitter->addWidget(radar_);
    splitter->addWidget(panels);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    layout->addWidget(splitter, 1);

    auto *reviewPanel = new QWidget(panels);
    reviewPanel->setObjectName(QStringLiteral("courseObservationsPanel"));
    auto *reviewLayout = new QVBoxLayout(reviewPanel);
    filter_ = new QComboBox(reviewPanel);
    filter_->setObjectName(QStringLiteral("courseFilter"));
    filter_->setAccessibleName(QStringLiteral("观测筛选"));
    filter_->addItems({QStringLiteral("全部观测"), QStringLiteral("有复核项"), QStringLiteral("检测点"),
                       QStringLiteral("外推点"), QStringLiteral("被排除")});
    reviewLayout->addWidget(filter_);
    observations_ = table(reviewPanel, QStringLiteral("courseObservationTable"),
        {QStringLiteral("序"), QStringLiteral("批号"), QStringLiteral("核对项"), QStringLiteral("斜距 m"),
         QStringLiteral("速度 m/s"), QStringLiteral("质量"), QStringLiteral("连续丢失"),
         QStringLiteral("年龄 ms"), QStringLiteral("状态")});
    reviewLayout->addWidget(observations_, 1);
    explanation_ = plain(reviewPanel, "courseExplanation", QStringLiteral("选择一条观测查看核对依据。"));
    reviewLayout->addWidget(explanation_);
    panels->addTab(reviewPanel, QStringLiteral("观测排序"));

    auto *groupPanel = new QWidget(panels);
    groupPanel->setObjectName(QStringLiteral("courseGroupPanel"));
    auto *groupLayout = new QVBoxLayout(groupPanel);
    auto *groupControls = new QHBoxLayout;
    groupCount_ = new QSpinBox(groupPanel);
    groupCount_->setObjectName(QStringLiteral("courseGroupCount"));
    groupCount_->setAccessibleName(QStringLiteral("复核组数"));
    groupCount_->setRange(1, course::kMaxReviewTargets);
    groupCount_->setValue(3);
    groupCapacity_ = new QSpinBox(groupPanel);
    groupCapacity_->setObjectName(QStringLiteral("courseGroupCapacity"));
    groupCapacity_->setAccessibleName(QStringLiteral("每组上限"));
    groupCapacity_->setRange(1, course::kMaxReviewTargets);
    groupCapacity_->setValue(4);
    generate_ = new QPushButton(QStringLiteral("生成复核分组"), groupPanel);
    generate_->setObjectName(QStringLiteral("courseGenerateGroups"));
    groupControls->addWidget(new QLabel(QStringLiteral("组数"), groupPanel));
    groupControls->addWidget(groupCount_);
    groupControls->addWidget(new QLabel(QStringLiteral("每组上限"), groupPanel));
    groupControls->addWidget(groupCapacity_);
    groupControls->addWidget(generate_);
    groupLayout->addLayout(groupControls);
    groups_ = table(groupPanel, QStringLiteral("courseGroups"),
        {QStringLiteral("复核组"), QStringLiteral("条数"), QStringLiteral("核对项总数"),
         QStringLiteral("每条平均核对项"), QStringLiteral("观测批号")});
    groupLayout->addWidget(groups_, 1);
    groupState_ = plain(groupPanel, "courseGroupStatus");
    groupLayout->addWidget(groupState_);
    panels->addTab(groupPanel, QStringLiteral("复核分组"));

    detail_ = new ui::TargetDetail(panels);
    detail_->setObjectName(QStringLiteral("courseDetail"));
    panels->addTab(detail_, QStringLiteral("观测详情"));

    timer_ = new QTimer(this);
    timer_->setInterval(int(course::kReviewStepMs));
    connect(timer_, &QTimer::timeout, this, &CourseReviewPage::advanceFrame);
    connect(reset, &QPushButton::clicked, this, &CourseReviewPage::resetScenario);
    connect(step_, &QPushButton::clicked, this, &CourseReviewPage::advanceFrame);
    connect(play_, &QPushButton::clicked, this, [this] {
        if (timer_->isActive()) pause();
        else {
            timer_->start();
            play_->setText(QStringLiteral("暂停"));
            step_->setEnabled(false);
            generate_->setEnabled(false);
        }
    });
    connect(filter_, &QComboBox::currentIndexChanged, this, &CourseReviewPage::refreshTable);
    connect(groupCount_, &QSpinBox::valueChanged, this, &CourseReviewPage::invalidateGroups);
    connect(groupCapacity_, &QSpinBox::valueChanged, this, &CourseReviewPage::invalidateGroups);
    connect(generate_, &QPushButton::clicked, this, &CourseReviewPage::generateGroups);
    connect(groups_, &QTableWidget::itemSelectionChanged, this, &CourseReviewPage::highlightGroup);
    connect(observations_, &QTableWidget::itemSelectionChanged, this, [this] {
        const auto *item = observations_->selectedItems().isEmpty() ? nullptr
            : observations_->item(observations_->currentRow(), 0);
        selectObservation(item ? quint16(item->data(Qt::UserRole).toUInt()) : 0);
    });
    connect(radar_, &ui::RadarView::trackClicked, this, &CourseReviewPage::selectObservation);
    pause();
    invalidateGroups();
}

void CourseReviewPage::pause() {
    timer_->stop();
    play_->setText(QStringLiteral("播放"));
    play_->setEnabled(source_.has_value());
    step_->setEnabled(source_.has_value());
    generate_->setEnabled(source_.has_value() || !batch_.observations.empty());
}

void CourseReviewPage::resetScenario() {
    const auto kind = static_cast<drone::ScenarioKind>(scenario_->currentIndex());
    source_.emplace(kind, std::uint32_t(seed_->value()), count_->value());
    activeScenario_ = QStringLiteral("%1 · 种子 %2").arg(scenario_->currentText()).arg(seed_->value());
    pause();
    selected_ = 0;
    radar_->setTracks({});
    radar_->setMaxRangeMeters(float(source_->horizontalRangeM()));
    advanceFrame();
}

void CourseReviewPage::advanceFrame() {
    if (!source_) return;
    const auto frame = source_->next();
    if (!frame) {
        source_.reset();
        pause();
        summary_->setText(summary_->text() + QStringLiteral(" · 已结束"));
        return;
    }
    batch_ = course::reviewObservations(*frame, qint64(ui::SymbolStyle::kStaleMs + ui::SymbolStyle::kFadeMs));
    const auto excluded = batch_.observations.size() - batch_.rankedCount - batch_.expiredCount;
    summary_->setText(QStringLiteral("%1 · 场景时间 %2 ms · 总计 %3 · 可复核 %4 · 过期 %5 · 无效 %6")
        .arg(activeScenario_).arg(frame->elapsedMs).arg(batch_.observations.size()).arg(batch_.rankedCount)
        .arg(batch_.expiredCount).arg(excluded));
    QVector<ui::TrackItem> display;
    for (const auto &entry : batch_.observations) {
        if (entry.rank) display.append(toView(entry.track));
    }
    radar_->setTracks(display);
    invalidateGroups();
    refreshTable();
}

void CourseReviewPage::refreshTable() {
    const QSignalBlocker guard(observations_);
    observations_->setRowCount(0);
    for (const auto &entry : batch_.observations) {
        const auto &track = entry.track;
        switch (filter_->currentIndex()) {
        case 1: if (!entry.rank || entry.reviewItems() == 1) continue; break;
        case 2: if (!entry.rank || entry.extrapolated) continue; break;
        case 3: if (!entry.rank || !entry.extrapolated) continue; break;
        case 4: if (entry.rank) continue; break;
        default: break;
        }
        const int row = observations_->rowCount();
        observations_->insertRow(row);
        putRow(observations_, row, {
            entry.rank ? QString::number(*entry.rank) : QStringLiteral("—"), QString::number(track.trackId),
            entry.rank ? QString::number(entry.reviewItems()) : QStringLiteral("—"),
            QString::number(track.distance, 'f', 1), QString::number(track.speed, 'f', 1),
            QString::number(track.quality), QString::number(track.lostCount),
            entry.ageMs ? QString::number(*entry.ageMs) : QStringLiteral("—"), statusText(entry.status)
        });
        observations_->item(row, 0)->setData(Qt::UserRole, track.trackId);
    }
    selectObservation(selected_);
}

void CourseReviewPage::selectObservation(quint16 id) {
    const auto found = std::find_if(batch_.observations.begin(), batch_.observations.end(),
        [id](const auto &entry) { return id != 0 && entry.track.trackId == id; });
    const QSignalBlocker guard(observations_);
    observations_->clearSelection();
    selected_ = found == batch_.observations.end() ? 0 : id;
    for (int row = 0; row < observations_->rowCount(); ++row) {
        if (selected_ != 0 && observations_->item(row, 0)->data(Qt::UserRole).toUInt() == selected_) {
            observations_->selectRow(row);
            break;
        }
    }
    if (selected_ == 0) {
        radar_->setSelectedTrack(0);
        detail_->clearTrack();
        explanation_->setText(QStringLiteral("选择一条观测查看核对依据。"));
        return;
    }
    radar_->setSelectedTrack(found->rank ? id : 0);
    detail_->setTrack(toView(found->track));
    if (found->rank) {
        explanation_->setText(QStringLiteral("批号 %1 · 核对项 %2（基础 1，质量低于 50 +%3，连续丢失 +%4，外推 +%5）")
            .arg(id).arg(found->reviewItems()).arg(found->lowQuality ? 1 : 0)
            .arg(found->missingFrames ? 1 : 0).arg(found->extrapolated ? 1 : 0));
    } else {
        explanation_->setText(QStringLiteral("批号 %1 · 排除原因：%2").arg(id).arg(statusText(found->status)));
    }
}

void CourseReviewPage::invalidateGroups() {
    const QSignalBlocker guard(groups_);
    grouping_ = {};
    groups_->setRowCount(0);
    radar_->setHighlightedTracks({});
    groupState_->setText(timer_->isActive() ? QStringLiteral("暂停后可分配当前帧的复核工作。")
                                           : QStringLiteral("等待生成当前帧的复核分组。"));
}

void CourseReviewPage::generateGroups() {
    if (timer_->isActive() || (batch_.observations.empty() && !source_)) return;
    invalidateGroups();
    grouping_ = course::groupReviewWork(batch_, {groupCount_->value(), groupCapacity_->value()});
    if (grouping_.error != course::GroupingError::None) {
        groupState_->setText(grouping_.error == course::GroupingError::InsufficientCapacity
            ? QStringLiteral("容量不足。当前有 %1 条可复核观测。").arg(batch_.rankedCount)
            : QStringLiteral("组数或容量无效。"));
        return;
    }
    for (const auto &group : grouping_.groups) {
        QStringList ids;
        for (const auto id : group.memberIds) ids.append(QString::number(id));
        const int row = groups_->rowCount();
        groups_->insertRow(row);
        putRow(groups_, row, {QString::number(group.id), QString::number(group.memberIds.size()),
            QString::number(group.reviewItems), group.memberIds.empty() ? QStringLiteral("—")
                : QString::number(double(group.reviewItems) / group.memberIds.size(), 'f', 1),
            ids.join(QStringLiteral(", "))});
    }
    QStringList exclusions;
    for (const auto &entry : grouping_.excluded)
        exclusions.append(QStringLiteral("%1（%2）").arg(entry.id).arg(statusText(entry.status)));
    groupState_->setText(QStringLiteral("按累计核对项、组内条数、组号择组。容量检查通过 · 已分组 %1 · 排除 %2\n%3")
        .arg(batch_.rankedCount).arg(grouping_.excluded.size()).arg(exclusions.join(QStringLiteral("、"))));
}

void CourseReviewPage::highlightGroup() {
    const int row = groups_->selectedItems().isEmpty() ? -1 : groups_->currentRow();
    QSet<quint16> ids;
    if (row >= 0 && std::size_t(row) < grouping_.groups.size()) {
        for (const auto id : grouping_.groups.at(std::size_t(row)).memberIds) ids.insert(id);
    }
    radar_->setHighlightedTracks(ids);
}

} // namespace radar::app
