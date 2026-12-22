#include "services/simulation_command_responder.h"

#include <QTimer>

namespace drone::services {
namespace {

constexpr quint16 kStandbyCommandId = 0x1003;
constexpr quint16 kSearchCommandId = 0x1004;

qint8 protocolCode(const drone::CommandResult& result) {
    return static_cast<qint8>(drone::protocolResultCode(result.status));
}

}  // namespace

SimulationCommandResponder::SimulationCommandResponder(drone::RadarStateMachine& machine,
                                                       ResponderConfig config)
    : machine_(machine), config_(config) {}

CommandFeedback SimulationCommandResponder::handle(const radar::protocol::Frame& frame) {
    CommandFeedback feedback;

    const auto id = frame.header.messageId;
    if (id != kStandbyCommandId && id != kSearchCommandId) {
        return feedback;
    }
    feedback.handled = true;

    QString error;
    if (!radar::protocol::isSupportedCommand(frame, &error)) {
        feedback.acks.push_back(-1);
        return feedback;
    }

    const drone::RadarCommand command{id == kSearchCommandId ? drone::RadarCommandType::Search
                                                             : drone::RadarCommandType::Standby, 0};

    switch (config_.mode) {
    case AckMode::AckZeroOnly:
        feedback.acks.push_back(0);
        break;

    case AckMode::AckFailure:
        feedback.acks.push_back(-1);
        break;

    case AckMode::NoAck:
        break;

    case AckMode::AckSuccess:
        feedback.executed = true;
        feedback.result = machine_.execute(command);
        feedback.acks.push_back(protocolCode(feedback.result));
        break;

    case AckMode::ZeroThenSuccess:
        feedback.acks.push_back(0);
        feedback.executed = true;
        feedback.result = machine_.execute(command);
        feedback.acks.push_back(protocolCode(feedback.result));
        break;

    case AckMode::ZeroThenFailure:
        feedback.acks.push_back(0);
        feedback.acks.push_back(-1);
        break;

    case AckMode::RetrySuccess: {
        const auto key = std::pair{id, frame.header.sequence};
        // The fixture also accepts repeated bytes from legacy loopback clients.
        if (!retryCommand_ || retryCommand_->first != id ||
            (retryCommand_->second != key.second && quint8(retryCommand_->second + 1) != key.second)) {
            retryCommand_ = key;
            break;
        }
        retryCommand_.reset();
        feedback.executed = true;
        feedback.result = machine_.execute(command);
        feedback.acks.push_back(protocolCode(feedback.result));
        break;
    }
    }

    return feedback;
}

bool SimulationCommandResponder::handleAndSend(radar::network::RadarService& service,
                                               const radar::protocol::Frame& frame,
                                               QString* error) {
    const CommandFeedback feedback = handle(frame);
    if (!feedback.handled) {
        if (error) {
            *error = QStringLiteral("unsupported simulation command");
        }
        return false;
    }

    const auto id = frame.header.messageId;
    const auto sequence = frame.header.sequence;
    for (std::size_t i = 0; i < feedback.acks.size(); ++i) {
        const qint8 code = feedback.acks[i];
        if (i > 0 && config_.finalAckDelayMs > 0) {
            auto *timer = new QTimer(&service);
            timer->setSingleShot(true);
            QObject::connect(&service, &radar::network::RadarService::serviceStopped, timer, [timer] {
                timer->stop();
                timer->deleteLater();
            });
            QObject::connect(timer, &QTimer::timeout, &service, [&service, timer, id, sequence, code] {
                QString sendError;
                if (!service.sendAck(id, sequence, code, &sendError)) {
                    qWarning("Delayed simulation ACK failed: %s", qPrintable(sendError));
                }
                timer->deleteLater();
            });
            timer->start(config_.finalAckDelayMs);
        } else if (!service.sendAck(id, sequence, code, error)) {
            return false;
        }
    }
    return true;
}

}  // namespace drone::services
