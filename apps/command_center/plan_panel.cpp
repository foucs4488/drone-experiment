#include "plan_panel.h"
#include <QAbstractTableModel>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace radar::app {
using namespace course;
using namespace observation;

class PlanTable final : public QAbstractTableModel {
public:
    using QAbstractTableModel::QAbstractTableModel;
    Plan plan;
    std::shared_ptr<const EvaluationDataset> dataset;

    void replace(Plan next, std::shared_ptr<const EvaluationDataset> input) {
        beginResetModel();
        plan = std::move(next);
        dataset = std::move(input);
        endResetModel();
    }

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(plan.rows.size()); }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : 12; }
    QVariant headerData(int col, Qt::Orientation orientation, int role) const override {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
        static const QStringList titles{"名次", "批号", "模拟分", "组号", "距离分", "速度分", "趋势分",
                                        "接近 m/s", "质量 %", "斜距 m", "速度 m/s", "分档"};
        return titles.value(col);
    }
    QVariant data(const QModelIndex &i, int role) const override {
        if (!i.isValid()) return {};
        if (role == Qt::TextAlignmentRole) return int(Qt::AlignCenter);
        if (role != Qt::DisplayRole && role != Qt::ToolTipRole) return {};
        const auto &r = plan.rows.at(i.row());
        const auto &o = dataset->observations.at(r.index);
        const auto number = [role](double v) {
            return role == Qt::DisplayRole ? QString::number(v, 'f', 2) : QString::number(v, 'g', 17);
        };
        switch (i.column()) {
        case 0: return i.row() + 1;
        case 1: return int(r.id);
        case 2: return number(r.score());
        case 3: return r.group;
        case 4: return number(r.nearPoints);
        case 5: return number(r.speedPoints);
        case 6: return number(r.trendPoints);
        case 7: return r.closing ? number(*r.closing) : QStringLiteral("无前值");
        case 8: return o.value(Quality) ? QString::number(*o.value(Quality)) : QStringLiteral("—");
        case 9: return number(*o.value(Distance));
        case 10: return number(*o.value(Speed));
        default: return r.band();
        }
    }
};

PlanPanel::PlanPanel(QWidget *parent) : QWidget(parent) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    auto *actions = new QHBoxLayout;
    auto *edits = new QHBoxLayout;
    const auto button = [this](QHBoxLayout *bar, const QString &text, const char *name) {
        auto *b = new QPushButton(text, this);
        b->setObjectName(QString::fromLatin1(name));
        bar->addWidget(b);
        return b;
    };
    run_ = button(actions, "评估并编组", "planRun");
    settingsButton_ = button(actions, "模拟参数…", "planSettings");
    actions->addStretch();
    history_ = button(actions, "操作记录", "planHistory");
    export_ = button(actions, "导出结果…", "planExport");
    layout->addLayout(actions);
    status_ = new QLabel(this);
    status_->setObjectName("planStatus");
    status_->setWordWrap(true);
    status_->setTextFormat(Qt::PlainText);
    layout->addWidget(status_);
    model_ = new PlanTable(this);
    table_ = new QTableView(this);
    table_->setObjectName("planTable");
    table_->setModel(model_);
    table_->verticalHeader()->hide();
    table_->verticalHeader()->setDefaultSectionSize(30);
    table_->horizontalHeader()->setDefaultSectionSize(76);
    table_->setColumnWidth(7, 96);
    table_->horizontalHeader()->moveSection(11, 4);
    for (int col : {0, 1, 3}) table_->setColumnWidth(col, 56);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setAlternatingRowColors(true);
    table_->setShowGrid(false);
    table_->setWordWrap(false);
    auto *split = new QSplitter(this);
    split->setObjectName("planSplit");
    split->addWidget(table_);
    layout->addWidget(split, 1);
    edits->addWidget(new QLabel("移至组号", this));
    destination_ = new QSpinBox(this);
    destination_->setObjectName("planDestination");
    destination_->setRange(1, 1);
    edits->addWidget(destination_);
    move_ = button(edits, "移动所选目标", "planMove");
    edits->addStretch();
    undo_ = button(edits, "撤销", "planUndo");
    confirm_ = button(edits, "检查并确认", "planConfirm");
    layout->addLayout(edits);
    auto *hint = new QLabel("仅作课程模拟，不发送指令。无前值时趋势计 0 分，质量独立显示。最后一组预留给人工调整。", this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    connect(table_->selectionModel(), &QItemSelectionModel::selectionChanged, this, &PlanPanel::updateActions);
    connect(settingsButton_, &QPushButton::clicked, this, &PlanPanel::configure);
    connect(run_, &QPushButton::clicked, this, [this] {
        if (job_) { cancel(); return; }
        run();
    });
    connect(move_, &QPushButton::clicked, this, [this] {
        const int row = table_->currentIndex().row();
        if (row < 0 || confirmed_ || job_) return;
        const auto old = model_->plan.rows.at(row);
        if (!course::move(model_->plan, row, destination_->value())) {
            record("未移动，请选择其他未满的组。");
            return;
        }
        changes_.append(Change{row, old.group});
        if (changes_.size() > 500) changes_.removeFirst();
        emit model_->dataChanged(model_->index(row, 3), model_->index(row, 3));
        record(QStringLiteral("批号 %1 从第 %2 组移至第 %3 组").arg(old.id).arg(old.group).arg(destination_->value()));
    });
    connect(undo_, &QPushButton::clicked, this, &PlanPanel::undo);
    connect(confirm_, &QPushButton::clicked, this, [this] {
        if (!data_ || !valid(model_->plan, *data_, frame_)) {
            record("检查失败，请重新评估。");
            return;
        }
        confirmed_ = true;
        record("已确认，快照完整、批号唯一、各组未超容量。可撤销确认或导出。");
    });
    connect(history_, &QPushButton::clicked, this, [this] {
        QDialog dialog(this);
        dialog.setWindowTitle("当前方案操作记录 · UTC");
        QVBoxLayout layout(&dialog);
        QPlainTextEdit log(events_.join(u'\n'), &dialog);
        log.setReadOnly(true);
        layout.addWidget(&log);
        dialog.resize(640, 360);
        dialog.exec();
    });
    connect(export_, &QPushButton::clicked, this, [this] {
        QString filter;
        auto path = QFileDialog::getSaveFileName(this, "导出已确认的模拟方案", "simulation",
                                                 "JSON (*.json);;CSV (*.csv)", &filter);
        if (path.isEmpty()) return;
        if (!path.endsWith(".json", Qt::CaseInsensitive) && !path.endsWith(".csv", Qt::CaseInsensitive))
            path += filter.startsWith("CSV") ? ".csv" : ".json";
        exportTo(path);
    });
}

