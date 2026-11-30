#include "config_controller.h"

#include "config_command_service.h"

#include <QDateTime>

namespace radar::config {

namespace {

bool isTerminal(ConfigCommandState state) {
    switch (state) {
    case ConfigCommandState::Sending:
    case ConfigCommandState::ReceivedByRadar:
        return false;
    case ConfigCommandState::Succeeded:
    case ConfigCommandState::Failed:
    case ConfigCommandState::ResultUnconfirmed:
    case ConfigCommandState::Timeout:
    case ConfigCommandState::TransportError:
    case ConfigCommandState::Busy:
    case ConfigCommandState::Cancelled:
        return true;
    }
    return true;
}

bool canTransition(ConfigCommandState current, ConfigCommandState next) {
    if (isTerminal(current)) {
        return false;
    }
    if (current == ConfigCommandState::Sending) {
        return true;
    }
    return next == ConfigCommandState::ReceivedByRadar || isTerminal(next);
}

} // namespace

ConfigController::ConfigController(QObject *parent)
    : QObject(parent) {}

void ConfigController::attach(IConfigCommandService *service) {
    detach();
    if (!service) {
        return;
    }

    service_ = service;
    const auto generation = attachmentGeneration_;
    commandConnection_ = connect(
        service_, &IConfigCommandService::commandUpdated,
        this, [this, generation](const ConfigResult &result) {
            if (generation == attachmentGeneration_) {
                applyResult(result);
            }
        }, Qt::QueuedConnection);
    serviceDestroyedConnection_ = connect(
        service_, &QObject::destroyed, this, [this, generation] {
            if (generation == attachmentGeneration_) {
                detach();
            }
        });
}

void ConfigController::detach() {
    ++attachmentGeneration_;
    disconnect(commandConnection_);
    disconnect(serviceDestroyedConnection_);
    commandConnection_ = {};
    serviceDestroyedConnection_ = {};
    service_ = nullptr;

    if (pendingRequestId_) {
        const auto &record = history_.last();
        applyResult({*pendingRequestId_, record.command,
                     ConfigCommandState::Cancelled, record.ackValue,
                     record.retryCount, QStringLiteral("配置界面已解除绑定")});
    }
}

bool ConfigController::busy() const {
    return pendingRequestId_.has_value();
}

std::optional<ConfigCommandState> ConfigController::currentState() const {
    return currentState_;
}

std::optional<SubmitRejection> ConfigController::lastRejection() const {
    return lastRejection_;
}

QVector<CommandRecord> ConfigController::history() const {
    return history_;
}

void ConfigController::requestStandby() {
    if (!service_) {
        const auto rejection = SubmitRejection::ServiceUnavailable;
        lastRejection_ = rejection;
        emit submissionRejected(rejection, QStringLiteral("通信服务不可用"));
        return;
    }
    if (pendingRequestId_) {
        const auto rejection = SubmitRejection::Busy;
        lastRejection_ = rejection;
        emit submissionRejected(rejection, QStringLiteral("等待上一条命令完成"));
        return;
    }

    const auto submission = service_->sendStandby();
    if (!submission.accepted) {
        lastRejection_ = submission.rejection;
        emit submissionRejected(submission.rejection, submission.error);
        return;
    }

    lastRejection_.reset();
    pendingRequestId_ = submission.requestId;
    currentState_ = ConfigCommandState::Sending;

    CommandRecord record;
    record.requestId = submission.requestId;
    record.submittedAtMs = QDateTime::currentMSecsSinceEpoch();
    record.state = ConfigCommandState::Sending;
    history_.append(record);

    emit busyChanged(true);
    emit stateChanged(*currentState_, {});
    emit historyChanged();
}

void ConfigController::applyResult(const ConfigResult &result) {
    if (!pendingRequestId_ || result.requestId != *pendingRequestId_) {
        return;
    }
    if (currentState_ && !canTransition(*currentState_, result.state)) {
        return;
    }

    currentState_ = result.state;
    auto &record = history_.last();
    record.state = result.state;
    record.ackValue = result.ackValue;
    record.retryCount = result.retryCount;
    record.error = result.error;

    if (isTerminal(result.state)) {
        pendingRequestId_.reset();
    }

    emit stateChanged(*currentState_, result.error);
    emit busyChanged(busy());
    emit historyChanged();
}

} // namespace radar::config
