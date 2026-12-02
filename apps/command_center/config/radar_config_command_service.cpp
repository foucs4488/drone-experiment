#include "radar_config_command_service.h"

namespace radar::config {
namespace {

SubmitRejection mapRejection(network::SubmitRejection value) {
    switch (value) {
    case network::SubmitRejection::None:
        return SubmitRejection::None;
    case network::SubmitRejection::Busy:
        return SubmitRejection::Busy;
    case network::SubmitRejection::ServiceUnavailable:
        return SubmitRejection::ServiceUnavailable;
    case network::SubmitRejection::QueueError:
        return SubmitRejection::QueueError;
    }
    return SubmitRejection::QueueError;
}

ConfigCommandState mapState(network::CommandState value) {
    switch (value) {
    case network::CommandState::Sending:
        return ConfigCommandState::Sending;
    case network::CommandState::ReceivedByRadar:
        return ConfigCommandState::ReceivedByRadar;
    case network::CommandState::Succeeded:
        return ConfigCommandState::Succeeded;
    case network::CommandState::Failed:
        return ConfigCommandState::Failed;
    case network::CommandState::ResultUnconfirmed:
        return ConfigCommandState::ResultUnconfirmed;
    case network::CommandState::Timeout:
        return ConfigCommandState::Timeout;
    case network::CommandState::TransportError:
        return ConfigCommandState::TransportError;
    case network::CommandState::Busy:
        return ConfigCommandState::Busy;
    case network::CommandState::Cancelled:
        return ConfigCommandState::Cancelled;
    }
    return ConfigCommandState::TransportError;
}

} // namespace

RadarConfigCommandService::RadarConfigCommandService(
    radar::network::RadarCommandClient &client, QObject *parent, bool searchEnabled)
    : IConfigCommandService(parent), client_(&client), searchEnabled_(searchEnabled) {
    qRegisterMetaType<ConfigResult>();
    connect(&client, &radar::network::RadarCommandClient::commandUpdated,
            this, [this](const radar::network::CommandResult &result) {
        const auto command = result.command == network::CommandType::Search ? ConfigCommandType::Search
                                                                            : ConfigCommandType::Standby;
        emit commandUpdated({result.requestId, command,
                             mapState(result.state), result.ackValue,
                             result.retryCount, result.error});
    });
}

SubmitResult RadarConfigCommandService::sendStandby() {
    return send(ConfigCommandType::Standby);
}

SubmitResult RadarConfigCommandService::sendSearch() {
    return searchEnabled_ ? send(ConfigCommandType::Search) : IConfigCommandService::sendSearch();
}

SubmitResult RadarConfigCommandService::send(ConfigCommandType type) {
    if (!client_) {
        return {false, 0, SubmitRejection::ServiceUnavailable,
                QStringLiteral("通信服务不可用")};
    }
    const auto submission = type == ConfigCommandType::Search ? client_->sendSearch() : client_->sendStandby();
    return {submission.accepted, submission.requestId,
            mapRejection(submission.rejection), submission.error};
}

} // namespace radar::config
