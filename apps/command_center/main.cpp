#include "../loopback_options.h"
#include "command_center_window.h"

#include <QApplication>
#include <QTimer>
#include <iostream>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("CommandCenter"));
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Local classroom radar monitor"));
    parser.addHelpOption();
    const radar::app::LoopbackOptions ports;
    ports.addTo(parser);
    const QCommandLineOption quitOpt("exit-after-ms", "Close the window after this many milliseconds (0 disables)",
                                    "ms", "0");
    parser.addOption(quitOpt);
    parser.process(app);
    quint16 radarPort = 0, centerPort = 0;
    bool validTimeout = false;
    const int quitMs = parser.value(quitOpt).toInt(&validTimeout);
    if (!ports.read(parser, radarPort, centerPort) || !validTimeout || quitMs < 0) {
        std::cerr << "Invalid local endpoint options. Use --help.\n";
        return 2;
    }
    radar::app::CommandCenterWindow window(centerPort, radarPort);
    window.show();
    if (quitMs) {
        QTimer::singleShot(quitMs, Qt::PreciseTimer, &window, [&window] {
            std::cout << "STATUS_RECEIVED " << window.hasReceivedStatus() << std::endl;
            window.close();
        });
    }
    return app.exec();
}
