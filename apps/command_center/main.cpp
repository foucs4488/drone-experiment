#include "../loopback_options.h"
#include "command_center_window.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QPixmap>
#include <QSettings>
#include <QTimer>
#include <iostream>

int main(int argc, char **argv) {
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("CommandCenter"));
    QCoreApplication::setOrganizationName(QStringLiteral("OUC Radar Lab"));
    QCoreApplication::setApplicationVersion(QStringLiteral(RADAR_VERSION));
    app.setStyle(QStringLiteral("Fusion"));
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Local classroom radar monitor"));
    parser.addHelpOption();
    parser.addVersionOption();
    const radar::app::LoopbackOptions ports;
    ports.addTo(parser);
    const QCommandLineOption quitOpt("exit-after-ms", "Close the window after this many milliseconds (0 disables)",
                                    "ms", "0");
    const QCommandLineOption screenshotOpt("screenshot", "Save the current window before a timed exit",
                                           "png-file");
    const QCommandLineOption multiOpt("allow-multiple", "Run independently with two explicit non-default ports");
    const QCommandLineOption startupOpt("startup-timeout-ms", "Managed simulator startup limit", "ms", "5000");
    const QCommandLineOption heartbeatOpt("heartbeat-timeout-ms", "Status frame silence limit", "ms", "1500");
    parser.addOptions({quitOpt, screenshotOpt, multiOpt, startupOpt, heartbeatOpt});
    parser.process(app);
    quint16 radarPort = 0, centerPort = 0;
    bool validTimeout = false;
    const int quitMs = parser.value(quitOpt).toInt(&validTimeout);
    bool startupOk = false, heartbeatOk = false;
    const int startupMs = parser.value(startupOpt).toInt(&startupOk);
    const int heartbeatMs = parser.value(heartbeatOpt).toInt(&heartbeatOk);
    const bool multiple = parser.isSet(multiOpt);
    if (!ports.read(parser, radarPort, centerPort) || !validTimeout || quitMs < 0 ||
        !startupOk || startupMs < 100 || startupMs > 60000 ||
        !heartbeatOk || heartbeatMs < 100 || heartbeatMs > 60000 ||
        (multiple && (!parser.isSet(ports.radarPort) || !parser.isSet(ports.centerPort) ||
                      radarPort == 42031 || radarPort == 42032 ||
                      centerPort == 42031 || centerPort == 42032)) ||
        (parser.isSet(screenshotOpt) && quitMs == 0)) {
        std::cerr << "Invalid local endpoint options. Use --help.\n";
        return 2;
    }
    QSettings settings(QSettings::IniFormat, QSettings::UserScope,
                       app.organizationName(), app.applicationName());
    const auto instanceName = QStringLiteral("ouc-radar-") + QString::fromLatin1(
        QCryptographicHash::hash(settings.fileName().toUtf8(), QCryptographicHash::Sha256).toHex().left(24));
    QLockFile lock(QDir::temp().filePath(instanceName + QStringLiteral(".lock")));
    lock.setStaleLockTime(0); // QLockFile still checks whether the recorded process is alive.
    QLocalServer activations;
    if (!multiple && !lock.tryLock()) {
        if (lock.error() == QLockFile::LockFailedError) {
            // The primary may have acquired its lock before the activation server starts listening.
            for (int i = 0; i < 8; ++i) {
                QLocalSocket socket;
                socket.connectToServer(instanceName);
                if (socket.waitForConnected(100) && socket.waitForReadyRead(400) &&
                    socket.readAll() == QByteArrayLiteral("ACTIVATED\n")) {
                    std::cout << "INSTANCE_ACTIVATED" << std::endl;
                    return 0;
                }
                QTimer delay;
                delay.setSingleShot(true);
                QEventLoop waiting;
                QObject::connect(&delay, &QTimer::timeout, &waiting, &QEventLoop::quit);
                delay.start(50);
                waiting.exec();
            }
            std::cerr << "An instance owns the lock but did not acknowledge activation.\n";
            return 1;
        }
        std::cerr << "Could not acquire the workbench instance lock.\n";
        return 1;
    }
    if (!multiple) {
        QLocalServer::removeServer(instanceName);
        activations.setSocketOptions(QLocalServer::UserAccessOption);
        if (!activations.listen(instanceName)) {
            std::cerr << "Could not listen for activation: " << qPrintable(activations.errorString()) << '\n';
            return 1;
        }
    }
    radar::app::CommandCenterWindow window(centerPort, radarPort, multiple ? nullptr : &settings,
                                          startupMs, heartbeatMs);
    QObject::connect(&window, &radar::app::CommandCenterWindow::receiverReady, &app, [](quint16 port) {
        std::cout << "RECEIVER_READY " << port << std::endl;
    });
    QObject::connect(&activations, &QLocalServer::newConnection, &window, [&] {
        while (auto *socket = activations.nextPendingConnection()) {
            if (window.isMinimized()) window.showNormal();
            else window.show();
            window.raise();
            window.activateWindow();
            socket->write("ACTIVATED\n");
            socket->flush();
            socket->disconnectFromServer();
            socket->deleteLater();
        }
    });
    if (multiple || window.restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray())) {
        window.show();
    } else {
        window.showMaximized();
    }
    if (!multiple) {
        QObject::connect(&app, &QApplication::aboutToQuit, &window, [&] {
            settings.setValue(QStringLiteral("window/geometry"), window.saveGeometry());
        });
    }
    if (quitMs) {
        const QString screenshot = parser.value(screenshotOpt);
        QTimer::singleShot(quitMs, Qt::PreciseTimer, &window, [&app, &window, screenshot] {
            std::cout << "STATUS_RECEIVED " << window.hasReceivedStatus() << std::endl;
            std::cout << "STATUS_SPAN_MS " << window.receivedStatusSpanMs() << std::endl;
            if (!screenshot.isEmpty() && !window.grab().save(screenshot, "PNG")) {
                std::cerr << "Could not save window screenshot.\n";
                app.exit(1);
            }
            window.close();
        });
    }
    return app.exec();
}
