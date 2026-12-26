#include "plan_panel.h"
#include <QAbstractTableModel>
#include <QCheckBox>
#include <QComboBox>
#include <QGuiApplication>
#include <QListView>
#include <QStringListModel>
#include <QTabWidget>
#include <QtMath>
#include <cmath>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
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
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : 18; }
    QVariant headerData(int col, Qt::Orientation orientation, int role) const override {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
        static const QStringList titles{"名次", "批号", "模拟分", "组号", "距离分", "速度分", "趋势分",
                                        "接近 m/s", "质量 %", "斜距 m", "速度 m/s", "分档",
                                        "加权分", "规则分", "TOPSIS", "样本数", "丢失次数", "点类型"};
        return titles.value(col);
    }
    QVariant data(const QModelIndex &i, int role) const override {
        if (!i.isValid()) return {};
        if (role == Qt::TextAlignmentRole) return int(Qt::AlignCenter);
        if (role == Qt::ForegroundRole && i.column() == 2) return QGuiApplication::palette().linkVisited();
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
        case 11: return r.band();
        case 12: return number(r.weighted);
        case 13: return number(r.rules);
        case 14: return number(r.topsis);
        case 15: return r.samples;
        case 16: return o.value(LostCount) ? QString::number(*o.value(LostCount)) : QStringLiteral("—");
        default: return o.value(PointType) ? QString::number(*o.value(PointType)) : QStringLiteral("—");
        }
    }
};

