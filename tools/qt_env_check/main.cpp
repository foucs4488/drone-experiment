#include <QApplication>
#include <QLabel>
#include <QSysInfo>
#include <QTimer>
#include <QtGlobal>
#include <QUdpSocket>
#include <QWindow>
#include <cstdio>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QUdpSocket udpSocket;
    const QString version = QString::fromLatin1(qVersion());
    const QString architecture = QSysInfo::currentCpuArchitecture();
    QLabel label(QStringLiteral("Qt environment is ready\nQt version: %1\nArchitecture: %2")
                     .arg(version, architecture));
    label.setAlignment(Qt::AlignCenter);
    label.setMinimumSize(440, 160);
    label.setWindowTitle(QStringLiteral("Drone Experiment - Qt Environment Check"));
    label.show();
    if (app.arguments().contains(QStringLiteral("--check"))) {
        QTimer::singleShot(400, &app, [&] {
            const bool exposed = label.windowHandle() && label.windowHandle()->isExposed();
            const bool ok = exposed && version == QStringLiteral("6.12.0") &&
                            architecture == QStringLiteral("x86_64") &&
                            app.platformName() == QStringLiteral("windows");
            std::printf("Qt %s | %s | platform=%s | exposed=%s | %s\n",
                        qPrintable(version), qPrintable(architecture), qPrintable(app.platformName()),
                        exposed ? "yes" : "no", ok ? "PASS" : "FAIL");
            app.exit(ok ? 0 : 1);
        });
    }
    return app.exec();
}
