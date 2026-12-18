#include "recording_assessment_page.h"

#include "course_observation_view.h"
#include "ui/radar_view.h"

#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <algorithm>
#include <exception>
#include <limits>

namespace radar::app {
namespace {
using namespace course;

const QStringList signalNames{QStringLiteral("调度压力"), QStringLiteral("缓冲占用"), QStringLiteral("重试压力")};
const QStringList rankNames{QStringLiteral("阈值规则"), QStringLiteral("WSM"), QStringLiteral("TOPSIS")};
const QStringList groupNames{QStringLiteral("贪心基线"), QStringLiteral("K-Means"), QStringLiteral("K-Medoids")};

QString number(std::optional<double> value, int precision = 3) {
    return value ? QString::number(*value, 'f', precision) : QStringLiteral("—");
}

QString status(RecordingStatus state, ObservationStatus observation) {
    switch (state) {
    case RecordingStatus::Ranked: return QStringLiteral("可评估");
    case RecordingStatus::Duplicate: return QStringLiteral("重复航迹");
    case RecordingStatus::MissingSignal: return QStringLiteral("缺少录像特征");
    case RecordingStatus::InvalidSignal: return QStringLiteral("录像特征无效");
    case RecordingStatus::InvalidObservation:
        if (observation == ObservationStatus::Expired) return QStringLiteral("已过期");
        if (observation == ObservationStatus::InvalidTime) return QStringLiteral("时间无效");
        return QStringLiteral("观测字段无效");
    }
    return {};
}

QString groupError(RecordingGroupingError error) {
    switch (error) {
    case RecordingGroupingError::None: return {};
    case RecordingGroupingError::InvalidConfiguration: return QStringLiteral("分组参数无效");
    case RecordingGroupingError::InsufficientCapacity: return QStringLiteral("总容量不足，请增加组数或每组容量");
    case RecordingGroupingError::Canceled: return QStringLiteral("计算已取消");
    case RecordingGroupingError::Inconsistent: return QStringLiteral("分组一致性检查失败");
    }
    return {};
}

QColor groupColor(int id) {
    return QColor::fromHsv((55 + 137 * id) % 360, 150, 240);
}

bool saveFile(const QString &path, const QByteArray &bytes, QString *error) {
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit()) return true;
    if (error) *error = file.errorString();
    return false;
}

} // namespace

