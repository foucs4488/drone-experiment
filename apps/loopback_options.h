#pragma once

#include <QCommandLineParser>

namespace radar::app {

struct LoopbackOptions {
    const QCommandLineOption radarPort{QStringLiteral("radar-port"),
        QStringLiteral("Simulator port on 127.0.0.1"), QStringLiteral("port"), QStringLiteral("42031")};
    const QCommandLineOption centerPort{QStringLiteral("center-port"),
        QStringLiteral("Command center port on 127.0.0.1"), QStringLiteral("port"), QStringLiteral("42032")};

    void addTo(QCommandLineParser &parser) const {
        parser.addOptions({radarPort, centerPort});
    }

    bool read(const QCommandLineParser &parser, quint16 &radar, quint16 &center) const {
        bool radarOk = false, centerOk = false;
        radar = parser.value(radarPort).toUShort(&radarOk);
        center = parser.value(centerPort).toUShort(&centerOk);
        return radarOk && centerOk && radar && center && radar != center &&
               parser.positionalArguments().isEmpty();
    }
};

} // namespace radar::app
