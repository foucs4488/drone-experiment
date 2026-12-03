#pragma once

#include "config_command_service.h"

#include <optional>

namespace radar::config {

class DemoCommandService final : public IConfigCommandService {
    Q_OBJECT
public:
    enum class Scenario {
        Ack0Success,
        AckFail,
        Ack0Only,
        NoAck,
        TransportError,
        RetrySuccess
    };

    explicit DemoCommandService(QObject *parent = nullptr);

    SubmitResult sendStandby() override;
    void setScenario(Scenario scenario);
    Scenario scenario() const;

private:
    void scheduleScenario(quint64 requestId);
    void publish(quint64 requestId, ConfigCommandState state,
                 std::optional<qint8> ackValue, int retryCount,
                 const QString &error = {});

    Scenario scenario_ = Scenario::Ack0Success;
    std::optional<quint64> pendingRequestId_;
    quint64 nextRequestId_ = 1;
};

} // namespace radar::config
