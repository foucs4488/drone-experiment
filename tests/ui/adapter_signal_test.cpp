// S1.5 验收测试（契约 v0.4 阶段一）：
//   T1 双订阅：adapter + 旁路订阅者同时收到数据（不再互相顶掉）
//   T2 解绑：detach 后新数据不进 adapter；解绑前已排队、尚未投递的旧消息被绑定编号过滤
//   T3 反复关窗：start → 收 10 帧 → close（detach + shutdown）循环 20 次，每次停止确认 < 1 s
//
// 运行方式：ctest 用例 `ui_adapter_signals`（QT_QPA_PLATFORM=offscreen），
// 原生窗口 T3/T4：`adapter_signal_test.exe --window -platform windows`。

#include "radar_data_adapter.h"
#include "radar_protocol.h"
#include "radar_service.h"
#include "radar_service_host.h"
#include "radar_view.h"
#include "udp_transport.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QSemaphore>
#include <QThread>
#include <QTimer>
#include <QWindow>

#include <algorithm>
#include <functional>
#include <iostream>
#include <memory>

namespace {
using radar::network::RadarService;
using radar::ui::RadarDataAdapter;
using radar::ui::RadarServiceHost;
using radar::ui::TrackItem;

#define CHECK(test) do {                                                        \
    if (!(test)) {                                                              \
        std::cerr << "Failed: " #test " at line " << __LINE__ << '\n';           \
        return 1;                                                               \
    }                                                                           \
} while (false)

