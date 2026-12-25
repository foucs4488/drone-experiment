#include "history_page.h"
#include "services/history_reporting.h"

#include <QComboBox>
#include <QFileDialog>
#include <QElapsedTimer>
#include <QFile>
#include <QMessageBox>
#include <QSaveFile>
#include <QLineEdit>
#include <QProgressBar>
#include <QStackedWidget>
#include <QTimer>
#include <cmath>
#include <new>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <utility>

namespace radar::ui {
namespace {

QLabel *plainLabel(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

QString valueText(const std::optional<double> &value) {
    return value ? QString::number(*value, 'g', 10) : QStringLiteral("—");
}

} // namespace

HistoryPage::HistoryPage(QWidget *parent, csv::InputFiles inputs)
    : QWidget(parent), inputs_(std::move(inputs)) {
    setObjectName(QStringLiteral("offlineHistory"));
    auto *root = new QVBoxLayout(this);
    auto *navigation = new QHBoxLayout;
    auto *back = new QPushButton(QStringLiteral("导入设置"), this);
    back->setObjectName(QStringLiteral("historyImportSettings"));
    returnPlayback_ = new QPushButton(QStringLiteral("返回回放"), this);
    returnPlayback_->setObjectName(QStringLiteral("historyReturnPlayback"));
    clear_ = new QPushButton(QStringLiteral("清空数据集"), this);
    clear_->setObjectName(QStringLiteral("historyClear"));
    navigation->addWidget(back);
    navigation->addWidget(returnPlayback_);
    navigation->addWidget(clear_);
    navigation->addStretch();
    exportRows_ = new QPushButton(QStringLiteral("导出坐标 CSV"), this);
    exportStats_ = new QPushButton(QStringLiteral("导出轨迹统计"), this);
    navigation->addWidget(exportRows_);
    navigation->addWidget(exportStats_);
    connect(exportRows_, &QPushButton::clicked, this, [this] { exportCurrent(false); });
    connect(exportStats_, &QPushButton::clicked, this, [this] { exportCurrent(true); });
    root->addLayout(navigation);
    panels_ = new QStackedWidget(this);
    root->addWidget(panels_, 1);
    importer_ = new QWidget(panels_);
    playback_ = new HistoryPlayback(panels_, inputs_);
    panels_->addWidget(importer_);
    panels_->addWidget(playback_);
    connect(back, &QPushButton::clicked, this, [this] {
        playback_->suspend();
        panels_->setCurrentWidget(importer_);
    });
    connect(returnPlayback_, &QPushButton::clicked, this, [this] { panels_->setCurrentWidget(playback_); });
    connect(clear_, &QPushButton::clicked, this, [this] {
        playback_->clear();
        inputs_->history = {};
        inputs_->historyPreview = {};
        source_.clear();
        resetPreview();
        fileLabel_->setText("选择 UTF-8 表格");
        fileLabel_->setToolTip({});
        status_->setText("已清空回放和预览。请重新打开文件或加载示例。");
        active_ = false;
        activeLabel_->setText(QStringLiteral("尚未载入数据集"));
        panels_->setCurrentWidget(importer_);
        updateActions();
    });
    auto *layout = new QVBoxLayout(importer_);
    auto *title = plainLabel(QStringLiteral("表格导入与历史回放"), this);
    title->setObjectName(QStringLiteral("sectionTitle"));
    layout->addWidget(title);
    activeLabel_ = plainLabel(QStringLiteral("尚未载入数据集"), this);
    activeLabel_->setObjectName(QStringLiteral("historyActive"));
    layout->addWidget(activeLabel_);

    auto *actions = new QHBoxLayout;
    open_ = new QPushButton(QStringLiteral("打开 CSV / TSV…"), this);
    open_->setObjectName(QStringLiteral("openHistory"));
    actions->addWidget(open_);
    example_ = new QPushButton(QStringLiteral("NGSIM 样本"), this);
    crossing_ = new QPushButton(QStringLiteral("中心穿越示例"), this);
    example_->setObjectName(QStringLiteral("historyExample"));
    actions->addWidget(example_);
    leica_ = new QPushButton(QStringLiteral("UZH-FPV 光学样本"), this);
    leica_->setObjectName(QStringLiteral("historyLeicaExample"));
    leica_->setToolTip(QStringLiteral("UZH-FPV Leica 光学位置参考 · CC BY-NC-SA 3.0"));
    actions->addWidget(leica_);
    actions->addWidget(crossing_);
    auto *templateButton = new QPushButton(QStringLiteral("保存 CSV 模板"), this);
    templateButton->setEnabled(QFile::exists(QStringLiteral(":/history/history-template.csv")));
    actions->addWidget(templateButton);
    connect(templateButton, &QPushButton::clicked, this, [this] {
        QFileDialog dialog(this, "保存 CSV 模板", {}, "CSV (*.csv)");
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setDefaultSuffix("csv");
        dialog.selectFile("history-template.csv");
        if (dialog.exec() != QDialog::Accepted) return;
        const auto path = dialog.selectedFiles().value(0);
        if (!path.endsWith(".csv", Qt::CaseInsensitive)) {
            status_->setText("请使用 .csv 文件名。");
            return;
        }
        if (inputs_->matches(path)) {
            status_->setText(QStringLiteral("不能覆盖导入原件，请为模板另选文件名。"));
            return;
        }
        QFile model(QStringLiteral(":/history/history-template.csv"));
        QSaveFile output(path);
        if (!model.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly)) {
            status_->setText(QStringLiteral("无法保存模板。"));
            return;
        }
        const auto bytes = model.readAll();
        if (output.write(bytes) != bytes.size() || !output.commit())
            status_->setText(QStringLiteral("无法完整写入模板。"));
        else status_->setText(QStringLiteral("CSV 模板已保存。"));
    });
    connect(example_, &QPushButton::clicked, this, [this] {
        openCsv(QStringLiteral(":/history/ngsim/us101.csv"));
    });
    connect(leica_, &QPushButton::clicked, this, [this] {
        openCsv(QStringLiteral(":/history/uzh-fpv/uzh-leica-indoor-forward-3.csv"));
    });
    connect(crossing_, &QPushButton::clicked, this, [this] {
        openCsv(QStringLiteral(":/history/overhead-crossing.csv"));
    });
    fileLabel_ = plainLabel(QStringLiteral("选择 UTF-8 表格"), this);
    actions->addWidget(fileLabel_, 1);
    layout->addLayout(actions);
    setupMapping(layout);

