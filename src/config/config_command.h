#pragma once

#include <QMetaType>
#include <QString>

#include <optional>

namespace radar::config {

enum class SubmitRejection {
    None,
    Busy,
    ServiceUnavailable,
    QueueError
};

enum class ConfigCommandType {
    Standby, Search
};

enum class ConfigCommandState {
    Sending,
    ReceivedByRadar,
    Succeeded,
    Failed,
    ResultUnconfirmed,
    Timeout,
    TransportError,
    Busy,
    Cancelled
};

struct ConfigResult {
    quint64 requestId = 0;
    ConfigCommandType command = ConfigCommandType::Standby;
    ConfigCommandState state = ConfigCommandState::Sending;
    std::optional<qint8> ackValue;
    int retryCount = 0;
    QString error;
};

struct SubmitResult {
    bool accepted = false;
    quint64 requestId = 0;
    SubmitRejection rejection = SubmitRejection::None;
    QString error;
};

struct CommandRecord {
    quint64 requestId = 0;
    ConfigCommandType command = ConfigCommandType::Standby;
    qint64 submittedAtMs = 0;
    ConfigCommandState state = ConfigCommandState::Sending;
    std::optional<qint8> ackValue;
    int retryCount = 0;
    QString error;
};

} // namespace radar::config

Q_DECLARE_METATYPE(radar::config::ConfigCommandType)
Q_DECLARE_METATYPE(radar::config::ConfigCommandState)
Q_DECLARE_METATYPE(radar::config::ConfigResult)
Q_DECLARE_METATYPE(radar::config::SubmitRejection)
