#include "radar_service.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QEventLoop>
#include <QSet>
#include <iostream>
#include <QTimer>
#include <cstdlib>

using radar::network::CommandManager;
using radar::network::RadarService;
using namespace radar::protocol;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Replay synthetic radar data over localhost UDP."));
    parser.addHelpOption();
    const QCommandLineOption frequencyOption(QStringLiteral("status-hz"),
                                            QStringLiteral("Simulated status frequency (10 or 50)."),
                                            QStringLiteral("hz"), QStringLiteral("50"));
    parser.addOption(frequencyOption);
    parser.process(app);

    auto &output = std::cout;
    auto &errorOutput = std::cerr;
    const int frequency = parser.value(frequencyOption).toInt();
    if (frequency != 10 && frequency != 50) {
        errorOutput << "Use --status-hz 10 or --status-hz 50." << std::endl;
        return EXIT_FAILURE;
    }

    QEventLoop loop;
    RadarService simulator;
    RadarService display;
    const QHostAddress local(QHostAddress::LocalHost);
    QString error;
    if (!simulator.bind(local, 0, &error) || !display.bind(local, 0, &error) ||
        !simulator.configurePeer(local, display.localPort(), &error) ||
        !display.configurePeer(local, simulator.localPort(), &error)) {
        errorOutput << error.toStdString() << std::endl;
        return EXIT_FAILURE;
    }

    constexpr quint8 searching = 0x14;
    constexpr quint8 standby = 0x13;
    constexpr quint16 standbyCommand = 0x1003;
    constexpr int initialStatusSamples = 5;
    StatusData status;
    status.state = searching;
    status.range = 1000;

    QSet<quint16> tracks;
    int searchSamples = 0;
    bool sentCommand = false;
    bool acknowledged = false;
    bool succeeded = false;
    bool sawStandby = false;
    const auto fail = [&](const QString &reason) {
        errorOutput << reason.toStdString() << std::endl;
        loop.exit(EXIT_FAILURE);
    };
    const auto finish = [&] {
        if (acknowledged && succeeded && sawStandby) {
            output << "PASS: two synthetic tracks, " << searchSamples
                   << " search status samples, and a confirmed switch to standby."
                   << std::endl;
            loop.exit(EXIT_SUCCESS);
        }
    };
    const auto sendStandbyWhenReady = [&] {
        if (!sentCommand && tracks.size() == 2 && searchSamples >= initialStatusSamples) {
            sentCommand = true;
            output << "Display: sending standby command." << std::endl;
            if (!display.sendCommand(makeSimpleCommand(standbyCommand, 0, 1), &error)) {
                fail(error);
            }
        }
    };

    simulator.onError = fail;
    display.onError = fail;
    display.onTrack = [&](const TrackData &track) {
        const bool expected =
            (track.trackId == 1 && track.distance == 125.0f) ||
            (track.trackId == 2 && track.distance == 250.0f);
        if (!expected || tracks.contains(track.trackId)) {
            fail(QStringLiteral("Unexpected synthetic track."));
            return;
        }
        tracks.insert(track.trackId);
        output << "Display: track " << track.trackId << ", " << track.distance << " m." << std::endl;
        sendStandbyWhenReady();
    };
    display.onStatus = [&](const StatusData &sample) {
        if (sample.state == searching) {
            ++searchSamples;
            sendStandbyWhenReady();
        } else if (sample.state == standby && sentCommand) {
            sawStandby = true;
            finish();
        } else {
            fail(QStringLiteral("Unexpected simulated radar state."));
        }
    };
    display.onCommandState = [&](CommandManager::State state) {
        if (state == CommandManager::State::Received) {
            acknowledged = true;
            output << "Display: command received by simulator." << std::endl;
        } else if (state == CommandManager::State::Succeeded) {
            succeeded = true;
            output << "Display: simulator completed the command." << std::endl;
            finish();
        } else {
            fail(QStringLiteral("Simulated standby command did not succeed."));
        }
    };
    simulator.onCommand = [&](const Frame &frame) {
        if (frame.header.messageId != standbyCommand) {
            fail(QStringLiteral("Unexpected demo command."));
            return;
        }
        if (!simulator.sendAck(standbyCommand, frame.header.sequence, 0, &error)) {
            fail(error);
            return;
        }
        status.state = standby;
        if (!simulator.sendAck(standbyCommand, frame.header.sequence, 1, &error)) {
            fail(error);
        }
    };

    FrameHeader header;
    QTimer timer;
    timer.setTimerType(Qt::PreciseTimer);
    QObject::connect(&timer, &QTimer::timeout, &app, [&] {
        ++header.counter;
        if (!simulator.sendStatus(status, header, &error)) {
            fail(error);
        }
    });
    QTimer::singleShot(0, &app, [&] {
        TrackData first;
        first.trackId = 1;
        first.distance = 125.0f;
        TrackData second;
        second.trackId = 2;
        second.distance = 250.0f;
        if (!simulator.sendTrack(first, header, &error) ||
            !simulator.sendTrack(second, header, &error)) {
            fail(error);
            return;
        }
        timer.start(1000 / frequency);
    });
    QTimer::singleShot(5000, &app, [&] {
        fail(QStringLiteral("Timed out waiting for the loopback demo."));
    });
    output << "Local simulation at " << frequency << " Hz." << std::endl;
    return loop.exec();
}
