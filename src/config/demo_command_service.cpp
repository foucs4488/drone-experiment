#include "demo_command_service.h"

#include <QTimer>

namespace radar::config {

DemoCommandService::DemoCommandService(QObject *parent)
    : IConfigCommandService(parent) {}

SubmitResult DemoCommandService::sendStandby() {
    SubmitResult result;
    if (pendingRequestId_) {
        result.rejection = SubmitRejection::Busy;
        result.error = QStringLiteral("模拟服务已有在途命令");
        return result;
    }

    result.accepted = true;
    result.requestId = nextRequestId_++;
    pendingRequestId_ = result.requestId;
    scheduleScenario(result.requestId);
    return result;
}

void DemoCommandService::setScenario(Scenario scenario) {
    scenario_ = scenario;
}

DemoCommandService::Scenario DemoCommandService::scenario() const {
    return scenario_;
}

void DemoCommandService::scheduleScenario(quint64 requestId) {
    switch (scenario_) {
    case Scenario::Ack0Success:
        QTimer::singleShot(50, this, [this, requestId] {
            publish(requestId, ConfigCommandState::ReceivedByRadar, 0, 0);
        });
        QTimer::singleShot(150, this, [this, requestId] {
            publish(requestId, ConfigCommandState::Succeeded, 1, 0);
        });
        break;
    case Scenario::AckFail:
        QTimer::singleShot(100, this, [this, requestId] {
            publish(requestId, ConfigCommandState::Failed, -1, 0,
                    QStringLiteral("模拟雷达拒绝执行"));
        });
        break;
    case Scenario::Ack0Only:
        QTimer::singleShot(50, this, [this, requestId] {
            publish(requestId, ConfigCommandState::ReceivedByRadar, 0, 0);
        });
        QTimer::singleShot(1150, this, [this, requestId] {
            publish(requestId, ConfigCommandState::ResultUnconfirmed, 0, 3,
                    QStringLiteral("模拟最终结果超时"));
        });
        break;
    case Scenario::NoAck:
        QTimer::singleShot(1150, this, [this, requestId] {
            publish(requestId, ConfigCommandState::Timeout, std::nullopt, 3,
                    QStringLiteral("模拟雷达无应答"));
        });
        break;
    case Scenario::TransportError:
        QTimer::singleShot(100, this, [this, requestId] {
            publish(requestId, ConfigCommandState::TransportError, std::nullopt, 0,
                    QStringLiteral("模拟发送失败"));
        });
        break;
    case Scenario::RetrySuccess:
        QTimer::singleShot(350, this, [this, requestId] {
            publish(requestId, ConfigCommandState::Succeeded, 1, 1);
        });
        break;
    }
}

void DemoCommandService::publish(quint64 requestId, ConfigCommandState state,
                                 std::optional<qint8> ackValue, int retryCount,
                                 const QString &error) {
    if (!pendingRequestId_ || *pendingRequestId_ != requestId) {
        return;
    }
    if (state != ConfigCommandState::ReceivedByRadar) {
        pendingRequestId_.reset();
    }
    emit commandUpdated({requestId, ConfigCommandType::Standby,
                         state, ackValue, retryCount, error});
}

} // namespace radar::config