PlanPanel::~PlanPanel() {
    if (job_) *job_ = true;
}

void PlanPanel::attachPlot(QWidget *plot) {
    auto *split = findChild<QSplitter *>("planSplit");
    split->addWidget(plot);
    split->setSizes({690, 280});
    connect(table_->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
            [this](const QModelIndex &index) { if (highlight) highlight(model_->plan, index.row()); });
    connect(model_, &QAbstractItemModel::dataChanged, this, [this] {
        if (highlight) highlight(model_->plan, table_->currentIndex().row());
    });
}

void PlanPanel::pick(quint16 id) {
    for (int i = 0; i < model_->rowCount(); ++i) {
        if (model_->plan.rows.at(i).id == id) {
            table_->selectRow(i);
            table_->scrollTo(model_->index(i, 0));
            return;
        }
    }
}

void PlanPanel::reset(std::shared_ptr<const EvaluationDataset> data, int frame) {
    data_ = std::move(data);
    frame_ = frame;
    clear();
}

void PlanPanel::clear() {
    if (job_) *job_ = true;
    job_.reset();
    confirmed_ = false;
    changes_.clear();
    events_.clear();
    model_->replace({}, {});
    if (highlight) highlight(model_->plan, -1);
    destination_->setRange(1, 1);
    status_->setText(data_ ? QStringLiteral("按当前时刻全部目标计算模拟威胁排名，每组最多 %1 个。").arg(settings_.capacity)
                           : QStringLiteral("请先载入 CSV 或选择内置仿真。"));
    updateActions();
}

void PlanPanel::updateActions() {
    const bool ready = !job_ && model_->rowCount() > 0;
    const bool draft = ready && !confirmed_;
    run_->setText(job_ ? "取消任务" : "评估并编组");
    run_->setEnabled(data_ && (job_ || !confirmed_));
    settingsButton_->setEnabled(!confirmed_ && !job_);
    move_->setEnabled(draft && table_->selectionModel()->hasSelection());
    destination_->setEnabled(draft);
    confirm_->setEnabled(draft);
    undo_->setEnabled(ready && (confirmed_ || !changes_.empty()));
    export_->setEnabled(ready && confirmed_);
    history_->setEnabled(!events_.isEmpty());
}

void PlanPanel::record(const QString &message) {
    status_->setText(message);
    events_.append(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs) + "  " + message);
    if (events_.size() > 1000) events_.removeFirst();
    updateActions();
}