RecordingAssessmentPage::RecordingAssessmentPage(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("recordingAssessmentPage"));
    auto *layout = new QVBoxLayout(this);
    auto *controls = new QGridLayout;
    controls->setHorizontalSpacing(8);
    for (int column = 1; column < 8; column += 2) controls->setColumnStretch(column, 1);
    layout->addLayout(controls);
    const auto option = [this](const QStringList &items, const char *name) {
        auto *box = new QComboBox(this);
        box->addItems(items);
        box->setObjectName(QString::fromLatin1(name));
        return box;
    };
    const auto spin = [this](int min, int max, int value, const char *name) {
        auto *box = new QSpinBox(this);
        box->setRange(min, max);
        box->setValue(value);
        box->setObjectName(QString::fromLatin1(name));
        return box;
    };
    const auto field = [this, controls](int row, int column, const QString &label, QWidget *widget) {
        auto *caption = new QLabel(label, this);
        caption->setBuddy(widget);
        controls->addWidget(caption, row, column);
        controls->addWidget(widget, row, column + 1);
    };
    scenario_ = option({QStringLiteral("直线"), QStringLiteral("交叉航线"), QStringLiteral("进出范围")}, "recordingScenario");
    seed_ = spin(0, std::numeric_limits<int>::max(), 42, "recordingSeed");
    count_ = spin(1, course::kMaxReviewTargets, 8, "recordingCount");
    speed_ = option({QStringLiteral("0.5×"), QStringLiteral("1×"), QStringLiteral("2×"), QStringLiteral("4×")}, "recordingSpeed");
    speed_->setCurrentIndex(1);
    field(0, 0, QStringLiteral("场景"), scenario_);
    field(0, 2, QStringLiteral("种子"), seed_);
    field(0, 4, QStringLiteral("航迹数"), count_);
    field(0, 6, QStringLiteral("速度"), speed_);

    rankingMethod_ = option(rankNames, "recordingRankingMethod");
    rankingMethod_->setCurrentIndex(1);
    groupingMethod_ = option(groupNames, "recordingGroupingMethod");
    groupingMethod_->setCurrentIndex(2);
    groups_ = spin(1, 32, 3, "recordingGroups");
    capacity_ = spin(1, 32, 4, "recordingCapacity");
    field(1, 0, QStringLiteral("评分"), rankingMethod_);
    field(1, 2, QStringLiteral("分组"), groupingMethod_);
    field(1, 4, QStringLiteral("组数"), groups_);
    field(1, 6, QStringLiteral("每组容量"), capacity_);
    for (std::size_t i = 0; i < weights_.size(); ++i) {
        auto *weight = new QDoubleSpinBox(this);
        weight->setRange(0, 100);
        weight->setDecimals(2);
        weight->setValue(1);
        weight->setObjectName(QStringLiteral("recordingWeight%1").arg(i));
        weights_[i] = weight;
        field(2, int(2 * i), signalNames.at(qsizetype(i)), weight);
    }

    auto *actions = new QHBoxLayout;
    layout->addLayout(actions);
    const auto button = [this, actions](const QString &label, const char *name) {
        auto *control = new QPushButton(label, this);
        control->setObjectName(QString::fromLatin1(name));
        actions->addWidget(control);
        return control;
    };
    auto *initializeButton = button(QStringLiteral("初始化 / 重置"), "recordingInitialize");
    play_ = button(QStringLiteral("播放"), "recordingPlay");
    step_ = button(QStringLiteral("单步"), "recordingStep");
    evaluate_ = button(QStringLiteral("重新计算"), "recordingEvaluate");
    cancel_ = button(QStringLiteral("取消"), "recordingCancel");
    export_ = button(QStringLiteral("导出实验"), "recordingExport");
    auto *defaults = button(QStringLiteral("默认参数"), "recordingDefaults");
    actions->addStretch();
    timeline_ = new QSlider(Qt::Horizontal, this);
    timeline_->setObjectName(QStringLiteral("recordingTimeline"));
    timeline_->setAccessibleName(QStringLiteral("合成场景回放时间轴"));
    timeline_->setRange(0, 0);
    layout->addWidget(timeline_);
    status_ = new QLabel(QStringLiteral("合成数据 · 录像中断评估 · 请初始化场景"), this);
    status_->setObjectName(QStringLiteral("recordingStatus"));
    status_->setWordWrap(true);
    layout->addWidget(status_);
    progress_ = new QProgressBar(this);
    progress_->setObjectName(QStringLiteral("recordingProgress"));
    layout->addWidget(progress_);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    layout->addWidget(splitter, 1);
    radar_ = new ui::RadarView(splitter);
    radar_->setObjectName(QStringLiteral("recordingRadar"));
    radar_->setAccessibleName(QStringLiteral("合成航迹与复核分组"));
    splitter->addWidget(radar_);
    auto *sidebar = new QWidget(splitter);
    auto *sideLayout = new QVBoxLayout(sidebar);
    const auto table = [sidebar, sideLayout](const QStringList &titles, const char *name) {
        auto *view = new QTableWidget(0, titles.size(), sidebar);
        view->setObjectName(QString::fromLatin1(name));
        view->setHorizontalHeaderLabels(titles);
        view->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        view->horizontalHeader()->setStretchLastSection(true);
        view->verticalHeader()->hide();
        view->setEditTriggers(QAbstractItemView::NoEditTriggers);
        view->setSelectionMode(QAbstractItemView::SingleSelection);
        view->setSelectionBehavior(QAbstractItemView::SelectRows);
        sideLayout->addWidget(view, 1);
        return view;
    };
    ranking_ = table({QStringLiteral("名次"), QStringLiteral("航迹"), QStringLiteral("中断指数"),
                      QStringLiteral("可信度"), QStringLiteral("等级"), QStringLiteral("状态")}, "recordingRanking");
    explanation_ = new QLabel(QStringLiteral("选择航迹查看评分依据"), sidebar);
    explanation_->setObjectName(QStringLiteral("recordingExplanation"));
    explanation_->setWordWrap(true);
    explanation_->setMinimumHeight(58);
    explanation_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    sideLayout->addWidget(explanation_);
    groupTable_ = table({QStringLiteral("复核组"), QStringLiteral("负载"), QStringLiteral("Medoid"),
                         QStringLiteral("成员")}, "recordingGroupTable");
    comparison_ = new QLabel(sidebar);
    comparison_->setObjectName(QStringLiteral("recordingComparison"));
    comparison_->setWordWrap(true);
    comparison_->setMinimumHeight(82);
    comparison_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    sideLayout->addWidget(comparison_);
    splitter->addWidget(sidebar);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 4);
    splitter->setSizes({480, 640});

    timer_ = new QTimer(this);
    progressTimer_ = new QTimer(this);
    progressTimer_->setInterval(30);
    connect(progressTimer_, &QTimer::timeout, this, [this] {
        if (control_) progress_->setValue(control_->progress.load(std::memory_order_relaxed));
    });
    connect(&watcher_, &QFutureWatcher<Run>::finished, this, &RecordingAssessmentPage::finish);
    connect(initializeButton, &QPushButton::clicked, this, &RecordingAssessmentPage::initialize);
    connect(timer_, &QTimer::timeout, this, &RecordingAssessmentPage::advance);
    connect(step_, &QPushButton::clicked, this, &RecordingAssessmentPage::advance);
    connect(play_, &QPushButton::clicked, this, [this] {
        if (timer_->isActive()) {
            pause();
        } else {
            if (timeline_->value() == timeline_->maximum()) timeline_->setValue(0);
            timer_->start(1000 >> speed_->currentIndex());
            updateActions();
        }
    });
    connect(timeline_, &QSlider::valueChanged, this, &RecordingAssessmentPage::assess);
    connect(evaluate_, &QPushButton::clicked, this, &RecordingAssessmentPage::assess);
    connect(cancel_, &QPushButton::clicked, this, [this] {
        pause();
        cancel();
    });
    connect(speed_, &QComboBox::currentIndexChanged, this, [this] {
        if (timer_->isActive()) timer_->setInterval(1000 >> speed_->currentIndex());
    });
    connect(rankingMethod_, &QComboBox::currentIndexChanged, this, &RecordingAssessmentPage::showRanking);
    connect(groupingMethod_, &QComboBox::currentIndexChanged, this, &RecordingAssessmentPage::showGroups);
    connect(radar_, &ui::RadarView::trackClicked, this, &RecordingAssessmentPage::selectObservation);
    connect(ranking_, &QTableWidget::currentCellChanged, this, [this](int row) {
        if (!rendering_) selectObservation(row < 0 ? 0 : ranking_->item(row, 1)->text().toUShort());
    });
    connect(groupTable_, &QTableWidget::currentCellChanged, this, [this](int row) {
        QSet<quint16> ids;
        if (run_ && row >= 0) {
            const auto &result = run_->groups[std::size_t(groupingMethod_->currentIndex())];
            if (std::size_t(row) < result.groups.size()) {
                for (const auto id : result.groups[row].workload.memberIds) ids.insert(id);
            }
        }
        radar_->setHighlightedTracks(ids);
    });
    const auto sourceChanged = [this] {
        configured_ = false;
        pause();
        cancel();
        run_.reset();
        radar_->setTracks({});
        showRanking();
        showGroups();
        status_->setText(QStringLiteral("场景参数已修改，请初始化"));
        updateActions();
    };
    connect(scenario_, &QComboBox::currentIndexChanged, this, sourceChanged);
    connect(seed_, &QSpinBox::valueChanged, this, sourceChanged);
    connect(count_, &QSpinBox::valueChanged, this, sourceChanged);
    connect(groups_, &QSpinBox::valueChanged, this, &RecordingAssessmentPage::assess);
    connect(capacity_, &QSpinBox::valueChanged, this, &RecordingAssessmentPage::assess);
    for (auto *weight : weights_) connect(weight, &QDoubleSpinBox::valueChanged, this, &RecordingAssessmentPage::assess);
    connect(defaults, &QPushButton::clicked, this, [this] {
        configured_ = false;
        scenario_->setCurrentIndex(0);
        seed_->setValue(42);
        count_->setValue(8);
        speed_->setCurrentIndex(1);
        groups_->setValue(3);
        capacity_->setValue(4);
        rankingMethod_->setCurrentIndex(1);
        groupingMethod_->setCurrentIndex(2);
        for (auto *weight : weights_) weight->setValue(1);
        initialize();
    });
    connect(export_, &QPushButton::clicked, this, [this] {
        const auto directory = QFileDialog::getExistingDirectory(this, QStringLiteral("选择实验导出目录"));
        if (directory.isEmpty()) return;
        QString error;
        const auto saved = exportRun(directory, &error);
        status_->setText(saved.isEmpty() ? error : QStringLiteral("实验已保存至 %1").arg(saved));
    });
    updateActions();
}

