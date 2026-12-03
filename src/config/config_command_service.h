#pragma once

#include "config_command.h"

#include <QObject>

namespace radar::config {

class IConfigCommandService : public QObject {
    Q_OBJECT
public:
    explicit IConfigCommandService(QObject *parent = nullptr)
        : QObject(parent) {}
    ~IConfigCommandService() override = default;

    virtual SubmitResult sendStandby() = 0;
    virtual bool supportsSearch() const { return false; }
    virtual SubmitResult sendSearch() {
        return {false, 0, SubmitRejection::ServiceUnavailable, QStringLiteral("Search is unavailable")};
    }

signals:
    void commandUpdated(radar::config::ConfigResult result);
};

} // namespace radar::config
