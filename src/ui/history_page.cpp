#include "history_page.h"

#include <QComboBox>
#include <QFileDialog>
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

HistoryPage::HistoryPage(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("offlineHistory"));
    auto *layout = new QVBoxLayout(this);
    auto *title = plainLabel(QStringLiteral("历史数据"), this);
    title->setObjectName(QStringLiteral("sectionTitle"));
    layout->addWidget(title);
    activeLabel_ = plainLabel(QStringLiteral("尚未载入数据集"), this);
    activeLabel_->setObjectName(QStringLiteral("historyActive"));
    layout->addWidget(activeLabel_);

    auto *actions = new QHBoxLayout;
    open_ = new QPushButton(QStringLiteral("打开 CSV…"), this);
    open_->setObjectName(QStringLiteral("openHistory"));
    actions->addWidget(open_);
    fileLabel_ = plainLabel(QStringLiteral("选择 UTF-8 CSV"), this);
    actions->addWidget(fileLabel_, 1);
    layout->addLayout(actions);
    setupMapping(layout);

    preview_ = new QTableWidget(this);
    preview_->setObjectName(QStringLiteral("historyPreview"));
    preview_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    preview_->horizontalHeader()->setDefaultSectionSize(118);
    preview_->setAlternatingRowColors(true);
    layout->addWidget(preview_, 1);

    auto *controls = new QHBoxLayout;
    validate_ = new QPushButton(QStringLiteral("校验全部记录"), this);
    validate_->setObjectName(QStringLiteral("validateHistory"));
    apply_ = new QPushButton(QStringLiteral("载入有效记录"), this);
    apply_->setObjectName(QStringLiteral("applyHistory"));
    controls->addWidget(validate_);
    controls->addWidget(apply_);
    controls->addStretch();
    layout->addLayout(controls);
    status_ = plainLabel(QStringLiteral("先预览原始列，再确认经纬度、时间与单位。"), this);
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
            this, QStringLiteral("打开历史 CSV"), {}, QStringLiteral("CSV (*.csv);;所有文件 (*)"));
        if (!path.isEmpty()) {
            openCsv(path);
        }
    });
    connect(validate_, &QPushButton::clicked, this, &HistoryPage::validateCsv);
    connect(apply_, &QPushButton::clicked, this, &HistoryPage::applyImport);
    updateActions();
}

