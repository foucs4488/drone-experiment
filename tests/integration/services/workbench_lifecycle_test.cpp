#include "command_center_window.h"
#include "simulation_panel.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QThread>
#include <QTimer>
#include <QUdpSocket>
#include <functional>
#include <iostream>

namespace {

bool spinUntil(const std::function<bool()> &ready, int timeoutMs = 5000) {
    QElapsedTimer timer;
    timer.start();
    do {
        QCoreApplication::processEvents();
        if (ready()) return true;
        QThread::msleep(5);
    } while (timer.elapsed() < timeoutMs);
    return false;
}

bool available(quint16 port) {
    QUdpSocket socket;
    return socket.bind(QHostAddress::LocalHost, port, QUdpSocket::DontShareAddress);
}

bool receiverStarted(QProcess &process, quint16 port) {
    // Never probe by binding while the child is still starting. A successful
    // probe can otherwise cause the child's exclusive bind to fail.
    QByteArray output;
    const auto ready = "RECEIVER_READY " + QByteArray::number(port);
    const bool finished = spinUntil([&] {
        output += process.readAllStandardOutput();
        return output.contains(ready) || process.state() == QProcess::NotRunning;
    }, 10000);
    if (!finished || !output.contains(ready)) {
        std::cerr << "Missing " << ready.constData() << ", process state " << int(process.state())
                  << ", stdout: " << output.constData()
                  << ", stderr: " << process.readAllStandardError().constData() << '\n';
        return false;
    }
    return !available(port);
}

struct Child {
    QProcess process;
    ~Child() {
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(2000);
        }
    }
};

} // namespace

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Line " << __LINE__ << ": " #expr "\n"; return 1; } } while (false)

int main(int argc, char **argv) {
    // Minimal process double: seed 43 exits early, seed 42 stays alive without a READY frame.
    if (argc > 2 && QByteArray(argv[1]) == "--radar-port") {
        QCoreApplication child(argc, argv);
        const auto args = child.arguments();
        if (args.value(args.indexOf("--seed") + 1) == "43") return 7;
        QTimer::singleShot(10000, &child, &QCoreApplication::quit);
        return child.exec();
    }

    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    CHECK(app.arguments().size() == 2);
    const auto executable = app.arguments().at(1);
    QUdpSocket reservedA, reservedB, reservedC, reservedD;
    const bool defaults = qEnvironmentVariableIsSet("RADAR_TEST_DEFAULT_PORTS");
    for (auto *socket : {&reservedA, &reservedB, &reservedC, &reservedD}) {
        const quint16 port = defaults && socket == &reservedA ? 42031 : defaults && socket == &reservedB ? 42032 : 0;
        CHECK(socket->bind(QHostAddress::LocalHost, port, QUdpSocket::DontShareAddress));
    }
    const auto radar = reservedA.localPort();
    const auto center = reservedB.localPort();
    std::cout << "Testing receiver " << center << ", simulator " << radar << '\n';
    const auto otherRadar = reservedC.localPort();
    const auto otherCenter = reservedD.localPort();
    reservedA.close();

    {
        radar::app::CommandCenterWindow blocked(center, radar);
        auto *start = blocked.findChild<QPushButton *>("startSimulator");
        auto *status = blocked.findChild<QLabel *>("simulatorProcessStatus");
        CHECK(start && status && !start->isEnabled());
        CHECK(spinUntil([&] { return status->text().contains(QStringLiteral("127.0.0.1:%1").arg(center)); }));
        CHECK(status->text().contains(QStringLiteral("占用")));
        start->click();
        CHECK(!start->isEnabled() && available(radar));
    }
    reservedB.close();
    {
        radar::app::CommandCenterWindow window(center, radar);
        auto *start = window.findChild<QPushButton *>("startSimulator");
        auto *stop = window.findChild<QPushButton *>("stopSimulator");
        auto *status = window.findChild<QLabel *>("simulatorProcessStatus");
        CHECK(start && stop && status && !start->isEnabled());
        CHECK(spinUntil([&] { return start->isEnabled(); }));
        CHECK(!available(center));
        CHECK(reservedA.bind(QHostAddress::LocalHost, radar, QUdpSocket::DontShareAddress));
        start->click();
        CHECK(spinUntil([&] {
            return start->isEnabled() && status->text().contains(QStringLiteral("127.0.0.1:%1").arg(radar));
        }));
        reservedA.close();
        for (int i = 0; i < 21; ++i) {
            start->click();
            CHECK(spinUntil([&] { return status->text().contains(QStringLiteral("运行中 · PID")); }));
            CHECK(stop->isEnabled() && !available(radar));
            if (i == 20) {
                window.close();
                break;
            }
            stop->click();
            CHECK(spinUntil([&] { return start->isEnabled(); }));
            CHECK(available(radar));
        }
    }
    CHECK(available(radar) && available(center));
    std::cout << "Exclusive bind, 20 managed restarts and window-close port release passed\n";

    {
        radar::app::SimulationPanel panel(center, radar, nullptr, nullptr, 2500, 300,
                                         QCoreApplication::applicationFilePath());
        panel.receiverReady();
        auto *start = panel.findChild<QPushButton *>("startSimulator");
        auto *status = panel.findChild<QLabel *>("simulatorProcessStatus");
        start->click();
        CHECK(spinUntil([&] { return start->isEnabled() && status->text().contains(QStringLiteral("启动超时")); }));
        panel.findChild<QLineEdit *>("scenarioSeed")->setText("43");
        start->click();
        const bool exitedEarly = spinUntil([&] {
            return start->isEnabled() && status->text().contains(QStringLiteral("退出码 7"));
        }, 7500);
        if (!exitedEarly) std::cerr << qPrintable(status->text()) << '\n';
        CHECK(exitedEarly);
    }

    Child primary, duplicate, separate, invalid;
    const auto ports = QStringList{"--radar-port", QString::number(radar), "--center-port", QString::number(center)};
    primary.process.start(executable, ports + QStringList{"--exit-after-ms", "12000"});
    CHECK(primary.process.waitForStarted(5000));
    CHECK(receiverStarted(primary.process, center));
    duplicate.process.start(executable, ports + QStringList{"--exit-after-ms", "1000"});
    CHECK(duplicate.process.waitForFinished(7500));
    CHECK(duplicate.process.exitCode() == 0 && duplicate.process.readAllStandardOutput().contains("INSTANCE_ACTIVATED"));
    CHECK(primary.process.state() == QProcess::Running && available(radar));
    invalid.process.start(executable, {"--allow-multiple", "--exit-after-ms", "1000"});
    CHECK(invalid.process.waitForFinished(4000) && invalid.process.exitCode() == 2);
    reservedC.close();
    reservedD.close();
    separate.process.start(executable, {"--allow-multiple", "--radar-port", QString::number(otherRadar),
        "--center-port", QString::number(otherCenter), "--exit-after-ms", "1600"});
    CHECK(separate.process.waitForStarted(5000));
    CHECK(receiverStarted(separate.process, otherCenter));
    CHECK(separate.process.waitForFinished(4500) && separate.process.exitCode() == 0);
    CHECK(spinUntil([&] { return available(otherCenter); }, 800));
    CHECK(available(otherRadar));
    CHECK(primary.process.state() == QProcess::Running && !available(center));
    CHECK(primary.process.waitForFinished(13000) && primary.process.exitCode() == 0);
    CHECK(available(center) && available(radar));
    std::cout << "READY timeout, early exit, duplicate activation and independent ports passed\n";
    return 0;
}