    preview_ = new QTableWidget(this);
    preview_->setObjectName(QStringLiteral("historyPreview"));
    preview_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    preview_->horizontalHeader()->setDefaultSectionSize(118);
    preview_->verticalHeader()->setToolTip("原始预览的行号包含表头和空行。校验载入后可看原始起始行列。");
    preview_->setAlternatingRowColors(true);
    layout->addWidget(preview_, 1);

    auto *controls = new QHBoxLayout;
    validate_ = new QPushButton(QStringLiteral("校验全部记录"), this);
    validate_->setObjectName(QStringLiteral("validateHistory"));
    apply_ = new QPushButton(QStringLiteral("载入有效记录"), this);
    apply_->setObjectName(QStringLiteral("applyHistory"));
    controls->addWidget(validate_);
    controls->addWidget(apply_);
    cancel_ = new QPushButton(QStringLiteral("取消读取"), this);
    cancel_->setObjectName(QStringLiteral("cancelHistory"));
    progress_ = new QProgressBar(this);
    progress_->setObjectName(QStringLiteral("historyProgress"));
    progress_->setRange(0, 100);
    controls->addWidget(cancel_);
    controls->addWidget(progress_, 1);
    connect(cancel_, &QPushButton::clicked, this, [this] {
        if (control_) control_->canceled = true;
        cancel_->setEnabled(false);
        status_->setText(QStringLiteral("正在取消，请稍候…"));
    });
    auto *progressTimer = new QTimer(this);
    progressTimer->setInterval(40);
    connect(progressTimer, &QTimer::timeout, this, [this] {
        if (control_ && busy_) progress_->setValue(control_->progress);
    });
    progressTimer->start();
    layout->addLayout(controls);
    status_ = plainLabel(QStringLiteral("打开本地 CSV / TSV 或加载示例。先检查预览，再确认坐标、时间、字段与单位。"), this);
    status_->setObjectName(QStringLiteral("historyImportStatus"));
    layout->addWidget(status_);
    issues_ = new QPlainTextEdit(this);
    issues_->setReadOnly(true);
    issues_->setMaximumHeight(110);
    issues_->setPlaceholderText(QStringLiteral("校验后的拒收原因会显示在这里"));
    issues_->setObjectName(QStringLiteral("historyImportIssues"));
    layout->addWidget(issues_);

