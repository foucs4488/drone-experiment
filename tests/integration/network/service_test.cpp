#include "radar_service.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>
#include <iostream>

#define CHECK(x) do { if(!(x)) { std::cerr << "Failed: " #x << " at line " << __LINE__ << '\n'; return 1; } } while(false)
using namespace radar;
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv); network::UdpTransport server,impostor; network::RadarService client;
    QString err; CHECK(server.bind(QHostAddress::LocalHost,0,&err)); CHECK(impostor.bind(QHostAddress::LocalHost,0,&err));
    CHECK(client.start(QHostAddress::LocalHost,0,QHostAddress::LocalHost,server.localPort(),&err));
    server.setPeer(QHostAddress::LocalHost,client.localPort()); impostor.setPeer(QHostAddress::LocalHost,client.localPort());
    int errors=0,tracks=0,statuses=0; QEventLoop loop;
    QTimer watchdog;
    watchdog.setSingleShot(true);
    QObject::connect(&watchdog, &QTimer::timeout, &loop, &QEventLoop::quit);
    const auto waitForResponse = [&] {
        watchdog.start(1000);
        loop.exec();
        watchdog.stop();
    };
    client.onError=[&](const QString &){++errors;};
    client.onTrack=[&](const protocol::TrackData &v){if(v.trackId==42 || v.trackId==43) ++tracks; if(errors && tracks==2 && statuses) loop.quit();};
    client.onStatus=[&](const protocol::StatusData &v){if(v.state==0x14) ++statuses; if(errors && tracks==2 && statuses) loop.quit();};
    protocol::TrackData data; data.trackId=42;
    CHECK(impostor.send(protocol::encodeTrack(data,{}),&err));
    QTimer::singleShot(30,[&]{
        server.send(protocol::encodeTrack(data,{})); data.trackId=43;
        server.send(protocol::encodeTrack(data,{})); protocol::StatusData status; status.state=0x14;
        server.send(protocol::encodeStatus(status,{}));
    });
    waitForResponse();
    CHECK(errors>=1 && tracks==2 && statuses==1);
    bool succeeded=false;
    client.onCommandState=[&](network::CommandManager::State s){if(s==network::CommandManager::State::Succeeded){succeeded=true;loop.quit();}};
    server.onDatagram=[&](const QByteArray &b,const QHostAddress &,quint16){
        auto f=protocol::decodeFrame(b); if(f && protocol::isSupportedCommand(*f)) server.send(protocol::makeAck(f->header.messageId,f->header.sequence,1));
    };
    CHECK(client.sendCommand(protocol::makeSimpleCommand(0x1004,1,11),&err));
    waitForResponse();
    CHECK(succeeded);
    bool commandReceived=false,ackReceived=false;
    client.onCommand=[&](const protocol::Frame &f){ commandReceived=true; client.sendAck(f.header.messageId,f.header.sequence,1); };
    server.onDatagram=[&](const QByteArray &b,const QHostAddress &,quint16){
        auto f=protocol::decodeFrame(b); if(!f) return; auto ack=protocol::parseAck(*f);
        if(ack && ack->commandId==0x1003 && ack->sequence==12 && ack->result==1) {ackReceived=true;loop.quit();}
    };
    CHECK(server.send(protocol::makeSimpleCommand(0x1003,0,12),&err));
    waitForResponse();
    CHECK(commandReceived && ackReceived);
    std::cout << "Service peer filtering and track checks passed\n"; return 0;
}
