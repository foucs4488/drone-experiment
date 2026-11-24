#include "radar_service.h"

namespace radar::network {
RadarService::RadarService(QObject *parent) : QObject(parent), commands_(transport_) {
    transport_.onDatagram=[this](const QByteArray &b,const QHostAddress &a,quint16 p){receive(b,a,p);};
    transport_.onError=[this](const QString &e){if(onError) onError(e);};
    commands_.onState=[this](CommandManager::State s){if(onCommandState) onCommandState(s);};
}
bool RadarService::start(const QHostAddress &local,quint16 localPort,const QHostAddress &peer,quint16 port,QString *error) {
    if(peer.isNull() || port==0) {if(error) *error="peer not configured";return false;}
    return bind(local, localPort, error) && configurePeer(peer, port, error);
}

bool RadarService::bind(const QHostAddress &localAddress, quint16 localPort, QString *error) {
    return transport_.bind(localAddress, localPort, error);
}

bool RadarService::configurePeer(const QHostAddress &address, quint16 port, QString *error) {
    if (error) {
        error->clear();
    }
    if (localPort() == 0 || peerPort_ != 0 || address.isNull() || port == 0) {
        if (error) {
            *error = QStringLiteral("bind first and configure one valid peer");
        }
        return false;
    }
    peer_ = address;
    peerPort_ = port;
    transport_.setPeer(address, port);
    return true;
}
bool RadarService::sendCommand(const QByteArray &f,QString *error) { return commands_.start(f,error); }
bool RadarService::sendAck(quint16 id,quint8 seq,qint8 result,QString *error) {
    const auto bytes=protocol::makeAck(id,seq,result,error); return !bytes.isEmpty() && transport_.send(bytes,error);
}
bool RadarService::sendTrack(const protocol::TrackData &v,const protocol::FrameHeader &h,QString *error) {
    const auto bytes=protocol::encodeTrack(v,h,error); return !bytes.isEmpty() && transport_.send(bytes,error);
}
bool RadarService::sendStatus(const protocol::StatusData &v,const protocol::FrameHeader &h,QString *error) {
    const auto bytes=protocol::encodeStatus(v,h,error); return !bytes.isEmpty() && transport_.send(bytes,error);
}
void RadarService::receive(const QByteArray &bytes,const QHostAddress &source,quint16 port) {
    if(source!=peer_ || port!=peerPort_) {if(onError) onError("datagram from unexpected peer");return;}
    QString error; auto f=protocol::decodeFrame(bytes,&error);
    if(!f) {if(onError) onError(error);return;}
    switch(f->header.messageId) {
    case 0x3001: {auto v=protocol::parseTrack(*f,&error); if(v) {if(onTrack) onTrack(*v);} else if(onError) onError(error); break;}
    case 0x3002: {auto v=protocol::parseStatus(*f,&error); if(v) {if(onStatus) onStatus(*v);} else if(onError) onError(error); break;}
    case 0xf000: {auto v=protocol::parseAck(*f,&error); if(v) commands_.acceptAck(*v); else if(onError) onError(error); break;}
    case 0x1003: case 0x1004: case 0x1005: case 0x1008: case 0xf001:
        if(protocol::isSupportedCommand(*f,&error)) {if(onCommand) onCommand(*f);} else if(onError) onError(error);
        break;
    default: if(onError) onError("unsupported inbound message id");
    }
}
}
