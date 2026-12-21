#include "command_center_window.h"
#include "course_review_page.h"
#include "history_page.h"
#include "observation_page.h"
#include "recording_assessment_page.h"

#include "simulation_panel.h"
#include "workspace_navigation.h"
#include "workspace_page_controls.h"
#include "workspace_theme.h"
#include "config/config_panel.h"
#include "config/radar_config_command_service.h"
#include "network/radar_command_client.h"
#include "ui/radar_view.h"
#include "ui/target_detail.h"
#include "ui/target_list.h"

#include <QAction>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QLineEdit>
#include <QMessageBox>
#include <QCoreApplication>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyle>
#include <QTabBar>
#include <QTableWidget>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>

#include <array>
#include <utility>

static void loadWorkbenchBrand() {
    Q_INIT_RESOURCE(workbench_brand);
}

namespace radar::app {
namespace {

constexpr quint64 kDropTrackMs = ui::SymbolStyle::kStaleMs + ui::SymbolStyle::kFadeMs;
constexpr qint64 kMaxLogBytes = 2 * 1024 * 1024;

QLabel *label(QWidget *parent, const QString &text, const QString &name = {}) {
    auto *widget = new QLabel(text, parent);
    widget->setObjectName(name);
    widget->setTextFormat(Qt::PlainText);
    return widget;
}

QFrame *section(QWidget *parent, const QString &title) {
    auto *frame = new QFrame(parent);
    frame->setObjectName(QStringLiteral("surface"));
    auto *layout = new QVBoxLayout(frame);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);
    layout->addWidget(label(frame, title, QStringLiteral("sectionTitle")));
    return frame;
}

void tableCell(QTableWidget *table, int row, int col, const QString &text) {
    auto *item = table->item(row, col);
    if (!item) {
        item = new QTableWidgetItem;
        table->setItem(row, col, item);
    }
    if (item->text() != text) {
        item->setText(text);
    }
}

QString workState(quint8 state) {
    switch (state) {
    case 0x11: return QStringLiteral("初始化");
    case 0x13: return QStringLiteral("待机");
    case 0x14: return QStringLiteral("搜索");
    case 0x15: return QStringLiteral("跟踪");
    default: return QStringLiteral("未知状态 %1").arg(state);
    }
}

} // namespace

