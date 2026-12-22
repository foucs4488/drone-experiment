#pragma once

#include "command_manager.h"
#include "frame_meta.h"
#include <atomic>
#include <functional>
#include <memory>

namespace radar::network {
// Draft adapter for the simulation endpoints. Application model mapping still
// needs agreement with the other module owners.
class RadarService : public QObject {
    Q_OBJECT

public:
    // Create and call the service in the thread that owns its socket and timer.
    explicit RadarService(QObject *parent = nullptr);
    ~RadarService() override;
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
    bool isRunning() const { return !stopPending_ && localPort() != 0 && peerPort_ != 0; }

    // Keep the legacy data callbacks until the display adapter has migrated.
    std::function<void(const protocol::TrackData &)> onTrack;
    std::function<void(const protocol::StatusData &)> onStatus;
    std::function<void(const protocol::Frame &)> onCommand;
    std::function<void(CommandManager::State)> onCommandState;
    std::function<void(const QString &)> onError;

public slots:
    // Stop requests coalesce until serviceStopped() acknowledges completion.
    void stop();

signals:
    void trackReceived(const radar::protocol::TrackData &data, const radar::network::FrameMeta &meta);
    void statusReceived(const radar::protocol::StatusData &data, const radar::network::FrameMeta &meta);
    void errorOccurred(const QString &error);
    void serviceStopped();

private:
    friend class RadarCommandClient;
    Q_SIGNAL void commandUpdated(radar::network::CommandResult result);
    Q_SIGNAL void commandSessionStopped(quint64 session);
    void submitCommand(radar::network::CommandType type, quint64 requestId, quint64 session);
    void receive(const QByteArray &bytes, const QHostAddress &source, quint16 port);
    void reportError(const QString &error);
    void finishDispatch();
    void queueStopCompletion();
    void completeStop();
    bool canSend(QString *error) const;
    UdpTransport transport_;
    CommandManager commands_;
    quint32 ackCounter_ = 0;
    QHostAddress peer_;
    quint16 peerPort_=0;
    // Odd while ready. Retired epochs distinguish queued requests after a restart.
    const std::shared_ptr<std::atomic<quint64>> commandSession_ =
        std::make_shared<std::atomic<quint64>>(0);
    quint64 sessionGeneration_ = 0;
    quint64 stoppingCommandSession_ = 0;
    int dispatchDepth_ = 0;
    bool stopPending_ = false;
};
}

Q_DECLARE_METATYPE(radar::protocol::TrackData)
Q_DECLARE_METATYPE(radar::protocol::StatusData)