    connect(open_, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("打开历史数据"), {}, QStringLiteral("表格 (*.csv *.tsv);;所有文件 (*)"));
        if (!path.isEmpty()) {
            openCsv(path);
        }
    });
    connect(validate_, &QPushButton::clicked, this, &HistoryPage::validateCsv);
    connect(apply_, &QPushButton::clicked, this, &HistoryPage::applyImport);
    setBusy(false);
}

HistoryPage::~HistoryPage() {
    if (control_) control_->canceled = true;
    if (job_) job_->waitForFinished();
}

void HistoryPage::suspendPlayback() {
    playback_->leave();
}

void HistoryPage::setupMapping(QVBoxLayout *layout) {
    auto *grid = new QGridLayout;
    const QStringList labels{QStringLiteral("时间"), QStringLiteral("编号"), QStringLiteral("纬度 (°)"),
                             QStringLiteral("经度 (°)"), QStringLiteral("高度"), QStringLiteral("速度"),
                             QStringLiteral("俯仰 (°)"), QStringLiteral("航向 (°)"),
                             QStringLiteral("路段"), QStringLiteral("类别")};
    auto mappingChanged = [this] {
        if (busy_) {
            return;
        }
        pending_ = {};
        if (normalizedPreview_) showOriginalRows();
        issues_->clear();
        status_->setText(QStringLiteral("映射或单位已修改，请重新校验。"));
        updateActions();
    };
    for (int i = 0; i < history::ColumnCount; ++i) {
        auto *combo = new QComboBox(this);
        combo->setObjectName(QStringLiteral("historyColumn%1").arg(i));
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->setMinimumContentsLength(10);
        auto *label = new QLabel(labels.at(i), this);
        label->setBuddy(combo);
        fieldLabels_[i] = label;
        grid->addWidget(label, i / 5 * 2, i % 5);
        grid->addWidget(combo, i / 5 * 2 + 1, i % 5);
        grid->setColumnStretch(i % 5, 1);
        mapping_[i] = combo;
        connect(combo, &QComboBox::currentIndexChanged, this, mappingChanged);
    }
    time_ = new QComboBox(this);
    time_->setObjectName(QStringLiteral("historyTimeFormat"));
    time_->addItems({QStringLiteral("Unix 毫秒"), QStringLiteral("Unix 整秒"),
                     QStringLiteral("ISO 8601（含时区）"), QStringLiteral("相对毫秒")});
    altitude_ = new QComboBox(this);
    altitude_->setObjectName(QStringLiteral("historyAltitudeUnit"));
    altitude_->addItems({QStringLiteral("米"), QStringLiteral("英尺")});
    speed_ = new QComboBox(this);
    speed_->setObjectName(QStringLiteral("historySpeedUnit"));
    speed_->addItems({QStringLiteral("m/s"), QStringLiteral("km/h"), QStringLiteral("节"), QStringLiteral("ft/s")});
    coordinates_ = new QComboBox(this);
    coordinates_->setObjectName(QStringLiteral("historyCoordinates"));
    coordinates_->addItems({QStringLiteral("地理坐标 WGS84"), QStringLiteral("本地平面 X/Y"), QStringLiteral("雷达极坐标")});
    distance_ = new QComboBox(this);
    distance_->setObjectName(QStringLiteral("historyDistance"));
    distance_->addItems({QStringLiteral("米"), QStringLiteral("英尺")});
    const std::array<QComboBox *, 5> units{time_, altitude_, speed_, coordinates_, distance_};
    const QStringList unitNames{QStringLiteral("时间格式"), QStringLiteral("高度单位"), QStringLiteral("速度单位"),
                                QStringLiteral("坐标类型"), QStringLiteral("距离 / XY 单位")};
    for (int i = 0; i < int(units.size()); ++i) {
        auto *label = new QLabel(unitNames.at(i), this);
        label->setBuddy(units[i]);
        grid->addWidget(label, 4, i);
        grid->addWidget(units[i], 5, i);
        connect(units[i], &QComboBox::currentIndexChanged, this, mappingChanged);
    }
    origin_ = new QLineEdit(this);
    origin_->setObjectName(QStringLiteral("historyOrigin"));
    origin_->setAccessibleName(QStringLiteral("可选局部投影原点"));
    origin_->setPlaceholderText(QStringLiteral("原点 经度,纬度 · 留空用最早有效点"));
    grid->addWidget(origin_, 6, 0, 1, 3);
    provenance_ = new QComboBox(this);
    provenance_->setObjectName(QStringLiteral("historyProvenance"));
    provenance_->setAccessibleName(QStringLiteral("数据来源"));
    provenance_->addItems({QStringLiteral("用户导入文件"), QStringLiteral("NGSIM 公开车辆历史轨迹"),
                           QStringLiteral("内置模拟导出文件"), QStringLiteral("中心穿越示例（合成）"),
                           QStringLiteral("UZH-FPV 光学位置参考")});
    grid->addWidget(provenance_, 6, 3, 1, 2);
    connect(origin_, &QLineEdit::textChanged, this, mappingChanged);
    connect(provenance_, &QComboBox::currentIndexChanged, this, mappingChanged);
    auto labelsForCoordinates = [this] {
        const auto kind = static_cast<history::Coordinates>(coordinates_->currentIndex());
        fieldLabels_[history::Latitude]->setText(kind == history::Coordinates::Geographic ? QStringLiteral("纬度 (°)")
            : kind == history::Coordinates::Local ? QStringLiteral("本地 X") : QStringLiteral("斜距"));
        fieldLabels_[history::Longitude]->setText(kind == history::Coordinates::Geographic ? QStringLiteral("经度 (°)")
            : kind == history::Coordinates::Local ? QStringLiteral("本地 Y") : QStringLiteral("方位 (°)"));
        origin_->setPlaceholderText(kind == history::Coordinates::Geographic ? QStringLiteral("原点 经度,纬度 · 留空用最早有效点")
            : kind == history::Coordinates::Local ? QStringLiteral("原点 X,Y · 留空用数据包围盒中心") : QStringLiteral("极坐标原点固定于文件定义"));
        updateActions();
    };
    connect(coordinates_, &QComboBox::currentIndexChanged, this, labelsForCoordinates);
    layout->addLayout(grid);
}

