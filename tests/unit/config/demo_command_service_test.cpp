#include "config_controller.h"
#include "demo_command_service.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>

#include <iostream>
#include <optional>

namespace {

bool expect(bool condition, const char *message) {
    if (!condition) {
        std::cerr << message << '\n';
    }
    return condition;
}

struct Expected {
    radar::config::DemoCommandService::Scenario scenario;
    radar::config::ConfigCommandState state;
    std::optional<qint8> ack;
    int retryCount;
    bool receivesAckZero;
};

bool runScenario(const Expected &expected) {
    radar::config::DemoCommandService service;
    service.setScenario(expected.scenario);
    radar::config::ConfigController controller;
    controller.attach(&service);

    bool receivedAckZero = false;
    QEventLoop loop;
    QObject::connect(&controller, &radar::config::ConfigController::stateChanged,
                     &loop, [&](radar::config::ConfigCommandState state, const QString &) {
        if (state == radar::config::ConfigCommandState::ReceivedByRadar) {
            receivedAckZero = true;
        }
        if (!controller.busy()) {
            loop.quit();
        }
    });

    controller.requestStandby();
    if (!expect(controller.busy(), "demo command was not accepted")) {
        return false;
    }
    QTimer::singleShot(2000, &loop, &QEventLoop::quit);
    loop.exec();

    const auto history = controller.history();
    return expect(!controller.busy(), "demo command did not reach a terminal state")
        && expect(controller.currentState() == expected.state, "demo final state mismatch")
        && expect(history.size() == 1, "demo history size mismatch")
        && expect(history.at(0).ackValue == expected.ack, "demo ACK mismatch")
        && expect(history.at(0).retryCount == expected.retryCount,
                  "demo retry count mismatch")
        && expect(receivedAckZero == expected.receivesAckZero,
                  "demo ACK 0 observation mismatch");
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const Expected cases[] = {
        {radar::config::DemoCommandService::Scenario::Ack0Success,
         radar::config::ConfigCommandState::Succeeded, 1, 0, true},
        {radar::config::DemoCommandService::Scenario::AckFail,
         radar::config::ConfigCommandState::Failed, -1, 0, false},
        {radar::config::DemoCommandService::Scenario::Ack0Only,
         radar::config::ConfigCommandState::ResultUnconfirmed, 0, 3, true},
        {radar::config::DemoCommandService::Scenario::NoAck,
         radar::config::ConfigCommandState::Timeout, std::nullopt, 3, false},
        {radar::config::DemoCommandService::Scenario::TransportError,
         radar::config::ConfigCommandState::TransportError, std::nullopt, 0, false},
        {radar::config::DemoCommandService::Scenario::RetrySuccess,
         radar::config::ConfigCommandState::Succeeded, 1, 1, false}
    };

    for (const auto &testCase : cases) {
        if (!runScenario(testCase)) {
            return 1;
        }
    }
    return 0;
}
