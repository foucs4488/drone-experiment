#include "config_controller.h"

#include "config_command_service.h"

#include <QDateTime>

namespace radar::config {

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
}

void ConfigController::detach() {
    ++attachmentGeneration_;
    disconnect(commandConnection_);
    commandConnection_ = {};
    service_ = nullptr;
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

void ConfigController::applyResult(const ConfigResult &) {
    // Result handling is implemented test-first in the next task.
}

} // namespace radar::config
