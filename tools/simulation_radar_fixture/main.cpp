// 仿真雷达命令端（E02/E03 联调用）
//
// 直接绑定本机 UDP 端口，接收 0x1003 待机命令，按配置返回 ACK。
// ACK 发送回命令的来源地址/端口，不依赖预先配置的对端端口。
//
// 用法示例：
//   simulation_radar_fixture --port 16280 --peer-port 16281 \
//       --ack-mode zero-then-success --ack-delay-ms 300 --initial-state search
//
// 端口分工：由 B/E 约定；--port 0 时自动分配并打印实际端口。
// --peer-port 仅为兼容旧启动脚本保留，当前不参与 ACK 发送。

#include "protocol/radar_protocol.h"
#include "services/simulation_command_responder.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QHostAddress>
#include <QNetworkDatagram>
#include <QTimer>
#include <QUdpSocket>

#define NOMINMAX
#include <windows.h>

namespace {

// 直接写 stderr 句柄，避免 Debug CRT 下 stdio 缓冲区为空导致的断言。
void logLine(const QString& text) {
    const QByteArray bytes = text.toUtf8() + '\n';
    HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
    if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(handle, bytes.constData(), static_cast<DWORD>(bytes.size()), &written,
                  nullptr);
    }
}

drone::services::AckMode parseMode(const QString& value, bool* ok) {
    *ok = true;
    if (value == QStringLiteral("zero-only")) {
        return drone::services::AckMode::AckZeroOnly;
    }
    if (value == QStringLiteral("success")) {
        return drone::services::AckMode::AckSuccess;
    }
    if (value == QStringLiteral("failure")) {
        return drone::services::AckMode::AckFailure;
    }
    if (value == QStringLiteral("zero-then-success")) {
        return drone::services::AckMode::ZeroThenSuccess;
    }
    if (value == QStringLiteral("zero-then-failure")) {
        return drone::services::AckMode::ZeroThenFailure;
    }
    if (value == QStringLiteral("retry-success")) {
        return drone::services::AckMode::RetrySuccess;
    }
    if (value == QStringLiteral("no-ack")) {
        return drone::services::AckMode::NoAck;
    }
    *ok = false;
    return drone::services::AckMode::AckSuccess;
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("simulation_radar_fixture"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "Local UDP simulation radar command endpoint for E02/E03 integration."));
    parser.addHelpOption();

    const QCommandLineOption portOption(
        QStringLiteral("port"),
        QStringLiteral("Local UDP port (0 = auto)."),
        QStringLiteral("port"), QStringLiteral("0"));
    const QCommandLineOption peerOption(
        QStringLiteral("peer-port"),
        QStringLiteral("Compatibility only; ACKs go to the command sender."),
        QStringLiteral("port"), QStringLiteral("0"));
    const QCommandLineOption modeOption(
        QStringLiteral("ack-mode"),
        QStringLiteral("zero-only | success | failure | zero-then-success | "
                       "zero-then-failure | retry-success | no-ack"),
        QStringLiteral("mode"), QStringLiteral("success"));
    const QCommandLineOption delayOption(
        QStringLiteral("ack-delay-ms"),
        QStringLiteral("Delay before the final ACK (demo only, default 0)."),
        QStringLiteral("ms"), QStringLiteral("0"));
    const QCommandLineOption stateOption(
        QStringLiteral("initial-state"),
        QStringLiteral("initializing | standby | search | tracking (default standby)."),
        QStringLiteral("state"), QStringLiteral("standby"));

    parser.addOption(portOption);
    parser.addOption(peerOption);
    parser.addOption(modeOption);
    parser.addOption(delayOption);
    parser.addOption(stateOption);
    parser.process(app);

    bool modeOk = false;
    const drone::services::AckMode mode = parseMode(parser.value(modeOption), &modeOk);
    if (!modeOk) {
        logLine(QStringLiteral("invalid --ack-mode"));
        return 1;
    }

    const int port = parser.value(portOption).toInt();
    const int peerPort = parser.value(peerOption).toInt();
    const int delayMs = parser.value(delayOption).toInt();

    drone::RadarStateMachine machine;
    const QString initialState = parser.value(stateOption);
    if (initialState == QStringLiteral("standby")) {
        machine.completeInitialization();
    } else if (initialState == QStringLiteral("search")) {
        machine.completeInitialization();
        machine.execute(drone::RadarCommand{drone::RadarCommandType::Search, 0});
    } else if (initialState == QStringLiteral("tracking")) {
        machine.completeInitialization();
        machine.execute(drone::RadarCommand{drone::RadarCommandType::Search, 0});
        machine.execute(drone::RadarCommand{drone::RadarCommandType::Track, 1});
    } else if (initialState != QStringLiteral("initializing")) {
        logLine(QStringLiteral("invalid --initial-state"));
        return 1;
    }
    drone::services::ResponderConfig config;
    config.mode = mode;
    config.finalAckDelayMs = delayMs;
    drone::services::SimulationCommandResponder responder(machine, config);
    QUdpSocket socket;
    if (!socket.bind(QHostAddress::LocalHost, static_cast<quint16>(port),
                     QAbstractSocket::DontShareAddress)) {
        logLine(QStringLiteral("bind failed: %1").arg(socket.errorString()));
        return 1;
    }
    QObject::connect(&socket, &QUdpSocket::readyRead, &app, [&] {
        while (socket.hasPendingDatagrams()) {
            const QNetworkDatagram datagram = socket.receiveDatagram();
            const auto frame = radar::protocol::decodeFrame(datagram.data());
            if (!frame || frame->header.messageId != 0x1003) {
                continue;
            }

            const int stateBefore = static_cast<int>(machine.state());
            const quint8 sequence = frame->header.sequence;
            const drone::services::CommandFeedback feedback = responder.handle(*frame);
            const QHostAddress targetAddress = datagram.senderAddress();
            const quint16 targetPort = static_cast<quint16>(datagram.senderPort());

            logLine(QStringLiteral("command 0x1003 seq:%1 state-before:0x%2 executed:%3 acks:%4")
                        .arg(sequence)
                        .arg(stateBefore, 0, 16)
                        .arg(feedback.executed ? QStringLiteral("yes") : QStringLiteral("no"))
                        .arg(feedback.acks.size()));

            for (std::size_t i = 0; i < feedback.acks.size(); ++i) {
                const qint8 code = feedback.acks[i];
                const auto send = [&socket, targetAddress, targetPort, sequence, code,
                                   &machine] {
                    const QByteArray bytes =
                        radar::protocol::makeAck(0x1003, sequence, code);
                    socket.writeDatagram(bytes, targetAddress, targetPort);
                    logLine(QStringLiteral("ack seq:%1 result:%2 state-after:0x%3")
                                .arg(sequence)
                                .arg(code)
                                .arg(static_cast<int>(machine.state()), 0, 16));
                };
                if (i > 0 && delayMs > 0) {
                    QTimer::singleShot(delayMs, &socket, send);
                } else {
                    send();
                }
            }
        }
    });

    logLine(QStringLiteral("listening 127.0.0.1:%1 peer:%2 mode:%3 delay-ms:%4 state:0x%5")
                .arg(socket.localPort())
                .arg(peerPort)
                .arg(parser.value(modeOption))
                .arg(delayMs)
                .arg(static_cast<int>(machine.state()), 0, 16));
    return app.exec();
}
