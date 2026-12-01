#include "config_panel.h"
#include "config_controller.h"
#include "fake_config_command_service.h"

#include <QApplication>
#include <QLabel>
#include <QPushButton>

#include <iostream>
#include <memory>

namespace {

bool expect(bool condition, const char *message) {
    if (!condition) {
        std::cerr << message << '\n';
    }
    return condition;
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);
    radar::config::ConfigPanel panel(&controller);

    auto *standby = panel.findChild<QPushButton *>(QStringLiteral("standbyButton"));
    auto *search = panel.findChild<QPushButton *>(QStringLiteral("searchButton"));
    auto *ip = panel.findChild<QPushButton *>(QStringLiteral("ipButton"));
    auto *status = panel.findChild<QLabel *>(QStringLiteral("statusLabel"));
    auto *banner = panel.findChild<QLabel *>(QStringLiteral("simulationBanner"));

    if (!expect(standby && search && ip && status && banner,
                "required controls are missing")
        || !expect(standby->isEnabled(), "standby should start enabled")
        || !expect(!search->isEnabled(), "search must be disabled")
        || !expect(!ip->isEnabled(), "IP configuration must be disabled")
        || !expect(status->text() == QStringLiteral("未发送"),
                   "initial status should be 未发送")
        || !expect(banner->text().contains(QStringLiteral("未连接真实通信服务")),
                   "initial banner should identify mock mode")) {
        return 1;
    }

    panel.showUdpSimulationMode();
    if (!expect(banner->text() == QStringLiteral("本机 UDP 仿真"),
                "UDP simulation banner mismatch")) {
        return 1;
    }

    standby->click();

    if (!expect(service.standbyCalls() == 1, "button did not submit standby")
        || !expect(!standby->isEnabled(), "standby remained enabled while busy")
        || !expect(status->text() == QStringLiteral("发送中"),
                   "status did not change to 发送中")) {
        return 1;
    }

    controller.requestStandby();
    QCoreApplication::processEvents();

    const bool duplicatePassed =
        expect(controller.busy(), "duplicate cleared controller busy state")
        && expect(!standby->isEnabled(), "Busy rejection re-enabled standby")
        && expect(status->text() == QStringLiteral("已有命令正在处理"),
                  "Busy rejection text mismatch");
    if (!duplicatePassed) {
        return 1;
    }

    radar::config::FakeConfigCommandService ownedService;
    radar::config::ConfigController ownedController;
    ownedController.attach(&ownedService);
    auto ownedPanel = std::make_unique<radar::config::ConfigPanel>(&ownedController);
    auto *ownedStandby = ownedPanel->findChild<QPushButton *>(
        QStringLiteral("standbyButton"));
    if (!expect(ownedStandby != nullptr, "owned panel standby button missing")) {
        return 1;
    }
    ownedStandby->click();
    ownedPanel.reset();

    return expect(!ownedController.busy(), "panel destruction left command pending")
        && expect(ownedController.currentState()
                  == radar::config::ConfigCommandState::Cancelled,
                  "panel destruction did not cancel command")
        ? 0 : 1;
}
