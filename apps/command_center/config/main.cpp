#include "config_controller.h"
#include "config_panel.h"
#include "demo_command_service.h"

#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

#include <iostream>

namespace {

bool runCheck(radar::config::ConfigPanel &panel) {
    auto *standby = panel.findChild<QPushButton *>(QStringLiteral("standbyButton"));
    auto *status = panel.findChild<QLabel *>(QStringLiteral("statusLabel"));
    if (!standby || !status) {
        std::cerr << "required panel controls missing\n";
        return false;
    }
    standby->click();
    QCoreApplication::processEvents();
    if (standby->isEnabled() || status->text() != QStringLiteral("发送中")) {
        std::cerr << "standby transition failed\n";
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);

    radar::config::DemoCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);

    QWidget window;
    window.setWindowTitle(QStringLiteral("雷达配置 - 模拟模式"));
    auto *layout = new QVBoxLayout(&window);

    auto *scenarioLabel = new QLabel(QStringLiteral("模拟结果场景"), &window);
    auto *scenario = new QComboBox(&window);
    scenario->setObjectName(QStringLiteral("scenarioSelector"));
    scenario->addItem(QStringLiteral("ACK 0 → 成功"),
                      static_cast<int>(radar::config::DemoCommandService::Scenario::Ack0Success));
    scenario->addItem(QStringLiteral("执行失败"),
                      static_cast<int>(radar::config::DemoCommandService::Scenario::AckFail));
    scenario->addItem(QStringLiteral("仅返回 ACK 0"),
                      static_cast<int>(radar::config::DemoCommandService::Scenario::Ack0Only));
    scenario->addItem(QStringLiteral("无应答"),
                      static_cast<int>(radar::config::DemoCommandService::Scenario::NoAck));
    scenario->addItem(QStringLiteral("传输错误"),
                      static_cast<int>(radar::config::DemoCommandService::Scenario::TransportError));
    scenario->addItem(QStringLiteral("首次重发成功"),
                      static_cast<int>(radar::config::DemoCommandService::Scenario::RetrySuccess));
    QObject::connect(scenario, &QComboBox::currentIndexChanged, &service,
                     [scenario, &service](int index) {
                         service.setScenario(static_cast<
                             radar::config::DemoCommandService::Scenario>(
                                 scenario->itemData(index).toInt()));
                     });

    auto *panel = new radar::config::ConfigPanel(&controller, &window);
    layout->addWidget(scenarioLabel);
    layout->addWidget(scenario);
    layout->addWidget(panel, 1);

    if (app.arguments().contains(QStringLiteral("--check"))) {
        return runCheck(*panel) ? 0 : 1;
    }

    window.resize(900, 600);
    window.show();
    return app.exec();
}
