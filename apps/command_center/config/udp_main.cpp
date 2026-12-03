#include "config_controller.h"
#include "config_panel.h"
#include "radar_config_command_service.h"
#include "radar_service.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDeadlineTimer>
#include <QEventLoop>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QSemaphore>
#include <QTableWidget>
#include <QThread>
#include <QTimer>

#include <iostream>

namespace {

using radar::config::ConfigCommandState;
using radar::config::ConfigController;
using radar::config::ConfigPanel;
using radar::config::RadarConfigCommandService;
using radar::network::RadarCommandClient;
using radar::network::RadarService;

class LocalRadar {
public:
    bool start(quint16 peerPort, quint16 localPort, bool checking) {
        auto *context = new QObject;
        context->moveToThread(&worker_);
        QObject::connect(&worker_, &QThread::finished, context, &QObject::deleteLater);
        QObject::connect(&worker_, &QThread::started, context,
                         [this, context, peerPort, localPort, checking] {
            service_ = new RadarService(context);
            QObject::connect(service_, &RadarService::serviceStopped,
                             &worker_, &QThread::quit, Qt::DirectConnection);
            if (checking) {
                service_->setRetryPolicy(300, 3);
            }
            const QHostAddress loopback(QHostAddress::LocalHost);
            started_ = service_->start(loopback, localPort, loopback, peerPort,
                                       &error_);
            assignedLocalPort_ = service_->localPort();
            ready_.release();
        });
        worker_.start();
        initialized_ = ready_.tryAcquire(1, 3000);
        return initialized_ && started_;
    }

    ~LocalRadar() {
        if (initialized_ && service_) {
            QMetaObject::invokeMethod(service_, &RadarService::stop,
                                      Qt::QueuedConnection);
        } else {
            worker_.quit();
        }
        if (!worker_.wait(3000)) {
            worker_.quit();
            if (!worker_.wait(3000)) {
                qFatal("UDP worker did not finish");
            }
        }
    }

    RadarService *service() const { return service_; }
    quint16 localPort() const {
        return assignedLocalPort_;
    }
    QString error() const {
        return initialized_ ? error_ : QStringLiteral("启动本机 UDP 超时");
    }

private:
    quint16 assignedLocalPort_ = 0;
    QSemaphore ready_;
    QThread worker_;
    RadarService *service_ = nullptr;
    bool initialized_ = false;
    bool started_ = false;
    QString error_;
};

class Fixture {
public:
    quint16 start(const QString &path, const QString &scenario) {
        process_.start(path, {"--port", "0", "--scenario", scenario});
        if (!process_.waitForStarted(3000)) {
            return 0;
        }
        QDeadlineTimer deadline(3000);
        while (!process_.canReadLine() && !deadline.hasExpired()) {
            if (!process_.waitForReadyRead(int(deadline.remainingTime()))) {
                break;
            }
        }
        const auto line = process_.readLine().trimmed();
        return line.startsWith("READY ") ? line.mid(6).toUShort() : 0;
    }

