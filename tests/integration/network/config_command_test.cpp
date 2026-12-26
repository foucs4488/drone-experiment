#include "radar_command_client.h"
#include "radar_service.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QEventLoop>
#include <QNetworkDatagram>
#include <QProcess>
#include <QSemaphore>
#include <QThread>
#include <QTimer>
#include <QUdpSocket>

#include <functional>
#include <iostream>
#include <vector>

namespace {

using namespace radar::network;
using radar::protocol::decodeFrame;
using radar::protocol::makeAck;
using radar::protocol::makeSimpleCommand;

const QHostAddress local(QHostAddress::LocalHost);

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::cerr << "Failed: " #condition " at line " << __LINE__ << '\n'; \
        return false; \
    } \
} while (false)

bool waitUntil(const std::function<bool()> &check, int timeoutMs = 2500) {
    if (check()) return true;
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (check()) loop.quit();
    });
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    poll.start(2);
    loop.exec();
    return check();
}

class Worker {
public:
    Worker() {
        const auto connection = QObject::connect(&thread_, &QThread::started, &thread_, [this] {
            service = new RadarService;
            QObject::connect(&thread_, &QThread::finished, service, &QObject::deleteLater);
            ready_.release();
        }, Qt::DirectConnection);
        thread_.start();
        if (!ready_.tryAcquire(1, 2000)) qFatal("Could not create RadarService on worker");
        QObject::disconnect(connection);
    }

    ~Worker() {
        thread_.quit();
        if (!thread_.wait(2000)) qFatal("Test worker did not finish");
    }

    bool start(quint16 peerPort, int timeout = 300, QHostAddress peer = local,
               quint16 localPort = 0) {
        bool started = false;
        QMetaObject::invokeMethod(service, [&] {
            started = service->setRetryPolicy(timeout, 3) && service->start(local, localPort, peer, peerPort);
            port = service->localPort();
        }, Qt::BlockingQueuedConnection);
        return started;
    }

    RadarService *service = nullptr;
    quint16 port = 0;

private:
    QSemaphore ready_;
    QThread thread_;
};

struct Results {
    explicit Results(RadarCommandClient &client) {
        QObject::connect(&client, &RadarCommandClient::commandUpdated, &receiver,
                         [this](const CommandResult &result) {
            onGuiThread = onGuiThread && QThread::currentThread() == receiver.thread();
            values.push_back(result);
        });
    }

    bool reached(CommandState state) const {
        return !values.empty() && values.back().state == state;
    }

    QObject receiver;
    std::vector<CommandResult> values;
    bool onGuiThread = true;
};

class FixtureProcess {
public:
    ~FixtureProcess() {
        if (process_.state() != QProcess::NotRunning) {
            process_.kill();
            process_.waitForFinished(2000);
        }
    }

    quint16 start(const QString &program, const QString &scenario) {
        process_.start(program, {"--port", "0", "--scenario", scenario});
        if (process_.waitForStarted(2000)) {
            QDeadlineTimer deadline(2000);
            while (!process_.canReadLine() && !deadline.hasExpired()) {
                if (!process_.waitForReadyRead(int(deadline.remainingTime()))) break;
            }
            const auto line = process_.readLine().trimmed();
            if (line.startsWith("READY ")) return line.mid(6).toUShort();
        }
        std::cerr << "Fixture failed to start: " << process_.errorString().toStdString()
                  << ' ' << process_.readAllStandardError().constData() << '\n';
        return 0;
    }

private:
    QProcess process_;
};

struct Scenario {
    const char *name;
    CommandState finalState;
    std::optional<qint8> ack;
    int retries;
    bool ackZeroExpected;
};

bool runFixtureCase(const QString &program, const Scenario &scenario) {
    FixtureProcess fixture;
    const auto peerPort = fixture.start(program, QString::fromLatin1(scenario.name));
    CHECK(peerPort != 0);

    Worker worker;
    RadarCommandClient client(worker.service);
    Results results(client);
    const auto unavailable = client.sendStandby();
    CHECK(!unavailable.accepted && unavailable.requestId && !unavailable.error.isEmpty());
    CHECK(unavailable.rejection == SubmitRejection::ServiceUnavailable);
    CHECK(worker.start(peerPort));
    const auto first = client.sendStandby();
    const auto duplicate = client.sendStandby();
    CHECK(first.accepted && first.requestId != 0 && first.error.isEmpty());
    CHECK(first.rejection == SubmitRejection::None && results.values.empty());
    CHECK(!duplicate.accepted && duplicate.requestId > first.requestId);
    CHECK(duplicate.rejection == SubmitRejection::Busy && !duplicate.error.isEmpty());
    CHECK(waitUntil([&] { return results.reached(scenario.finalState); }));
    CHECK(results.values.size() == (scenario.ackZeroExpected ? 3 : 2));
    CHECK(results.values.front().state == CommandState::Sending && !results.values.front().ackValue);
    for (const auto &result : results.values) {
        CHECK(result.requestId == first.requestId && result.command == CommandType::Standby);
    }
    CHECK(results.onGuiThread);
    if (scenario.ackZeroExpected) {
        CHECK(results.values[1].state == CommandState::ReceivedByRadar);
        CHECK(results.values[1].ackValue == 0);
    }
    const auto &final = results.values.back();
    CHECK(final.ackValue == scenario.ack && final.retryCount == scenario.retries);
    return true;
}

