#include <QApplication>
#include <QLabel>
#include <QSysInfo>
#include <QtGlobal>
#include <QUdpSocket>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QUdpSocket udpSocket;
    auto *label = new QLabel(
        QStringLiteral("Qt environment is ready\\nQt version: %1\\nArchitecture: %2")
            .arg(QString::fromLatin1(QT_VERSION_STR), QSysInfo::currentCpuArchitecture()));
    label->setAlignment(Qt::AlignCenter);
    label->setMinimumSize(440, 160);
    label->setWindowTitle(QStringLiteral("Drone Experiment - Qt Environment Check"));
    label->show();
    return app.exec();
}
