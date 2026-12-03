#pragma once

#include "config_command.h"

#include <QMetaObject>
#include <QObject>
#include <QVector>

#include <optional>

namespace radar::config {

class IConfigCommandService;

class ConfigController : public QObject {
    Q_OBJECT
public:
    explicit ConfigController(QObject *parent = nullptr);

    void attach(IConfigCommandService *service);
    void detach();

    bool busy() const;
    bool supportsSearch() const;
    std::optional<ConfigCommandState> currentState() const;
    std::optional<SubmitRejection> lastRejection() const;
    QVector<CommandRecord> history() const;

public slots:
    void requestStandby();
    void requestSearch();

signals:
    void stateChanged(radar::config::ConfigCommandState state, const QString &message);
    void busyChanged(bool busy);
    void capabilitiesChanged();
    void submissionRejected(radar::config::SubmitRejection rejection, const QString &error);
    void historyChanged();

private:
    void applyResult(const ConfigResult &result);
    void request(ConfigCommandType command);

    IConfigCommandService *service_ = nullptr;
    QMetaObject::Connection commandConnection_;
    QMetaObject::Connection serviceDestroyedConnection_;
    quint64 attachmentGeneration_ = 0;
    std::optional<quint64> pendingRequestId_;
    std::optional<ConfigCommandState> currentState_;
    std::optional<SubmitRejection> lastRejection_;
    QVector<CommandRecord> history_;
};

} // namespace radar::config