    ~Fixture() {
        if (process_.state() != QProcess::NotRunning) {
            process_.kill();
            process_.waitForFinished(2000);
        }
    }

private:
    QProcess process_;
};

struct Expected {
    ConfigCommandState state;
    QString text;
    std::optional<qint8> ack;
    int retries;
    bool receivesAckZero;
};

std::optional<Expected> expectation(const QString &scenario) {
    if (scenario == QStringLiteral("ack0") ||
        scenario == QStringLiteral("ack0-only")) {
        return Expected{ConfigCommandState::ResultUnconfirmed,
                        QStringLiteral("已收到，执行结果未确认"), 0, 0, true};
    }
    if (scenario == QStringLiteral("ack0-success")) {
        return Expected{ConfigCommandState::Succeeded,
                        QStringLiteral("执行成功"), 1, 0, true};
    }
    if (scenario == QStringLiteral("ack-fail")) {
        return Expected{ConfigCommandState::Failed,
                        QStringLiteral("执行失败"), -1, 0, false};
    }
    if (scenario == QStringLiteral("no-ack")) {
        return Expected{ConfigCommandState::Timeout,
                        QStringLiteral("未收到雷达应答"), std::nullopt, 3, false};
    }
    if (scenario == QStringLiteral("retry-success")) {
        return Expected{ConfigCommandState::Succeeded,
                        QStringLiteral("执行成功"), 1, 1, false};
    }
    return std::nullopt;
}

bool checkPanel(ConfigPanel &panel, ConfigController &controller,
                const Expected &expected) {
    auto *button = panel.findChild<QPushButton *>(QStringLiteral("standbyButton"));
    auto *status = panel.findChild<QLabel *>(QStringLiteral("statusLabel"));
    auto *table = panel.findChild<QTableWidget *>(QStringLiteral("historyTable"));
    if (!button || !status || !table) {
        return false;
    }

    QEventLoop loop;
    bool receivedAckZero = false;
    bool ackZeroCorrect = true;
    QObject::connect(&controller, &ConfigController::stateChanged, &loop,
                     [&](ConfigCommandState state, const QString &) {
        if (state == ConfigCommandState::ReceivedByRadar) {
            receivedAckZero = true;
            ackZeroCorrect = ackZeroCorrect && controller.busy()
                && !button->isEnabled()
                && status->text() == QStringLiteral("雷达已收到");
        }
        if (!controller.busy()) {
            loop.quit();
        }
    });
    button->click();
    if (!controller.busy() || button->isEnabled()
        || status->text() != QStringLiteral("发送中")) {
        return false;
    }
    QTimer::singleShot(3500, &loop, &QEventLoop::quit);
    loop.exec();

    const auto history = controller.history();
    if (history.size() != 1 || table->rowCount() != 1) {
        return false;
    }
    const auto &record = history.first();
    const auto expectedAckText = expected.ack
        ? QString::number(*expected.ack) : QStringLiteral("—");
    return receivedAckZero == expected.receivesAckZero
        && ackZeroCorrect
        && !controller.busy()
        && button->isEnabled()
        && status->text() == expected.text
        && record.requestId != 0
        && record.submittedAtMs > 0
        && record.state == expected.state
        && record.ackValue == expected.ack
        && record.retryCount == expected.retries
        && table->item(0, 1)->text() == QStringLiteral("待机")
        && table->item(0, 2)->text() == QString::number(record.requestId)
        && table->item(0, 4)->text() == expectedAckText
        && table->item(0, 5)->text() == QString::number(expected.retries);
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Radar configuration over local UDP simulation"));
    parser.addHelpOption();
    const QCommandLineOption portOption(
        QStringLiteral("port"), QStringLiteral("Local fixture destination port"),
        QStringLiteral("port"), QStringLiteral("42031"));
    const QCommandLineOption localPortOption(
        QStringLiteral("local-port"),
        QStringLiteral("Configuration endpoint local port; 0 chooses a free port"),
        QStringLiteral("local-port"), QStringLiteral("0"));
    const QCommandLineOption checkOption(
        QStringLiteral("check"), QStringLiteral("Run an offscreen panel check"),
        QStringLiteral("scenario"));
    const QCommandLineOption fixtureOption(
        QStringLiteral("fixture"), QStringLiteral("Fixture executable used for --check"),
        QStringLiteral("path"));
    const QCommandLineOption verifyPortsOption(
        QStringLiteral("verify-ports"),
        QStringLiteral("Validate that local and peer ports are distinct and nonzero"));
    parser.addOptions({portOption, localPortOption, checkOption, fixtureOption,
                       verifyPortsOption});
    parser.process(app);

    Fixture fixture;
    bool validPort = false;
    auto port = parser.value(portOption).toUShort(&validPort);
    bool validLocalPort = false;
    const auto localPort = parser.value(localPortOption).toUShort(&validLocalPort);
    const bool checking = parser.isSet(checkOption);
    const auto scenario = parser.value(checkOption);
    const auto expected = expectation(scenario);
    if (checking && expected && parser.isSet(fixtureOption)) {
        port = fixture.start(parser.value(fixtureOption), scenario);
        validPort = port != 0;
    } else if (checking || parser.isSet(fixtureOption)) {
        validPort = false;
    }
    if (!validPort || port == 0 || !validLocalPort
        || !parser.positionalArguments().isEmpty()) {
        std::cerr << "Invalid UDP configuration. Use --help.\n";
        return 2;
    }

    LocalRadar radar;
    if (!radar.start(port, localPort, checking)) {
        std::cerr << radar.error().toUtf8().constData() << '\n';
        return 1;
    }
    std::cout << "LOCAL_PORT " << radar.localPort() << " PEER_PORT " << port
              << std::endl;
    if (parser.isSet(verifyPortsOption)
        && (radar.localPort() == 0 || radar.localPort() == port)) {
        std::cerr << "Invalid local or peer port assignment.\n";
        return 1;
    }

    RadarCommandClient client(radar.service());
    RadarConfigCommandService adapter(client);
    ConfigController controller;
    controller.attach(&adapter);
    ConfigPanel panel(&controller);
    panel.showUdpSimulationMode();
    panel.setWindowTitle(QStringLiteral("雷达配置 - 本机 UDP 仿真"));
    panel.resize(900, 600);

    if (checking) {
        QTimer::singleShot(0, &app, [&] {
            const bool passed = checkPanel(panel, controller, *expected);
            std::cout << scenario.toUtf8().constData()
                      << (passed ? ": panel check passed" : ": panel check failed")
                      << std::endl;
            app.exit(passed ? 0 : 1);
        });
    } else {
        panel.show();
    }
    return app.exec();
}