PlanPanel::PlanPanel(QWidget *parent, csv::InputFiles inputs)
    : QWidget(parent), inputs_(std::move(inputs)) {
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
    groups_ = button(actions, "分组详情", "planGroups");
    actions->addStretch();
    history_ = button(actions, "操作记录", "planHistory");
    reopen_ = button(actions, "读回方案…", "planReopen");
    reopen_->setToolTip("先载入原始航迹或相同的内置场景，再打开已确认的 JSON 方案。");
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
    table_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    table_->horizontalHeader()->setSectionsMovable(true);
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
    redo_ = button(edits, "重做", "planRedo");
    confirm_ = button(edits, "检查并确认", "planConfirm");
    layout->addLayout(edits);
    auto *hint = new QLabel("仅限课堂模拟  ·  末组预留  ·  距离、速度、趋势列解释加权分  ·  质量不参与评分", this);
    hint->setObjectName("minor");
    hint->setWordWrap(true);
    layout->addWidget(hint);

    connect(table_->selectionModel(), &QItemSelectionModel::selectionChanged, this, &PlanPanel::updateActions);
    connect(settingsButton_, &QPushButton::clicked, this, &PlanPanel::configure);
    connect(groups_, &QPushButton::clicked, this, &PlanPanel::showGroup);
    connect(run_, &QPushButton::clicked, this, [this] {
        if (job_) { cancel(); return; }
        run();
    });
    connect(move_, &QPushButton::clicked, this, [this] {
        const int row = table_->currentIndex().row();
        if (row < 0 || confirmed_ || job_) return;
        const auto old = model_->plan.rows.at(row);
        if (!valid(model_->plan, *data_, frame_) || !course::move(model_->plan, row, destination_->value())) {
            record("未移动，请选择其他未满的组。");
            return;
        }
        future_.clear();
        changes_.append(Change{row, old.group, destination_->value()});
        if (changes_.size() > 500) changes_.removeFirst();
        emit model_->dataChanged(model_->index(row, 3), model_->index(row, 3));
        record(QStringLiteral("批号 %1 从第 %2 组移至第 %3 组").arg(old.id).arg(old.group).arg(destination_->value()));
    });
    connect(undo_, &QPushButton::clicked, this, &PlanPanel::undo);
    connect(redo_, &QPushButton::clicked, this, &PlanPanel::redo);
    // Keep text editing shortcuts local to the focused input.
    const auto shortcut = [this](QKeySequence::StandardKey key, QPushButton *action) {
        auto *binding = new QShortcut(key, table_);
        binding->setContext(Qt::WidgetWithChildrenShortcut);
        connect(binding, &QShortcut::activated, action, &QPushButton::click);
        action->setToolTip("在方案表中按 " + QKeySequence(key).toString(QKeySequence::NativeText));
    };
    shortcut(QKeySequence::Undo, undo_);
    shortcut(QKeySequence::Redo, redo_);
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
    connect(reopen_, &QPushButton::clicked, this, [this] {
        reopenFrom(QFileDialog::getOpenFileName(this, "核对并读回已确认的模拟方案", {}, "JSON (*.json)"));
    });
    connect(export_, &QPushButton::clicked, this, [this] {
        QFileDialog dialog(this, "导出已确认的模拟方案", {}, "JSON (*.json);;CSV (*.csv)");
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setDefaultSuffix("json");
        dialog.selectFile("simulation");
        connect(&dialog, &QFileDialog::filterSelected, &dialog, [&](const QString &filter) {
            dialog.setDefaultSuffix(filter.startsWith("CSV") ? "csv" : "json");
        });
        if (dialog.exec() == QDialog::Accepted) exportTo(dialog.selectedFiles().value(0));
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
    inputs_->plan = {};
    changes_.clear();
    future_.clear();
    events_.clear();
    model_->replace({}, {});
    if (highlight) highlight(model_->plan, -1);
    destination_->setRange(1, 1);
    status_->setText(data_ ? QStringLiteral("按当前时刻全部目标计算模拟威胁排名，每组最多 %1 个。").arg(settings_.capacity)
                           : QStringLiteral("请先载入 CSV / TSV 或选择内置仿真。"));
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
    redo_->setEnabled(draft && !future_.empty());
    groups_->setEnabled(ready);
    reopen_->setEnabled(data_ && !job_);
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
        future_.append(change);
        auto &r = model_->plan.rows[change.row];
        r.group = change.from;
        emit model_->dataChanged(model_->index(change.row, 3), model_->index(change.row, 3));
        record(QStringLiteral("已撤销移动，批号 %1 回到第 %2 组").arg(r.id).arg(r.group));
    }
}

void PlanPanel::redo() {
    if (confirmed_ || job_ || future_.empty()) return;
    const auto change = future_.last();
    if (!course::move(model_->plan, change.row, change.to)) return;
    changes_.append(future_.takeLast());
    emit model_->dataChanged(model_->index(change.row, 3), model_->index(change.row, 3));
    record(QStringLiteral("重做移动，批号 %1 移至第 %2 组").arg(model_->plan.rows.at(change.row).id).arg(change.to));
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
        installDraft(std::move(result));
        const QStringList scores{"归一化加权", "规则", "TOPSIS"};
        record(QStringLiteral("模拟威胁排名  ·  %1  ·  %2  ·  %3 个目标 / %4 组  ·  容量 %5  ·  窗口 %6 s")
            .arg(scores.at(int(settings_.scoring)), settings_.grouping == GroupMethod::Medoids ? "空间聚类" : "轮转")
            .arg(model_->rowCount()).arg(model_->plan.groups - 1).arg(settings_.capacity).arg(settings_.windowMs / 1000.));
    });
    status_->setText("正在评估当前时刻…");
    updateActions();
    watch->setFuture(QtConcurrent::run([data = data_, frame = frame_, s = settings_, token = job_] {
        try { return evaluate(*data, frame, s, *token); }
        catch (const std::bad_alloc &) { Plan p; p.error = "内存不足，评估未完成。"; return p; }
    }));
}

void PlanPanel::installDraft(Plan plan) {
    settings_ = plan.settings;
    destination_->setRange(1, plan.groups);
    destination_->setValue(plan.groups);
    model_->replace(std::move(plan), data_);
}

