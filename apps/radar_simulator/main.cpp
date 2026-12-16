#include "../loopback_options.h"
#include "network/frame_meta.h"
#include "services/simulation_command_responder.h"
#include "services/simulation_publisher.h"
#include "simulation/scenario.h"
#include "simulation/target_lifecycle.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QLocalSocket>
#include <QTimer>

#include <algorithm>
#include <iostream>
#include <optional>

namespace {

std::optional<drone::ScenarioKind> sceneKind(const QString &name) {
    using drone::ScenarioKind;
    for (const auto kind : {ScenarioKind::StraightLine, ScenarioKind::Crossing, ScenarioKind::InOutRange}) {
        if (name == QLatin1String(drone::toString(kind))) {
            return kind;
        }
    }
    return std::nullopt;
}

std::optional<drone::services::AckMode> ackMode(const QString &name) {
    using drone::services::AckMode;
    if (name == QStringLiteral("normal")) return AckMode::ZeroThenSuccess;
    if (name == QStringLiteral("failure")) return AckMode::ZeroThenFailure;
    if (name == QStringLiteral("received-only")) return AckMode::AckZeroOnly;
    if (name == QStringLiteral("retry-success")) return AckMode::RetrySuccess;
    if (name == QStringLiteral("silent")) return AckMode::NoAck;
    return std::nullopt;
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("RadarSimulator"));
    QCoreApplication::setApplicationVersion(QStringLiteral(RADAR_VERSION));
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Local classroom radar simulator"));
    parser.addHelpOption();
    parser.addVersionOption();
    const radar::app::LoopbackOptions ports;
    ports.addTo(parser);
    const QCommandLineOption sceneOpt("scene", "straight-line, crossing or in-out-range", "name", "crossing");
    const QCommandLineOption seedOpt("seed", "Fixed scenario seed", "number", "42");
    const QCommandLineOption countOpt("targets", "Number of synthetic targets (1-100)", "count", "8");
    const QCommandLineOption durationOpt("scene-seconds", "Scenario duration (5-86400 s)", "seconds", "300");
    const QCommandLineOption statusOpt("status-hz", "Local status frequency (10 or 50 Hz)", "hz", "50");
    const QCommandLineOption ackOpt("ack", "normal, failure, received-only, retry-success or silent", "mode", "normal");
    const QCommandLineOption ackDelayOpt("ack-delay-ms", "Delay final ACK (0-500 ms)", "ms", "0");
    const QCommandLineOption quitOpt("exit-after-ms", "Exit normally after this many milliseconds (0 disables)", "ms", "0");
    QCommandLineOption controllerOpt("local-controller", "Name of a local lifetime socket", "name");
    controllerOpt.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOptions({sceneOpt, seedOpt, countOpt, durationOpt, statusOpt, ackOpt, ackDelayOpt, quitOpt, controllerOpt});
    parser.process(app);

    quint16 radarPort = 0, centerPort = 0;
    bool seedOk = false, countOk = false, durationOk = false, statusOk = false, quitOk = false, ackDelayOk = false;
    const auto kind = sceneKind(parser.value(sceneOpt));
    const auto mode = ackMode(parser.value(ackOpt));
    drone::ScenarioConfig settings;
    settings.seed = parser.value(seedOpt).toUInt(&seedOk);
    settings.targetCount = parser.value(countOpt).toInt(&countOk);
    const int seconds = parser.value(durationOpt).toInt(&durationOk);
    const int statusHz = parser.value(statusOpt).toInt(&statusOk);
    const int exitAfterMs = parser.value(quitOpt).toInt(&quitOk);
    const int ackDelayMs = parser.value(ackDelayOpt).toInt(&ackDelayOk);
    if (!ports.read(parser, radarPort, centerPort) || !kind || !mode || !seedOk || !countOk ||
        !durationOk || !statusOk || !quitOk || !ackDelayOk || ackDelayMs < 0 || ackDelayMs > 500 ||
        settings.targetCount < 1 || settings.targetCount > 100 ||
        seconds < 5 || seconds > 86400 || (statusHz != 10 && statusHz != 50) || exitAfterMs < 0) {
        std::cerr << "Invalid simulation options. Use --help.\n";
        return 2;
    }
    settings.kind = *kind;
    settings.durationSeconds = seconds;
    settings.detectionRangeM = 5000;
    settings.samplePeriodSeconds = 0.1;
    const auto scenario = drone::makeScenario(settings);

