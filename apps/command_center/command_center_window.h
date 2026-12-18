#pragma once

#include "config/config_controller.h"
#include "ui/radar_data_adapter.h"
#include "ui/radar_service_host.h"

#include <QMainWindow>
#include <QMap>
#include <QFile>

#include <memory>
#include <optional>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSettings;
class QSplitter;
class QTableWidget;

namespace radar::config {
class ConfigPanel;
class RadarConfigCommandService;
}
namespace radar::network { class RadarCommandClient; }
namespace radar::ui {
class RadarView;
class TargetList;
class TargetDetail;
}

namespace radar::app {

class SimulationPanel;

class CommandCenterWindow final : public QMainWindow {
    Q_OBJECT
public:
    CommandCenterWindow(quint16 localPort, quint16 radarPort, QSettings *settings = nullptr,
                        int startupMs = 5000, int heartbeatMs = 1500);
    ~CommandCenterWindow() override;
    bool hasReceivedStatus() const { return status_.has_value(); }
    quint64 receivedStatusSpanMs() const {
        return status_ && firstStatusAt_ ? status_->receivedAtMs - *firstStatusAt_ : 0;
    }

signals:
    void receiverReady(quint16 port);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void refresh();
    void showSelection(quint16 trackId);
    void stopNetwork();
    void updateReview(quint64 now);
    void updateMonitor(quint64 now);
    void logEvent(const QString &level, const QString &message);

    ui::RadarServiceHost host_;
    ui::RadarDataAdapter telemetry_;
    config::ConfigController config_;
    std::unique_ptr<network::RadarCommandClient> client_;
    std::unique_ptr<config::RadarConfigCommandService> commandService_;
    config::ConfigPanel *panel_ = nullptr;
    SimulationPanel *simulatorPanel_ = nullptr;
    ui::RadarView *view_ = nullptr;
    ui::TargetList *list_ = nullptr;
    ui::TargetDetail *detail_ = nullptr;
    QLabel *linkLabel_ = nullptr;
    QLabel *radarLabel_ = nullptr;
    QPushButton *openSetup_ = nullptr;
    QSplitter *ppiLayout_ = nullptr;
    QSplitter *sidebarLayout_ = nullptr;
    QSettings *settings_ = nullptr;
    quint64 heartbeatTimeoutMs_;
    QLabel *trackCountLabel_ = nullptr;
    QLabel *reviewSummary_ = nullptr;
    QLabel *reviewSelection_ = nullptr;
    QLabel *rates_ = nullptr;
    QLabel *counters_ = nullptr;
    QTableWidget *reviewTable_ = nullptr;
    QPlainTextEdit *eventLog_ = nullptr;
    QFile logFile_;
    QMap<quint16, ui::TrackItem> tracks_;
    std::optional<ui::StatusItem> status_;
    std::optional<quint64> firstStatusAt_;
    quint16 selectedTrack_ = 0;
    quint32 errorCount_ = 0;
    quint32 expiredCount_ = 0;
    quint32 previousTracks_ = 0;
    quint32 previousStatuses_ = 0;
    quint64 startedAt_ = 0;
    quint64 lastSummaryAt_ = 0;
    quint64 lastRatesAt_ = 0;
    QString lastLinkState_;
    QString lastErrorLogged_;
    QString linkError_;
    bool tracksChanged_ = false;
    bool closing_ = false;
};

} // namespace radar::app
