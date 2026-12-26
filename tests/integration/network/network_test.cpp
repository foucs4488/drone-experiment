#include "udp_transport.h"
#include "command_manager.h"
#include "radar_protocol.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>
#include <iostream>

#define CHECK(x) do { if(!(x)) { std::cerr << "Failed: " #x << " at line " << __LINE__ << '\n'; return 1; } } while(false)
using namespace radar;
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    network::UdpTransport client,server;
    QString err;
    CHECK(client.bind(QHostAddress::LocalHost,0,&err));
    CHECK(server.bind(QHostAddress::LocalHost,0,&err));
    client.setPeer(QHostAddress::LocalHost,server.localPort());
    server.setPeer(QHostAddress::LocalHost,client.localPort());
    network::CommandManager manager(client);
    // Leave headroom for loopback event delivery on loaded Windows runners.
    // The test still requires exactly one retransmission before the ACK.
    CHECK(manager.setRetryPolicy(150,2));
    CHECK(!manager.start(protocol::makeQuery(0x2012,1),&err));
    int count=0; bool succeeded=false; QEventLoop loop;
    QTimer watchdog;
    watchdog.setSingleShot(true);
    QObject::connect(&watchdog, &QTimer::timeout, &loop, &QEventLoop::quit);
    const auto waitForResponse = [&] {
        watchdog.start(3000);
        loop.exec();
        watchdog.stop();
    };
    int firstSequence = -1, retrySequence = -1;
    server.onDatagram=[&](const QByteArray &data,const QHostAddress &,quint16) {
        ++count; auto f=protocol::decodeFrame(data); if (!f) return;
        if (count == 1) firstSequence = f->header.sequence;
        if (count == 2) {
            retrySequence = f->header.sequence;
            server.send(protocol::makeAck(f->header.messageId, quint8(firstSequence), -1));
            server.send(protocol::makeAck(f->header.messageId, f->header.sequence, 1));
        }
    };
    client.onDatagram=[&](const QByteArray &data,const QHostAddress &address,quint16 port) {
        if(address!=QHostAddress::LocalHost || port!=server.localPort()) return;
        auto f=protocol::decodeFrame(data); if(!f) return;
        auto ack=protocol::parseAck(*f); if(ack) manager.acceptAck(*ack);
    };
    manager.onState=[&](network::CommandManager::State s) { if(s==network::CommandManager::State::Succeeded) { succeeded=true; loop.quit(); } };
    CHECK(manager.start(protocol::makeSimpleCommand(0x1003,0,7),&err));
    waitForResponse();
    CHECK(succeeded && count==2 && !manager.pending());
    CHECK(firstSequence == 7 && retrySequence == 8);
    CHECK(!manager.start(protocol::makeSimpleCommand(0x1003, 0, 8), &err));
    CHECK(!manager.start(protocol::makeSimpleCommand(0x1003, 0, 7), &err));
    CHECK(!err.isEmpty());
    count=0; bool timedOut=false;
    server.onDatagram=[&](const QByteArray &,const QHostAddress &,quint16){++count;};
    manager.onState=[&](network::CommandManager::State s) { if(s==network::CommandManager::State::TimedOut) {timedOut=true;loop.quit();} };
    CHECK(manager.start(protocol::makeSimpleCommand(0x1004,1,20),&err));
    manager.acceptAck(protocol::CommandAck{0x1004,21,1}); CHECK(manager.pending());
    waitForResponse();
    CHECK(timedOut && count==3 && !manager.pending());
    count=0; int received=0; timedOut=false;
    server.onDatagram=[&](const QByteArray &data,const QHostAddress &,quint16){
        ++count; auto f=protocol::decodeFrame(data); if(f) server.send(protocol::makeAck(f->header.messageId,f->header.sequence,0));
    };
    manager.onState=[&](network::CommandManager::State s) {
        if(s==network::CommandManager::State::Received) ++received;
        if(s==network::CommandManager::State::TimedOut) {timedOut=true;loop.quit();}
    };
    CHECK(manager.start(protocol::makeSimpleCommand(0x1008,1,10),&err));
    waitForResponse();
    CHECK(received==1 && timedOut && count==1 && !manager.pending());
    using State = network::CommandManager::State;
    bool failed = false;
    manager.onState = [&](State state) { failed = state == State::Failed; };
    CHECK(manager.start(protocol::makeSimpleCommand(0x1003, 0, 11), &err));
    manager.acceptAck(protocol::CommandAck{0x1003, 7, 1});
    manager.acceptAck(protocol::CommandAck{0x1004, 11, 1});
    manager.acceptAck(protocol::CommandAck{0x1003, 9, 2});
    manager.acceptAck(protocol::CommandAck{0x1004, 11, -2});
    CHECK(manager.pending() && !failed);
    manager.acceptAck(protocol::CommandAck{0x1003, 11, -1});
    CHECK(!manager.pending() && failed);
    // Section 3.2 specifies signed int8 status, including codes other than +/-1.
    for (int value : {-128, -2, 2, 127}) {
        bool terminal = false;
        manager.onState = [&](State state) {
            terminal = state == (value < 0 ? State::Failed : State::Succeeded);
        };
        const auto seq = quint8(50 + value);
        CHECK(manager.start(protocol::makeSimpleCommand(0x1003, 0, seq), &err));
        manager.acceptAck({0x1003, seq, qint8(value)});
        CHECK(!manager.pending() && terminal);
    }
    std::cout << "UDP and retry checks passed\n"; return 0;
}