RecordingAssessmentPage::~RecordingAssessmentPage() {
    cancel();
}

void RecordingAssessmentPage::pause() {
    timer_->stop();
    updateActions();
}

void RecordingAssessmentPage::initialize() {
    pause();
    radar_->setTracks({});
    selected_ = 0;
    course::ReviewScenario source(static_cast<drone::ScenarioKind>(scenario_->currentIndex()),
                                  static_cast<std::uint32_t>(seed_->value()), count_->value());
    frames_.clear();
    while (auto frame = source.next()) frames_.push_back(std::move(*frame));
    radar_->setMaxRangeMeters(static_cast<float>(source.horizontalRangeM()));
    const QSignalBlocker block(timeline_);
    timeline_->setRange(0, int(frames_.size()) - 1);
    timeline_->setValue(0);
    configured_ = true;
    assess();
}

void RecordingAssessmentPage::advance() {
    if (!configured_ || watcher_.isRunning()) return;
    if (timeline_->value() == timeline_->maximum()) {
        pause();
        return;
    }
    timeline_->setValue(timeline_->value() + 1);
}

void RecordingAssessmentPage::assess() {
    if (!configured_) return;
    if (control_) {
        pending_ = true;
        control_->canceled = true;
        return;
    }
    pending_ = false;
    Run run;
    run.context.seed = std::uint32_t(seed_->value());
    run.scenario = scenario_->currentText();
    run.targetCount = count_->value();
    run.playbackSpeed = speed_->currentIndex();
    run.groupConfig.limits = {groups_->value(), capacity_->value()};
    run.groupConfig.seed = run.context.seed;
    for (std::size_t j = 0; j < weights_.size(); ++j) run.riskConfig.weights[j] = weights_[j]->value();
    const auto frame = frames_.at(std::size_t(timeline_->value()));
    if (!run_ || frame.elapsedMs != run_->elapsedMs + course::kReviewStepMs) radar_->setTracks({});
    run_.reset();
    status_->setText(QStringLiteral("合成数据 · 正在计算录像中断指数和复核分组"));
    progress_->setValue(0);
    control_ = std::make_shared<course::RecordingGroupingControl>();
    const auto control = control_;
    auto future = QtConcurrent::run([frame, control, run = std::move(run)]() mutable {
        QElapsedTimer elapsed;
        elapsed.start();
        run.elapsedMs = frame.elapsedMs;
        try {
            std::vector<course::RecordingRiskInput> inputs;
            std::vector<course::RecordingTruth> truth;
            for (auto &row : course::reviewObservations(frame, 3000).observations) {
                const auto id = row.track.trackId;
                if (row.status == course::ObservationStatus::Valid) run.display.push_back(toCourseView(row.track));
                inputs.push_back({row, course::recordingSignals(run.context, id, run.elapsedMs)});
                truth.push_back(course::recordingTruth(run.context, id, run.elapsedMs));
            }
            run.risk = course::assessRecordingRisk(inputs, run.riskConfig);
            if (!run.risk.error.empty()) {
                run.error = QStringLiteral("至少需要一个正权重");
            } else {
                for (std::size_t i = 0; i < run.groups.size() && !control->canceled; ++i) {
                    run.evaluation[i] = course::evaluateRecordingRisk(run.risk, static_cast<course::RecordingMethod>(i), truth, 5);
                    auto config = run.groupConfig;
                    config.method = static_cast<course::RecordingGroupingMethod>(i);
                    run.groups[i] = course::clusterRecordings(run.risk, config, control.get());
                }
            }
        } catch (const std::exception &error) {
            run.error = QString::fromUtf8(error.what());
        }
        run.runtimeMs = elapsed.nsecsElapsed() / 1000000.0;
        return run;
    });
    watcher_.setFuture(future);
    progressTimer_->start();
    updateActions();
}

