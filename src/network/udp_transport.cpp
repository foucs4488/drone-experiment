#include "udp_transport.h"

#include <QNetworkDatagram>

namespace radar::network {
UdpTransport::UdpTransport(QObject *parent) : QObject(parent) {
    connect(&socket_, &QUdpSocket::readyRead, this, [this] {
        while (socket_.hasPendingDatagrams()) {
            const auto d = socket_.receiveDatagram();
            if (!d.isValid()) {
                if (onError) {
                    onError(socket_.errorString());
                }
                break;
            }
            if (onDatagram) onDatagram(d.data(), d.senderAddress(), d.senderPort());
        }
    });
    connect(&socket_, &QUdpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (onError) onError(socket_.errorString());
    });
}
bool UdpTransport::bind(const QHostAddress &address, quint16 port, QString *error) {
    if (error) error->clear();
    if (socket_.state()!=QAbstractSocket::UnconnectedState) { if(error) *error="socket already bound"; return false; }
    if (!socket_.bind(address,port)) { if(error) *error=socket_.errorString(); return false; }
    return true;
}
void UdpTransport::setPeer(const QHostAddress &address, quint16 port) { peer_=address; peerPort_=port; }
bool UdpTransport::send(const QByteArray &data, QString *error) {
    if (error) error->clear();
    if (peer_.isNull() || peerPort_==0) { if(error) *error="peer not configured"; return false; }
    if (data.isEmpty() || data.size()>65507) { if(error) *error="invalid UDP datagram size"; return false; }
    if (socket_.writeDatagram(data,peer_,peerPort_)!=data.size()) { if(error) *error=socket_.errorString(); return false; }
    return true;
}
quint16 UdpTransport::localPort() const { return socket_.localPort(); }
}
