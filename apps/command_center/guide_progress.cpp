#include "guide_progress.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSysInfo>
#include <QVBoxLayout>
#include <utility>

namespace radar::app {
namespace {
constexpr qint64 kMaxBytes = 256 * 1024;
constexpr int kMaxNote = 500;
const QStringList outcomes{"未测试", "通过", "失败", "受阻"};

bool validLine(const QJsonValue &value, int limit) {
    if (!value.isString()) return false;
    const auto text = value.toString();
    return text.size() <= limit && !text.contains(QChar::Null) &&
           !text.contains('\n') && !text.contains('\r');
}
} // namespace

GuideProgress::GuideProgress(QDialog *guide, QListWidget *topics, QLabel *status, csv::InputFiles inputs)
    : QWidget(guide), guide_(guide), status_(status), inputs_(std::move(inputs)) {
    for (int i = 0; i < topics->count(); ++i) {
        auto *row = topics->item(i);
        const auto id = row->data(Qt::UserRole + 1).toString();
        if (id.isEmpty()) continue;
        entries_.insert(id, Entry{});
        topics_.insert(id, row);
        row->setData(Qt::UserRole + 2, row->text());
    }
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(6);
    summary_ = new QLabel(this);
    summary_->setObjectName("guideProgressSummary");
    summary_->setWordWrap(true);
    box->addWidget(summary_);
    auto *row = new QHBoxLayout;
    verdict_ = new QComboBox(this);
    verdict_->setObjectName("guideVerdict");
    verdict_->setAccessibleName("当前用例的人工判定");
    verdict_->addItems(outcomes);
    notes_ = new QLineEdit(this);
    notes_->setObjectName("guideNote");
    notes_->setAccessibleName("本项实测现象或证据位置");
    notes_->setMaxLength(kMaxNote);
    notes_->setPlaceholderText("选择一个测试编号后，填写实测现象或证据位置（最多 500 字）");
    row->addWidget(verdict_);
    row->addWidget(notes_, 1);
    box->addLayout(row);
    connect(topics, &QListWidget::currentItemChanged, this, [this](const QListWidgetItem *item) { selectCase(item); });
    connect(verdict_, &QComboBox::currentIndexChanged, this, &GuideProgress::updateEntry);
    connect(notes_, &QLineEdit::textChanged, this, &GuideProgress::updateEntry);
    selectCase(topics->currentItem());
    refreshSummary();
}

void GuideProgress::selectCase(const QListWidgetItem *item) {
    current_ = item ? item->data(Qt::UserRole + 1).toString() : QString{};
    const auto entry = entries_.value(current_);
    const QSignalBlocker blockVerdict(verdict_), blockNotes(notes_);
    verdict_->setEnabled(!current_.isEmpty());
    notes_->setEnabled(!current_.isEmpty());
    verdict_->setCurrentIndex(entry.state);
    notes_->setText(entry.note);
    notes_->setToolTip((entry.updated + "  " + entry.system).trimmed().toHtmlEscaped());
}

void GuideProgress::updateEntry() {
    if (current_.isEmpty()) return;
    auto &entry = entries_[current_];
    entry.state = verdict_->currentIndex();
    entry.note = notes_->text();
    entry.note.replace('\n', ' ').replace('\r', ' ').remove(QChar::Null);
    if (entry.note != notes_->text()) {
        const QSignalBlocker block(notes_);
        notes_->setText(entry.note);
    }
    if (entry.state == 0 && entry.note.isEmpty()) entry = {};
    else {
        entry.system = QSysInfo::prettyProductName() + " / " + QSysInfo::currentCpuArchitecture();
        entry.updated = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    }
    notes_->setToolTip((entry.updated + "  " + entry.system).trimmed().toHtmlEscaped());
    guide_->setWindowModified(true);
    status_->clear();
    status_->setToolTip({});
    refreshSummary();
}

void GuideProgress::refreshSummary() {
    int counts[4]{};
    for (auto it = entries_.cbegin(); it != entries_.cend(); ++it) {
        ++counts[it->state];
        auto *row = topics_.value(it.key());
        const auto label = row->data(Qt::UserRole + 2).toString();
        const auto text = it->state ? label + "  " + outcomes.at(it->state) : label;
        if (row->text() != text) {
            row->setText(text);
            row->setToolTip(text);
        }
    }
    summary_->setText(QStringLiteral("未测试 %1    通过 %2    失败 %3    受阻 %4")
        .arg(counts[0]).arg(counts[1]).arg(counts[2]).arg(counts[3]) +
        (guide_->isWindowModified() ? "    进度未保存，退出工作台前请保存" : ""));
}

void GuideProgress::chooseFile(bool save) {
    auto *picker = new QFileDialog(guide_, save ? "保存测试进度" : "打开测试进度");
    picker->setObjectName("guideProgressFile");
    picker->setAttribute(Qt::WA_DeleteOnClose);
    picker->setAcceptMode(save ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
    picker->setFileMode(save ? QFileDialog::AnyFile : QFileDialog::ExistingFile);
    picker->setDefaultSuffix("radartest");
    picker->setNameFilter("测试进度 (*.radartest)");
    picker->setLabelText(QFileDialog::Accept, save ? "保存" : "打开");
    picker->setLabelText(QFileDialog::Reject, "取消");
    if (save) picker->selectFile("测试进度-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".radartest");
    status_->clear();
    status_->setToolTip({});
    connect(picker, &QFileDialog::fileSelected, this, [this, save](const QString &path) {
        if (!path.endsWith(".radartest", Qt::CaseInsensitive) || inputs_->matches(path)) {
            status_->setText("请另选 .radartest 文件，勿覆盖导入原件。");
            return;
        }
        if (!(save ? saveTo(path) : openFrom(path))) return;
        guide_->setWindowModified(false);
        refreshSummary();
        status_->setText(save ? "已保存全部测试进度" : "已载入测试进度");
        status_->setToolTip(path.toHtmlEscaped());
    });
    picker->open();
}

bool GuideProgress::saveTo(const QString &path) {
    QJsonObject cases;
    for (auto it = entries_.cbegin(); it != entries_.cend(); ++it) {
        cases.insert(it.key(), QJsonObject{{"result", outcomes.at(it->state)}, {"note", it->note},
                                          {"system", it->system}, {"updated_utc", it->updated}});
    }
    const auto bytes = QJsonDocument(QJsonObject{{"schema", "radar-tests-v1"},
        {"version", QCoreApplication::applicationVersion()}, {"cases", cases}}).toJson();
    QSaveFile file(path);
    if (bytes.size() > kMaxBytes || !file.open(QIODevice::WriteOnly) ||
        file.write(bytes) != bytes.size() || !file.commit()) {
        status_->setText("未保存，请检查文件大小和目录权限。");
        status_->setToolTip(file.errorString());
        return false;
    }
    return true;
}

bool GuideProgress::openFrom(const QString &path) {
    // Validate the entire file before prompting or changing visible results.
    QFile file(path);
    const auto fail = [this] {
        status_->setText("进度文件无效或版本不符，已保留当前记录。");
        return false;
    };
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)) return fail();
    const auto bytes = file.read(kMaxBytes + 1);
    if (file.error() != QFileDevice::NoError || bytes.size() > kMaxBytes || file.size() != bytes.size()) return fail();
    const auto doc = QJsonDocument::fromJson(bytes).object();
    const auto cases = doc["cases"].toObject();
    if (doc["schema"] != "radar-tests-v1" || doc["version"] != QCoreApplication::applicationVersion() ||
        cases.size() != entries_.size()) return fail();
    QMap<QString, Entry> candidate;
    for (auto it = cases.begin(); it != cases.end(); ++it) {
        const auto row = it.value().toObject();
        const int state = int(outcomes.indexOf(row["result"].toString()));
        if (!entries_.contains(it.key()) || state < 0 || !validLine(row["note"], kMaxNote) ||
            !validLine(row["system"], 200) || !validLine(row["updated_utc"], 32)) return fail();
        Entry entry{state, row["note"].toString(), row["system"].toString(), row["updated_utc"].toString()};
        if (state || !entry.note.isEmpty()) {
            if (entry.system.isEmpty() || !entry.updated.endsWith('Z') ||
                !QDateTime::fromString(entry.updated, Qt::ISODateWithMs).isValid()) return fail();
        } else if (!entry.system.isEmpty() || !entry.updated.isEmpty()) return fail();
        candidate.insert(it.key(), std::move(entry));
    }
    if (guide_->isWindowModified()) {
        QMessageBox prompt(QMessageBox::Question, "替换当前记录", "打开文件将替换尚未保存的测试进度。", QMessageBox::NoButton, guide_);
        auto *replace = prompt.addButton("放弃更改并打开", QMessageBox::DestructiveRole);
        prompt.setDefaultButton(prompt.addButton("取消", QMessageBox::RejectRole));
        prompt.exec();
        if (prompt.clickedButton() != replace) return false;
    }
    entries_ = std::move(candidate);
    selectCase(topics_.value(current_));
    return true;
}

bool GuideProgress::allowExit(QDialog *guide) {
    if (!guide->isWindowModified()) return true;
    QMessageBox prompt(QMessageBox::Question, "退出工作台", "测试进度尚未保存。返回手册可以保存这次的记录。",
                       QMessageBox::NoButton, guide->parentWidget());
    auto *discard = prompt.addButton("放弃进度并退出", QMessageBox::DestructiveRole);
    prompt.setDefaultButton(prompt.addButton("返回手册", QMessageBox::RejectRole));
    prompt.exec();
    return prompt.clickedButton() == discard;
}

} // namespace radar::app