void RecordingAssessmentPage::finish() {
    progressTimer_->stop();
    const bool canceled = control_ && control_->canceled;
    control_.reset();
    if (pending_ && configured_) {
        assess();
        return;
    }
    if (!canceled && configured_) {
        run_ = watcher_.result();
        radar_->setTracks(run_->display);
        status_->setText(run_->error.isEmpty()
            ? QStringLiteral("合成数据 · %1 · %2 s · 计算 %3 ms").arg(run_->scenario)
                  .arg(run_->elapsedMs / 1000.0, 0, 'f', 1).arg(run_->runtimeMs, 0, 'f', 2)
            : run_->error);
        progress_->setValue(100);
    } else if (configured_) {
        status_->setText(QStringLiteral("计算已取消"));
    }
    showRanking();
    showGroups();
    updateActions();
}

void RecordingAssessmentPage::cancel() {
    pending_ = false;
    if (control_) control_->canceled = true;
}

void RecordingAssessmentPage::showRanking() {
    rendering_ = true;
    ranking_->setRowCount(0);
    if (run_) {
        const auto method = static_cast<course::RecordingMethod>(rankingMethod_->currentIndex());
        std::vector<const course::RecordingRiskRow *> ordered;
        for (const auto &row : run_->risk.rows) ordered.push_back(&row);
        std::stable_sort(ordered.begin(), ordered.end(), [method](const auto *a, const auto *b) {
            const auto rank = [method](const auto *row) {
                return row->status == course::RecordingStatus::Ranked ? row->score(method).rank
                                                                    : std::numeric_limits<std::size_t>::max();
            };
            return rank(a) < rank(b);
        });
        for (const auto *row : ordered) {
            const auto &score = row->score(method);
            const bool ranked = row->status == course::RecordingStatus::Ranked;
            const auto level = score.index >= 70 ? QStringLiteral("高") :
                               score.index >= 40 ? QStringLiteral("中") : QStringLiteral("低");
            const QStringList values{ranked ? QString::number(score.rank) : QStringLiteral("—"),
                                     QString::number(row->id), ranked ? number(score.index, 1) : QStringLiteral("—"),
                                     number(row->credibility, 1), ranked ? level : QStringLiteral("—"),
                                     status(row->status, row->observationStatus)};
            const auto index = ranking_->rowCount();
            ranking_->insertRow(index);
            for (int i = 0; i < values.size(); ++i) ranking_->setItem(index, i, new QTableWidgetItem(values.at(i)));
        }
    }
    rendering_ = false;
    selectObservation(selected_);
}

