#pragma once

#include "config_command_service.h"
#include "radar_command_client.h"

#include <QPointer>

namespace radar::config {

class RadarConfigCommandService final : public IConfigCommandService {
public:
    explicit RadarConfigCommandService(radar::network::RadarCommandClient &client,
                                       QObject *parent = nullptr, bool searchEnabled = false);

    SubmitResult sendStandby() override;
    bool supportsSearch() const override { return searchEnabled_; }
    SubmitResult sendSearch() override;

private:
    QPointer<radar::network::RadarCommandClient> client_;
    bool searchEnabled_;
    SubmitResult send(ConfigCommandType type);
};

} // namespace radar::config
