#pragma once

#include "config_command.h"

#include <QWidget>

class QLabel;
class QPushButton;
class QTableWidget;

namespace radar::config {

class ConfigController;
class ConfigPanel : public QWidget {
    Q_OBJECT
public:
    explicit ConfigPanel(ConfigController *controller, QWidget *parent = nullptr);
    ~ConfigPanel() override;
    void showUdpSimulationMode();

private slots:
    void applyState(radar::config::ConfigCommandState state, const QString &message);
    void rebuildHistory();
    void showRejection(radar::config::SubmitRejection rejection, const QString &error);
    void updateControls();

private:
    ConfigController *controller_ = nullptr;
    QLabel *modeLabel_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    QLabel *errorLabel_ = nullptr;
    QPushButton *standbyButton_ = nullptr;
    QPushButton *searchButton_ = nullptr;
    QTableWidget *historyTable_ = nullptr;
};

} // namespace radar::config
