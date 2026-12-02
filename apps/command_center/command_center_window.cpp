#include "command_center_window.h"

#include "config/config_panel.h"
#include "config/radar_config_command_service.h"
#include "network/radar_command_client.h"
#include "ui/radar_view.h"
#include "ui/target_detail.h"
#include "ui/target_list.h"

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QSplitter>
#include <QTabWidget>
#include <QVBoxLayout>

namespace radar::app {
namespace {

constexpr quint64 kHeartbeatTimeoutMs = 1500;
constexpr quint64 kDropTrackMs = ui::SymbolStyle::kStaleMs + ui::SymbolStyle::kFadeMs;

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

CommandCenterWindow::CommandCenterWindow(quint16 localPort, quint16 radarPort) {
    setWindowTitle(QStringLiteral("CommandCenter · 雷达监测仿真"));
    resize(1240, 820);
    auto *root = new QWidget(this);
    auto *layout = new QVBoxLayout(root);
    linkLabel_ = new QLabel(QStringLiteral("正在打开本机 UDP"), root);
    linkLabel_->setObjectName(QStringLiteral("linkStatus"));
    linkLabel_->setTextFormat(Qt::PlainText);
    radarLabel_ = new QLabel(QStringLiteral("等待雷达状态"), root);
    radarLabel_->setObjectName(QStringLiteral("radarStatus"));
    layout->addWidget(linkLabel_);
    layout->addWidget(radarLabel_);

    auto *tabs = new QTabWidget(root);
    auto *splitter = new QSplitter(Qt::Horizontal, tabs);
    view_ = new ui::RadarView(splitter);
    auto *sidebar = new QWidget(splitter);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    list_ = new ui::TargetList(sidebar);
    detail_ = new ui::TargetDetail(sidebar);
    sidebarLayout->addWidget(list_);
    sidebarLayout->addWidget(detail_, 1);
    splitter->addWidget(view_);
    splitter->addWidget(sidebar);
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 1);
    tabs->addTab(splitter, QStringLiteral("实时航迹"));
    panel_ = new config::ConfigPanel(&config_, tabs);
    panel_->showUdpSimulationMode();
    tabs->addTab(panel_, QStringLiteral("仿真配置"));
    layout->addWidget(tabs, 1);
    setCentralWidget(root);

    connect(view_, &ui::RadarView::trackClicked, this, [this](quint16 id) { showSelection(id); });
    connect(list_, &ui::TargetList::targetSelected, this, [this](quint16 id) { showSelection(id); });
    connect(&telemetry_, &ui::RadarDataAdapter::trackArrived, this, [this](const ui::TrackItem &track) {
        if (track.trackId == 0) {
            linkError_ = QStringLiteral("已忽略未分配批号的航迹");
            return;
        }
        if (auto old = tracks_.constFind(track.trackId); old != tracks_.cend() &&
            track.receivedAtMs < old->receivedAtMs) {
            return;
        }
        linkError_.clear();
        tracks_.insert(track.trackId, track);
        tracksChanged_ = true;
    });
    connect(&telemetry_, &ui::RadarDataAdapter::statusArrived, this,
            [this](const ui::StatusItem &status) { status_ = status; });
    connect(&telemetry_, &ui::RadarDataAdapter::linkIssue, this,
            [this](const QString &text) { linkError_ = text; });
    connect(&telemetry_, &ui::RadarDataAdapter::linkRecovered, this, [this] { linkError_.clear(); });
    connect(&host_, &ui::RadarServiceHost::serviceReady, this, [this](network::RadarService *service) {
        telemetry_.attach(service);
        client_ = std::make_unique<network::RadarCommandClient>(service);
        commandService_ = std::make_unique<config::RadarConfigCommandService>(*client_, nullptr, true);
        config_.attach(commandService_.get());
    });
    connect(&host_, &ui::RadarServiceHost::serviceDown, this, [this] {
        if (!host_.lastError().isEmpty()) {
            linkError_ = host_.lastError();
        }
        stopNetwork();
        refresh();
    });
    auto *render = new QTimer(this);
    connect(render, &QTimer::timeout, this, [this] { refresh(); });
    render->start(50);
    host_.start(QHostAddress::LocalHost, localPort, QHostAddress::LocalHost, radarPort, &linkError_);
}

CommandCenterWindow::~CommandCenterWindow() {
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
    stopNetwork();
    QMainWindow::closeEvent(event);
}

void CommandCenterWindow::showSelection(quint16 trackId) {
    view_->setSelectedTrack(trackId);
    list_->setSelectedTrack(trackId);
    if (const auto *track = list_->trackAt(trackId)) {
        detail_->setTrack(*track);
    } else {
        detail_->clearTrack();
    }
}

void CommandCenterWindow::refresh() {
    const auto now = ui::SymbolStyle::monotonicNowMs();
    for (auto it = tracks_.begin(); it != tracks_.end();) {
        if (it->receivedAtMs <= now && now - it->receivedAtMs >= kDropTrackMs) {
            it = tracks_.erase(it);
            tracksChanged_ = true;
        } else {
            ++it;
        }
    }
    if (tracksChanged_) {
        const auto snapshot = tracks_.values();
        view_->setTracks(snapshot);
        list_->setTracks(snapshot);
        showSelection(list_->selectedTrack());
        tracksChanged_ = false;
    }

    const bool current = status_ && status_->receivedAtMs <= now &&
                         now - status_->receivedAtMs < kHeartbeatTimeoutMs;
    if (!linkError_.isEmpty()) {
        linkLabel_->setText(QStringLiteral("通信异常 · %1").arg(linkError_));
    } else if (current) {
        linkLabel_->setText(QStringLiteral("本机 UDP 已收到状态 · %1 条航迹").arg(tracks_.size()));
    } else {
        linkLabel_->setText(status_ ? QStringLiteral("状态超时 · 检查仿真进程与端口")
                                   : QStringLiteral("等待状态 · 请启动仿真并检查两端端口"));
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
