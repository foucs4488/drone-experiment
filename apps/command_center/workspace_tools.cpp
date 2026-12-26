#include "workspace_tools.h"
#include "guide_progress.h"
#include "history_page.h"
#include "observation_page.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QDateTime>
#include <QSaveFile>
#include <QSysInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QTextBrowser>
#include <QTextDocument>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

static void loadGuideResources() {
    Q_INIT_RESOURCE(workbench_guide);
    Q_INIT_RESOURCE(workbench_examples);
}

namespace radar::app {
namespace {

QString readGuide(const QString &name) {
    QFile file(":/guide/" + name);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

QString localTable(const QMimeData *mime) {
    if (!mime || !mime->hasUrls()) return {};
    const auto urls = mime->urls();
    if (urls.size() != 1 || !urls.first().isLocalFile() || !urls.first().host().isEmpty()) return {};
    const auto path = urls.first().toLocalFile();
    if (!path.endsWith(".csv", Qt::CaseInsensitive) && !path.endsWith(".tsv", Qt::CaseInsensitive)) return {};
    return QFileInfo(path).isFile() ? path : QString{};
}

// A worksheet is never pre-graded. Save all cases even if the user has filtered the index.
void saveWorksheet(QDialog *guide, QLabel *status, const QString &sheet, const csv::InputFiles &inputs) {
    auto *dialog = new QFileDialog(guide, "导出空白测试记录");
    dialog->setObjectName("guideExportDialog");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setAcceptMode(QFileDialog::AcceptSave);
    dialog->setDefaultSuffix("md");
    dialog->setNameFilter("Markdown (*.md)");
    dialog->selectFile("雷达测试记录-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".md");
    dialog->setLabelText(QFileDialog::Accept, "保存");
    dialog->setLabelText(QFileDialog::Reject, "取消");
    status->clear();
    status->setToolTip({});
    QObject::connect(dialog, &QFileDialog::fileSelected, status, [status, sheet, inputs](const QString &path) {
        if (inputs->matches(path)) {
            status->setText("不能覆盖导入原件，请另选文件名。");
            return;
        }
        if (!path.endsWith(".md", Qt::CaseInsensitive)) {
            status->setText("请使用 .md 文件名");
            return;
        }
        QSaveFile file(path);
        const auto bytes = sheet.toUtf8();
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
            status->setText("保存失败，请检查目录权限和空间");
            status->setToolTip(file.errorString());
            return;
        }
        status->setText("已导出全部用例，实际结果待填写");
        status->setToolTip(path);
    });
    dialog->open();
}

// The installed guide and repository use the same numbered manual test rows.
QDialog *buildGuide(QWidget *parent, const csv::InputFiles &inputs) {
    auto *guide = new QDialog(parent);
    guide->setAttribute(Qt::WA_WindowPropagation);
    guide->setObjectName("workspaceGuide");
    guide->setWindowTitle("帮助与测试手册[*]");
    guide->resize(840, 550);
    auto *layout = new QVBoxLayout(guide);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    auto *title = new QLabel("雷达监测工作台  " + QCoreApplication::applicationVersion() + "    /    离线帮助", guide);
    title->setObjectName("sectionTitle");
    layout->addWidget(title);
    auto *search = new QLineEdit(guide);
    search->setObjectName("guideSearch");
    search->setPlaceholderText("搜索操作或测试编号，例如 端口、导出、PLAN-02");
    search->setAccessibleName("搜索使用说明和测试用例");
    auto *find = new QShortcut(QKeySequence::Find, guide);
    QObject::connect(find, &QShortcut::activated, search, [search] { search->setFocus(); search->selectAll(); });
    layout->addWidget(search);
    auto *body = new QHBoxLayout;
    auto *topics = new QListWidget(guide);
    topics->setAccessibleName("帮助目录");
    topics->setObjectName("guideTopics");
    topics->setMinimumWidth(170);
    topics->setMaximumWidth(280);
    topics->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    topics->setTextElideMode(Qt::ElideRight);
    topics->setSpacing(2);
    auto *content = new QTextBrowser(guide);
    content->setObjectName("guideContent");
    content->setAccessibleName("当前说明");
    content->setOpenLinks(false);
    content->document()->setDocumentMargin(16);
    body->addWidget(topics, 2);
    body->addWidget(content, 4);
    layout->addLayout(body, 1);
    auto *buttons = new QHBoxLayout;
    auto *loadProgress = new QPushButton("打开进度…", guide);
    auto *saveProgress = new QPushButton("保存进度…", guide);
    loadProgress->setObjectName("guideLoadProgress");
    saveProgress->setObjectName("guideSaveProgress");
    loadProgress->setAutoDefault(false);
    saveProgress->setAutoDefault(false);
    buttons->addWidget(loadProgress);
    buttons->addWidget(saveProgress);
    auto *save = new QPushButton("导出空白记录…", guide);
    save->setObjectName("guideExport");
    save->setAutoDefault(false);
    auto *status = new QLabel(guide);
    status->setObjectName("guideStatus");
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    auto *footer = new QDialogButtonBox(guide);
    footer->addButton("关闭", QDialogButtonBox::RejectRole);
    QObject::connect(footer, &QDialogButtonBox::rejected, guide, &QDialog::reject);
    buttons->addWidget(save);
    buttons->addWidget(status, 1);
    buttons->addWidget(footer);
    const auto add = [topics](QString label, const QString &markdown, const QString &id = {}) {
        auto *row = new QListWidgetItem(label, topics);
        row->setToolTip(label);
        row->setData(Qt::UserRole, markdown);
        row->setData(Qt::UserRole + 1, id);
    };
    const auto chapters = readGuide("first-run.md").split(QRegularExpression("(?m)^## "));
    for (qsizetype i = 1; i < chapters.size(); ++i) {
        const auto chapter = chapters.at(i).trimmed();
        add(chapter.section('\n', 0, 0), "## " + chapter);
    }
    const QRegularExpression id("^[A-Z]+-[0-9]{2}$");
    const QRegularExpression links(R"(\[([^\]]+)\]\([^)]+\))");
    const QRegularExpression heading(R"(^\*\*([^*]+)\*\*\s*)");
    QString sheet = QStringLiteral("# 雷达监测工作台测试记录\n\n版本 %1  \n系统 %2 (%3)  \n"
                                   "测试人 ______　日期 ______　场景 ______\n\n"
                                   "根据实际结果判定。没有操作的用例保留为未测试。\n")
        .arg(QCoreApplication::applicationVersion(), QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture());
    const auto cases = readGuide("manual-test-cases.md").split('\n');
    for (const auto &line : cases) {
        const auto parts = line.split('|');
        if (parts.size() != 6 || !id.match(parts.at(1).trimmed()).hasMatch()) continue;
        const auto test = parts.at(1).trimmed();
        auto steps = parts.at(2).trimmed().replace(links, "\\1");
        const auto summary = heading.match(steps).captured(1);
        steps = steps.remove(heading).trimmed();
        const auto expected = parts.at(3).trimmed().replace(links, "\\1");
        const auto label = test + "   " + summary;
        const auto bodyText = "## " + label + "\n\n**操作**\n\n" + steps + "\n\n**预期结果**\n\n" + expected;
        add(label, bodyText, test);
        sheet += "\n" + bodyText + "\n\n**实际结果**　待填写\n\n**判定**　未测试\n\n**问题及证据**　待填写\n";
    }
    auto *progress = new GuideProgress(guide, topics, status, inputs);
    layout->addWidget(progress);
    layout->addLayout(buttons);
    QObject::connect(loadProgress, &QPushButton::clicked, progress, [progress] { progress->chooseFile(false); });
    QObject::connect(saveProgress, &QPushButton::clicked, progress, [progress] { progress->chooseFile(true); });
    QObject::connect(save, &QPushButton::clicked, guide, [guide, status, sheet, inputs] {
        saveWorksheet(guide, status, sheet, inputs);
    });
    QObject::connect(topics, &QListWidget::currentItemChanged, content, [content](QListWidgetItem *item) {
        if (item) content->setMarkdown(item->data(Qt::UserRole).toString());
        else content->setPlainText("没有匹配项，请换一个关键词。");
    });
    QObject::connect(search, &QLineEdit::textChanged, topics, [topics](const QString &text) {
        int first = -1;
        const auto words = text.simplified().split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < topics->count(); ++i) {
            auto *row = topics->item(i);
            const QString entry = row->data(Qt::UserRole).toString();
            const bool hit = std::all_of(words.begin(), words.end(), [&](const QString &word) {
                return entry.contains(word, Qt::CaseInsensitive);
            });
            row->setHidden(!hit);
            const bool exactId = row->text().section(' ', 0, 0).compare(text.trimmed(), Qt::CaseInsensitive) == 0;
            if (hit && (first < 0 || exactId)) first = i;
        }
        topics->setCurrentRow(first);
    });
    topics->setCurrentRow(0);
    return guide;
}

} // namespace

WorkspaceTools::WorkspaceTools(QWidget &window, QStackedWidget &pages, ui::HistoryPage &history,
                               ObservationPage &observations, csv::InputFiles inputs)
    : QObject(&window), window_(window), pages_(pages), history_(history), observations_(observations),
      inputs_(std::move(inputs)) {
    static const bool loaded = [] { loadGuideResources(); return true; }();
    Q_UNUSED(loaded);
    window_.setAcceptDrops(true);
    window_.installEventFilter(this);
    auto *open = new QShortcut(QKeySequence::Open, &window_);
    open->setObjectName("workspaceOpenData");
    connect(open, &QShortcut::activated, this, [this] { chooseRoute(); });
}

bool WorkspaceTools::eventFilter(QObject *watched, QEvent *event) {
    if (watched == &window_ && event->type() == QEvent::Close && guide_) {
        if (!GuideProgress::allowExit(guide_)) {
            event->ignore();
            showHelp();
            return true;
        }
        guide_->hide();
        return false;
    }
    if (watched != &window_ || (event->type() != QEvent::DragEnter && event->type() != QEvent::Drop))
        return false;
    auto *drop = static_cast<QDropEvent *>(event);
    const auto path = localTable(drop->mimeData());
    if (path.isEmpty() || !drop->possibleActions().testFlag(Qt::CopyAction)) {
        drop->ignore();
        return true;
    }
    drop->setDropAction(Qt::CopyAction);
    drop->accept();
    if (event->type() == QEvent::Drop) {
        QMetaObject::invokeMethod(this, [this, path] { chooseRoute(path); }, Qt::QueuedConnection);
    }
    return true;
}

void WorkspaceTools::chooseRoute(const QString &path) {
    auto *dialog = new QDialog(&window_);
    dialog->setAttribute(Qt::WA_WindowPropagation);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("dataRouteDialog");
    dialog->setWindowTitle("打开本地数据");
    auto *layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    auto *title = new QLabel(dialog);
    title->setObjectName("sectionTitle");
    title->setTextFormat(Qt::PlainText);
    title->setText(path.isEmpty() ? "选择用途，再打开 CSV 或 TSV" :
                   title->fontMetrics().elidedText(QFileInfo(path).fileName(), Qt::ElideMiddle, 380));
    title->setToolTip(path);
    layout->addWidget(title);
    const auto route = [&](bool strict, const QString &label, const QString &detail) {
        auto *button = new QPushButton(label, dialog);
        button->setObjectName(strict ? "openStrictRoute" : "openHistoryRoute");
        button->setShortcut(QKeySequence(strict ? "Ctrl+8" : "Ctrl+5"));
        layout->addWidget(button);
        auto *hint = new QLabel(detail, dialog);
        hint->setWordWrap(true);
        layout->addWidget(hint);
        connect(button, &QPushButton::clicked, dialog, [this, dialog, strict, path] {
            dialog->accept();
            preview(strict, path);
        });
    };
    route(true, "航迹校验与模拟决策    Ctrl+8", "按固定表头校验。任一行有错都不能替换，确认后才清空旧方案。");
    route(false, "历史回放与热力图    Ctrl+5", "手动映射时间、坐标和单位。核对拒收行后，可载入有效记录。");
    auto *buttons = new QDialogButtonBox(dialog);
    buttons->addButton("取消", QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog->resize(440, 276);
    dialog->open();
}

void WorkspaceTools::preview(bool strict, const QString &path) {
    if (strict) {
        pages_.setCurrentWidget(&observations_);
        if (!path.isEmpty()) observations_.openCsv(path);
        else observations_.findChild<QPushButton *>("openObservationFile")->click();
    } else {
        pages_.setCurrentWidget(&history_);
        if (!path.isEmpty()) history_.openCsv(path);
        else history_.findChild<QPushButton *>("openHistory")->click();
    }
}

void WorkspaceTools::showHelp() {
    if (!guide_) guide_ = buildGuide(&window_, inputs_);
    guide_->show();
    guide_->raise();
    guide_->activateWindow();
    auto *search = guide_->findChild<QLineEdit *>("guideSearch");
    search->setFocus();
    search->selectAll();
}

QList<WorkspaceCommand> WorkspaceTools::commands(QToolButton *log, QComboBox *theme) {
    return {
        {"打开本地数据…     Ctrl+O", "csv tsv 导入 文件", [this] { chooseRoute(); }},
        {"模拟决策 · 打开航迹表…", "csv tsv 严格 导入 替换", [this] { preview(true, {}); }},
        {"模拟决策 · 读回方案…", "json 复查 草案 重新评分", [this] {
            pages_.setCurrentWidget(&observations_);
            observations_.choosePlan();
        }},
        {"历史回放 · 打开表格…", "csv tsv 导入 热力图", [this] { preview(false, {}); }},
        {"模拟决策 · 预览五列样例", "csv 入门 测试", [this] { preview(true, ":/guide/course-check.csv"); }},
        {"模拟决策 · 预览制表符样例", "tsv 入门 测试", [this] { preview(true, ":/guide/course-check.tsv"); }},
        {"模拟决策 · 检查重复行样例", "csv 错误 测试", [this] { preview(true, ":/guide/course-invalid-duplicate.csv"); }},
        {"模拟决策 · 保存航迹模板…", "csv tsv 表头", [this] {
            pages_.setCurrentWidget(&observations_);
            observations_.findChild<QPushButton *>("saveObservationTemplate")->click();
        }},
        {"显示或收起运行日志     Ctrl+J", "排错 监控", [log] { log->toggle(); }},
        {"切换到下一主题", "浅色 深蓝 石墨灰", [theme] {
            theme->setCurrentIndex((theme->currentIndex() + 1) % theme->count());
        }},
        {"帮助与测试手册     F1", "说明 版本 排错", [this] { showHelp(); }}
    };
}

} // namespace radar::app
