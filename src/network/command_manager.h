#pragma once

#include "udp_transport.h"
#include "radar_protocol.h"
#include "radar_command_types.h"
#include <QTimer>
#include <functional>
#include <optional>

namespace radar::network {
// One outstanding command avoids sequence reuse while a command is pending.
class CommandManager : public QObject {
public:
    enum class State { Received, Succeeded, Failed, TimedOut, TransportError };
    enum class StartResult { Started, Busy, TransportError };
    using StandbyStart = StartResult;
    using Report = std::function<void(CommandState, std::optional<qint8>, int, const QString &)>;
    explicit CommandManager(UdpTransport &transport, QObject *parent = nullptr);
    ~CommandManager() override;
    bool setRetryPolicy(int timeoutMs, int retries);
    bool start(const QByteArray &command, QString *error = nullptr);
    StandbyStart startStandby(Report report, QString *error);
    StartResult startSimple(CommandType type, Report report, QString *error);
    void cancelPending();
    // Caller must check sender endpoint before forwarding an ACK.
    void acceptAck(const protocol::CommandAck &ack);
    bool pending() const { return pending_.has_value() || sending_; }
    std::function<void(State)> onState;
private:
    struct Pending {
        QByteArray bytes;
        quint16 id;
        quint8 seq;
        int retries = 0;
        std::optional<qint8> ack;
        Report report;
        std::function<void()> releaseSequence;
        bool managed = false;
    };
    bool startReserved(Pending command, QString *error);
    bool transmit(const QByteArray &command, QString *error);
    void timeout();
    void finish(CommandState state, std::optional<State> legacy, const QString &error = {});
    UdpTransport &transport_;
    QTimer timer_;
    std::optional<Pending> pending_;
    int timeoutMs_ = 1000;
    int retries_ = 3;
    quint8 nextSequence_ = 0;
    quint32 commandCounter_ = 0;
    bool sending_ = false;
};
}
