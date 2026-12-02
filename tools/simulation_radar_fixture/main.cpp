// 仿真雷达命令端（E02 联调用）
//
// 启动一个本机 UDP 端点，接收 0x1003 待机命令，按配置返回 ACK。
// 不发送航迹/状态；本工具只用于验证配置窗口与 C 状态机的命令链路。
//
// 用法示例：
//   simulation_radar_fixture --port 16280 --peer-port 16281 \
//       --ack-mode zero-then-success --ack-delay-ms 300
//
// 端口分工：由 B/E 约定；--port 0 时自动分配并打印实际端口。

#include "services/simulation_command_responder.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QHostAddress>

#include <iostream>

namespace {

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
        "Local UDP simulation radar command endpoint for E02 integration."));
    parser.addHelpOption();

    const QCommandLineOption portOption(
        QStringLiteral("port"),
        QStringLiteral("Local UDP port (0 = auto)."),
        QStringLiteral("port"), QStringLiteral("0"));
    const QCommandLineOption peerOption(
        QStringLiteral("peer-port"),
        QStringLiteral("Peer UDP port (configuration window). 0 = ACK cannot be sent."),
        QStringLiteral("port"), QStringLiteral("0"));
    const QCommandLineOption modeOption(
        QStringLiteral("ack-mode"),
        QStringLiteral("zero-only | success | failure | zero-then-success | "
                       "zero-then-failure | retry-success | no-ack"),
        QStringLiteral("mode"), QStringLiteral("success"));
    const QCommandLineOption delayOption(
        QStringLiteral("ack-delay-ms"),
        QStringLiteral("Delay between the first ACK and the final ACK (demo only, default 0)."),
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
        std::cerr << "invalid --ack-mode\n";
        return 1;
    }

    const int port = parser.value(portOption).toInt();
    const int peerPort = parser.value(peerOption).toInt();
    const int delayMs = parser.value(delayOption).toInt();
    if (peerPort <= 0) {
        std::cerr << "warning: --peer-port is 0; ACKs will not be sent\n";
    }

    radar::network::RadarService service;
    const QHostAddress local(QHostAddress::LocalHost);
    QString error;
    if (!service.bind(local, static_cast<quint16>(port), &error)) {
        std::cerr << "bind failed: " << error.toStdString() << '\n';
        return 1;
    }
    if (!service.configurePeer(local, static_cast<quint16>(peerPort), &error)) {
        std::cerr << "configurePeer failed: " << error.toStdString() << '\n';
        return 1;
    }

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
        std::cerr << "invalid --initial-state\n";
        return 1;
    }

    drone::services::ResponderConfig config;
    config.mode = mode;
    config.finalAckDelayMs = delayMs;
    drone::services::SimulationCommandResponder responder(machine, config);

    service.onCommand = [&](const radar::protocol::Frame& frame) {
        if (frame.header.messageId != 0x1003) {
            return;
        }
        QString ackError;
        if (!responder.handleAndSend(service, frame, &ackError)) {
            std::cerr << "ack failed: " << ackError.toStdString() << '\n';
        }
    };
    service.onError = [](const QString& message) {
        std::cerr << "service error: " << message.toStdString() << '\n';
    };

    std::cout << "listening 127.0.0.1:" << service.localPort()
              << " peer:" << peerPort
              << " mode:" << parser.value(modeOption).toStdString()
              << " delay-ms:" << delayMs
              << " state:0x" << std::hex << static_cast<int>(machine.state()) << std::dec
              << std::endl;
    return app.exec();
}
