#include "config_controller.h"
#include "fake_config_command_service.h"

#include <iostream>

int main() {
    radar::config::FakeConfigCommandService service;
    radar::config::ConfigController controller;
    controller.attach(&service);

    controller.requestStandby();

    if (service.standbyCalls() != 1) {
        std::cerr << "expected one standby call\n";
        return 1;
    }
    if (!controller.busy()) {
        std::cerr << "expected controller to be busy\n";
        return 1;
    }
    if (controller.currentState() != radar::config::ConfigCommandState::Sending) {
        std::cerr << "expected Sending state\n";
        return 1;
    }
    return 0;
}