CommandCenterWindow::CommandCenterWindow(quint16 localPort, quint16 radarPort, QSettings *settings,
                                         int startupMs, int heartbeatMs)
    : settings_(settings), heartbeatTimeoutMs_(heartbeatMs) {
    setWindowTitle(QStringLiteral("雷达监测工作台 · CommandCenter"));
    static const QIcon brand = [] {
        loadWorkbenchBrand();
        return QIcon(":/workbench/ouc-radar-workbench.png");
    }();
    setWindowIcon(brand);
    resize(1280, 800);
    setMinimumSize(980, 600);
    auto *root = new QWidget(this);
    root->setObjectName(QStringLiteral("workspace"));
    auto *layout = new QVBoxLayout(root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *top = new QFrame(root);
    top->setObjectName(QStringLiteral("topBar"));
    auto *topLayout = new QHBoxLayout(top);
    top->setFixedHeight(46);
    topLayout->setContentsMargins(12, 6, 12, 6);
    topLayout->setSpacing(10);
    auto *mark = label(top, {}, "productMark");
    mark->setPixmap(brand.pixmap(QSize(26, 26), devicePixelRatioF()));
    topLayout->addWidget(mark);
    topLayout->addWidget(label(top, QStringLiteral("雷达监测工作台"), QStringLiteral("productName")));
    topLayout->addStretch();
    auto *theme = new QComboBox(top);
    theme->setObjectName(QStringLiteral("workspaceTheme"));
    theme->setAccessibleName(QStringLiteral("界面主题"));
    theme->addItems({"石墨灰", "浅色", "深蓝"});
    if (settings) {
        const int prior = settings->value("window/lightTheme", false).toBool() ? 1 : 0;
        const int saved = settings->value("window/themeId", prior).toInt();
        theme->setCurrentIndex(saved >= 0 && saved < theme->count() ? saved : 0);
    }
    topLayout->addWidget(theme);
    auto *layoutMenu = new QToolButton(top);
    layoutMenu->setObjectName(QStringLiteral("workspaceLayoutMenu"));
    layoutMenu->setText(QStringLiteral("布局"));
    layoutMenu->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(layoutMenu);
    layoutMenu->setMenu(menu);
    topLayout->addWidget(layoutMenu);
    auto *help = new QToolButton(top);
    help->setText(QStringLiteral("帮助"));
    help->setAutoRaise(true);
    help->setObjectName(QStringLiteral("workspaceHelp"));
    help->setShortcut(QKeySequence(Qt::Key_F1));
    help->setToolTip(QStringLiteral("使用帮助与版本 (F1)"));
    topLayout->addWidget(help);
    connect(help, &QToolButton::clicked, this, [this] {
        QMessageBox::information(this, QStringLiteral("工作台帮助"),
            QStringLiteral("雷达监测工作台  %1\n\n"
                           "Ctrl+2  启动本地仿真，Ctrl+1  查看实时航迹。\n"
                           "Ctrl+4  查看端口和进程，Ctrl+J  打开日志。\n"
                           "Ctrl+5  历史回放和轨迹热力图。\n"
                           "Ctrl+6 / 7  质量复核和合成录像实验。\n"
                           "Ctrl+8  选择内置仿真或用严格 CSV 替换，进入模拟决策。\n\n"
                           "端口冲突时请先检查已有窗口。模拟决策只保存本地结果。")
                .arg(QCoreApplication::applicationVersion()));
    });
    auto *compactMode = menu->addAction(QStringLiteral("图标活动栏和标签页"));
    compactMode->setObjectName(QStringLiteral("workspaceCompactMode"));
    compactMode->setCheckable(true);
    compactMode->setChecked(!settings || settings->value(QStringLiteral("workspace/compactNavigation"), true).toBool());
    connect(theme, &QComboBox::currentIndexChanged, root, [root, settings](int index) {
        ThemeManager::apply(*root, index);
        if (settings) {
            settings->setValue("window/lightTheme", index == 1);
            settings->setValue("window/themeId", index);
        }
    });
    layout->addWidget(top);

    auto *pages = new WorkspacePages(root);
    pages->setObjectName(QStringLiteral("workspacePages"));
    auto *navigation = new QFrame(root);
    navigation->setObjectName(QStringLiteral("navigation"));
    navigation->setFixedWidth(172);
    auto *navigationLayout = new QVBoxLayout(navigation);
    navigationLayout->setContentsMargins(6, 8, 6, 8);
    navigationLayout->setSpacing(2);
    auto *navigationGroup = new QButtonGroup(navigation);
    const QStringList pageNames{QStringLiteral("实时态势"), QStringLiteral("仿真配置"),
                                QStringLiteral("航迹复核"), QStringLiteral("运行监控"),
                                QStringLiteral("历史数据"), QStringLiteral("仿真复核"),
                                QStringLiteral("观测评估"), QStringLiteral("航迹校验与决策")};
    topLayout->insertWidget(3, createPageJump(top, *pages, pageNames));
    topLayout->insertStretch(4);
    constexpr std::array<WorkspaceIcon, 8> icons{WorkspaceIcon::Radar, WorkspaceIcon::Controls,
        WorkspaceIcon::Review, WorkspaceIcon::Monitor, WorkspaceIcon::History,
        WorkspaceIcon::Scenario, WorkspaceIcon::Analysis, WorkspaceIcon::Document};
    auto *monitoringHeading = label(navigation, QStringLiteral("本机监测"), QStringLiteral("navSection"));
    auto *offlineHeading = label(navigation, QStringLiteral("离线数据"), QStringLiteral("navSection"));
    navigationLayout->addWidget(monitoringHeading);
    for (int page = 0; page < pageNames.size(); ++page) {
        if (page == 4) {
            navigationLayout->addSpacing(12);
            navigationLayout->addWidget(offlineHeading);
        }
        auto *entry = new WorkspaceNavigationButton(icons.at(page), navigation);
        entry->setObjectName(QStringLiteral("workspaceNavigation"));
        entry->setCheckable(true);
        entry->setText(pageNames.at(page));
        const auto shortcut = QStringLiteral("Ctrl+%1").arg(page + 1);
        entry->setShortcut(QKeySequence(shortcut));
        entry->setToolTip(QStringLiteral("%1 (%2)").arg(entry->text(), shortcut));
        entry->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        navigationGroup->addButton(entry, page);
        navigationLayout->addWidget(entry);
    }
    navigationLayout->addStretch();
    connect(navigationGroup, &QButtonGroup::idClicked, pages, &QStackedWidget::setCurrentIndex);
    connect(pages, &QStackedWidget::currentChanged, navigation, [navigationGroup](int page) {
        if (auto *entry = navigationGroup->button(page)) {
            entry->setChecked(true);
        }
    });
    auto *workArea = new QHBoxLayout;
    workArea->setSpacing(1);
    workArea->addWidget(navigation);
    auto *editorSplit = new QSplitter(Qt::Vertical, root);
    editorSplit->setObjectName(QStringLiteral("workspaceEditorSplit"));
    editorSplit->setChildrenCollapsible(false);
    editorSplit->setHandleWidth(6);
    auto *editor = new QWidget(editorSplit);
    auto *editorLayout = new QVBoxLayout(editor);
    editorLayout->setContentsMargins(0, 0, 0, 0);
    editorLayout->setSpacing(0);
    auto *tabStrip = new QFrame(editor);
    tabStrip->setObjectName(QStringLiteral("workspaceTabStrip"));
    auto *tabLayout = new QHBoxLayout(tabStrip);
    tabLayout->setContentsMargins(0, 0, 0, 0);
    auto *tabs = new QTabBar(tabStrip);
    tabLayout->addWidget(tabs, 1);
    editorLayout->addWidget(tabStrip);
    editorLayout->addWidget(pages, 1);
    editorSplit->addWidget(editor);
    workArea->addWidget(editorSplit, 1);
    layout->addLayout(workArea, 1);
    const auto setCompact = [navigation, navigationGroup, monitoringHeading, offlineHeading, tabStrip, settings](bool value) {
        navigation->setFixedWidth(value ? 54 : 172);
        monitoringHeading->setVisible(!value);
        offlineHeading->setVisible(!value);
        tabStrip->setVisible(value);
        for (auto *button : navigationGroup->buttons())
            static_cast<WorkspaceNavigationButton *>(button)->setCompact(value);
        if (settings) settings->setValue(QStringLiteral("workspace/compactNavigation"), value);
    };
    connect(compactMode, &QAction::toggled, navigation, setCompact);
    setCompact(compactMode->isChecked());

    auto *splitter = new QSplitter(Qt::Horizontal, pages);
    ppiLayout_ = splitter;
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(5);
    auto *radar = section(splitter, QStringLiteral("雷达 PPI"));
    auto *radarLayout = static_cast<QVBoxLayout *>(radar->layout());
    auto *radarToolbar = new QHBoxLayout;
    radarToolbar->setSpacing(8);
    auto *radarTitle = radarLayout->takeAt(0);
    radarToolbar->addWidget(radarTitle->widget());
    delete radarTitle;
    radarToolbar->addStretch();
    radarLayout->addLayout(radarToolbar);
    openSetup_ = new QPushButton(QStringLiteral("设置并启动仿真"), radar);
    openSetup_->setObjectName(QStringLiteral("openSetup"));
    radarToolbar->addWidget(openSetup_);
    connect(openSetup_, &QPushButton::clicked, pages, [pages] { pages->setCurrentIndex(1); });
    view_ = new ui::RadarView(radar);
    view_->setObjectName(QStringLiteral("liveRadar"));
    view_->setAccessibleName(QStringLiteral("实时雷达态势"));
    radar->layout()->addWidget(view_);
    auto *sidebar = new QSplitter(Qt::Vertical, splitter);
    sidebarLayout_ = sidebar;
    sidebar->setChildrenCollapsible(false);
    sidebar->setHandleWidth(5);
    auto *inspector = new QPushButton(QStringLiteral("航迹检查器"), radar);
    inspector->setObjectName(QStringLiteral("toggleLiveInspector"));
    inspector->setCheckable(true);
    inspector->setChecked(!settings || settings->value(QStringLiteral("window/showInspector"), true).toBool());
    sidebar->setVisible(inspector->isChecked());
    radarToolbar->addWidget(inspector);
    connect(inspector, &QPushButton::toggled, sidebar, [sidebar, settings](bool visible) {
        sidebar->setVisible(visible);
        if (settings) settings->setValue(QStringLiteral("window/showInspector"), visible);
    });
    auto *listSection = section(sidebar, QStringLiteral("航迹列表"));
    list_ = new ui::TargetList(listSection);
    list_->setAccessibleName(QStringLiteral("实时航迹列表"));
    list_->setMaximumHeight(QWIDGETSIZE_MAX);
    trackCountLabel_ = label(listSection, QStringLiteral("等待航迹数据"), QStringLiteral("minor"));
    listSection->layout()->addWidget(trackCountLabel_);
    auto *filter = new QLineEdit(listSection);
    filter->setObjectName(QStringLiteral("liveTrackFilter"));
    filter->setPlaceholderText(QStringLiteral("按批号或类型筛选列表"));
    filter->setClearButtonEnabled(true);
    connect(filter, &QLineEdit::textChanged, list_, &ui::TargetList::setFilter);
    listSection->layout()->addWidget(filter);
    listSection->layout()->addWidget(list_);
    auto *detailSection = section(sidebar, QStringLiteral("航迹详情"));
    auto *detailScroll = new QScrollArea(detailSection);
    detailScroll->setWidgetResizable(true);
    detailScroll->viewport()->setObjectName(QStringLiteral("detailViewport"));
    detail_ = new ui::TargetDetail(detailScroll);
    detail_->setObjectName(QStringLiteral("detailContent"));
    detailScroll->setWidget(detail_);
    detailSection->layout()->addWidget(detailScroll);
    sidebar->addWidget(listSection);
    sidebar->addWidget(detailSection);
    sidebar->setStretchFactor(0, 3);
    sidebar->setStretchFactor(1, 2);
    splitter->addWidget(radar);
    splitter->addWidget(sidebar);
    splitter->setSizes({740, 505});
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    if (settings_) {
        splitter->restoreState(settings_->value(QStringLiteral("window/ppiSplit")).toByteArray());
        sidebar->restoreState(settings_->value(QStringLiteral("window/sidebarSplit")).toByteArray());
    }
    pages->addWidget(splitter);

    auto *configuration = new QWidget(pages);
    configuration->setObjectName(QStringLiteral("configurationPage"));
    auto *configurationLayout = new QVBoxLayout(configuration);
    configurationLayout->setContentsMargins(0, 0, 0, 0);
    auto *scenario = section(configuration, QStringLiteral("仿真参数"));
    simulatorPanel_ = new SimulationPanel(localPort, radarPort, settings, scenario, startupMs, heartbeatMs);
    scenario->layout()->addWidget(simulatorPanel_);
    configurationLayout->addWidget(scenario);
    auto *commands = section(configuration, QStringLiteral("雷达命令与操作历史"));
    panel_ = new config::ConfigPanel(&config_, commands);
    panel_->showUdpSimulationMode();
    commands->layout()->addWidget(panel_);
    configurationLayout->addWidget(commands, 1);
    auto *configurationScroll = new QScrollArea(pages);
    configurationScroll->setWidgetResizable(true);
    configurationScroll->viewport()->setObjectName(QStringLiteral("configurationViewport"));
    configurationScroll->setWidget(configuration);
    pages->addWidget(configurationScroll);

    auto *review = section(pages, QStringLiteral("航迹数据质量"));
    reviewSummary_ = label(review, QStringLiteral("等待航迹数据"), QStringLiteral("reviewSummary"));
    review->layout()->addWidget(reviewSummary_);
    auto *explanation = label(review, QStringLiteral("按航迹批号查看数据来源、质量、帧龄与连续丢失。选中航迹会同步到实时态势。"),
                              QStringLiteral("minor"));
    explanation->setWordWrap(true);
    review->layout()->addWidget(explanation);
    reviewTable_ = new QTableWidget(0, 5, review);
    reviewTable_->setObjectName(QStringLiteral("reviewTable"));
    reviewTable_->setHorizontalHeaderLabels({QStringLiteral("批号"), QStringLiteral("数据状态"),
        QStringLiteral("质量"), QStringLiteral("最后接收"), QStringLiteral("连续丢失")});
    reviewTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    reviewTable_->verticalHeader()->hide();
    reviewTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    reviewTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    reviewTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    reviewTable_->setAlternatingRowColors(true);
    reviewTable_->setShowGrid(false);
    review->layout()->addWidget(reviewTable_);
    reviewSelection_ = label(review, QStringLiteral("可选择一条航迹"), QStringLiteral("minor"));
    reviewSelection_->setWordWrap(true);
    review->layout()->addWidget(reviewSelection_);
    pages->addWidget(review);

    auto *monitor = section(pages, QStringLiteral("本机通信"));
    auto *endpoints = label(monitor, QStringLiteral("接收 127.0.0.1:%1   ·   仿真 127.0.0.1:%2")
                            .arg(localPort).arg(radarPort), QStringLiteral("minor"));
    monitor->layout()->addWidget(endpoints);
    auto *managedProcess = label(monitor, QStringLiteral("正在绑定 UDP 接收端口"));
    managedProcess->setWordWrap(true);
    monitor->layout()->addWidget(managedProcess);
    connect(simulatorPanel_, &SimulationPanel::processStatusChanged, managedProcess, &QLabel::setText);
    rates_ = label(monitor, QStringLiteral("等待首个统计窗口"), QStringLiteral("receiveRates"));
    counters_ = label(monitor, {}, QStringLiteral("receiveCounters"));
    counters_->setWordWrap(true);
    monitor->layout()->addWidget(rates_);
    monitor->layout()->addWidget(counters_);
    auto *countNote = label(monitor, QStringLiteral("接收指标统计已解析帧。线协议未提供可验证的独立丢包总数。"),
                            QStringLiteral("minor"));
    countNote->setWordWrap(true);
    monitor->layout()->addWidget(countNote);
    auto *monitorLog = new QPushButton(QStringLiteral("打开运行日志"), monitor);
    static_cast<QVBoxLayout *>(monitor->layout())->addWidget(monitorLog, 0, Qt::AlignLeft);
    auto *output = new QFrame(editorSplit);
    output->setObjectName(QStringLiteral("workspaceOutput"));
    auto *outputLayout = new QVBoxLayout(output);
    outputLayout->setContentsMargins(0, 0, 0, 0);
    outputLayout->setSpacing(0);
    auto *outputBar = new QWidget(output);
    auto *outputTools = new QHBoxLayout(outputBar);
    outputTools->setContentsMargins(12, 2, 8, 2);
    outputTools->addWidget(label(outputBar, QStringLiteral("运行日志"), QStringLiteral("outputTitle")));
    outputTools->addStretch();
    auto *hideOutput = new QToolButton(outputBar);
    hideOutput->setText(QStringLiteral("×"));
    hideOutput->setAccessibleName(QStringLiteral("收起运行日志"));
    outputTools->addWidget(hideOutput);
    outputLayout->addWidget(outputBar);
    eventLog_ = new QPlainTextEdit(output);
    eventLog_->setObjectName(QStringLiteral("eventLog"));
    eventLog_->setReadOnly(true);
    eventLog_->setMinimumHeight(56);
    eventLog_->document()->setMaximumBlockCount(250);
    outputLayout->addWidget(eventLog_, 1);
    editorSplit->addWidget(output);
    editorSplit->setStretchFactor(0, 1);
    editorSplit->setStretchFactor(1, 0);
    if (settings) {
        const QString path = QFileInfo(settings->fileName()).absolutePath();
        if (!path.isEmpty() && QDir().mkpath(path)) {
            logFile_.setFileName(QDir(path).filePath(QStringLiteral("command-center.log")));
            (void)logFile_.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
        }
        auto *logPath = label(monitor, logFile_.isOpen() ? QStringLiteral("日志文件 · command-center.log")
            : QStringLiteral("日志文件不可写，可在日志面板查看本次会话。"), QStringLiteral("minor"));
        logPath->setWordWrap(true);
        logPath->setToolTip(logFile_.fileName());
        monitor->layout()->addWidget(logPath);
    }
    static_cast<QVBoxLayout *>(monitor->layout())->addStretch();
    pages->addWidget(monitor);
    auto *bottom = new QFrame(root);
    bottom->setObjectName(QStringLiteral("workspaceStatusBar"));
    bottom->setFixedHeight(30);
    auto *bottomLayout = new QHBoxLayout(bottom);
    bottomLayout->setContentsMargins(16, 4, 16, 4);
    linkLabel_ = label(bottom, QStringLiteral("正在打开本机 UDP"), QStringLiteral("linkStatus"));
    radarLabel_ = label(bottom, QStringLiteral("等待雷达状态"), QStringLiteral("radarStatus"));
    auto *offlineStatus = label(bottom, QStringLiteral("离线历史回放 · 本地数据"));
    offlineStatus->setObjectName(QStringLiteral("offlineWorkspaceStatus"));
    offlineStatus->hide();
    bottomLayout->addWidget(linkLabel_);
    bottomLayout->addWidget(offlineStatus);
    bottomLayout->addStretch();
    bottomLayout->addWidget(radarLabel_);
    auto *toggleOutput = new QToolButton(bottom);
    toggleOutput->setObjectName(QStringLiteral("toggleRuntimeLog"));
    toggleOutput->setText(QStringLiteral("日志"));
    toggleOutput->setCheckable(true);
    toggleOutput->setToolTip(QStringLiteral("运行日志 (Ctrl+J)"));
    toggleOutput->setAccessibleName(QStringLiteral("显示或收起运行日志"));
    bottomLayout->addWidget(toggleOutput);
    auto *showLogAction = menu->addAction(QStringLiteral("运行日志"));
    showLogAction->setCheckable(true);
    auto *logShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+J")), this);
    connect(logShortcut, &QShortcut::activated, toggleOutput, [toggleOutput] { toggleOutput->toggle(); });
    connect(monitorLog, &QPushButton::clicked, toggleOutput, [toggleOutput] { toggleOutput->setChecked(true); });
    connect(hideOutput, &QToolButton::clicked, toggleOutput, [toggleOutput] { toggleOutput->setChecked(false); });
    connect(showLogAction, &QAction::toggled, toggleOutput, &QToolButton::setChecked);
    connect(toggleOutput, &QToolButton::toggled, showLogAction, &QAction::setChecked);
    const auto setOutputVisible = [editorSplit, output, settings](bool visible) {
        if (!visible && !output->isHidden() && settings && output->height() >= 96)
            settings->setValue(QStringLiteral("workspace/logHeight"), output->height());
        output->setVisible(visible);
        if (visible) {
            const int height = qBound(96, settings ? settings->value(QStringLiteral("workspace/logHeight"), 168).toInt() : 168, 260);
            editorSplit->setSizes({qMax(320, editorSplit->height() - height), height});
        }
        if (settings) settings->setValue(QStringLiteral("window/showLog"), visible);
    };
    const bool showOutput = settings && settings->value(QStringLiteral("window/showLog"), false).toBool();
    toggleOutput->setChecked(showOutput);
    showLogAction->setChecked(showOutput);
    setOutputVisible(showOutput);
    connect(toggleOutput, &QToolButton::toggled, output, setOutputVisible);
    if (settings) {
        connect(editorSplit, &QSplitter::splitterMoved, output, [output, settings] {
            if (output->isVisible()) settings->setValue(QStringLiteral("workspace/logHeight"), output->height());
        });
    }
    layout->addWidget(bottom);
    auto *history = new ui::HistoryPage(pages);
    pages->addWidget(history);
    auto *courseReview = new CourseReviewPage(pages);
    pages->addWidget(courseReview);
    auto *recordingAssessment = new RecordingAssessmentPage(pages);
    pages->addWidget(recordingAssessment);
    auto *observations = new ObservationPage(pages);
    pages->addWidget(observations);
    connect(pages, &QStackedWidget::currentChanged, pages,
            [this, pages, history, courseReview, recordingAssessment, observations, offlineStatus](int) {
        const bool historyMode = pages->currentWidget() == history;
        const bool reviewMode = pages->currentWidget() == courseReview;
        const bool assessmentMode = pages->currentWidget() == recordingAssessment;
        const bool validationMode = pages->currentWidget() == observations;
        const bool localMode = historyMode || reviewMode || assessmentMode || validationMode;
        linkLabel_->setVisible(!localMode);
        radarLabel_->setVisible(!localMode);
        offlineStatus->setVisible(localMode);
        if (historyMode) offlineStatus->setText(QStringLiteral("离线历史回放 · 本地数据"));
        if (reviewMode) offlineStatus->setText(QStringLiteral("仿真复核 · 进程内合成数据"));
        if (assessmentMode) offlineStatus->setText(QStringLiteral("观测评估 · 进程内合成数据"));
        if (validationMode) offlineStatus->setText(QStringLiteral("航迹校验与决策 · 本地数据"));
        if (!historyMode) history->suspendPlayback();
        if (!reviewMode) courseReview->pause();
        if (!assessmentMode) recordingAssessment->pause();
    });
    connectPageTabs(*tabs, *pages, pageNames, settings);
    setCentralWidget(root);
    ThemeManager::apply(*root, theme->currentIndex());

    connect(view_, &ui::RadarView::trackClicked, this, [this](quint16 id) { showSelection(id); });
    connect(list_, &ui::TargetList::targetSelected, this, [this](quint16 id) { showSelection(id); });
    connect(reviewTable_, &QTableWidget::itemSelectionChanged, this, [this] {
        const auto rows = reviewTable_->selectionModel()->selectedRows();
        showSelection(rows.isEmpty() ? 0 : reviewTable_->item(rows.first().row(), 0)->text().toUShort());
    });
    connect(simulatorPanel_, &SimulationPanel::eventLogged, this, &CommandCenterWindow::logEvent);
    connect(&config_, &config::ConfigController::stateChanged, this,
            [this](config::ConfigCommandState state, const QString &message) {
        if (!message.isEmpty()) {
            logEvent(QStringLiteral("WARN"), message);
        } else if (state == config::ConfigCommandState::Succeeded) {
            logEvent(QStringLiteral("INFO"), QStringLiteral("雷达确认执行命令 · ACK 1"));
        }
    });
    connect(&telemetry_, &ui::RadarDataAdapter::trackArrived, this, [this](const ui::TrackItem &track) {
        if (track.trackId == 0) {
            ++errorCount_;
            const auto error = QStringLiteral("已忽略未分配批号的航迹");
            if (linkError_ != error) {
                logEvent(QStringLiteral("WARN"), error);
            }
            linkError_ = error;
            return;
        }
        if (auto old = tracks_.constFind(track.trackId); old != tracks_.cend() &&
            track.receivedAtMs < old->receivedAtMs) {
            return;
        }
        tracks_.insert(track.trackId, track);
        tracksChanged_ = true;
    });
    connect(&telemetry_, &ui::RadarDataAdapter::statusArrived, this,
            [this](const ui::StatusItem &status) {
        if (!status_ || status_->state != status.state) {
            logEvent(QStringLiteral("INFO"), QStringLiteral("雷达状态 · %1").arg(workState(status.state)));
        }
        if (linkError_ == QStringLiteral("已忽略未分配批号的航迹")) {
            linkError_.clear();
        }
        if (!firstStatusAt_) firstStatusAt_ = status.receivedAtMs;
        status_ = status;
        simulatorPanel_->statusReceived();
    });
    connect(&telemetry_, &ui::RadarDataAdapter::linkIssue, this,
            [this](const QString &text) {
        ++errorCount_;
        linkError_ = text;
        if (lastErrorLogged_ != text) {
            logEvent(QStringLiteral("ERROR"), text);
            lastErrorLogged_ = text;
        }
    });
    connect(&telemetry_, &ui::RadarDataAdapter::linkRecovered, this, [this] { linkError_.clear(); });
    connect(&host_, &ui::RadarServiceHost::serviceReady, this, [this, localPort](network::RadarService *service) {
        telemetry_.attach(service);
        client_ = std::make_unique<network::RadarCommandClient>(service);
        commandService_ = std::make_unique<config::RadarConfigCommandService>(*client_, nullptr, true);
        config_.attach(commandService_.get());
        simulatorPanel_->receiverReady();
        emit receiverReady(localPort);
    });
    connect(&host_, &ui::RadarServiceHost::serviceDown, this, [this] {
        if (!host_.lastError().isEmpty()) {
            linkError_ = host_.lastError();
            ++errorCount_;
        }
        if (!closing_) {
            if (linkError_.isEmpty()) linkError_ = QStringLiteral("UDP 接收端已关闭");
            simulatorPanel_->receiverUnavailable(linkError_);
        }
        stopNetwork();
        refresh();
    });
    auto *render = new QTimer(this);
    connect(render, &QTimer::timeout, this, [this] { refresh(); });
    render->start(50);
    startedAt_ = ui::SymbolStyle::monotonicNowMs();
    lastRatesAt_ = startedAt_;
    logEvent(QStringLiteral("INFO"), endpoints->text());
    host_.start(QHostAddress::LocalHost, localPort, QHostAddress::LocalHost, radarPort, &linkError_);
}

CommandCenterWindow::~CommandCenterWindow() {
    delete simulatorPanel_;
    stopNetwork();
    delete panel_; // The panel detaches from config_, which is still alive here.
}

void CommandCenterWindow::stopNetwork() {
    telemetry_.detach();
    config_.detach();
    commandService_.reset();
    client_.reset();
    host_.shutdown();
}

void CommandCenterWindow::closeEvent(QCloseEvent *event) {
    closing_ = true;
    if (settings_) {
        settings_->setValue(QStringLiteral("window/ppiSplit"), ppiLayout_->saveState());
        settings_->setValue(QStringLiteral("window/sidebarSplit"), sidebarLayout_->saveState());
    }
    simulatorPanel_->stop();
    stopNetwork();
    QMainWindow::closeEvent(event);
}

void CommandCenterWindow::showSelection(quint16 trackId) {
    selectedTrack_ = tracks_.contains(trackId) ? trackId : 0;
    trackId = selectedTrack_;
    view_->setSelectedTrack(trackId);
    list_->setSelectedTrack(trackId);
    if (const auto *track = list_->trackAt(trackId)) {
        detail_->setTrack(*track);
    } else {
        detail_->clearTrack();
    }
    const QSignalBlocker block(reviewTable_);
    if (trackId) {
        for (int row = 0; row < reviewTable_->rowCount(); ++row) {
            if (reviewTable_->item(row, 0)->text().toUShort() == trackId) {
                if (!reviewTable_->selectionModel()->isRowSelected(row, {})) {
                    reviewTable_->selectRow(row);
                }
                reviewSelection_->setText(QStringLiteral("当前航迹 %1 · 详情见实时态势").arg(trackId));
                return;
            }
        }
    }
    reviewTable_->clearSelection();
    reviewSelection_->setText(trackId ? QStringLiteral("当前航迹 %1 · 详情见实时态势").arg(trackId)
                                      : QStringLiteral("可选择一条航迹"));
}

void CommandCenterWindow::updateReview(quint64 now) {
    const QSignalBlocker block(reviewTable_);
    reviewTable_->setRowCount(tracks_.size());
    int row = 0, detected = 0, extrapolated = 0, aging = 0;
    for (const auto &track : std::as_const(tracks_)) {
        const auto age = track.receivedAtMs <= now ? now - track.receivedAtMs : 0;
        QString state;
        if (age >= ui::SymbolStyle::kStaleMs) {
            state = QStringLiteral("停止更新");
            ++aging;
        } else if (track.lostCount || track.pointType) {
            state = QStringLiteral("外推 / 丢失");
            ++extrapolated;
        } else {
            state = QStringLiteral("检测点");
            ++detected;
        }
        tableCell(reviewTable_, row, 0, QString::number(track.trackId));
        tableCell(reviewTable_, row, 1, state);
        tableCell(reviewTable_, row, 2, QStringLiteral("%1 / 100").arg(track.quality));
        tableCell(reviewTable_, row, 3, QStringLiteral("%1 s 前").arg(age / 1000.0, 0, 'f', 1));
        tableCell(reviewTable_, row, 4, QString::number(track.lostCount));
        ++row;
    }
    reviewSummary_->setText(QStringLiteral("检测点 %1   ·   外推／丢失 %2   ·   停止更新 %3")
                             .arg(detected).arg(extrapolated).arg(aging));
    trackCountLabel_->setText(tracks_.isEmpty() ? QStringLiteral("暂无航迹 · 等待仿真上报")
        : QStringLiteral("%1 条航迹 · %2 条外推或停止更新").arg(tracks_.size()).arg(extrapolated + aging));
    showSelection(selectedTrack_);
}

void CommandCenterWindow::updateMonitor(quint64 now) {
    const auto tracks = telemetry_.trackCount();
    const auto statuses = telemetry_.statusCount();
    if (now - lastRatesAt_ >= 1000) {
        const double seconds = (now - lastRatesAt_) / 1000.0;
        rates_->setText(QStringLiteral("状态 %1 帧/s    航迹 %2 帧/s")
            .arg((statuses - previousStatuses_) / seconds, 0, 'f', 1)
            .arg((tracks - previousTracks_) / seconds, 0, 'f', 1));
        previousTracks_ = tracks;
        previousStatuses_ = statuses;
        lastRatesAt_ = now;
    }
    counters_->setText(QStringLiteral("运行 %1 s    状态帧 %2    航迹帧 %3    异常事件 %4    过期移除 %5")
        .arg((now - startedAt_) / 1000).arg(statuses).arg(tracks).arg(errorCount_).arg(expiredCount_));
}

void CommandCenterWindow::logEvent(const QString &level, const QString &message) {
    const auto line = QStringLiteral("%1  %2  %3")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")), level, message);
    eventLog_->appendPlainText(line);
    const auto encoded = (QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd ")) + line + '\n').toUtf8();
    if (logFile_.isOpen() && logFile_.size() + encoded.size() > kMaxLogBytes) {
        const auto path = logFile_.fileName();
        const auto backup = path + QStringLiteral(".1");
        logFile_.close();
        const bool backupAvailable = !QFile::exists(backup) || QFile::remove(backup);
        if (backupAvailable && QFile::rename(path, backup)) {
            (void)logFile_.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
        }
        if (!logFile_.isOpen()) eventLog_->appendPlainText(QStringLiteral("文件日志轮转失败，当前会话仍在此显示。"));
    }
    if (logFile_.isOpen()) {
        logFile_.write(encoded);
        logFile_.flush();
    }
}

void CommandCenterWindow::refresh() {
    const auto now = ui::SymbolStyle::monotonicNowMs();
    for (auto it = tracks_.begin(); it != tracks_.end();) {
        if (it->receivedAtMs <= now && now - it->receivedAtMs >= kDropTrackMs) {
            it = tracks_.erase(it);
            ++expiredCount_;
            tracksChanged_ = true;
        } else {
            ++it;
        }
    }
    const bool newSnapshot = tracksChanged_;
    if (tracksChanged_) {
        const auto snapshot = tracks_.values();
        view_->setTracks(snapshot);
        list_->setTracks(snapshot);
        showSelection(selectedTrack_);
        tracksChanged_ = false;
    }
    if (now - lastSummaryAt_ >= 500) {
        updateReview(now);
        updateMonitor(now);
        if (!newSnapshot && !tracks_.isEmpty()) {
            list_->setTracks(tracks_.values());
        }
        lastSummaryAt_ = now;
    }

    const bool current = status_ && status_->receivedAtMs <= now &&
                         now - status_->receivedAtMs < heartbeatTimeoutMs_;
    if (!linkError_.isEmpty()) {
        linkLabel_->setText(QStringLiteral("通信异常 · %1").arg(linkError_));
    } else if (current) {
        linkLabel_->setText(QStringLiteral("本机 UDP 已收到状态 · %1 条航迹").arg(tracks_.size()));
    } else {
        linkLabel_->setText(status_ ? QStringLiteral("状态超时 · 检查仿真进程与端口")
                                   : QStringLiteral("等待状态 · 请启动仿真并检查两端端口"));
    }
    const QString linkState = !linkError_.isEmpty() ? QStringLiteral("通信异常") : current
        ? QStringLiteral("收到雷达状态") : status_ ? QStringLiteral("雷达状态超时") : QStringLiteral("等待状态");
    if (linkState != lastLinkState_) {
        openSetup_->setVisible(!current);
        const bool warning = !linkError_.isEmpty() || (!current && status_.has_value());
        linkLabel_->setProperty("warning", warning);
        linkLabel_->style()->unpolish(linkLabel_);
        linkLabel_->style()->polish(linkLabel_);
        logEvent(warning ? QStringLiteral("WARN") : QStringLiteral("INFO"), linkState);
        lastLinkState_ = linkState;
    }
    if (current) {
        QStringList faults;
        for (quint8 value : status_->faults) {
            faults.append(QStringLiteral("%1").arg(value, 2, 16, QLatin1Char('0')));
        }
        radarLabel_->setText(QStringLiteral("雷达 %1 · 探测范围 %2 m · 故障字节 %3")
                             .arg(workState(status_->state)).arg(status_->rangeM).arg(faults.join(' ')));
    } else {
        radarLabel_->setText(QStringLiteral("雷达状态不可用"));
    }
    const bool scanning = current && (status_->state == 0x14 || status_->state == 0x15);
    view_->setSweepVisible(scanning);
    if (scanning) {
        view_->setSweepAzimuth(static_cast<float>(now % 4000) * (360.0f / 4000.0f));
    }
}

} // namespace radar::app