void PlanPanel::cancel() {
    *job_ = true;
    run_->setEnabled(false);
    status_->setText("正在取消…");
}

void PlanPanel::undo() {
    if (confirmed_) {
        confirmed_ = false;
        record("已撤销确认，可继续调整。");
    } else if (!changes_.isEmpty()) {
        const auto change = changes_.takeLast();
        auto &r = model_->plan.rows[change.row];
        r.group = change.from;
        emit model_->dataChanged(model_->index(change.row, 3), model_->index(change.row, 3));
        record(QStringLiteral("已撤销移动，批号 %1 回到第 %2 组").arg(r.id).arg(r.group));
    }
}

void PlanPanel::run() {
    clear();
    job_ = std::make_shared<std::atomic_bool>(false);
    auto *watch = new QFutureWatcher<Plan>(this);
    connect(watch, &QFutureWatcher<Plan>::finished, this, [this, watch, token = job_] {
        watch->deleteLater();
        if (token != job_) return;
        job_.reset();
        if (*token) { record("已取消评估。"); return; }
        auto result = watch->result();
        if (!result.error.isEmpty()) { record(result.error); return; }
        destination_->setRange(1, result.groups);
        destination_->setValue(result.groups);
        model_->replace(std::move(result), data_);
        record(QStringLiteral("模拟威胁排名 · %1 个目标按名次轮流编入 %2 组，每组上限 %3 个。")
            .arg(model_->rowCount()).arg(model_->plan.groups - 1).arg(settings_.capacity));
    });
    status_->setText("正在评估当前时刻…");
    updateActions();
    watch->setFuture(QtConcurrent::run([data = data_, frame = frame_, s = settings_, token = job_] {
        return evaluate(*data, frame, s, *token);
    }));
}

void PlanPanel::exportTo(const QString &path) {
    if (!confirmed_ || job_ || path.isEmpty()) return;
    job_ = std::make_shared<std::atomic_bool>(false);
    auto *watch = new QFutureWatcher<QString>(this);
    connect(watch, &QFutureWatcher<QString>::finished, this, [this, watch, token = job_] {
        watch->deleteLater();
        if (token != job_) return;
        job_.reset();
        const auto error = watch->result();
        record(error.isEmpty() ? QStringLiteral("已导出已确认方案。") : QStringLiteral("未导出 · ") + error);
    });
    status_->setText("正在导出已确认方案…");
    updateActions();
    watch->setFuture(QtConcurrent::run([path, data = data_, frame = frame_, p = model_->plan,
                                       events = events_, token = job_] {
        return course::save(path, *data, frame, p, events, *token);
    }));
}

void PlanPanel::configure() {
    QDialog dialog(this);
    dialog.setWindowTitle("课程模拟参数");
    QFormLayout form(&dialog);
    const auto input = [&](const QString &label, double value, bool weight = false) {
        auto *box = new QDoubleSpinBox(&dialog);
        box->setRange(weight ? 0. : .01, weight ? 1. : 1000000.);
        box->setSingleStep(weight ? .05 : 1.);
        box->setValue(value);
        form.addRow(label, box);
        return box;
    };
    auto *range = input("距离参考 (m)", settings_.range);
    auto *speed = input("速度参考 (m/s)", settings_.speed);
    auto *closing = input("接近速度参考 (m/s)", settings_.closing);
    auto *nearW = input("距离权重", settings_.nearWeight, true);
    auto *speedW = input("速度权重", settings_.speedWeight, true);
    auto *trendW = input("趋势权重", settings_.trendWeight, true);
    QSpinBox capacity(&dialog);
    capacity.setRange(1, 65536);
    capacity.setValue(settings_.capacity);
    form.addRow("每组容量", &capacity);
    QLabel hint("三项权重之和须为 1。应用后清除当前方案。", &dialog);
    form.addRow(&hint);
    QDialogButtonBox buttons(&dialog);
    auto *apply = buttons.addButton("应用", QDialogButtonBox::AcceptRole);
    buttons.addButton("取消", QDialogButtonBox::RejectRole);
    form.addRow(&buttons);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(apply, &QPushButton::clicked, &dialog, [&] {
        if (!qFuzzyCompare(nearW->value() + speedW->value() + trendW->value(), 1.)) {
            hint.setText("权重之和不等于 1，请修改后再应用。");
            return;
        }
        settings_ = {range->value(), speed->value(), closing->value(),
                     nearW->value(), speedW->value(), trendW->value(), capacity.value()};
        dialog.accept();
        clear();
    });
    dialog.exec();
}
}
