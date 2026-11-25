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

signals:
    void commandUpdated(radar::config::ConfigResult result);
};

} // namespace radar::config
