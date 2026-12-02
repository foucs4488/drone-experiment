#pragma once

#include "config_command_service.h"
#include "radar_command_client.h"

#include <QPointer>

namespace radar::config {

class RadarConfigCommandService final : public IConfigCommandService {
public:
    explicit RadarConfigCommandService(radar::network::RadarCommandClient &client,
                                       QObject *parent = nullptr);

    SubmitResult sendStandby() override;

private:
    QPointer<radar::network::RadarCommandClient> client_;
};

} // namespace radar::config
