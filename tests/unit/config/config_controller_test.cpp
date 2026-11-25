#include "config_controller.h"
#include "fake_config_command_service.h"

#include <QCoreApplication>

#include <iostream>

namespace {

bool expect(bool condition, const char *message) {
    if (!condition) {
        std::cerr << message << '\n';
    }
    return condition;
}

bool acceptsStandby() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);

    controller.requestStandby();

    return expect(service.standbyCalls() == 1, "expected one standby call")
        && expect(controller.busy(), "expected controller to be busy")
        && expect(controller.currentState()
                  == radar::config::ConfigCommandState::Sending,
                  "expected Sending state");
}

bool rejectsDuplicateSubmission() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);

    controller.requestStandby();
    controller.requestStandby();

    return expect(service.standbyCalls() == 1, "duplicate reached the service")
        && expect(controller.lastRejection()
                  == radar::config::SubmitRejection::Busy,
                  "duplicate did not report Busy");
}

bool recordsAckZeroWithoutCompleting() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);
    controller.requestStandby();

    service.emitResult({1, radar::config::ConfigCommandType::Standby,
                        radar::config::ConfigCommandState::ReceivedByRadar,
                        0, 0, {}});
    QCoreApplication::processEvents();

    return expect(controller.busy(), "ACK 0 completed the command")
        && expect(controller.currentState()
                  == radar::config::ConfigCommandState::ReceivedByRadar,
                  "ACK 0 state not recorded")
        && expect(controller.history().size() == 1, "history size is not one")
        && expect(controller.history().at(0).ackValue == 0,
                  "ACK 0 value not recorded");
}

bool completesOnAckOne() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);
    controller.requestStandby();

    service.emitResult({1, radar::config::ConfigCommandType::Standby,
                        radar::config::ConfigCommandState::Succeeded,
                        1, 0, {}});
    QCoreApplication::processEvents();

    return expect(!controller.busy(), "ACK 1 left controller busy")
        && expect(controller.currentState()
                  == radar::config::ConfigCommandState::Succeeded,
                  "ACK 1 did not enter Succeeded");
}

bool failsOnNegativeAck() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);
    controller.requestStandby();

    service.emitResult({1, radar::config::ConfigCommandType::Standby,
                        radar::config::ConfigCommandState::Failed,
                        -1, 0, QStringLiteral("rejected")});
    QCoreApplication::processEvents();

    return expect(!controller.busy(), "ACK -1 left controller busy")
        && expect(controller.currentState()
                  == radar::config::ConfigCommandState::Failed,
                  "ACK -1 did not enter Failed")
        && expect(controller.history().at(0).error == QStringLiteral("rejected"),
                  "failure text not recorded");
}

bool ignoresUnknownRequest() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);
    controller.requestStandby();

    service.emitResult({999, radar::config::ConfigCommandType::Standby,
                        radar::config::ConfigCommandState::Succeeded,
                        1, 0, {}});
    QCoreApplication::processEvents();

    return expect(controller.busy(), "unknown result completed the command")
        && expect(controller.currentState()
                  == radar::config::ConfigCommandState::Sending,
                  "unknown result changed the command state");
}

bool recordsHistoryDetails() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);
    controller.requestStandby();

    service.emitResult({1, radar::config::ConfigCommandType::Standby,
                        radar::config::ConfigCommandState::Succeeded,
                        1, 2, {}});
    QCoreApplication::processEvents();

    const auto record = controller.history().at(0);
    return expect(record.requestId == 1, "requestId not recorded")
        && expect(record.submittedAtMs > 0, "submission time not recorded")
        && expect(record.state == radar::config::ConfigCommandState::Succeeded,
                  "terminal state not recorded")
        && expect(record.ackValue == 1, "ACK value not recorded")
        && expect(record.retryCount == 2, "retry count not recorded");
}

bool reportsImmediateRejection() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);
    service.setNextResult({false, 0, radar::config::SubmitRejection::QueueError,
                           QStringLiteral("queue failed")});

    controller.requestStandby();

    return expect(service.standbyCalls() == 1, "rejected request did not reach service")
        && expect(!controller.busy(), "rejected request left controller busy")
        && expect(controller.history().isEmpty(), "rejected request entered history")
        && expect(controller.lastRejection()
                  == radar::config::SubmitRejection::QueueError,
                  "queue rejection not recorded");
}

