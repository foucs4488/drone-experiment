#include "udp_transport.h"

#include <QNetworkDatagram>
#include <QScopedValueRollback>

namespace radar::network {
UdpTransport::UdpTransport(QObject *parent) : QObject(parent) {
    connect(&socket_, &QUdpSocket::readyRead, this, &UdpTransport::drainDatagrams);
    connect(&socket_, &QUdpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (onError) onError(socket_.errorString());
    });
}

void UdpTransport::drainDatagrams() {
    if (draining_ || drainQueued_ || socket_.state() != QAbstractSocket::BoundState) {
        return;
    }
    const QScopedValueRollback<bool> draining(draining_, true);
    const auto generation = socketGeneration_;
    constexpr int batchLimit = 32;
    for (int i = 0; i < batchLimit && generation == socketGeneration_ &&
                    socket_.hasPendingDatagrams(); ++i) {
        const auto datagram = socket_.receiveDatagram();
        if (!datagram.isValid()) {
            if (onError) {
                onError(socket_.errorString());
            }
            return;
        }
        if (onDatagram) {
            onDatagram(datagram.data(), datagram.senderAddress(), datagram.senderPort());
        }
    }
    if (socket_.state() == QAbstractSocket::BoundState && socket_.hasPendingDatagrams()) {
        scheduleDrain();
    }
}

void UdpTransport::scheduleDrain() {
    drainQueued_ = true;
    const auto generation = socketGeneration_;
    QMetaObject::invokeMethod(this, [this, generation] {
        // A queued continuation from a closed socket must not read its replacement.
        if (generation != socketGeneration_) {
            return;
        }
        drainQueued_ = false;
        drainDatagrams();
    }, Qt::QueuedConnection);
}

bool UdpTransport::bind(const QHostAddress &address, quint16 port, QString *error) {
    if (error) error->clear();
    if (socket_.state()!=QAbstractSocket::UnconnectedState) { if(error) *error="socket already bound"; return false; }
    if (!socket_.bind(address, port, QUdpSocket::DontShareAddress)) {
        if (error) {
            const bool busy = socket_.error() == QAbstractSocket::AddressInUseError;
            *error = (busy ? QStringLiteral("UDP %1:%2 已被占用，请关闭重复实例后重启")
                           : QStringLiteral("UDP %1:%2 绑定失败，请检查端口占用和权限"))
                         .arg(address.toString()).arg(port);
        }
        return false;
    }
    return true;
}

void UdpTransport::close() {
    ++socketGeneration_;
    drainQueued_ = false;
    peer_ = QHostAddress{};
    peerPort_ = 0;
    socket_.abort();
}

void UdpTransport::setPeer(const QHostAddress &address, quint16 port) { peer_=address; peerPort_=port; }
bool UdpTransport::send(const QByteArray &data, QString *error) {
    if (error) error->clear();
    if (peer_.isNull() || peerPort_==0) { if(error) *error="peer not configured"; return false; }
    if (data.isEmpty() || data.size()>65507) { if(error) *error="invalid UDP datagram size"; return false; }
    if (socket_.localAddress().protocol() == QAbstractSocket::IPv4Protocol) {
        bool ipv4Peer = false;
        (void)peer_.toIPv4Address(&ipv4Peer);
        if (!ipv4Peer) {
            if (error) *error = QStringLiteral("IPv6 destination on an IPv4 UDP socket");
            return false;
        }
    }
    if (socket_.writeDatagram(data,peer_,peerPort_)!=data.size()) { if(error) *error=socket_.errorString(); return false; }
    return true;
}
quint16 UdpTransport::localPort() const { return socket_.localPort(); }
}
