#pragma once

#include "config_command_service.h"

namespace radar::config {
class FakeConfigCommandService final : public IConfigCommandService {
public:
    SubmitResult sendStandby() override {
        ++standbyCalls_;
        SubmitResult result;
        result.accepted = true;
        result.requestId = nextRequestId_++;
        return result;
    }

    int standbyCalls() const { return standbyCalls_; }

private:
    int standbyCalls_ = 0;
    quint64 nextRequestId_ = 1;
};
}