void RecordingAssessmentPage::selectObservation(quint16 id) {
    const QSignalBlocker block(ranking_);
    ranking_->clearSelection();
    ranking_->setCurrentCell(-1, -1);
    selected_ = 0;
    radar_->setSelectedTrack(0);
    explanation_->setText(QStringLiteral("选择航迹查看评分依据"));
    if (!run_ || id == 0) return;
    const auto found = std::find_if(run_->risk.rows.begin(), run_->risk.rows.end(), [id](const auto &row) { return row.id == id; });
    if (found == run_->risk.rows.end()) return;
    selected_ = id;
    radar_->setSelectedTrack(id);
    for (int row = 0; row < ranking_->rowCount(); ++row) {
        if (ranking_->item(row, 1)->text().toUShort() == id) ranking_->setCurrentCell(row, 1);
    }
    const auto method = static_cast<course::RecordingMethod>(rankingMethod_->currentIndex());
    QStringList details;
    for (std::size_t j = 0; j < course::kRecordingFeatures; ++j) {
        const auto &score = found->score(method);
        auto contribution = QString();
        if (found->status == course::RecordingStatus::Ranked) {
            contribution = method == course::RecordingMethod::Topsis
                ? QStringLiteral("（距优/劣平方 %1 / %2）").arg(number(score.distanceFromBestSquared[j], 5),
                                                               number(score.distanceFromWorstSquared[j], 5))
                : QStringLiteral("（%1 分）").arg(number(score.contributions[j], 2));
        }
        details << QStringLiteral("%1 %2%3").arg(signalNames.at(qsizetype(j)), number(found->features.values[j]), contribution);
    }
    details << QStringLiteral("帧龄 %1 ms，质量 %2，缺测 %3，%4，完整度 %5")
                   .arg(found->ageMs ? QString::number(*found->ageMs) : QStringLiteral("—"))
                   .arg(found->quality).arg(found->lostCount)
                   .arg(found->extrapolated ? QStringLiteral("外推") : QStringLiteral("观测"))
                   .arg(number(found->completeness));
    explanation_->setText(details.join(QStringLiteral(" · ")));
}

