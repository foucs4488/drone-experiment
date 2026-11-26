#include "radar_service.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QMetaObject>
#include <QThread>
#include <QTimer>

#include <functional>
#include <iostream>

namespace {
using radar::network::FrameMeta;
using radar::network::RadarService;
using radar::network::UdpTransport;
using radar::network::monotonicNowMs;
using namespace radar::protocol;

#define CHECK(test) do {                                                         \
    if (!(test)) {                                                              \
        std::cerr << "Failed: " #test " at line " << __LINE__ << '\n';            \
        return 1;                                                               \
    }                                                                           \
} while (false)

bool waitUntil(const std::function<bool()> &check, int timeoutMs = 1000) {
    if (check()) {
        return true;
    }
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (check()) {
            loop.quit();
        }
    });
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    poll.start(2);
    loop.exec();
    return check();
}

bool drainYieldsToQueuedWork() {
    const QHostAddress local(QHostAddress::LocalHost);
    UdpTransport sender;
    UdpTransport receiver;
    if (!sender.bind(local, 0) || !receiver.bind(local, 0)) {
        return false;
    }
    sender.setPeer(local, receiver.localPort());
    constexpr int burstSize = 48;
    int received = 0;
    int receivedBeforeControl = 0;
    receiver.onDatagram = [&](const QByteArray &, const QHostAddress &, quint16) {
        if (++received == 1) {
            QMetaObject::invokeMethod(&receiver, [&] {
                receivedBeforeControl = received;
            }, Qt::QueuedConnection);
        }
    };
    for (int i = 0; i < burstSize; ++i) {
        if (!sender.send(QByteArray("status sample"))) {
            return false;
        }
    }
    return waitUntil([&] { return received == burstSize && receivedBeforeControl != 0; }) &&
           receivedBeforeControl < burstSize;
}

bool stopAndDetachDuringNotification() {
    const QHostAddress local(QHostAddress::LocalHost);
    UdpTransport sender;
    RadarService service;
    QObject receiver;
    if (!sender.bind(local, 0) || !service.start(local, 0, local, sender.localPort())) {
        return false;
    }
    sender.setPeer(local, service.localPort());

    quint64 subscription = 1;
    int staleEvents = 0;
    int displayed = 0;
    int legacyCalls = 0;
    int stopConfirmations = 0;
    int independentDeliveries = 0;
    bool stopWasSynchronous = false;
    const auto retiredSubscription = subscription;
    const auto retiringConnection = QObject::connect(
        &service, &RadarService::trackReceived, &receiver,
        [&](const TrackData &, const FrameMeta &) {
            ++staleEvents;
            if (retiredSubscription == subscription) {
                ++displayed;
            }
        }, Qt::QueuedConnection);
    QObject::connect(&service, &RadarService::trackReceived, &receiver,
        [&](const TrackData &, const FrameMeta &) { ++independentDeliveries; }, Qt::QueuedConnection);
    QObject::connect(&service, &RadarService::serviceStopped, &receiver,
        [&] { ++stopConfirmations; });
    QObject::connect(&service, &RadarService::trackReceived, &service,
        [&](const TrackData &, const FrameMeta &) {
            ++subscription;
            QObject::disconnect(retiringConnection);
            service.stop();
            service.stop();
            QCoreApplication::processEvents(QEventLoop::AllEvents);
            stopWasSynchronous = stopConfirmations != 0;
        }, Qt::SingleShotConnection);
    service.onTrack = [&](const TrackData &) { ++legacyCalls; };

    if (!sender.send(encodeTrack(TrackData{}, {})) ||
        !waitUntil([&] { return independentDeliveries == 1 && stopConfirmations == 1; })) {
        return false;
    }
    // Qt may still invoke an event posted before disconnect. It must not update the display.
    if (displayed != 0 || staleEvents > 1 || legacyCalls != 0 || stopWasSynchronous ||
        service.isRunning() || service.localPort() != 0) {
        return false;
    }
    if (!service.start(local, 0, local, sender.localPort())) {
        return false;
    }
    sender.setPeer(local, service.localPort());
    const auto newSubscription = subscription;
    QObject::connect(&service, &RadarService::trackReceived, &receiver,
        [&](const TrackData &, const FrameMeta &) {
            if (newSubscription == subscription) {
                ++displayed;
            }
        }, Qt::QueuedConnection);
    return sender.send(encodeTrack(TrackData{}, {})) &&
           waitUntil([&] { return displayed == 1 && independentDeliveries == 2; }) &&
           legacyCalls == 1;
}