bool waitUntil(const std::function<bool()> &check, int timeoutMs = 2000) {
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < timeoutMs) {
        if (check()) {
            return true;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return check();
}

radar::protocol::TrackData makeTrack(quint16 id) {
    radar::protocol::TrackData data;
    data.trackId = id;
    data.distance = 1000.0f;
    data.azimuth = 45.0f;
    return data;
}

QByteArray encodeTrack(quint16 id, quint32 counter, quint8 sequence, float azimuth = 45.0f) {
    radar::protocol::FrameHeader header;
    header.counter = counter;
    header.sequence = sequence;
    header.timestamp = static_cast<quint64>(counter) * 1000;
    auto track = makeTrack(id);
    track.azimuth = azimuth;
    return radar::protocol::encodeTrack(track, header);
}

class LoopbackWindow : public radar::ui::RadarView {
public:
    LoopbackWindow(RadarDataAdapter &adapter, RadarServiceHost &host) : adapter_(adapter), host_(host) {
        setWindowTitle(QStringLiteral("B-D UDP loopback"));
        resize(600, 600);
        connect(&adapter_, &RadarDataAdapter::trackArrived, this, [this](const TrackItem &track) {
            latestCounter_ = track.counter;
            lastArrivalMs_ = static_cast<qint64>(track.receivedAtMs);
            setProbes({QPointF(track.distance, track.azimuth)});
        });
    }

    quint32 paintedCounter() const { return paintedCounter_; }
    quint32 paintedUpdates() const { return paintedUpdates_; }
    qint64 timeSinceLastArrival() const { return radar::network::monotonicNowMs() - lastArrivalMs_; }

protected:
    void closeEvent(QCloseEvent *event) override {
        adapter_.detach();
        host_.shutdown();
        RadarView::closeEvent(event);
    }

    void paintEvent(QPaintEvent *event) override {
        RadarView::paintEvent(event);
        if (paintedCounter_ != latestCounter_) {
            paintedCounter_ = latestCounter_;
            ++paintedUpdates_;
        }
    }

private:
    RadarDataAdapter &adapter_;
    RadarServiceHost &host_;
    qint64 lastArrivalMs_ = 0;
    quint32 latestCounter_ = 0;
    quint32 paintedCounter_ = 0;
    quint32 paintedUpdates_ = 0;
};

int runT1T2() {
    const QHostAddress local(QHostAddress::LocalHost);
    radar::network::UdpTransport sender;
    CHECK(sender.bind(local, 0));

    QSemaphore oldTrackQueued;
    RadarServiceHost host;
    RadarService *service = nullptr;
    bool ready = false;
    bool down = false;
    QObject::connect(&host, &RadarServiceHost::serviceReady, [&](RadarService *svc) {
        service = svc;
        ready = true;
    });
    QObject::connect(&host, &RadarServiceHost::serviceDown, [&] { down = true; });

    CHECK(host.start(local, 0, local, sender.localPort()));
    CHECK(waitUntil([&] { return ready; }));
    CHECK(host.state() == RadarServiceHost::State::Running && service != nullptr);

    RadarDataAdapter adapter;
    int adapterTracks = 0;
    int spyTracks = 0;
    bool threadsOk = true;
    TrackItem lastTrack;
    quint64 wallBefore = static_cast<quint64>(QDateTime::currentMSecsSinceEpoch());

    // T1：双订阅——adapter 与旁路 spy 同时连同一服务。
    QObject spy;
    QObject::connect(&adapter, &RadarDataAdapter::trackArrived, &spy,
                     [&](const TrackItem &item) {
                         threadsOk &= QThread::currentThread() == adapter.thread();
                         lastTrack = item;
                         ++adapterTracks;
                     }, Qt::QueuedConnection);
    QObject::connect(service, &RadarService::trackReceived, &spy,
                     [&](const radar::protocol::TrackData &, const radar::network::FrameMeta &) {
                         threadsOk &= QThread::currentThread() == spy.thread();
                         ++spyTracks;
                     }, Qt::QueuedConnection);
    adapter.attach(service);

    sender.setPeer(local, service->localPort());
    CHECK(sender.send(encodeTrack(101, 1, 1)));
    CHECK(sender.send(encodeTrack(102, 2, 2)));
    CHECK(waitUntil([&] { return adapterTracks == 2 && spyTracks == 2; }));
    CHECK(threadsOk);
    CHECK(lastTrack.trackId == 102);
    CHECK(lastTrack.counter == 2 && lastTrack.sequence == 2);
    CHECK(lastTrack.receivedAtMs > 0);
    CHECK(lastTrack.receivedWallMs >= wallBefore);
    std::cout << "T1 pass: adapter=" << adapterTracks << " spy=" << spyTracks << '\n';

    // T2：解绑——detach 后新数据只进 spy，不进 adapter。
    adapter.detach();
    CHECK(!adapter.attached());
    for (int i = 0; i < 5; ++i) {
        CHECK(sender.send(encodeTrack(200 + i, 10 + i, 10 + i)));
    }
    CHECK(waitUntil([&] { return spyTracks == 7; }));
    CHECK(adapterTracks == 2);
    std::cout << "T2a pass: after detach adapter=" << adapterTracks << " spy=" << spyTracks << '\n';

    // Qt 按连接顺序分发信号。worker 确认时，adapter 的旧帧已入队，
    // GUI 仍在同步等待，不会提前处理这条消息。
    const int beforeReattach = adapterTracks;
    adapter.attach(service);
    const auto queuedMarker = QObject::connect(
        service, &RadarService::trackReceived, service,
        [&](const radar::protocol::TrackData &data, const radar::network::FrameMeta &) {
            if (data.trackId == 300) {
                oldTrackQueued.release();
            }
        }, Qt::DirectConnection);
    CHECK(sender.send(encodeTrack(300, 20, 20)));
    CHECK(oldTrackQueued.tryAcquire(1, 1000));
    QObject::disconnect(queuedMarker);
    adapter.detach();
    adapter.attach(service);
    CHECK(sender.send(encodeTrack(301, 21, 21)));
    CHECK(waitUntil([&] { return spyTracks == 9 && lastTrack.trackId == 301; }));
    CHECK(adapterTracks == beforeReattach + 1);
    std::cout << "T2b pass: queued old frame rejected after reattach; both subscribers got the new frame\n";

    adapter.detach();
    host.shutdown();
    CHECK(waitUntil([&] { return down && host.state() == RadarServiceHost::State::Stopped; }));
    std::cout << "T1/T2 pass.\n";
    return 0;
}

int runT3(bool realWindow = false) {
    const QHostAddress local(QHostAddress::LocalHost);
    radar::network::UdpTransport sender;
    CHECK(sender.bind(local, 0));

    RadarDataAdapter adapter;
    int adapterTracks = 0;
    QObject::connect(&adapter, &RadarDataAdapter::trackArrived, &adapter,
                     [&](const TrackItem &) { ++adapterTracks; }, Qt::QueuedConnection);

    qint64 maxStopMs = 0;
    qint64 maxArrivalToCloseMs = 0;
    int cycles = 0;
    for (int cycle = 1; cycle <= 20; ++cycle) {
        RadarServiceHost host;
        std::unique_ptr<LoopbackWindow> window;
        if (realWindow) {
            window = std::make_unique<LoopbackWindow>(adapter, host);
            window->show();
            CHECK(waitUntil([&] { return window->windowHandle() && window->windowHandle()->isExposed(); }));
        }
        RadarService *service = nullptr;
        bool ready = false;
        bool down = false;
        bool timedOut = false;
        QObject::connect(&host, &RadarServiceHost::serviceReady, [&](RadarService *svc) {
            service = svc;
            ready = true;
        });
        QObject::connect(&host, &RadarServiceHost::serviceDown, [&] { down = true; });
        QObject::connect(&host, &RadarServiceHost::shutdownTimedOut, [&] { timedOut = true; });

        CHECK(host.start(local, 0, local, sender.localPort()));
        CHECK(waitUntil([&] { return ready; }));
        adapter.attach(service);
        sender.setPeer(local, service->localPort());

        const int expected = adapterTracks + 10;
        for (int i = 0; i < 10; ++i) {
            CHECK(sender.send(encodeTrack(static_cast<quint16>(400 + cycle),
                                          static_cast<quint32>(cycle * 10 + i),
                                          static_cast<quint8>(i))));
        }
        CHECK(waitUntil([&] { return adapterTracks == expected; }));

        QElapsedTimer clock;
        clock.start();
        if (window) {
            const qint64 arrivalToCloseMs = window->timeSinceLastArrival();
            CHECK(arrivalToCloseMs <= 100);
            maxArrivalToCloseMs = std::max(maxArrivalToCloseMs, arrivalToCloseMs);
            CHECK(window->close());
        } else {
            adapter.detach();
            host.shutdown();
        }
        CHECK(waitUntil([&] { return down && host.state() == RadarServiceHost::State::Stopped; },
                        1000));
        const qint64 stopMs = clock.elapsed();
        CHECK(!timedOut);
        CHECK(stopMs < 1000);
        maxStopMs = std::max(maxStopMs, stopMs);
        CHECK(host.service() == nullptr);
        ++cycles;
    }
    CHECK(cycles == 20);
    std::cout << "T3 " << (realWindow ? "native window" : "offscreen lifecycle") << " pass: "
              << cycles << " close cycles, max stop=" << maxStopMs << " ms";
    if (realWindow) {
        std::cout << ", max last arrival to close=" << maxArrivalToCloseMs << " ms";
    }
    std::cout << '\n';
    return 0;
}

int runT4() {
    const QHostAddress local(QHostAddress::LocalHost);
    radar::network::UdpTransport sender;
    CHECK(sender.bind(local, 0));

    RadarServiceHost host;
    RadarDataAdapter adapter;
    LoopbackWindow window(adapter, host);
    bool ready = false;
    bool down = false;
    bool timedOut = false;
    QObject::connect(&host, &RadarServiceHost::serviceReady, [&](RadarService *service) {
        sender.setPeer(local, service->localPort());
        adapter.attach(service);
        ready = true;
    });
    QObject::connect(&host, &RadarServiceHost::serviceDown, [&] { down = true; });
    QObject::connect(&host, &RadarServiceHost::shutdownTimedOut, [&] { timedOut = true; });
    window.show();
    CHECK(host.start(local, 0, local, sender.localPort()));
    CHECK(waitUntil([&] { return ready && window.windowHandle() && window.windowHandle()->isExposed(); }));

    constexpr quint32 frameCount = 3000;
    quint32 sent = 0;
    bool sendOk = true;
    QTimer pacing;
    pacing.setTimerType(Qt::PreciseTimer);
    QObject::connect(&pacing, &QTimer::timeout, [&] {
        ++sent;
        sendOk = sender.send(encodeTrack(1, sent, static_cast<quint8>(sent),
                                         static_cast<float>(sent % 360)));
        if (!sendOk || sent == frameCount) {
            pacing.stop();
        }
    });
    QElapsedTimer run;
    run.start();
    pacing.start(20);
    CHECK(waitUntil([&] { return !pacing.isActive(); }, 65000));
    const qint64 runMs = run.elapsed();
    CHECK(sendOk && sent == frameCount && runMs >= 60000);
    CHECK(waitUntil([&] {
        return adapter.trackCount() == frameCount && window.paintedCounter() == frameCount;
    }));
    const quint32 received = adapter.trackCount();

    QElapsedTimer stop;
    stop.start();
    CHECK(window.close());
    CHECK(waitUntil([&] { return down; }, 1000));
    const qint64 stopMs = stop.elapsed();
    CHECK(!timedOut && stopMs < 1000 && host.state() == RadarServiceHost::State::Stopped);
    std::cout << "T4 50 Hz pass: duration=" << runMs << " ms, sent=" << sent
              << ", received=" << received << ", painted updates=" << window.paintedUpdates()
              << ", last painted counter=" << window.paintedCounter() << ", stop=" << stopMs << " ms\n";
    return 0;
}

int runShutdownWithoutGuiEvents() {
    const QHostAddress local(QHostAddress::LocalHost);
    radar::network::UdpTransport sender;
    CHECK(sender.bind(local, 0));

    for (const bool waitUntilRunning : {false, true}) {
        QElapsedTimer clock;
        {
            RadarServiceHost host;
            CHECK(host.start(local, 0, local, sender.localPort()));
            if (waitUntilRunning) {
                CHECK(waitUntil([&] { return host.state() == RadarServiceHost::State::Running; }));
            }
            clock.start();
        }
        CHECK(clock.elapsed() < 2000);
    }
    std::cout << "Shutdown regression pass: destruction during startup and while running\n";
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    std::cout << "platform=" << QGuiApplication::platformName().toStdString() << '\n';
    if (app.arguments().contains(QStringLiteral("--shutdown-regression"))) {
        return runShutdownWithoutGuiEvents();
    }
    if (app.arguments().contains(QStringLiteral("--window"))) {
        CHECK(QGuiApplication::platformName() == QStringLiteral("windows"));
        app.setQuitOnLastWindowClosed(false);
        return runT3(true) == 0 ? runT4() : 1;
    }
    if (runT1T2() != 0) {
        return 1;
    }
    if (runT3() != 0) {
        return 1;
    }
    if (runShutdownWithoutGuiEvents() != 0) {
        return 1;
    }
    std::cout << "T1/T2/T3 all passed.\n";
    return 0;
}