void RecordingAssessmentPage::showGroups() {
    groupTable_->setRowCount(0);
    radar_->setHighlightedTracks({});
    radar_->setObservationColors({});
    comparison_->clear();
    if (!run_ || !run_->error.isEmpty()) return;
    const auto &grouping = run_->groups[std::size_t(groupingMethod_->currentIndex())];
    QHash<quint16, QColor> colors;
    for (const auto &group : grouping.groups) {
        const auto color = groupColor(group.workload.id);
        QStringList members;
        for (const auto id : group.workload.memberIds) {
            colors.insert(id, color);
            members << QString::number(id);
        }
        const QStringList values{QString::number(group.workload.id),
            QStringLiteral("%1 条 / %2 项").arg(members.size()).arg(group.workload.reviewItems),
            group.medoid ? QString::number(*group.medoid) : QStringLiteral("—"), members.join(QStringLiteral(", "))};
        const auto row = groupTable_->rowCount();
        groupTable_->insertRow(row);
        for (int col = 0; col < values.size(); ++col) groupTable_->setItem(row, col, new QTableWidgetItem(values.at(col)));
        groupTable_->item(row, 0)->setForeground(color);
    }
    radar_->setObservationColors(colors);
    QStringList results;
    const auto &metrics = grouping.metrics;
    results << (grouping.error == course::RecordingGroupingError::None
        ? QStringLiteral("轮廓 %1 · DB %2 · 负载 CV %3 · 排除 %4")
              .arg(number(metrics.silhouette), number(metrics.daviesBouldin), number(metrics.loadCv))
              .arg(grouping.excluded.size())
        : groupError(grouping.error));
    for (std::size_t i = 0; i < run_->groups.size(); ++i) {
        const auto &rank = run_->evaluation[i];
        const auto &group = run_->groups[i];
        results << QStringLiteral("%1 NDCG@%2 %3 · %4 轮廓 %5")
                       .arg(rankNames.at(qsizetype(i))).arg(rank.topK).arg(number(rank.ndcg),
                            groupNames.at(qsizetype(i)), number(group.metrics.silhouette));
    }
    comparison_->setText(results.join(QLatin1Char('\n')));
}

void RecordingAssessmentPage::updateActions() {
    const bool busy = bool(control_);
    timeline_->setEnabled(configured_);
    progress_->setVisible(busy);
    play_->setEnabled(configured_);
    play_->setText(timer_->isActive() ? QStringLiteral("暂停") : QStringLiteral("播放"));
    step_->setEnabled(configured_ && !busy && timeline_->value() < timeline_->maximum());
    evaluate_->setEnabled(configured_ && !busy);
    cancel_->setEnabled(busy);
    export_->setEnabled(!busy && run_ && run_->error.isEmpty() && !timer_->isActive());
}