void HistoryPage::resetPreview() {
    rawPreview_ = {};
    normalizedPreview_ = false;
    pending_ = {};
    apply_->setText("载入有效记录");
    for (auto *choice : mapping_) {
        const QSignalBlocker guard(choice);
        choice->clear();
    }
    origin_->clear();
    issues_->clear();
    showTable({}, {});
}

void HistoryPage::openCsv(const QString &path) {
    if (busy_ || path.isEmpty()) {
        return;
    }
    playback_->suspend();
    panels_->setCurrentWidget(importer_);
    source_ = path;
    inputs_->historyPreview = csv::SourceFile::fromPath(path);
    setBusy(true);
    resetPreview();
    fileLabel_->setText(QFileInfo(path).fileName());
    fileLabel_->setToolTip(path);
    status_->setText(QStringLiteral("正在读取表格预览…"));
    auto *watcher = new QFutureWatcher<history::CsvPreview>(this);
    connect(watcher, &QFutureWatcher<history::CsvPreview>::finished, this, [this, watcher] {
        job_ = nullptr;
        if (control_->canceled) status_->setText(QStringLiteral("已取消导入。"));
        else showPreview(watcher->result());
        watcher->deleteLater();
        setBusy(false);
    });
    job_ = watcher;
    watcher->setFuture(QtConcurrent::run([path, control = control_] { return history::previewCsv(path, control.get()); }));
}

