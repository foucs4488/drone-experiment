// C-08 本机回环集成测试
//
// 用两个 RadarService 在同一进程内互发：
//   模拟器 -> 显示端：0x3001 航迹 + 0x3002 状态
// 验证 C 的模型经适配层、B 的编码器、UDP、B 的解码器后字段仍然正确。

#include "services/simulation_publisher.h"

#include <QCoreApplication>
#include <QHostAddress>
#include <QTimer>

#include <iostream>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    radar::network::RadarService simulator;
    radar::network::RadarService display;
    const QHostAddress local(QHostAddress::LocalHost);
    QString error;

    if (!simulator.bind(local, 0, &error) || !display.bind(local, 0, &error) ||
        !simulator.configurePeer(local, display.localPort(), &error) ||
        !display.configurePeer(local, simulator.localPort(), &error)) {
        std::cerr << "bind/configure failed: " << error.toStdString() << '\n';
        return 1;
    }

    bool gotTrack = false;
    bool gotStatus = false;

    display.onTrack = [&](const radar::protocol::TrackData& track) {
        if (track.trackId != 1 || track.distance != 125.0f || track.azimuth != 45.0f) {
            std::cerr << "unexpected track\n";
            app.exit(1);
            return;
        }
        gotTrack = true;
        std::cout << "received track: id=" << track.trackId
                  << " distance=" << track.distance << " azimuth=" << track.azimuth << '\n';
    };

    display.onStatus = [&](const radar::protocol::StatusData& status) {
        if (status.state != 0x14 || status.range != 1000) {
            std::cerr << "unexpected status\n";
            app.exit(1);
            return;
        }
        gotStatus = true;
        std::cout << "received status: state=0x" << std::hex << static_cast<int>(status.state)
                  << std::dec << " range=" << status.range << '\n';
    };

    display.onError = [&](const QString& message) {
        std::cerr << "display error: " << message.toStdString() << '\n';
        app.exit(1);
    };
    simulator.onError = [&](const QString& message) {
        std::cerr << "simulator error: " << message.toStdString() << '\n';
        app.exit(1);
    };

    drone::TargetTrack track;
    track.trackId = 1;
    track.longitude = 120.001;
    track.latitude = 30.001;
    track.altitude = 150.0f;
    track.distance = 125.0f;
    track.azimuth = 45.0f;
    track.elevation = 10.0f;
    track.speed = 20.0f;
    track.heading = 90.0f;
    track.intensity = -10.0f;
    track.targetType = drone::TargetType::RotaryWingUav;
    track.targetSize = drone::TargetSize::Small;
    track.trackPointType = drone::TrackPointType::Detected;
    track.trackType = drone::TrackType::Search;
    track.quality = 90;
    track.rawDistance = 125.0f;
    track.rawAzimuth = 45.0f;
    track.rawElevation = 10.0f;

    drone::RadarStatus status;
    status.workState = drone::RadarWorkState::Search;
    status.detectionRange = 1000;
    status.longitude = 120.0;
    status.latitude = 30.0;
    status.altitude = 50.0f;
    status.yaw = 0.0f;
    status.frequencyGhz = 15.8f;
    status.antennaPower = drone::AntennaPowerMode::ReceiveOnly;

    drone::services::SimulationPublisher publisher(simulator, drone::GeoPoint{30.0, 120.0, 50.0});

    QTimer::singleShot(100, [&] {
        if (!publisher.publishTrack(track, &error) || !publisher.publishStatus(status, &error)) {
            std::cerr << "publish failed: " << error.toStdString() << '\n';
            app.exit(1);
        }
    });

    QTimer::singleShot(1500, [&] {
        if (gotTrack && gotStatus) {
            std::cout << "PASS: track and status received\n";
            app.exit(0);
        } else {
            std::cerr << "FAIL: track=" << gotTrack << " status=" << gotStatus << '\n';
            app.exit(1);
        }
    });

    return app.exec();
}
