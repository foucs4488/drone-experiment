#include "config_controller.h"
#include "config_panel.h"
#include "demo_command_service.h"

#include <QApplication>
#include <QEventLoop>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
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
    QString finalText;
    QString ackText;
    QString retryText;
    bool receivesAckZero;
};

bool runScenario(const Expected &expected) {
    radar::config::DemoCommandService service;
    service.setScenario(expected.scenario);
    radar::config::ConfigController controller;
    controller.attach(&service);
    radar::config::ConfigPanel panel(&controller);

    auto *standby = panel.findChild<QPushButton *>(QStringLiteral("standbyButton"));
    auto *status = panel.findChild<QLabel *>(QStringLiteral("statusLabel"));
    auto *table = panel.findChild<QTableWidget *>(QStringLiteral("historyTable"));
    if (!expect(standby && status && table, "required controls are missing")) {
        return false;
    }

    bool receivedAckZero = false;
    bool ackZeroUiCorrect = true;
    QEventLoop loop;
    QObject::connect(&controller, &radar::config::ConfigController::stateChanged,
                     &loop, [&](radar::config::ConfigCommandState state, const QString &) {
        if (state == radar::config::ConfigCommandState::ReceivedByRadar) {
            receivedAckZero = true;
            ackZeroUiCorrect = ackZeroUiCorrect
                && status->text() == QStringLiteral("雷达已收到")
                && !standby->isEnabled();
        }
        if (!controller.busy()) {
            loop.quit();
        }
    });

    standby->click();
    if (!expect(!standby->isEnabled(), "standby stayed enabled while busy")) {
        return false;
    }
    QTimer::singleShot(2000, &loop, &QEventLoop::quit);
    loop.exec();
    QCoreApplication::processEvents();

    if (!expect(!controller.busy(), "scenario did not finish")
        || !expect(standby->isEnabled(), "standby was not restored")
        || !expect(status->text() == expected.finalText, "final status text mismatch")
        || !expect(receivedAckZero == expected.receivesAckZero,
                   "ACK 0 observation mismatch")
        || !expect(ackZeroUiCorrect, "ACK 0 UI text or button state mismatch")
        || !expect(table->rowCount() == 1, "history row count mismatch")
        || !expect(table->columnCount() == 7, "history should have 7 columns")
        || !expect(table->horizontalHeaderItem(1)->text() == QStringLiteral("命令"),
                   "history command column missing")
        || !expect(table->item(0, 1)->text() == QStringLiteral("待机"),
                   "history command value mismatch")
        || !expect(table->item(0, 4)->text() == expected.ackText,
                   "history ACK mismatch")
        || !expect(table->item(0, 5)->text() == expected.retryText,
                   "history retry count mismatch")) {
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    const Expected cases[] = {
        {radar::config::DemoCommandService::Scenario::Ack0Success,
         QStringLiteral("执行成功"), QStringLiteral("1"), QStringLiteral("0"), true},
        {radar::config::DemoCommandService::Scenario::AckFail,
         QStringLiteral("执行失败"), QStringLiteral("-1"), QStringLiteral("0"), false},
        {radar::config::DemoCommandService::Scenario::Ack0Only,
         QStringLiteral("已收到，执行结果未确认"), QStringLiteral("0"),
         QStringLiteral("3"), true},
        {radar::config::DemoCommandService::Scenario::NoAck,
         QStringLiteral("未收到雷达应答"), QStringLiteral("—"),
         QStringLiteral("3"), false},
        {radar::config::DemoCommandService::Scenario::TransportError,
         QStringLiteral("发送错误"), QStringLiteral("—"),
         QStringLiteral("0"), false},
        {radar::config::DemoCommandService::Scenario::RetrySuccess,
         QStringLiteral("执行成功"), QStringLiteral("1"), QStringLiteral("1"), false}
    };

    for (const auto &testCase : cases) {
        if (!runScenario(testCase)) {
            return 1;
        }
    }
    return 0;
}