bool runSoak(RadarService &service, UdpTransport &sender, int &stopConfirmations) {
    constexpr int sampleCount = 3000;
    constexpr quint16 sampleTrackId = 103;
    QEventLoop loop;
    QTimer timer;
    timer.setTimerType(Qt::PreciseTimer);
    int sent = 0;
    int received = 0;
    qint64 lastArrival = 0;
    bool sendError = false;
    QObject::connect(&service, &RadarService::trackReceived, &loop,
        [&](const TrackData &data, const FrameMeta &meta) {
            if (data.trackId == sampleTrackId) {
                lastArrival = meta.receivedAtMs;
                if (++received == sampleCount) {
                    loop.quit();
                }
            }
        }, Qt::QueuedConnection);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
        TrackData data;
        data.trackId = sampleTrackId;
        FrameHeader header;
        header.counter = static_cast<quint32>(sent + 1);
        header.sequence = static_cast<quint8>(header.counter);
        if (!sender.send(encodeTrack(data, header))) {
            sendError = true;
            loop.quit();
        } else if (++sent == sampleCount) {
            timer.stop();
        }
    });
    QTimer::singleShot(68000, &loop, &QEventLoop::quit);
    const auto begin = monotonicNowMs();
    timer.start(20);
    loop.exec();
    timer.stop();
    if (sendError || sent != sampleCount || received != sampleCount) {
        std::cerr << "50 Hz soak incomplete: sent=" << sent << ", received=" << received << '\n';
        return false;
    }
    const auto requestedAt = monotonicNowMs();
    const int nextConfirmation = stopConfirmations + 1;
    if (!QMetaObject::invokeMethod(&service, &RadarService::stop, Qt::QueuedConnection) ||
        !waitUntil([&] { return stopConfirmations == nextConfirmation; })) {
        return false;
    }
    const auto ackDelay = monotonicNowMs() - requestedAt;
    std::cout << "50 Hz soak: sent=" << sent << ", received=" << received
              << ", stream_ms=" << (lastArrival - begin)
              << ", last_frame_to_stop_request_ms=" << (requestedAt - lastArrival)
              << ", stop_ack_ms=" << ackDelay << '\n';
    return lastArrival - begin >= 59000 && requestedAt - lastArrival <= 100 && ackDelay < 1000;
}

struct JoinWorker {
    QThread &thread;

