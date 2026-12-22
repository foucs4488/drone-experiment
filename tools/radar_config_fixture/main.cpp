#include "radar_protocol.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QNetworkDatagram>
#include <QTimer>
#include <QUdpSocket>

#include <iostream>

namespace {

enum class Scenario { AckOnly, AckThenSuccess, Failure, Silence, RetrySuccess };

std::optional<Scenario> parseScenario(const QString &value) {
    if (value == QStringLiteral("ack0") || value == QStringLiteral("ack0-only")) {
        return Scenario::AckOnly;
    }
    if (value == QStringLiteral("ack0-success")) return Scenario::AckThenSuccess;
    if (value == QStringLiteral("ack-fail")) return Scenario::Failure;
    if (value == QStringLiteral("no-ack")) return Scenario::Silence;
    if (value == QStringLiteral("retry-success")) return Scenario::RetrySuccess;
    return std::nullopt;
}

struct CommandSource {
    QHostAddress address;
    quint16 port = 0;
    quint8 sequence = 0;

    bool follows(const CommandSource &other) const {
        return address == other.address && port == other.port &&
               (sequence == other.sequence || sequence == quint8(other.sequence + 1));
    }
};

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Local UDP standby command fixture"));
    parser.addHelpOption();
    const QCommandLineOption portOption(QStringLiteral("port"),
        QStringLiteral("Loopback UDP port (0 chooses a free port)."), QStringLiteral("port"),
        QStringLiteral("42031"));
    const QCommandLineOption scenarioOption(QStringLiteral("scenario"),
        QStringLiteral("ack0, ack0-success, ack-fail, ack0-only, no-ack, or retry-success."),
        QStringLiteral("scenario"), QStringLiteral("ack0-success"));
    parser.addOption(portOption);
    parser.addOption(scenarioOption);
    parser.process(app);

    bool validPort = false;
    const auto port = parser.value(portOption).toUShort(&validPort);
    const auto scenario = parseScenario(parser.value(scenarioOption));
    if (!validPort || !scenario || !parser.positionalArguments().isEmpty()) {
        std::cerr << "Invalid fixture arguments. Use --help.\n";
        return 2;
    }

    QUdpSocket socket;
    if (!socket.bind(QHostAddress::LocalHost, port, QAbstractSocket::DontShareAddress)) {
        std::cerr << socket.errorString().toUtf8().constData() << '\n';
        return 1;
    }

    std::optional<CommandSource> waitingForRetry;
    const auto respond = [&socket](const CommandSource &source, qint8 result) {
        const auto bytes = radar::protocol::makeAck(0x1003, source.sequence, result);
        if (socket.writeDatagram(bytes, source.address, source.port) != bytes.size()) {
            std::cerr << socket.errorString().toUtf8().constData() << '\n';
        }
    };
    QObject::connect(&socket, &QUdpSocket::readyRead, &app, [&] {
        while (socket.hasPendingDatagrams()) {
            const auto datagram = socket.receiveDatagram();
            const auto frame = radar::protocol::decodeFrame(datagram.data());
            if (!frame || frame->header.messageId != 0x1003 ||
                !radar::protocol::isSupportedCommand(*frame)) {
                continue;
            }
            const CommandSource source{datagram.senderAddress(), quint16(datagram.senderPort()),
                                       frame->header.sequence};
            switch (*scenario) {
            case Scenario::AckOnly:
                respond(source, 0);
                break;
            case Scenario::AckThenSuccess:
                respond(source, 0);
                QTimer::singleShot(100, &socket, [respond, source] { respond(source, 1); });
                break;
            case Scenario::Failure:
                respond(source, -1);
                break;
            case Scenario::Silence:
                break;
            case Scenario::RetrySuccess:
                if (waitingForRetry && source.follows(*waitingForRetry)) {
                    respond(source, 1);
                    waitingForRetry.reset();
                } else {
                    waitingForRetry = source;
                }
                break;
            }
        }
    });
    std::cout << "READY " << socket.localPort() << std::endl;
    return app.exec();
}
