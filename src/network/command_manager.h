#pragma once

#include "udp_transport.h"
#include "radar_protocol.h"
#include <QElapsedTimer>
#include <QTimer>
#include <array>
#include <functional>
#include <optional>

namespace radar::network {
// One outstanding command avoids sequence reuse while a command is pending.
class CommandManager : public QObject {
public:
    enum class State { Received, Succeeded, Failed, TimedOut, TransportError };
    explicit CommandManager(UdpTransport &transport, QObject *parent = nullptr);
    bool setRetryPolicy(int timeoutMs, int retries);
    bool start(const QByteArray &command, QString *error = nullptr);
    void cancelPending();
    // Caller must check sender endpoint before forwarding an ACK.
    void acceptAck(const protocol::CommandAck &ack);
    bool pending() const { return pending_.has_value(); }
    std::function<void(State)> onState;
private:
    struct Pending { QByteArray bytes; quint16 id; quint8 seq; int retriesLeft; bool received = false; };
    void timeout();
    void finish(State state);
    UdpTransport &transport_;
    QTimer timer_;
    QElapsedTimer clock_;
    std::array<qint64, 256> sequenceReusableAt_{};
    std::optional<Pending> pending_;
    int timeoutMs_ = 1000;
    int retries_ = 3;
};
}
