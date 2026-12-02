// 仿真数据流（给显示端/指挥中心联调）
//
// 按场景生成目标航迹和雷达状态，以固定频率编码为 0x3001 / 0x3002，
// 通过本机 UDP 发到 --peer-port。
//
// 与 simulation_radar_fixture 的分工：
//   - fixture：只收命令、回 ACK
//   - stream：持续发送航迹与状态，供 D 的 PPI/列表显示
//
// 用法：
//   simulation_stream --peer-port 16281 --scenario straight --seed 7 --status-hz 50

#include "models/radar_state.h"
#include "protocol/radar_protocol.h"
#include "services/simulation_adapter.h"
#include "simulation/scenario.h"
#include "simulation/target_lifecycle.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QHostAddress>
#include <QTimer>
#include <QUdpSocket>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <string>

#define NOMINMAX
#include <windows.h>

namespace {

void logLine(const QString& text) {
    const QByteArray bytes = text.toUtf8() + '\n';
    HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
    if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(handle, bytes.constData(), static_cast<DWORD>(bytes.size()), &written,
                  nullptr);
    }
}

quint64 nowMs() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return static_cast<quint64>(
        std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

drone::ScenarioKind parseScenario(const QString& value, bool* ok) {
    *ok = true;
    if (value == QStringLiteral("straight")) {
        return drone::ScenarioKind::StraightLine;
    }
    if (value == QStringLiteral("crossing")) {
        return drone::ScenarioKind::Crossing;
    }
    if (value == QStringLiteral("in-out")) {
        return drone::ScenarioKind::InOutRange;
    }
    *ok = false;
    return drone::ScenarioKind::StraightLine;
}

drone::RadarStatus makeStatus(const drone::Scenario& scenario) {
    drone::RadarStatus status;
    status.workState = drone::RadarWorkState::Search;
    status.detectionRange = static_cast<std::uint16_t>(
        std::min(scenario.detectionRangeM, 65535.0));
    status.insValid = true;
    status.simulationEnabled = false;
    status.retracted = false;
    status.driving = false;
    status.longitude = scenario.radar.longitudeDeg;
    status.latitude = scenario.radar.latitudeDeg;
    status.altitude = static_cast<float>(scenario.radar.altitudeM);
    status.yaw = 0.0f;
    status.pitch = 0.0f;
    status.roll = 0.0f;
    status.frequencyGhz = 15.80f;
    status.antennaPower = drone::AntennaPowerMode::ReceiveOnly;
    status.silenceStart = 0;
    status.silenceEnd = 0;
    return status;
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("simulation_stream"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "Stream synthetic radar tracks and status over localhost UDP."));
    parser.addHelpOption();

    const QCommandLineOption peerOption(
        QStringLiteral("peer-port"),
        QStringLiteral("Destination UDP port (display / command center)."),
        QStringLiteral("port"), QStringLiteral("16281"));
    const QCommandLineOption scenarioOption(
        QStringLiteral("scenario"),
        QStringLiteral("straight | crossing | in-out"),
        QStringLiteral("name"), QStringLiteral("straight"));
    const QCommandLineOption seedOption(
        QStringLiteral("seed"), QStringLiteral("Scenario seed."),
        QStringLiteral("n"), QStringLiteral("7"));
    const QCommandLineOption hzOption(
        QStringLiteral("status-hz"),
        QStringLiteral("Status/track rate: 50 or 10."),
        QStringLiteral("hz"), QStringLiteral("50"));
    const QCommandLineOption durationOption(
        QStringLiteral("duration"),
        QStringLiteral("Stop after N seconds; 0 = run until Ctrl+C."),
        QStringLiteral("seconds"), QStringLiteral("0"));
    const QCommandLineOption targetCountOption(
        QStringLiteral("targets"), QStringLiteral("Number of targets."),
        QStringLiteral("n"), QStringLiteral("5"));

    parser.addOption(peerOption);
    parser.addOption(scenarioOption);
    parser.addOption(seedOption);
    parser.addOption(hzOption);
    parser.addOption(durationOption);
    parser.addOption(targetCountOption);
    parser.process(app);

    bool scenarioOk = false;
    const drone::ScenarioKind kind = parseScenario(parser.value(scenarioOption), &scenarioOk);
    if (!scenarioOk) {
        logLine(QStringLiteral("invalid --scenario"));
        return 1;
    }

    const int peerPort = parser.value(peerOption).toInt();
    const int hz = parser.value(hzOption).toInt();
    const int duration = parser.value(durationOption).toInt();
    const int targetCount = parser.value(targetCountOption).toInt();
    if (peerPort <= 0 || (hz != 50 && hz != 10) || targetCount < 1) {
        logLine(QStringLiteral("invalid port/hz/targets"));
        return 1;
    }

    drone::ScenarioConfig scenarioConfig;
    scenarioConfig.kind = kind;
    scenarioConfig.seed = static_cast<std::uint32_t>(parser.value(seedOption).toUInt());
    scenarioConfig.targetCount = targetCount;
    const drone::Scenario scenario = drone::makeScenario(scenarioConfig);
    if (scenario.targets.empty()) {
        logLine(QStringLiteral("scenario generation failed"));
        return 1;
    }

    // 生命周期按 3 s / 10 s 配置，与显示端的墙钟策略对齐。
    drone::LifecycleConfig lifecycleConfig;
    lifecycleConfig.detectionRangeM = scenario.detectionRangeM;
    lifecycleConfig.lostThreshold = hz * 3;
    lifecycleConfig.removeAfterExpiredFrames = hz * 10;
    drone::TargetLifecycle lifecycle(lifecycleConfig);

    QUdpSocket socket;
    const QHostAddress peerAddress(QHostAddress::LocalHost);
    const drone::RadarStatus statusTemplate = makeStatus(scenario);

    quint8 sequence = 0;
    quint32 counter = 0;
    double simTime = 0.0;
    const double dt = 1.0 / static_cast<double>(hz);
    quint64 sentTracks = 0;
    quint64 sentStatuses = 0;
    double nextLog = 1.0;
    QTimer timer;
    timer.setInterval(static_cast<int>(1000 / hz));
    QObject::connect(&timer, &QTimer::timeout, &app, [&] {
        simTime += dt;
        const quint64 stamp = nowMs();
        const drone::LifecycleUpdate update =
            lifecycle.update(scenario.targets, scenario.radar, simTime, static_cast<std::int64_t>(stamp));

        for (const drone::TargetTrack& track : update.tracks) {
            const auto data = drone::services::toTrackData(track, scenario.radar, true);
            if (!data) {
                continue;
            }
            const radar::protocol::FrameHeader header =
                drone::services::makeHeader(0x3001, sequence++, counter++, stamp);
            const QByteArray bytes = radar::protocol::encodeTrack(*data, header);
            if (!bytes.isEmpty()) {
                socket.writeDatagram(bytes, peerAddress, static_cast<quint16>(peerPort));
                ++sentTracks;
            }
        }

        drone::RadarStatus status = statusTemplate;
        status.longitude = scenario.radar.longitudeDeg;
        status.latitude = scenario.radar.latitudeDeg;
        status.altitude = static_cast<float>(scenario.radar.altitudeM);
        const auto statusData = drone::services::toStatusData(status);
        if (statusData) {
            const radar::protocol::FrameHeader header =
                drone::services::makeHeader(0x3002, sequence++, counter++, stamp);
            const QByteArray bytes = radar::protocol::encodeStatus(*statusData, header);
            if (!bytes.isEmpty()) {
                socket.writeDatagram(bytes, peerAddress, static_cast<quint16>(peerPort));
                ++sentStatuses;
            }
        }

        if (simTime >= nextLog) {
            nextLog += 1.0;
            logLine(QStringLiteral("t=%1s tracks=%2 events=%3 sent-tracks=%4 sent-status=%5")
                        .arg(simTime, 0, 'f', 1)
                        .arg(update.tracks.size())
                        .arg(update.events.size())
                        .arg(sentTracks)
                        .arg(sentStatuses));
        }

        if (duration > 0 && simTime >= duration) {
            app.quit();
        }
    });
    logLine(QString::fromStdString(
        "streaming peer:127.0.0.1:" + std::to_string(peerPort) +
        " scenario:" + scenario.name +
        " seed:" + std::to_string(scenarioConfig.seed) +
        " hz:" + std::to_string(hz) +
        " targets:" + std::to_string(scenario.targets.size())));
    timer.start();
    return app.exec();
}
