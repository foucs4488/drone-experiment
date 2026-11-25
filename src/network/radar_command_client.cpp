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
    if (!service) {
        return;
    }
    session_ = service->commandSession_;
    requestConnection_ = connect(this, &RadarCommandClient::standbyRequested,
                                 service, &RadarService::submitStandby, Qt::QueuedConnection);
    connect(service, &RadarService::standbyUpdated,
            this, &RadarCommandClient::deliverResult, Qt::QueuedConnection);
    connect(service, &RadarService::commandSessionStopped, this, [this](quint64 session) {
        if (activeSession_ == session) {
            cancelActive();
        }
    }, Qt::QueuedConnection);
    connect(service, &QObject::destroyed, this, [this] { cancelActive(); }, Qt::QueuedConnection);
}

CommandSubmission RadarCommandClient::sendStandby() {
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
        return {false, id, SubmitRejection::QueueError, QStringLiteral("cannot queue standby command")};
    }
    active_.requestId = id;
    activeSession_ = session;
    emit standbyRequested(id, session);
    return {true, id, SubmitRejection::None, {}};
}

void RadarCommandClient::deliverResult(CommandResult result) {
    if (active_.requestId == 0 || result.requestId != active_.requestId) {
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
