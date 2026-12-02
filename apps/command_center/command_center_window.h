#pragma once

#include "config/config_controller.h"
#include "ui/radar_data_adapter.h"
#include "ui/radar_service_host.h"

#include <QMainWindow>
#include <QMap>

#include <memory>
#include <optional>

class QLabel;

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

class CommandCenterWindow final : public QMainWindow {
public:
    CommandCenterWindow(quint16 localPort, quint16 radarPort);
    ~CommandCenterWindow() override;
    bool hasReceivedStatus() const { return status_.has_value(); }

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void refresh();
    void showSelection(quint16 trackId);
    void stopNetwork();

    ui::RadarServiceHost host_;
    ui::RadarDataAdapter telemetry_;
    config::ConfigController config_;
    std::unique_ptr<network::RadarCommandClient> client_;
    std::unique_ptr<config::RadarConfigCommandService> commandService_;
    config::ConfigPanel *panel_ = nullptr;
    ui::RadarView *view_ = nullptr;
    ui::TargetList *list_ = nullptr;
    ui::TargetDetail *detail_ = nullptr;
    QLabel *linkLabel_ = nullptr;
    QLabel *radarLabel_ = nullptr;
    QMap<quint16, ui::TrackItem> tracks_;
    std::optional<ui::StatusItem> status_;
    QString linkError_;
    bool tracksChanged_ = false;
};

} // namespace radar::app