void PlanPanel::reopenFrom(const QString &path) {
    if (job_ || !data_ || path.isEmpty()) return;
    job_ = std::make_shared<std::atomic_bool>(false);
    auto *watch = new QFutureWatcher<Plan>(this);
    connect(watch, &QFutureWatcher<Plan>::finished, this, [this, watch, token = job_, path] {
        watch->deleteLater();
        if (token != job_) return;
        auto result = watch->result();
        if (*token || !result.error.isEmpty() || result.rows.isEmpty()) {
            job_.reset();
            status_->setText(*token ? "已取消读回，原方案保留。" : "未读回 · " + result.error);
            updateActions();
            return;
        }
        previewDraft(std::move(result), path);
    });
    status_->setText("正在核对来源、重新评分并检查分组…");
    updateActions();
    watch->setFuture(QtConcurrent::run([path, data = data_, token = job_] {
        try { return course::reopen(path, *data, *token); }
        catch (const std::bad_alloc &) { Plan p; p.error = "内存不足，原方案保留。"; return p; }
    }));
}

void PlanPanel::previewDraft(Plan plan, const QString &path) {
    auto *dialog = new QDialog(this);
    dialog->setObjectName("planPreview");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setAttribute(Qt::WA_WindowPropagation);
    dialog->setWindowTitle("读回模拟方案");
    auto *layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    auto *title = new QLabel("来源、时刻和重算结果一致", dialog);
    title->setObjectName("sectionTitle");
    layout->addWidget(title);
    const QStringList methods{"归一化加权", "规则", "TOPSIS"};
    auto *body = new QLabel(dialog);
    body->setTextFormat(Qt::PlainText);
    body->setWordWrap(true);
    body->setObjectName("planPreviewSummary");
    body->setText(QStringLiteral("第 %1 帧    %2 个目标    %3    每组上限 %4\n%5\n\n"
        "打开后会切到该帧，替换当前方案和参数，保留文件里的分组。"
        "操作记录和撤销从本次读回开始，导出前需重新检查并确认。")
        .arg(plan.frame + 1).arg(plan.rows.size()).arg(methods.at(int(plan.settings.scoring)))
        .arg(plan.settings.capacity).arg(QFileInfo(path).fileName()));
    layout->addWidget(body);
    auto *box = new QDialogButtonBox(dialog);
    box->addButton("打开为草案", QDialogButtonBox::AcceptRole)->setObjectName("planApplyDraft");
    box->addButton("取消", QDialogButtonBox::RejectRole)->setDefault(true);
    layout->addWidget(box);
    connect(box, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(dialog, &QDialog::finished, this, [this, token = job_, plan = std::move(plan), path](int code) mutable {
        if (token != job_) return;
        job_.reset();
        if (code != QDialog::Accepted || *token) {
            status_->setText("已取消读回，原方案保留。");
            updateActions();
            return;
        }
        if (selectFrame) selectFrame(plan.frame);
        clear();
        inputs_->plan = csv::SourceFile::fromPath(path);
        installDraft(std::move(plan));
        record(QStringLiteral("已读回第 %1 帧 · %2 个目标。已重新评分并保留分组，请检查并确认。")
            .arg(frame_ + 1).arg(model_->rowCount()));
    });
    dialog->resize(460, 220);
    dialog->open();
}

void PlanPanel::exportTo(const QString &path) {
    if (!confirmed_ || job_ || path.isEmpty()) return;
    if (inputs_->matches(path)) {
        record("未导出 · 不能覆盖导入原件，请另选文件名。");
        return;
    }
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
        try { return course::save(path, *data, frame, p, events, *token); }
        catch (const std::bad_alloc &) { return QStringLiteral("内存不足，导出未完成。"); }
    }));
}