QString RecordingAssessmentPage::exportRun(const QString &directory, QString *error) const {
    if (!run_ || !run_->error.isEmpty() || control_ || timer_->isActive()) {
        if (error) *error = QStringLiteral("请暂停并等待一批有效评估完成");
        return {};
    }
    const auto &run = *run_;
    QTemporaryDir output(QDir(directory).filePath(QStringLiteral("recording-assessment-XXXXXX")));
    if (!output.isValid()) {
        if (error) *error = output.errorString();
        return {};
    }
    QByteArray inputBytes, scoreBytes, groupBytes;
    QTextStream input(&inputBytes), scores(&scoreBytes), groups(&groupBytes);
    for (auto *stream : {&input, &scores, &groups}) stream->setRealNumberPrecision(17);
    input << "id,scheduler,buffer,retry,age_ms,quality,lost,extrapolated,observation_status\n";
    scores << "id,status,credibility,rule_score,rule_rank,wsm_score,wsm_rank,topsis_score,topsis_rank\n";
    groups << "method,group,capacity,review_items,medoid,member\n";
    for (const auto &row : run.risk.rows) {
        input << row.id;
        for (const auto feature : row.features.values) {
            input << ',';
            if (feature) input << *feature;
        }
        input << ',';
        if (row.ageMs) input << *row.ageMs;
        input << ',' << int(row.quality) << ',' << int(row.lostCount) << ',' << int(row.extrapolated)
              << ',' << int(row.observationStatus) << '\n';
        scores << row.id << ',' << int(row.status) << ',';
        if (row.credibility) scores << *row.credibility;
        for (const auto &score : row.scores) {
            scores << ',';
            if (score.rank) scores << score.index << ',' << score.rank;
            else scores << ',';
        }
        scores << '\n';
    }
    QJsonArray comparison, weights;
    for (const auto weight : run.riskConfig.weights) weights.append(weight);
    for (std::size_t i = 0; i < run.groups.size(); ++i) {
        const auto &grouping = run.groups[i];
        const auto method = i == 0 ? "greedy" : i == 1 ? "kmeans" : "kmedoids";
        for (const auto &group : grouping.groups) {
            const auto line = [&](std::optional<std::uint16_t> member) {
                groups << method << ',' << group.workload.id << ',' << run.groupConfig.limits.capacityPerGroup
                       << ',' << group.workload.reviewItems << ',';
                if (group.medoid) groups << *group.medoid;
                groups << ',';
                if (member) groups << *member;
                groups << '\n';
            };
            if (group.workload.memberIds.empty()) line(std::nullopt);
            for (const auto id : group.workload.memberIds) line(id);
        }
        const auto jsonNumber = [](std::optional<double> value) {
            return value ? QJsonValue(*value) : QJsonValue(QJsonValue::Null);
        };
        const auto &rank = run.evaluation[i];
        comparison.append(QJsonObject{{"scoring_method", rankNames.at(qsizetype(i))}, {"grouping_method", method},
            {"spearman", jsonNumber(rank.spearman)}, {"kendall_tau_b", jsonNumber(rank.kendallTauB)},
            {"ndcg", jsonNumber(rank.ndcg)}, {"top_k", int(rank.topK)}, {"top_k_overlap", jsonNumber(rank.topKOverlap)},
            {"silhouette", jsonNumber(grouping.metrics.silhouette)}, {"db", jsonNumber(grouping.metrics.daviesBouldin)},
            {"load_cv", jsonNumber(grouping.metrics.loadCv)}, {"iterations", int(grouping.iterations)},
            {"converged", grouping.converged}, {"grouping_ms", grouping.elapsedMs}, {"grouping_error", int(grouping.error)}});
    }
    input.flush();
    scores.flush();
    groups.flush();
    const auto hash = [](const QByteArray &bytes) {
        return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    };
    const QJsonObject manifest{{"id", QDir(output.path()).dirName()},
        {"dataset", "in-process fictional recorder exercise"}, {"created_utc", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
        {"scene", run.scenario}, {"seed", qint64(run.context.seed)}, {"sensor_noise", run.context.sensorNoise},
        {"elapsed_ms", qint64(run.elapsedMs)}, {"track_count", run.targetCount}, {"playback_speed", 0.5 * (1 << run.playbackSpeed)},
        {"weights", weights}, {"group_count", run.groupConfig.limits.groupCount},
        {"group_capacity", run.groupConfig.limits.capacityPerGroup}, {"group_iterations", int(run.groupConfig.maxIterations)},
        {"group_distance", "euclidean"}, {"group_initialization", "farthest_first"},
        {"ranking_version", course::kRecordingRiskVersion}, {"grouping_version", course::kRecordingGroupingVersion},
        {"runtime_ms", run.runtimeMs}, {"comparison", comparison},
        {"sha256", QJsonObject{{"input.csv", hash(inputBytes)}, {"ranking.csv", hash(scoreBytes)},
                               {"grouping.csv", hash(groupBytes)}}}};
    if (!saveFile(output.filePath(QStringLiteral("input.csv")), inputBytes, error) ||
        !saveFile(output.filePath(QStringLiteral("ranking.csv")), scoreBytes, error) ||
        !saveFile(output.filePath(QStringLiteral("grouping.csv")), groupBytes, error) ||
        !saveFile(output.filePath(QStringLiteral("run.json")), QJsonDocument(manifest).toJson(), error)) return {};
    output.setAutoRemove(false);
    return output.path();
}

} // namespace radar::app
