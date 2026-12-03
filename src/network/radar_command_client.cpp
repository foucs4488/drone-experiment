#include "radar_command_client.h"

#include "radar_service.h"

#include <QThread>

namespace radar::network {
namespace {

RequestId allocateRequestId() {
    static std::atomic<RequestId> next{1};
    auto id = next.fetch_add(1, std::memory_order_relaxed);
    if (id == 0) {
        id = next.fetch_add(1, std::memory_order_relaxed);
    }
    return id;
}

} // namespace

RadarCommandClient::RadarCommandClient(RadarService *service, QObject *parent)
    : QObject(parent) {
    qRegisterMetaType<CommandResult>();
    qRegisterMetaType<CommandType>();
    if (!service) {
        return;
    }
    session_ = service->commandSession_;
    requestConnection_ = connect(this, &RadarCommandClient::commandRequested,
                                 service, &RadarService::submitCommand, Qt::QueuedConnection);
    connect(service, &RadarService::commandUpdated,
            this, &RadarCommandClient::deliverResult, Qt::QueuedConnection);
    connect(service, &RadarService::commandSessionStopped, this, [this](quint64 session) {
        if (activeSession_ == session) {
            cancelActive();
        }
    }, Qt::QueuedConnection);
    connect(service, &QObject::destroyed, this, [this] { cancelActive(); }, Qt::QueuedConnection);
}

CommandSubmission RadarCommandClient::sendStandby() {
    return send(CommandType::Standby);
}

CommandSubmission RadarCommandClient::sendSearch() {
    return send(CommandType::Search);
}

CommandSubmission RadarCommandClient::send(CommandType type) {
    Q_ASSERT(QThread::currentThread() == thread());
    const auto id = allocateRequestId();
    if (active_.requestId != 0) {
        return {false, id, SubmitRejection::Busy, QStringLiteral("command already pending")};
    }
    const auto session = session_ ? session_->load() : 0;
    if (session % 2 == 0) {
        return {false, id, SubmitRejection::ServiceUnavailable, QStringLiteral("service is not running")};
    }
    if (!requestConnection_) {
        return {false, id, SubmitRejection::QueueError, QStringLiteral("cannot queue radar command")};
    }
    active_.requestId = id;
    active_.command = type;
    activeSession_ = session;
    emit commandRequested(type, id, session);
    return {true, id, SubmitRejection::None, {}};
}

void RadarCommandClient::deliverResult(CommandResult result) {
    if (active_.requestId == 0 || result.requestId != active_.requestId || result.command != active_.command) {
        return;
    }
    if (result.state == CommandState::Sending || result.state == CommandState::ReceivedByRadar) {
        active_ = result;
    } else {
        active_ = {};
        activeSession_ = 0;
    }
    emit commandUpdated(result);
}

void RadarCommandClient::cancelActive() {
    if (active_.requestId == 0) {
        return;
    }
    auto result = active_;
    result.state = CommandState::Cancelled;
    result.error = QStringLiteral("service stopped");
    deliverResult(result);
}

} // namespace radar::network