void PlanPanel::showGroup() {
    if (!data_ || model_->plan.rows.isEmpty()) return;
    QDialog dialog(this);
    dialog.setWindowTitle("分组详情 · 双击成员定位");
    QVBoxLayout layout(&dialog);
    QSpinBox group(&dialog);
    group.setObjectName("planGroupIndex");
    group.setRange(1, model_->plan.groups);
    group.setPrefix("组号  ");
    if (table_->currentIndex().isValid()) group.setValue(model_->plan.rows.at(table_->currentIndex().row()).group);
    layout.addWidget(&group);
    QLabel summary(&dialog);
    summary.setObjectName("groupSummary");
    summary.setTextFormat(Qt::PlainText);
    summary.setWordWrap(true);
    layout.addWidget(&summary);
    QListView list(&dialog);
    QStringListModel names(&dialog);
    list.setModel(&names);
    list.setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout.addWidget(&list);
    QVector<int> indices;
    const auto refresh = [&] {
        const auto &p = model_->plan;
        indices.clear();
        QStringList entries;
        double low = 100, high = 0, sum = 0, radius = 1;
        bool approximate = false;
        for (int i = 0; i < p.rows.size(); ++i) {
            const auto &r = p.rows.at(i);
            if (r.group != group.value()) continue;
            indices.append(i);
            low = std::min(low, r.score());
            high = std::max(high, r.score());
            sum += r.score();
            const auto &o = data_->observations.at(r.index);
            approximate |= !o.value(Elevation);
            radius = std::max(radius, *o.value(Distance));
            entries.append(QStringLiteral("第 %1 名     批号 %2     %3 分").arg(i + 1).arg(r.id).arg(r.score(), 0, 'f', 2));
        }
        names.setStringList(entries);
        if (indices.empty()) { summary.setText("空组，可用于人工调整。"); table_->setCurrentIndex({}); return; }
        const auto point = [&](int i) {
            const auto &o = data_->observations.at(p.rows.at(i).index);
            const auto h = *o.value(Distance) / radius * std::cos(qDegreesToRadians(o.value(Elevation).value_or(0)));
            const auto a = qDegreesToRadians(*o.value(Azimuth));
            return QPointF(h * std::sin(a), h * std::cos(a));
        };
        QPointF center;
        for (int i : std::as_const(indices)) center += point(i);
        center /= indices.size();
        double spread = 0;
        for (int i : std::as_const(indices)) {
            const auto d = point(i) - center;
            spread += std::hypot(d.x(), d.y());
        }
        summary.setText(QStringLiteral("%1 / %2 个目标    均分 %3    范围 %4 – %5\n"
            "中心（东、北）%6、%7 m    平均离心距 %8 m%9\n%10  ·  v2  ·  %11")
            .arg(indices.size()).arg(settings_.capacity).arg(sum / indices.size(), 0, 'f', 2)
            .arg(low, 0, 'f', 2).arg(high, 0, 'f', 2).arg(center.x() * radius, 0, 'g', 5)
            .arg(center.y() * radius, 0, 'g', 5).arg(spread / indices.size() * radius, 0, 'g', 5)
            .arg(approximate ? "（二维近似）" : "", data_->name, p.generatedUtc));
        table_->selectRow(indices.first());
    };
    connect(&group, &QSpinBox::valueChanged, &dialog, refresh);
    connect(&list, &QListView::clicked, &dialog, [&](const QModelIndex &i) { table_->selectRow(indices.at(i.row())); });
    connect(&list, &QListView::doubleClicked, &dialog, &QDialog::accept);
    refresh();
    dialog.resize(520, 380);
    dialog.exec();
}