    radar::network::RadarService service;
    QString error;
    if (!service.start(QHostAddress::LocalHost, radarPort, QHostAddress::LocalHost, centerPort, &error)) {
        std::cerr << "Simulator bind failed: " << qPrintable(error) << '\n';
        return 1;
    }
    QLocalSocket controller;
    if (parser.isSet(controllerOpt)) {
        controller.connectToServer(parser.value(controllerOpt), QIODevice::ReadOnly);
        if (!controller.waitForConnected(1000)) {
            std::cerr << "Local controller connection failed: " << qPrintable(controller.errorString()) << '\n';
            return 1;
        }
        QObject::connect(&controller, &QLocalSocket::disconnected, &app, &QCoreApplication::quit);
        if (controller.state() != QLocalSocket::ConnectedState) {
            return 0;
        }
    }
    drone::RadarStateMachine machine;
    machine.completeInitialization();
    machine.execute({drone::RadarCommandType::Search});
    drone::LifecycleConfig lifecycleConfig;
    lifecycleConfig.detectionRangeM = scenario.detectionRangeM;
    lifecycleConfig.seed = scenario.seed;
    drone::TargetLifecycle lifecycle(lifecycleConfig);
    drone::services::SimulationPublisher publisher(service, scenario.radar);
    drone::services::SimulationCommandResponder responder(machine, {*mode, ackDelayMs});

    QObject::connect(&service, &radar::network::RadarService::errorOccurred, &app,
                     [](const QString &message) { std::cerr << qPrintable(message) << '\n'; });
    QElapsedTimer running;
    running.start();
    service.onCommand = [&](const radar::protocol::Frame &frame) {
        if (frame.header.messageId != 0x1003 && frame.header.messageId != 0x1004) {
            return;
        }
        QString sendError;
        const bool sceneEnded = running.elapsed() >= scenario.durationSeconds * 1000.0;
        const bool sent = sceneEnded && frame.header.messageId == 0x1004
            ? service.sendAck(frame.header.messageId, frame.header.sequence, -1, &sendError)
            : responder.handleAndSend(service, frame, &sendError);
        if (!sent) {
            std::cerr << "ACK send failed: " << qPrintable(sendError) << '\n';
        }
    };

    QTimer tracks;
    QObject::connect(&tracks, &QTimer::timeout, &app, [&] {
        const double secondsElapsed = running.elapsed() / 1000.0;
        if (secondsElapsed >= scenario.durationSeconds) {
            machine.execute({drone::RadarCommandType::Standby});
            tracks.stop();
        }
        if (machine.state() != drone::RadarWorkState::Search) {
            lifecycle.reset();
            return;
        }
        const auto snapshot = lifecycle.update(scenario.targets, scenario.radar, secondsElapsed,
                                               radar::network::monotonicNowMs());
        for (const auto &track : snapshot.tracks) {
            // Publish the final lost sample once, then let the receiver age it out.
            if (track.lostCount >= lifecycleConfig.lostThreshold &&
                std::none_of(snapshot.events.begin(), snapshot.events.end(), [&](const auto &event) {
                    return event.trackId == track.trackId && event.kind == drone::TrackEventKind::Expired;
                })) {
                continue;
            }
            QString sendError;
            if (!publisher.publishTrack(track, &sendError)) {
                std::cerr << qPrintable(sendError) << '\n';
            }
        }
    });
    tracks.start(100);

    drone::RadarStatus status;
    status.insValid = true;
    status.longitude = scenario.radar.longitudeDeg;
    status.latitude = scenario.radar.latitudeDeg;
    status.altitude = static_cast<float>(scenario.radar.altitudeM);
    status.detectionRange = static_cast<std::uint16_t>(scenario.detectionRangeM);
    QTimer statuses;
    statuses.setTimerType(Qt::PreciseTimer);
    QObject::connect(&statuses, &QTimer::timeout, &app, [&] {
        status.workState = machine.state();
        QString sendError;
        if (!publisher.publishStatus(status, &sendError)) {
            std::cerr << qPrintable(sendError) << '\n';
        }
    });
    statuses.start(1000 / statusHz);

    if (exitAfterMs) {
        QTimer::singleShot(exitAfterMs, Qt::PreciseTimer, &app, &QCoreApplication::quit);
    }
    std::cout << "READY " << service.localPort() << " -> " << centerPort << " local UDP; "
              << scenario.name << ", seed=" << scenario.seed << ", targets=" << scenario.targets.size() << std::endl;
    return app.exec();
}