void HistoryPage::showPreview(const history::CsvPreview &preview) {
    if (!preview.error.isEmpty()) {
        status_->setText(preview.error);
        return;
    }
    rawPreview_ = preview;
    const auto mapping = history::suggestMapping(preview.header);
    for (int i = 0; i < history::ColumnCount; ++i) {
        auto *choice = mapping_[i];
        const QSignalBlocker guard(choice);
        choice->clear();
        choice->addItem(QStringLiteral("未映射"));
        for (qsizetype column = 0; column < preview.header.size(); ++column) {
            choice->addItem(QStringLiteral("%1 · %2").arg(column + 1).arg(preview.header.at(column).left(100)));
        }
        choice->setCurrentIndex(mapping.columns[i] + 1);
    }
    time_->setCurrentIndex(static_cast<int>(mapping.time));
    altitude_->setCurrentIndex(static_cast<int>(mapping.altitude));
    speed_->setCurrentIndex(static_cast<int>(mapping.speed));
    origin_->clear();
    coordinates_->setCurrentIndex(static_cast<int>(mapping.coordinates));
    distance_->setCurrentIndex(static_cast<int>(mapping.distance));
    const int provenance = source_.startsWith(QStringLiteral(":/history/ngsim/")) ? 1
        : source_ == QStringLiteral(":/history/overhead-crossing.csv") ? 3
        : source_.startsWith(QStringLiteral(":/history/uzh-fpv/")) ? 4 : 0;
    provenance_->setCurrentIndex(provenance);
    showOriginalRows();
    status_->setText(QStringLiteral("显示最前 %1 行原始数据。确认列映射后校验全部记录。").arg(preview.rows.size()));
}

void HistoryPage::showOriginalRows() {
    normalizedPreview_ = false;
    showTable(rawPreview_.header, rawPreview_.rows);
    for (int i = 0; i < rawPreview_.lines.size(); ++i)
        preview_->setVerticalHeaderItem(i, new QTableWidgetItem(QStringLiteral("行 %1").arg(rawPreview_.lines.at(i))));
}

void HistoryPage::validateCsv() {
    if (busy_ || rawPreview_.header.isEmpty()) {
        return;
    }
    if (normalizedPreview_) showOriginalRows();
    history::Mapping mapping;
    for (int i = 0; i < history::ColumnCount; ++i) {
        mapping.columns[i] = mapping_[i]->currentIndex() - 1;
    }
    mapping.coordinates = static_cast<history::Coordinates>(coordinates_->currentIndex());
    mapping.distance = static_cast<history::AltitudeUnit>(distance_->currentIndex());
    mapping.ngsim = provenance_->currentIndex() == 1 || history::suggestMapping(rawPreview_.header).ngsim;
    if (mapping.coordinates != history::Coordinates::Polar && !origin_->text().trimmed().isEmpty()) {
        const auto parts = origin_->text().split(u',');
        bool firstOk = false, secondOk = false;
        const double first = parts.value(0).toDouble(&firstOk);
        const double second = parts.value(1).toDouble(&secondOk);
        if (parts.size() != 2 || !firstOk || !secondOk || !std::isfinite(first) || !std::isfinite(second)) {
            status_->setText(QStringLiteral("原点格式为两个数值，以半角逗号分隔。"));
            return;
        }
        mapping.origin = QPointF(first, second);
    }
    mapping.time = static_cast<history::TimeFormat>(time_->currentIndex());
    mapping.altitude = static_cast<history::AltitudeUnit>(altitude_->currentIndex());
    mapping.speed = static_cast<history::SpeedUnit>(speed_->currentIndex());
    pending_ = {};
    issues_->clear();
    setBusy(true);
    status_->setText(QStringLiteral("正在校验全部记录…"));
    auto *watcher = new QFutureWatcher<PlaybackData>(this);
    connect(watcher, &QFutureWatcher<PlaybackData>::finished, this, [this, watcher] {
        job_ = nullptr;
        if (control_->canceled) {
            pending_ = {};
            status_->setText(QStringLiteral("已取消导入。"));
        } else {
            pending_ = watcher->result();
            showValidation();
        }
        watcher->deleteLater();
        setBusy(false);
    });
    job_ = watcher;
    watcher->setFuture(QtConcurrent::run([path = source_, headers = rawPreview_.header, mapping, control = control_,
                                         digest = rawPreview_.sha256] {
        PlaybackData data;
        data.dataset = history::importCsv(path, headers, mapping, control.get(), digest);
        if (data.dataset.error.isEmpty() && !control->canceled) {
            try {
                QElapsedTimer timer;
                timer.start();
                data.index.build(data.dataset.rows, control.get());
                data.indexMs = timer.elapsed();
            } catch (const std::bad_alloc &) {
                data = {};
                data.dataset.error = QStringLiteral("内存不足，无法构建回放索引。");
            }
        }
        if (!control->canceled) control->progress = 100;
        return data;
    }));
}