bool filtersAndStops() {
    QUdpSocket peer;
    QUdpSocket rogue;
    CHECK(peer.bind(local, 0) && rogue.bind(local, 0));
    Worker worker;
    CHECK(worker.start(peer.localPort(), 400));
    RadarCommandClient client(worker.service);
    Results results(client);
    const auto first = client.sendStandby();
    CHECK(first.accepted && waitUntil([&] { return peer.hasPendingDatagrams(); }));
    const auto packet = peer.receiveDatagram();
    const auto frame = decodeFrame(packet.data());
    CHECK(frame && frame->header.messageId == 0x1003);
    CHECK(frame->header.timestamp > 0 && frame->header.counter > 0);
    const auto seq = frame->header.sequence;
    const auto sendAck = [&](QUdpSocket &socket, quint16 id, quint8 sequence, qint8 value) {
        const auto bytes = makeAck(id, sequence, value);
        return !bytes.isEmpty() && socket.writeDatagram(bytes, local, worker.port) == bytes.size();
    };
    CHECK(sendAck(rogue, 0x1003, seq, 1));
    CHECK(sendAck(peer, 0x1004, seq, 1));
    CHECK(sendAck(peer, 0x1003, quint8(seq + 1), 1));
    CHECK(sendAck(peer, 0x1003, seq, 0));
    CHECK(waitUntil([&] { return results.reached(CommandState::ReceivedByRadar); }));
    CHECK(results.values.size() == 2);

    int stopCount = 0;
    QObject::connect(worker.service, &RadarService::serviceStopped, &results.receiver,
                     [&] { ++stopCount; }, Qt::QueuedConnection);
    CHECK(QMetaObject::invokeMethod(worker.service, &RadarService::stop, Qt::QueuedConnection));
    CHECK(waitUntil([&] { return stopCount == 1 && results.reached(CommandState::Cancelled); }));
    CHECK(results.values.size() == 3 && results.values.back().ackValue == 0);
    CHECK(results.values.back().requestId == first.requestId);
    CHECK(client.sendStandby().rejection == SubmitRejection::ServiceUnavailable);

    CHECK(worker.start(peer.localPort()));
    bool legacyAccepted = false;
    QMetaObject::invokeMethod(worker.service, [&] {
        legacyAccepted = worker.service->sendCommand(makeSimpleCommand(0x1003, 0, 90));
    }, Qt::BlockingQueuedConnection);
    CHECK(legacyAccepted);
    const auto conflict = client.sendStandby();
    CHECK(conflict.accepted && waitUntil([&] { return results.reached(CommandState::Busy); }));
    CHECK(results.values.size() == 4 && results.values.back().requestId == conflict.requestId);
    CHECK(waitUntil([&] { return peer.hasPendingDatagrams(); }));
    const auto legacyFrame = decodeFrame(peer.receiveDatagram().data());
    CHECK(legacyFrame && legacyFrame->header.sequence == 90);
    CHECK(sendAck(peer, 0x1003, 90, 1));

    // Queue stop ahead of a request which the GUI accepted for the old session.
    QSemaphore gateEntered;
    QSemaphore continueWorker;
    QMetaObject::invokeMethod(worker.service, [&] {
        gateEntered.release();
        continueWorker.acquire();
    }, Qt::QueuedConnection);
    if (!gateEntered.tryAcquire(1, 2000)) qFatal("Test worker did not enter the gate");
    const bool queuedStop = QMetaObject::invokeMethod(worker.service, &RadarService::stop, Qt::QueuedConnection);
    const auto retiring = client.sendStandby();
    continueWorker.release();
    CHECK(queuedStop && retiring.accepted);
    CHECK(waitUntil([&] { return stopCount == 2 && results.reached(CommandState::Cancelled); }));
    CHECK(results.values.size() == 5 && results.values.back().requestId == retiring.requestId);

    CHECK(worker.start(peer.localPort()));
    const auto next = client.sendStandby();
    CHECK(next.accepted && waitUntil([&] { return peer.hasPendingDatagrams(); }));
    const auto resumed = decodeFrame(peer.receiveDatagram().data());
    CHECK(resumed && resumed->header.sequence != seq && resumed->header.sequence != 90);
    CHECK(sendAck(peer, 0x1003, resumed->header.sequence, 1));
    CHECK(waitUntil([&] { return results.reached(CommandState::Succeeded); }));
    CHECK(results.values.size() == 7 && results.values.back().requestId == next.requestId);
    return true;
}

