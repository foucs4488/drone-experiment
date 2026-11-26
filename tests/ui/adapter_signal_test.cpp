// S1.5 验收测试（契约 v0.4 阶段一）：
//   T1 双订阅：adapter + 旁路订阅者同时收到数据（不再互相顶掉）
//   T2 解绑：detach 后新数据不进 adapter；解绑前已排队、尚未投递的旧消息被绑定编号过滤
//   T3 反复关窗：start → 收 10 帧 → close（detach + shutdown）循环 20 次，每次停止确认 < 1 s
//
// 运行方式：ctest 用例 `ui_adapter_signals`（QT_QPA_PLATFORM=offscreen），
// 也可手动运行 `adapter_signal_test.exe`（会打印每轮停止耗时）。

#include "radar_data_adapter.h"
#include "radar_protocol.h"
#include "radar_service.h"
#include "radar_service_host.h"
#include "udp_transport.h"

#include <QApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <functional>
#include <iostream>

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

QByteArray encodeTrack(quint16 id, quint32 counter, quint8 sequence) {
    radar::protocol::FrameHeader header;
    header.counter = counter;
    header.sequence = sequence;
    header.timestamp = static_cast<quint64>(counter) * 1000;
    return radar::protocol::encodeTrack(makeTrack(id), header);
}

int runT1T2() {
    const QHostAddress local(QHostAddress::LocalHost);
    radar::network::UdpTransport sender;
    CHECK(sender.bind(local, 0));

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
    int adapterStatuses = 0;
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

    // T2b：解绑前已排队的旧消息——发送后立刻（同一轮事件循环内）detach，
    // 排队中的旧帧必须被绑定编号过滤，不得更新界面。
    const int beforeReattach = adapterTracks;
    adapter.attach(service);
    CHECK(sender.send(encodeTrack(300, 20, 20)));
    adapter.detach(); // 不等事件循环
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    QThread::msleep(5);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    CHECK(adapterTracks == beforeReattach);
    CHECK(spyTracks == 8);
    std::cout << "T2b pass: stale queued frame filtered (adapter=" << adapterTracks << ")\n";

    adapter.detach();
    host.shutdown();
    CHECK(waitUntil([&] { return down && host.state() == RadarServiceHost::State::Stopped; }));
    std::cout << "T1/T2 pass.\n";
    return 0;
}

int runT3() {
    const QHostAddress local(QHostAddress::LocalHost);
    radar::network::UdpTransport sender;
    CHECK(sender.bind(local, 0));

    RadarDataAdapter adapter;
    int adapterTracks = 0;
    QObject::connect(&adapter, &RadarDataAdapter::trackArrived, &adapter,
                     [&](const TrackItem &) { ++adapterTracks; }, Qt::QueuedConnection);

    qint64 maxStopMs = 0;
    int cycles = 0;
    for (int cycle = 1; cycle <= 20; ++cycle) {
        RadarServiceHost host;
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

        // 关窗动作：等价于 closeEvent 里 detach + shutdown（真实窗口关闭由联调 T3 覆盖）。
        adapter.detach();
        QElapsedTimer clock;
        clock.start();
        host.shutdown();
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
    std::cout << "T3 pass: " << cycles << " close cycles, max stop=" << maxStopMs << " ms\n";
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    std::cout << "platform=" << QGuiApplication::platformName().toStdString() << '\n';
    if (runT1T2() != 0) {
        return 1;
    }
    if (runT3() != 0) {
        return 1;
    }
    std::cout << "T1/T2/T3 all passed.\n";
    return 0;
}
