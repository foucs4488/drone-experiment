#pragma once

#include <QMetaType>
#include <QString>
#include <QtGlobal>

#include <optional>

namespace radar::network {

using RequestId = quint64;

enum class SubmitRejection { None, Busy, ServiceUnavailable, QueueError };

struct CommandSubmission {
    bool accepted = false;
    RequestId requestId = 0;
    SubmitRejection rejection = SubmitRejection::None;
    QString error;
};

enum class CommandType { Standby, Search };
enum class CommandState {
    Sending, ReceivedByRadar, Succeeded, Failed,
    ResultUnconfirmed, Timeout, TransportError, Busy, Cancelled
};

struct CommandResult {
    RequestId requestId = 0;
    CommandType command = CommandType::Standby;
    CommandState state = CommandState::Sending;
    std::optional<qint8> ackValue;
    int retryCount = 0;
    QString error;
};

} // namespace radar::network

Q_DECLARE_METATYPE(radar::network::CommandResult)
Q_DECLARE_METATYPE(radar::network::CommandType)
