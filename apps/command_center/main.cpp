#include "../loopback_options.h"
#include "command_center_window.h"

#include <QApplication>
#include <QPixmap>
#include <QSettings>
#include <QTimer>
#include <iostream>

int main(int argc, char **argv) {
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
    parser.addOptions({quitOpt, screenshotOpt});
    parser.process(app);
    quint16 radarPort = 0, centerPort = 0;
    bool validTimeout = false;
    const int quitMs = parser.value(quitOpt).toInt(&validTimeout);
    if (!ports.read(parser, radarPort, centerPort) || !validTimeout || quitMs < 0 ||
        (parser.isSet(screenshotOpt) && quitMs == 0)) {
        std::cerr << "Invalid local endpoint options. Use --help.\n";
        return 2;
    }
    QSettings settings(QSettings::IniFormat, QSettings::UserScope,
                       app.organizationName(), app.applicationName());
    radar::app::CommandCenterWindow window(centerPort, radarPort, &settings);
    if (window.restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray())) {
        window.show();
    } else {
        window.showMaximized();
    }
    QObject::connect(&app, &QApplication::aboutToQuit, &window, [&] {
        settings.setValue(QStringLiteral("window/geometry"), window.saveGeometry());
    });
    if (quitMs) {
        const QString screenshot = parser.value(screenshotOpt);
        QTimer::singleShot(quitMs, Qt::PreciseTimer, &window, [&app, &window, screenshot] {
            std::cout << "STATUS_RECEIVED " << window.hasReceivedStatus() << std::endl;
            if (!screenshot.isEmpty() && !window.grab().save(screenshot, "PNG")) {
                std::cerr << "Could not save window screenshot.\n";
                app.exit(1);
            }
            window.close();
        });
    }
    return app.exec();
}
