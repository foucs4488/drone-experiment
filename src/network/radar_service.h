#pragma once

#include "command_manager.h"
#include <functional>

namespace radar::network {
// Draft adapter for the simulation endpoints. Application model mapping still
// needs agreement with the other module owners.
class RadarService : public QObject {
public:
    explicit RadarService(QObject *parent = nullptr);
    bool bind(const QHostAddress &localAddress, quint16 localPort, QString *error = nullptr);
    bool configurePeer(const QHostAddress &peerAddress, quint16 peerPort, QString *error = nullptr);
    bool start(const QHostAddress &localAddress, quint16 localPort,
               const QHostAddress &peerAddress, quint16 peerPort, QString *error = nullptr);
    bool sendCommand(const QByteArray &frame, QString *error = nullptr);
    bool setRetryPolicy(int timeoutMs, int retries) { return commands_.setRetryPolicy(timeoutMs,retries); }
    bool sendAck(quint16 commandId, quint8 sequence, qint8 result, QString *error = nullptr);
    bool sendTrack(const protocol::TrackData &track, const protocol::FrameHeader &header, QString *error = nullptr);
    bool sendStatus(const protocol::StatusData &status, const protocol::FrameHeader &header, QString *error = nullptr);
    quint16 localPort() const { return transport_.localPort(); }
    std::function<void(const protocol::TrackData &)> onTrack;
    std::function<void(const protocol::StatusData &)> onStatus;
    std::function<void(const protocol::Frame &)> onCommand;
    std::function<void(CommandManager::State)> onCommandState;
    std::function<void(const QString &)> onError;
private:
    void receive(const QByteArray &bytes, const QHostAddress &source, quint16 port);
    UdpTransport transport_;
    CommandManager commands_;
    QHostAddress peer_;
    quint16 peerPort_=0;
};
}
