#pragma once

#include "config_command_service.h"

namespace radar::config {
class FakeConfigCommandService final : public IConfigCommandService {
public:
    SubmitResult sendStandby() override {
        ++standbyCalls_;
        if (nextResult_.has_value()) {
            return *nextResult_;
        }
        ++lastRequestId_;
        SubmitResult result;
        result.accepted = true;
        result.requestId = lastRequestId_;
        return result;
    }

    void setNextResult(const SubmitResult &result) { nextResult_ = result; }
    void emitResult(const ConfigResult &result) { emit commandUpdated(result); }

    int standbyCalls() const { return standbyCalls_; }

private:
    int standbyCalls_ = 0;
    quint64 lastRequestId_ = 0;
    std::optional<SubmitResult> nextResult_;
};
}