void HistoryPage::setupMapping(QVBoxLayout *layout) {
    auto *grid = new QGridLayout;
    const QStringList labels{QStringLiteral("时间"), QStringLiteral("编号"), QStringLiteral("纬度 (°)"),
                             QStringLiteral("经度 (°)"), QStringLiteral("高度"), QStringLiteral("速度")};
    auto mappingChanged = [this] {
        if (busy_) {
            return;
        }
        pending_ = {};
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
        grid->addWidget(label, i / 3 * 2, i % 3);
        grid->addWidget(combo, i / 3 * 2 + 1, i % 3);
        grid->setColumnStretch(i % 3, 1);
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
    speed_->addItems({QStringLiteral("m/s"), QStringLiteral("km/h"), QStringLiteral("节")});
    const std::array<QComboBox *, 3> units{time_, altitude_, speed_};
    const QStringList unitNames{QStringLiteral("时间格式"), QStringLiteral("高度单位"), QStringLiteral("速度单位")};
    for (int i = 0; i < int(units.size()); ++i) {
        auto *label = new QLabel(unitNames.at(i), this);
        label->setBuddy(units[i]);
        grid->addWidget(label, 4, i);
        grid->addWidget(units[i], 5, i);
        connect(units[i], &QComboBox::currentIndexChanged, this, mappingChanged);
    }
    layout->addLayout(grid);
}

void HistoryPage::openCsv(const QString &path) {
    if (busy_ || path.isEmpty()) {
        return;
    }
    source_ = path;
    fileLabel_->setText(QFileInfo(path).fileName());
    fileLabel_->setToolTip(path);
    pending_ = {};
    headers_.clear();
    issues_->clear();
    showTable({}, {});
    setBusy(true);
    status_->setText(QStringLiteral("正在读取 CSV 预览…"));
    auto *watcher = new QFutureWatcher<history::CsvPreview>(this);
    connect(watcher, &QFutureWatcher<history::CsvPreview>::finished, this, [this, watcher] {
        showPreview(watcher->result());
        watcher->deleteLater();
        setBusy(false);
    });
    watcher->setFuture(QtConcurrent::run(history::previewCsv, path));
}

void HistoryPage::showPreview(const history::CsvPreview &preview) {
    if (!preview.error.isEmpty()) {
        status_->setText(preview.error);
        return;
    }
    headers_ = preview.header;
    const auto mapping = history::suggestMapping(headers_);
    for (int i = 0; i < history::ColumnCount; ++i) {
        auto *choice = mapping_[i];
        const QSignalBlocker guard(choice);
        choice->clear();
        choice->addItem(QStringLiteral("未映射"));
        for (qsizetype column = 0; column < headers_.size(); ++column) {
            choice->addItem(QStringLiteral("%1 · %2").arg(column + 1).arg(headers_.at(column).left(100)));
        }
        choice->setCurrentIndex(mapping.columns[i] + 1);
    }
    time_->setCurrentIndex(static_cast<int>(mapping.time));
    altitude_->setCurrentIndex(static_cast<int>(mapping.altitude));
    speed_->setCurrentIndex(static_cast<int>(mapping.speed));
    showTable(headers_, preview.rows);
    status_->setText(QStringLiteral("显示最前 %1 行原始数据。确认列映射后校验全部记录。").arg(preview.rows.size()));
}

void HistoryPage::validateCsv() {
    if (busy_ || headers_.isEmpty()) {
        return;
    }
    history::Mapping mapping;
    for (int i = 0; i < history::ColumnCount; ++i) {
        mapping.columns[i] = mapping_[i]->currentIndex() - 1;
    }
    mapping.time = static_cast<history::TimeFormat>(time_->currentIndex());
    mapping.altitude = static_cast<history::AltitudeUnit>(altitude_->currentIndex());
    mapping.speed = static_cast<history::SpeedUnit>(speed_->currentIndex());
    pending_ = {};
    issues_->clear();
    setBusy(true);
    status_->setText(QStringLiteral("正在校验全部记录…"));
    auto *watcher = new QFutureWatcher<history::ImportResult>(this);
    connect(watcher, &QFutureWatcher<history::ImportResult>::finished, this, [this, watcher] {
        pending_ = watcher->result();
        watcher->deleteLater();
        if (!pending_.error.isEmpty()) {
            status_->setText(pending_.error);
        } else {
            status_->setText(QStringLiteral("有效 %1 · 拒收 %2（重复 %3）· 文件时间逆序 %4 · 缺高度 %5 · 缺速度 %6")
                                 .arg(pending_.rows.size()).arg(pending_.rejected).arg(pending_.duplicates)
                                 .arg(pending_.reordered).arg(pending_.missingAltitude).arg(pending_.missingSpeed));
            QStringList lines;
            for (const auto &issue : pending_.issues) {
                lines.append(QStringLiteral("第 %1 行  %2").arg(issue.line).arg(issue.message));
            }
            if (pending_.rejected > pending_.issues.size()) {
                lines.append(QStringLiteral("这里只显示 %1 条原因。").arg(pending_.issues.size()));
            }
            issues_->setPlainText(lines.join(u'\n'));
        }
        setBusy(false);
    });
    watcher->setFuture(QtConcurrent::run(history::importCsv, source_, headers_, mapping));
}

void HistoryPage::applyImport() {
    if (busy_ || pending_.rows.isEmpty() || !pending_.error.isEmpty()) {
        return;
    }
    active_ = std::exchange(pending_, {});
    activeLabel_->setText(QStringLiteral("已载入 %1 · %2 条 · 拒收 %3 条")
                              .arg(QFileInfo(source_).fileName())
                              .arg(active_.rows.size()).arg(active_.rejected));
    QVector<QStringList> normalized;
    const qsizetype limit = std::min<qsizetype>(20, active_.rows.size());
    for (qsizetype i = 0; i < limit; ++i) {
        const auto &row = active_.rows.at(i);
        normalized.append({QString::number(row.timeMs), row.id, QString::number(row.latitudeDeg, 'g', 10),
                           QString::number(row.longitudeDeg, 'g', 10),
                           valueText(row.altitudeM), valueText(row.speedMps), QString::number(row.sourceLine)});
    }
    showTable({active_.time == history::TimeFormat::ElapsedMilliseconds ? QStringLiteral("相对毫秒")
                                                                       : QStringLiteral("Unix 毫秒"),
               QStringLiteral("编号"), QStringLiteral("纬度 (°)"), QStringLiteral("经度 (°)"),
               QStringLiteral("高度 (m)"), QStringLiteral("速度 (m/s)"), QStringLiteral("原始起始行")}, normalized);
    status_->setText(QStringLiteral("显示按时间排序后的前 %1 条，空值以 — 表示。").arg(limit));
    updateActions();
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
    updateActions();
}

void HistoryPage::updateActions() {
    open_->setEnabled(!busy_);
    const bool canMap = !busy_ && !headers_.isEmpty();
    for (auto *choice : mapping_) {
        choice->setEnabled(canMap);
    }
    time_->setEnabled(canMap);
    altitude_->setEnabled(canMap);
    speed_->setEnabled(canMap);
    validate_->setEnabled(canMap);
    apply_->setEnabled(!busy_ && pending_.error.isEmpty() && !pending_.rows.isEmpty());
}

} // namespace radar::ui
