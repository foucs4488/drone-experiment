#pragma once

#include "radar_command_types.h"

#include <QObject>

#include <atomic>
#include <memory>

namespace radar::network {

class RadarService;

// Create and use on the GUI thread. The service host owns the worker and socket.
class RadarCommandClient : public QObject {
    Q_OBJECT
public:
    explicit RadarCommandClient(RadarService *service, QObject *parent = nullptr);
    [[nodiscard]] CommandSubmission sendStandby();
    [[nodiscard]] CommandSubmission sendSearch();

signals:
    void commandUpdated(radar::network::CommandResult result);

private:
    Q_SIGNAL void commandRequested(radar::network::CommandType type, quint64 requestId, quint64 session);
    CommandSubmission send(CommandType type);
    void deliverResult(CommandResult result);
    void cancelActive();

    std::shared_ptr<const std::atomic<quint64>> session_;
    QMetaObject::Connection requestConnection_;
    CommandResult active_;
    quint64 activeSession_ = 0;
};

} // namespace radar::network
