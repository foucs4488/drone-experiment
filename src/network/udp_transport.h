#pragma once

#include <QHostAddress>
#include <QObject>
#include <QUdpSocket>
#include <functional>

namespace radar::network {
class UdpTransport : public QObject {
public:
    explicit UdpTransport(QObject *parent = nullptr);
    bool bind(const QHostAddress &address, quint16 port, QString *error = nullptr);
    void close();
    void setPeer(const QHostAddress &address, quint16 port);
    bool send(const QByteArray &data, QString *error = nullptr);
    quint16 localPort() const;
    const QHostAddress &peerAddress() const { return peer_; }
    quint16 peerPort() const { return peerPort_; }
    std::function<void(const QByteArray &, const QHostAddress &, quint16)> onDatagram;
    std::function<void(const QString &)> onError;
private:
    void drainDatagrams();
    void scheduleDrain();

    QUdpSocket socket_;
    QHostAddress peer_;
    quint16 peerPort_ = 0;
    quint64 socketGeneration_ = 0;
    bool draining_ = false;
    bool drainQueued_ = false;
};
}