void HistoryPage::showValidation() {
    const auto &result = pending_.dataset;
    if (!result.error.isEmpty()) {
        status_->setText(result.error);
    } else {
        status_->setText(QStringLiteral("共 %1 · 有效 %2 · 拒收 %3（重复 %4）· 轨迹 %5 · 逆序 %6 · 缺高度 %7 · 缺速度 %8 · 俯仰缺失按 0°：%9\n时间范围 %10 至 %11 ms")
            .arg(result.total).arg(result.rows.size()).arg(result.rejected).arg(result.duplicates)
            .arg(result.trajectories).arg(result.reordered).arg(result.missingAltitude)
            .arg(result.missingSpeed).arg(result.assumedElevation).arg(result.rows.first().timeMs).arg(result.rows.last().timeMs));
        apply_->setText(result.rejected ? QStringLiteral("确认跳过 %1 条并载入").arg(result.rejected)
                                        : QStringLiteral("载入有效记录"));
    }
    QStringList lines;
    for (const auto &issue : result.issues)
        lines.append(QStringLiteral("第 %1 行  %2").arg(issue.line).arg(issue.message));
    if (result.rejected > result.issues.size())
        lines.append(QStringLiteral("这里只显示 %1 条原因。").arg(result.issues.size()));
    issues_->setPlainText(lines.join(u'\n'));
    preview_->clearSelection();
    for (const auto &issue : result.issues) {
        const auto row = rawPreview_.lines.indexOf(issue.line);
        if (row < 0) continue;
        preview_->selectRow(int(row));
        preview_->scrollToItem(preview_->item(int(row), 0));
        break;
    }
}

void HistoryPage::applyImport() {
    if (busy_ || pending_.dataset.rows.isEmpty() || !pending_.dataset.error.isEmpty()) {
        return;
    }
    active_ = true;
    const auto &dataset = pending_.dataset;
    inputs_->history = dataset.inputFile;
    const auto kind = dataset.mapping.coordinates;
    const QStringList sources{QStringLiteral("用户导入数据"), QStringLiteral("公开车辆历史轨迹（视频提取）· FHWA NGSIM"),
                              QStringLiteral("内置模拟导出"), QStringLiteral("中心穿越示例（合成）"),
                              QStringLiteral("公开光学位置参考 · UZH-FPV Leica")};
    const QString source = QStringLiteral("%1 · %2 · %3 条 · 轨迹 %4 · 拒收 %5")
            .arg(sources.at(provenance_->currentIndex()), dataset.name)
            .arg(dataset.rows.size()).arg(dataset.trajectories).arg(dataset.rejected);
    activeLabel_->setText(source);
    QVector<QStringList> normalized;
    const qsizetype limit = std::min<qsizetype>(20, dataset.rows.size());
    for (qsizetype i = 0; i < limit; ++i) {
        const auto &row = dataset.rows.at(i);
        normalized.append({QString::number(row.timeMs), row.id, QString::number(row.horizontal.x(), 'g', 10),
                           QString::number(row.horizontal.y(), 'g', 10),
                           valueText(row.altitudeM), valueText(row.speedMps), QString::number(row.sourceLine)});
    }
    normalizedPreview_ = true;
    showTable({dataset.time == history::TimeFormat::ElapsedMilliseconds ? QStringLiteral("相对毫秒")
                                                                       : QStringLiteral("Unix 毫秒"),
               QStringLiteral("编号"), QStringLiteral("水平 X (m)"), QStringLiteral("水平 Y (m)"),
               QStringLiteral("高度 (m)"), QStringLiteral("速度 (m/s)"), QStringLiteral("原始起始行")}, normalized);
    status_->setText(QStringLiteral("显示按时间排序后的前 %1 条，空值以 — 表示。").arg(limit));
    const QString reference = kind == history::Coordinates::Local ? QStringLiteral("局部原点 %1, %2（数据单位）· 局部方向")
        : kind == history::Coordinates::Geographic ? QStringLiteral("WGS84 原点 %1°, %2° · ENU")
        : QStringLiteral("极坐标原点 · 俯仰缺失 %1 条按 0°");
    const auto axis = kind == history::Coordinates::Polar ? reference.arg(dataset.assumedElevation)
        : reference.arg(QString::number(dataset.origin.x(), 'g', 10), QString::number(dataset.origin.y(), 'g', 10));
    playback_->load(std::exchange(pending_, {}), source + u'\n' + axis);
    panels_->setCurrentWidget(playback_);
    updateActions();
}