bool reportsTransportError() {
    Worker worker;
    CHECK(worker.start(42031, 300, QHostAddress::LocalHostIPv6));
    RadarCommandClient client(worker.service);
    Results results(client);
    const auto first = client.sendStandby();
    CHECK(first.accepted && waitUntil([&] { return results.reached(CommandState::TransportError); }));
    const auto &final = results.values.back();
    CHECK(results.values.size() == 2 && final.retryCount == 0 && !final.ackValue);
    CHECK(final.requestId == first.requestId && !final.error.isEmpty());
    return true;
}

bool ignoresOldAckAfterSamePortRecreation(bool gracefulStop) {
    QUdpSocket peer;
    CHECK(peer.bind(local, 0));
    quint16 localPort = 0;
    quint8 oldSequence = 0;
    RequestId oldId = 0;
    {
        Worker worker;
        CHECK(worker.start(peer.localPort(), 2000));
        localPort = worker.port;
        RadarCommandClient client(worker.service);
        Results results(client);
        const auto request = client.sendStandby();
        CHECK(request.accepted && waitUntil([&] { return peer.hasPendingDatagrams(); }));
        oldId = request.requestId;
        const auto frame = decodeFrame(peer.receiveDatagram().data());
        CHECK(frame && frame->header.messageId == 0x1003);
        oldSequence = frame->header.sequence;
        if (gracefulStop) {
            CHECK(QMetaObject::invokeMethod(worker.service, &RadarService::stop, Qt::QueuedConnection));
            CHECK(waitUntil([&] { return results.reached(CommandState::Cancelled); }));
        }
    }

    Worker replacement;
    CHECK(replacement.start(peer.localPort(), 2000, local, localPort));
    RadarCommandClient client(replacement.service);
    Results results(client);
    const auto request = client.sendStandby();
    CHECK(request.accepted && request.requestId != oldId);
    CHECK(waitUntil([&] { return peer.hasPendingDatagrams(); }));
    const auto frame = decodeFrame(peer.receiveDatagram().data());
    CHECK(frame && frame->header.sequence != oldSequence);
    const auto oldAck = makeAck(0x1003, oldSequence, 1);
    CHECK(peer.writeDatagram(oldAck, local, localPort) == oldAck.size());
    CHECK(!waitUntil([&] { return results.reached(CommandState::Succeeded); }, 75));
    const auto newAck = makeAck(0x1003, frame->header.sequence, 1);
    CHECK(peer.writeDatagram(newAck, local, localPort) == newAck.size());
    CHECK(waitUntil([&] { return results.reached(CommandState::Succeeded); }));
    CHECK(results.values.size() == 2 && results.values.back().requestId == request.requestId);
    return true;
}

bool skipsCoolingSequencesAtWrap() {
    QUdpSocket peer;
    CHECK(peer.bind(local, 0));
    UdpTransport sender;
    CHECK(sender.bind(local, 0));
    sender.setPeer(local, peer.localPort());
    CommandManager manager(sender);
    CHECK(manager.setRetryPolicy(30000, 0));
    QString error;
    CHECK(manager.start(makeSimpleCommand(0x1003, 0, 0), &error));
    const auto nextFrame = [&]() {
        if (!peer.hasPendingDatagrams()) peer.waitForReadyRead(1000);
        return decodeFrame(peer.receiveDatagram().data());
    };
    const auto first = nextFrame();
    CHECK(first && first->header.sequence == 0);
    manager.acceptAck({0x1003, 0, 1});
    for (int sequence = 1; sequence <= 255; ++sequence) {
        CHECK(manager.startStandby({}, &error) == CommandManager::StandbyStart::Started);
        const auto frame = nextFrame();
        CHECK(frame && frame->header.sequence == sequence);
        manager.acceptAck({0x1003, quint8(sequence), 1});
    }
    CHECK(manager.startStandby({}, &error) == CommandManager::StandbyStart::Busy);
    CHECK(!peer.hasPendingDatagrams());
    return true;
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (app.arguments().size() != 2) return 2;
    const Scenario scenarios[] = {
        {"ack0", CommandState::ResultUnconfirmed, 0, 0, true},
        {"ack0-success", CommandState::Succeeded, 1, 0, true},
        {"ack-fail", CommandState::Failed, -1, 0, false},
        {"ack0-only", CommandState::ResultUnconfirmed, 0, 0, true},
        {"no-ack", CommandState::Timeout, {}, 3, false},
        {"retry-success", CommandState::Succeeded, 1, 1, false},
    };
    for (const auto &scenario : scenarios) {
        if (!runFixtureCase(app.arguments().last(), scenario)) {
            std::cerr << "Scenario: " << scenario.name << '\n';
            return 1;
        }
    }
    if (!filtersAndStops() || !reportsTransportError() ||
        !ignoresOldAckAfterSamePortRecreation(true) || !ignoresOldAckAfterSamePortRecreation(false) ||
        !skipsCoolingSequencesAtWrap()) return 1;
    std::cout << "Standby, ACK filtering, service recreation and sequence wrap tests passed.\n";
    return 0;
}