bool handlesTerminalStates() {
    const radar::config::ConfigCommandState states[] = {
        radar::config::ConfigCommandState::ResultUnconfirmed,
        radar::config::ConfigCommandState::Timeout,
        radar::config::ConfigCommandState::TransportError,
        radar::config::ConfigCommandState::Busy,
        radar::config::ConfigCommandState::Cancelled
    };
    for (const auto state : states) {
        radar::config::FakeConfigCommandService service;
        radar::config::ConfigController controller;
        controller.attach(&service);
        controller.requestStandby();

        service.emitResult({1, radar::config::ConfigCommandType::Standby,
                            state, std::nullopt, 3,
                            QStringLiteral("terminal detail")});
        QCoreApplication::processEvents();

        if (!expect(controller.currentState() == state, "terminal state not recorded")
            || !expect(!controller.busy(), "terminal state left controller busy")
            || !expect(controller.history().at(0).retryCount == 3,
                       "terminal retry count not recorded")
            || !expect(controller.history().at(0).error
                       == QStringLiteral("terminal detail"),
                       "terminal error not recorded")) {
            return false;
        }
    }
    return true;
}

bool ignoresSendingAfterAckZero() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);
    controller.requestStandby();

    service.emitResult({1, radar::config::ConfigCommandType::Standby,
                        radar::config::ConfigCommandState::ReceivedByRadar,
                        0, 0, {}});
    QCoreApplication::processEvents();
    service.emitResult({1, radar::config::ConfigCommandType::Standby,
                        radar::config::ConfigCommandState::Sending,
                        std::nullopt, 0, {}});
    QCoreApplication::processEvents();

    return expect(controller.currentState()
                  == radar::config::ConfigCommandState::ReceivedByRadar,
                  "ReceivedByRadar regressed to Sending");
}

bool ignoresResultFromOldAttachment() {
    radar::config::FakeConfigCommandService oldService;
    radar::config::FakeConfigCommandService newService;
    radar::config::ConfigController controller;
    controller.attach(&oldService);
    controller.requestStandby();
    oldService.emitResult({1, radar::config::ConfigCommandType::Standby,
                           radar::config::ConfigCommandState::Succeeded,
                           1, 0, {}});
    controller.attach(&newService);
    if (!expect(!controller.busy(), "reattach kept the previous request busy") ||
        !expect(controller.history().first().state == radar::config::ConfigCommandState::Cancelled,
                "detached request was not marked as locally cancelled")) return false;
    controller.requestStandby();
    QCoreApplication::processEvents();

    if (!expect(newService.standbyCalls() == 1, "new service did not accept a request") ||
        !expect(controller.currentState() == radar::config::ConfigCommandState::Sending,
                "old attachment result changed the new request")) return false;
    newService.emitResult({1, radar::config::ConfigCommandType::Standby,
                           radar::config::ConfigCommandState::Succeeded,
                           1, 0, {}});
    QCoreApplication::processEvents();
    return expect(!controller.busy(), "new attachment result did not clear busy state")
        && expect(controller.history().last().state == radar::config::ConfigCommandState::Succeeded,
                  "new attachment result was dropped");
}

bool unavailableServiceDoesNotEnterHistory() {
    radar::config::ConfigController controller;
    controller.requestStandby();

    return expect(!controller.busy(), "unavailable service made controller busy")
        && expect(controller.history().isEmpty(), "unavailable service entered history")
        && expect(controller.lastRejection()
                  == radar::config::SubmitRejection::ServiceUnavailable,
                  "unavailable service rejection not recorded");
}

bool destroyedServiceEndsLocalWait() {
    radar::config::ConfigController controller;
    {
        radar::config::FakeConfigCommandService service;
        controller.attach(&service);
        controller.requestStandby();
        if (!expect(controller.busy(), "request did not enter busy state")) return false;
    }
    controller.requestStandby();
    return expect(!controller.busy(), "destroyed service kept controller busy")
        && expect(controller.history().size() == 1 && controller.history().first().state ==
                  radar::config::ConfigCommandState::Cancelled, "local wait was not cancelled")
        && expect(controller.lastRejection() == radar::config::SubmitRejection::ServiceUnavailable,
                  "destroyed service should be unavailable");
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const bool passed = acceptsStandby()
        && rejectsDuplicateSubmission()
        && recordsAckZeroWithoutCompleting()
        && completesOnAckOne()
        && failsOnNegativeAck()
        && ignoresUnknownRequest()
        && recordsHistoryDetails()
        && reportsImmediateRejection()
        && handlesTerminalStates()
        && ignoresSendingAfterAckZero()
        && ignoresResultFromOldAttachment()
        && destroyedServiceEndsLocalWait()
        && unavailableServiceDoesNotEnterHistory();
    return passed ? 0 : 1;
}