void HistoryPage::exportCurrent(bool statistics) {
    if (!active_ || busy_) return;
    const auto defaultName = statistics ? QStringLiteral("track-statistics.csv") : QStringLiteral("normalized-history.csv");
    QFileDialog dialog(this, "导出历史数据", {}, "CSV (*.csv)");
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix("csv");
    dialog.selectFile(defaultName);
    if (dialog.exec() == QDialog::Accepted) exportTo(dialog.selectedFiles().value(0), statistics);
}

void HistoryPage::exportTo(const QString &path, bool statistics) {
    if (path.isEmpty() || !active_ || busy_) return;
    playback_->suspend();
    panels_->setCurrentWidget(importer_);
    if (inputs_->matches(path)) {
        status_->setText(QStringLiteral("不能覆盖导入原件，请为导出结果另选文件名。"));
        return;
    }
    setBusy(true);
    cancel_->setText("取消导出");
    status_->setText(QStringLiteral("正在导出…"));
    auto *watcher = new QFutureWatcher<QString>(this);
    job_ = watcher;
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher] {
        job_ = nullptr;
        const auto error = watcher->result();
        status_->setText(error.isEmpty() ? QStringLiteral("导出完成。") : error);
        watcher->deleteLater();
        setBusy(false);
    });
    const QString filter = playback_->filterId();
    const auto category = playback_->filterCategory();
    const auto interval = playback_->filterTime();
    watcher->setFuture(QtConcurrent::run([path, statistics, filter, category, interval,
                                         data = playback_->dataset(), control = control_] {
        return history::exportReport(path, data, filter, statistics, control.get(), category, interval);
    }));
}

void HistoryPage::showTable(const QStringList &headers, const QVector<QStringList> &rows) {
    preview_->clear();
    preview_->setRowCount(rows.size());
    preview_->setColumnCount(headers.size());
    QStringList captions;
    for (const auto &header : headers) {
        captions.append(header.left(160));
    }
    preview_->setHorizontalHeaderLabels(captions);
    for (int i = 0; i < rows.size(); ++i) {
        const int count = std::min(headers.size(), rows.at(i).size());
        for (int j = 0; j < count; ++j) {
            preview_->setItem(i, j, new QTableWidgetItem(rows.at(i).at(j)));
        }
    }
}

void HistoryPage::setBusy(bool busy) {
    busy_ = busy;
    if (busy_) {
        control_ = std::make_shared<history::ImportControl>();
        cancel_->setText("取消读取");
        progress_->setValue(0);
    }
    progress_->setVisible(busy_);
    cancel_->setVisible(busy_);
    cancel_->setEnabled(busy_);
    updateActions();
}

void HistoryPage::updateActions() {
    open_->setEnabled(!busy_);
    example_->setEnabled(!busy_ && QFile::exists(QStringLiteral(":/history/ngsim/us101.csv")));
    leica_->setEnabled(!busy_ && QFile::exists(QStringLiteral(":/history/uzh-fpv/uzh-leica-indoor-forward-3.csv")));
    crossing_->setEnabled(!busy_ && QFile::exists(QStringLiteral(":/history/overhead-crossing.csv")));
    clear_->setEnabled((active_ || !source_.isEmpty()) && !busy_);
    returnPlayback_->setEnabled(active_ && !busy_);
    exportRows_->setEnabled(active_ && !busy_);
    exportStats_->setEnabled(active_ && !busy_);
    const bool canMap = !busy_ && !rawPreview_.header.isEmpty();
    for (auto *choice : mapping_) {
        choice->setEnabled(canMap);
    }
    const auto kind = static_cast<history::Coordinates>(coordinates_->currentIndex());
    coordinates_->setEnabled(canMap);
    distance_->setEnabled(canMap && kind != history::Coordinates::Geographic);
    origin_->setEnabled(canMap && kind != history::Coordinates::Polar);
    provenance_->setEnabled(canMap);
    mapping_[history::Elevation]->setEnabled(canMap && kind == history::Coordinates::Polar);
    time_->setEnabled(canMap);
    altitude_->setEnabled(canMap);
    speed_->setEnabled(canMap);
    validate_->setEnabled(canMap);
    apply_->setEnabled(!busy_ && pending_.dataset.error.isEmpty() && !pending_.dataset.rows.isEmpty());
}

} // namespace radar::ui
