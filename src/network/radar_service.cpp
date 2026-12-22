#include "radar_service.h"

#include <QDateTime>
#include <QScopeGuard>
#include <QThread>

namespace radar::network {
RadarService::RadarService(QObject *parent) : QObject(parent), commands_(transport_) {
    qRegisterMetaType<protocol::TrackData>();
    qRegisterMetaType<protocol::StatusData>();
    qRegisterMetaType<FrameMeta>();

    transport_.onDatagram=[this](const QByteArray &b,const QHostAddress &a,quint16 p){receive(b,a,p);};
    transport_.onError = [this](const QString &error) { reportError(error); };
    commands_.onState=[this](CommandManager::State s){if(onCommandState) onCommandState(s);};
}

RadarService::~RadarService() {
    const auto session = commandSession_->load();
    if (session % 2 != 0) {
        commandSession_->store(session + 1);
    }
}
bool RadarService::start(const QHostAddress &local,quint16 localPort,const QHostAddress &peer,quint16 port,QString *error) {
    if(peer.isNull() || port==0) {if(error) *error="peer not configured";return false;}
    return bind(local, localPort, error) && configurePeer(peer, port, error);
}

bool RadarService::bind(const QHostAddress &localAddress, quint16 localPort, QString *error) {
    if (stopPending_) {
        if (error) {
            *error = QStringLiteral("service is stopping");
        }
        return false;
    }
    return transport_.bind(localAddress, localPort, error);
}

bool RadarService::configurePeer(const QHostAddress &address, quint16 port, QString *error) {
    if (error) {
        error->clear();
    }
    if (stopPending_ || localPort() == 0 || peerPort_ != 0 || address.isNull() || port == 0) {
        if (error) {
            *error = QStringLiteral("bind first and configure one valid peer");
        }
        return false;
    }
    peer_ = address;
    peerPort_ = port;
    transport_.setPeer(address, port);
    ++(*commandSession_);
    return true;
}
bool RadarService::canSend(QString *error) const {
    if (isRunning()) {
        return true;
    }
    if (error) {
        *error = QStringLiteral("service is not running");
    }
    return false;
}

bool RadarService::sendCommand(const QByteArray &frame, QString *error) {
    return canSend(error) && commands_.start(frame, error);
}

void RadarService::submitCommand(CommandType type, quint64 requestId, quint64 session) {
    const auto report = [this, type, requestId](CommandState state, std::optional<qint8> ack,
                                          int retries, const QString &error) {
        emit commandUpdated({requestId, type, state, ack, retries, error});
    };
    if (session != commandSession_->load() || !isRunning()) {
        report(CommandState::Cancelled, {}, 0, QStringLiteral("service stopped"));
        return;
    }
    if (commands_.pending()) {
        report(CommandState::Busy, {}, 0, QStringLiteral("command already pending"));
        return;
    }
    ++dispatchDepth_;
    const auto dispatch = qScopeGuard([this] { finishDispatch(); });
    report(CommandState::Sending, {}, 0, {});
    QString error;
    const auto started = commands_.startSimple(type, report, &error);
    if (session != commandSession_->load()) {
        if (started == CommandManager::StartResult::Started) {
            commands_.cancelPending();
        } else {
            report(CommandState::Cancelled, {}, 0, QStringLiteral("service stopped"));
        }
    } else if (started == CommandManager::StartResult::Busy) {
        report(CommandState::Busy, {}, 0, error);
    } else if (started == CommandManager::StartResult::TransportError) {
        report(CommandState::TransportError, {}, 0, error);
    }
}
bool RadarService::sendAck(quint16 id,quint8 seq,qint8 result,QString *error) {
    if (!canSend(error)) return false;
    const auto bytes = protocol::makeAck(id, seq, result, error,
                                         {quint64(QDateTime::currentMSecsSinceEpoch()), ++ackCounter_});
    return !bytes.isEmpty() && transport_.send(bytes, error);
}
bool RadarService::sendTrack(const protocol::TrackData &v,const protocol::FrameHeader &h,QString *error) {
    if (!canSend(error)) return false;
    const auto bytes=protocol::encodeTrack(v,h,error); return !bytes.isEmpty() && transport_.send(bytes,error);
}
bool RadarService::sendStatus(const protocol::StatusData &v,const protocol::FrameHeader &h,QString *error) {
    if (!canSend(error)) return false;
    const auto bytes=protocol::encodeStatus(v,h,error); return !bytes.isEmpty() && transport_.send(bytes,error);
}

void RadarService::stop() {
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, &RadarService::stop, Qt::QueuedConnection);
        return;
    }
    if (stopPending_) {
        return;
    }
    stopPending_ = true;
    ++sessionGeneration_;
    const auto session = commandSession_->load();
    if (session % 2 != 0) {
        stoppingCommandSession_ = session;
        commandSession_->store(session + 1);
    }
    commands_.cancelPending();
    if (dispatchDepth_ == 0) {
        queueStopCompletion();
    }
}