    ~JoinWorker() {
        thread.quit();
        if (!thread.wait(2000)) {
            qFatal("Worker did not finish within the test timeout.");
        }
    }
};
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    CHECK(drainYieldsToQueuedWork());
    CHECK(stopAndDetachDuringNotification());
    const QHostAddress local(QHostAddress::LocalHost);
    UdpTransport sender;
    CHECK(sender.bind(local, 0));
    const auto senderPort = sender.localPort();
    int commandDatagrams = 0;
    sender.onDatagram = [&](const QByteArray &bytes, const QHostAddress &, quint16) {
        const auto frame = decodeFrame(bytes);
        if (frame && frame->header.messageId == 0x1003) {
            ++commandDatagrams;
        }
    };

    RadarService *service = nullptr;
    quint16 servicePort = 0;
    bool initFinished = false;
    bool started = false;
    bool initialStopConfirmed = false;
    QObject display;
    QObject observer;
    bool correctThread = true;
    int displayTracks = 0;
    int observedTracks = 0;
    int statuses = 0;
    int errors = 0;
    int stops = 0;
    bool sendAccepted = false;
    bool stopped = false;
    bool restarted = false;
    bool workerPhaseFinished = false;
    TrackData lastTrack;
    StatusData lastStatus;
    FrameMeta trackMeta;
    FrameMeta statusMeta;
    QThread worker;
    auto *workerContext = new QObject;
    workerContext->moveToThread(&worker);
    QObject::connect(&worker, &QThread::finished, workerContext, &QObject::deleteLater);
    QObject::connect(&worker, &QThread::started, workerContext, [&] {
        auto *instance = new RadarService(workerContext);
        QObject::connect(instance, &RadarService::serviceStopped, instance, [&, instance] {
            const bool confirmed = !instance->isRunning() && instance->localPort() == 0;
            const bool ok = instance->start(local, 0, local, senderPort);
            const auto port = instance->localPort();
            QMetaObject::invokeMethod(&app, [&, instance, ok, port, confirmed] {
                service = instance;
                started = ok;
                servicePort = port;
                initialStopConfirmed = confirmed;
                initFinished = true;
            }, Qt::QueuedConnection);
        }, Qt::SingleShotConnection);
        instance->stop();
    });
    JoinWorker join{worker};
    worker.start();
    CHECK(waitUntil([&] { return initFinished; }));
    CHECK(started && initialStopConfirmed && servicePort != 0);
    sender.setPeer(local, servicePort);

    const auto displayConnection = QObject::connect(service, &RadarService::trackReceived, &display,
        [&](const TrackData &, const FrameMeta &) {
            correctThread &= QThread::currentThread() == display.thread();
            ++displayTracks;
        }, Qt::QueuedConnection);
    QObject::connect(service, &RadarService::trackReceived, &observer,
        [&](const TrackData &data, const FrameMeta &meta) {
            correctThread &= QThread::currentThread() == observer.thread();
            lastTrack = data;
            trackMeta = meta;
            ++observedTracks;
        }, Qt::QueuedConnection);
    QObject::connect(service, &RadarService::statusReceived, &observer,
        [&](const StatusData &data, const FrameMeta &meta) {
            correctThread &= QThread::currentThread() == observer.thread();
            lastStatus = data;
            statusMeta = meta;
            ++statuses;
        }, Qt::QueuedConnection);
    QObject::connect(service, &RadarService::errorOccurred, &observer, [&](const QString &error) {
        correctThread &= QThread::currentThread() == observer.thread();
        if (!error.isEmpty()) {
            ++errors;
        }
    }, Qt::QueuedConnection);
    QObject::connect(service, &RadarService::serviceStopped, &observer, [&] {
        correctThread &= QThread::currentThread() == observer.thread();
        ++stops;
    }, Qt::QueuedConnection);

    FrameHeader header;
    header.counter = 100;
    header.sequence = 255;
    header.timestamp = 123456789;
    TrackData track;
    track.trackId = 42;
    const auto before = monotonicNowMs();
    CHECK(sender.send(encodeTrack(track, header)));
    CHECK(waitUntil([&] { return observedTracks == 1 && displayTracks == 1; }));
    CHECK(lastTrack.trackId == 42 && trackMeta.messageId == 0x3001);
    CHECK(trackMeta.counter == 100 && trackMeta.sequence == 255);
    CHECK(trackMeta.deviceTimestamp == header.timestamp);
    CHECK(trackMeta.receivedAtMs >= before && trackMeta.receivedAtMs <= monotonicNowMs());

    CHECK(QObject::disconnect(displayConnection));
    header.counter = 101;
    header.sequence = 0;
    CHECK(sender.send(encodeTrack(track, header)));
    StatusData status;
    status.state = 0x13;
    header.counter = 102;
    header.sequence = 1;
    CHECK(sender.send(encodeStatus(status, header)));
    CHECK(sender.send(QByteArray("invalid frame")));
    CHECK(waitUntil([&] { return observedTracks == 2 && statuses == 1 && errors == 1; }));
    CHECK(displayTracks == 1 && lastStatus.state == 0x13);
    CHECK(statusMeta.messageId == 0x3002 && statusMeta.counter == 102 && statusMeta.sequence == 1);
    CHECK(statusMeta.receivedAtMs >= before && statusMeta.receivedAtMs <= monotonicNowMs());

    CHECK(QMetaObject::invokeMethod(service, [&] {
        const bool accepted = service->setRetryPolicy(50, 2) &&
                              service->sendCommand(makeSimpleCommand(0x1003, 0, 9));
        service->stop();
        service->stop();
        const bool inactive = !service->isRunning();
        QMetaObject::invokeMethod(&observer, [&, accepted, inactive] {
            sendAccepted = accepted;
            stopped = inactive;
            workerPhaseFinished = true;
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection));
    CHECK(waitUntil([&] { return workerPhaseFinished && stops == 1 && commandDatagrams >= 1; }));
    CHECK(stopped && sendAccepted);
    CHECK(!waitUntil([&] { return commandDatagrams > 1; }, 200));

    UdpTransport secondPeer;
    CHECK(secondPeer.bind(local, 0));
    const auto secondPort = secondPeer.localPort();
    workerPhaseFinished = false;
    CHECK(QMetaObject::invokeMethod(service, [&, secondPort] {
        const bool ok = service->start(local, servicePort, local, secondPort);
        QMetaObject::invokeMethod(&observer, [&, ok] {
            restarted = ok;
            workerPhaseFinished = true;
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection));
    CHECK(waitUntil([&] { return workerPhaseFinished; }));
    CHECK(restarted);
    secondPeer.setPeer(local, servicePort);
    CHECK(secondPeer.send(encodeTrack(track, header)));
    CHECK(waitUntil([&] { return observedTracks == 3; }));
    CHECK(displayTracks == 1 && correctThread);
    if (app.arguments().contains(QStringLiteral("--soak"))) {
        CHECK(runSoak(*service, secondPeer, stops));
    } else {
        CHECK(QMetaObject::invokeMethod(service, &RadarService::stop, Qt::QueuedConnection));
        CHECK(waitUntil([&] { return stops == 2; }));
    }
    std::cout << "Queued signals, frame metadata, and service stop/restart passed.\n";
    return 0;
}