void PlanPanel::configure() {
    QDialog dialog(this);
    dialog.setWindowTitle("课程模拟参数");
    QVBoxLayout layout(&dialog);
    QTabWidget tabs(&dialog);
    layout.addWidget(&tabs);
    QWidget scoring, timing, grouping;
    tabs.addTab(&scoring, "评分与比较");
    tabs.addTab(&timing, "时序与分档");
    tabs.addTab(&grouping, "编组");
    QFormLayout form(&scoring), times(&timing), groups(&grouping);
    QComboBox method;
    method.setObjectName("scoreMethod");
    method.addItems({"归一化加权", "规则", "TOPSIS"});
    method.setCurrentIndex(int(settings_.scoring));
    form.addRow("排名依据", &method);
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
    QSpinBox window, cut1, cut2, cut3;
    window.setRange(1, 600000);
    window.setValue(settings_.windowMs);
    window.setObjectName("trendWindow");
    times.addRow("趋势窗口 (ms)", &window);
    QCheckBox regression("使用窗口内全部同批号样本做线性回归");
    regression.setChecked(settings_.regression);
    times.addRow(&regression);
    QCheckBox single("无前值时按距离、速度权重比例重新计分");
    single.setChecked(settings_.normalizeSingle);
    times.addRow(&single);
    for (auto *cut : {&cut1, &cut2, &cut3}) cut->setRange(1, 100);
    cut1.setValue(settings_.cut1);
    cut2.setValue(settings_.cut2);
    cut3.setValue(settings_.cut3);
    times.addRow("第 2 档下限", &cut1);
    times.addRow("第 3 档下限", &cut2);
    times.addRow("第 4 档下限", &cut3);
    QComboBox algorithm;
    algorithm.setObjectName("groupMethod");
    algorithm.addItems({"排名轮转", "容量约束 K-Medoids"});
    algorithm.setCurrentIndex(int(settings_.grouping));
    groups.addRow("编组方法", &algorithm);
    QSpinBox capacity, count;
    capacity.setRange(1, 65536);
    capacity.setValue(settings_.capacity);
    groups.addRow("每组容量", &capacity);
    count.setRange(0, 65536);
    count.setValue(settings_.groupCount);
    count.setSpecialValueText("自动");
    count.setObjectName("groupCount");
    groups.addRow("组数（不含预留组）", &count);
    QDoubleSpinBox spatial;
    spatial.setRange(0, 1);
    spatial.setSingleStep(.05);
    spatial.setValue(settings_.spatialWeight);
    spatial.setEnabled(algorithm.currentIndex() == 1);
    connect(&algorithm, &QComboBox::currentIndexChanged, &spatial, [&](int i) { spatial.setEnabled(i == 1); });
    groups.addRow("空间权重", &spatial);
    groups.addRow(new QLabel("聚类按水平投影距离和分差计算，分差权重为 1 减空间权重。\n每帧最多聚类 2000 个目标，大帧请选轮转。"));
    QLabel hint("课堂模拟参数，未经设备校准。应用后清空当前方案。", &dialog);
    layout.addWidget(&hint);
    QDialogButtonBox buttons(&dialog);
    auto *apply = buttons.addButton("应用", QDialogButtonBox::AcceptRole);
    buttons.addButton("取消", QDialogButtonBox::RejectRole);
    layout.addWidget(&buttons);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(apply, &QPushButton::clicked, &dialog, [&] {
        if (!qFuzzyCompare(nearW->value() + speedW->value() + trendW->value(), 1.)) {
            hint.setText("权重之和不等于 1，请修改后再应用。");
            return;
        }
        Settings next{range->value(), speed->value(), closing->value(),
                      nearW->value(), speedW->value(), trendW->value(), capacity.value()};
        next.scoring = ScoreMethod(method.currentIndex());
        next.windowMs = window.value();
        next.regression = regression.isChecked();
        next.normalizeSingle = single.isChecked();
        next.cut1 = cut1.value();
        next.cut2 = cut2.value();
        next.cut3 = cut3.value();
        next.grouping = GroupMethod(algorithm.currentIndex());
        next.groupCount = count.value();
        next.spatialWeight = spatial.value();
        if (!acceptable(next)) {
            hint.setText("分档下限须递增，单帧重算需要距离或速度权重。");
            return;
        }
        settings_ = next;
        dialog.accept();
        clear();
    });
    dialog.exec();
}
}