void RadarService::finishDispatch() {
    if (--dispatchDepth_ == 0 && stopPending_) {
        queueStopCompletion();
    }
}

void RadarService::queueStopCompletion() {
    QMetaObject::invokeMethod(this, &RadarService::completeStop, Qt::QueuedConnection);
}

void RadarService::completeStop() {
    commands_.cancelPending();
    peer_ = QHostAddress{};
    peerPort_ = 0;
    transport_.close();
    if (stoppingCommandSession_ != 0) {
        emit commandSessionStopped(stoppingCommandSession_);
        stoppingCommandSession_ = 0;
    }
    stopPending_ = false;
    emit serviceStopped();
}

void RadarService::reportError(const QString &error) {
    if (stopPending_) {
        return;
    }
    ++dispatchDepth_;
    const auto dispatch = qScopeGuard([this] { finishDispatch(); });
    const auto generation = sessionGeneration_;
    emit errorOccurred(error);
    if (generation == sessionGeneration_ && onError) {
        onError(error);
    }
}

void RadarService::receive(const QByteArray &bytes, const QHostAddress &source, quint16 port) {
    if (!isRunning()) {
        return;
    }
    ++dispatchDepth_;
    const auto dispatch = qScopeGuard([this] { finishDispatch(); });
    const auto generation = sessionGeneration_;
    const auto receivedAtMs = monotonicNowMs();
    if (source != peer_ || port != peerPort_) {
        reportError(QStringLiteral("datagram from unexpected peer"));
        return;
    }
    QString error;
    const auto frame = protocol::decodeFrame(bytes, &error);
    if (!frame) {
        reportError(error);
        return;
    }
    const auto &header = frame->header;
    const FrameMeta meta{header.counter, header.sequence, header.messageId,
                         header.timestamp, receivedAtMs};
    switch (header.messageId) {
    case 0x3001: {
        const auto data = protocol::parseTrack(*frame, &error);
        if (!data) {
            reportError(error);
            return;
        }
        emit trackReceived(*data, meta);
        if (generation == sessionGeneration_ && onTrack) {
            onTrack(*data);
        }
        break;
    }
    case 0x3002: {
        const auto data = protocol::parseStatus(*frame, &error);
        if (!data) {
            reportError(error);
            return;
        }
        emit statusReceived(*data, meta);
        if (generation == sessionGeneration_ && onStatus) {
            onStatus(*data);
        }
        break;
    }
    case 0xf000: {
        const auto ack = protocol::parseAck(*frame, &error);
        if (ack) {
            commands_.acceptAck(*ack);
        } else {
            reportError(error);
        }
        break;
    }
    case 0x1003:
    case 0x1004:
    case 0x1005:
    case 0x1008:
    case 0xf001:
        if (!protocol::isSupportedCommand(*frame, &error)) {
            reportError(error);
        } else if (onCommand) {
            onCommand(*frame);
        }
        break;
    default:
        reportError(QStringLiteral("unsupported inbound message id"));
    }
}
}
