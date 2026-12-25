#pragma once
#include "services/source_file.h"
#include <atomic>

#include <QLocalServer>
#include <QProcess>
#include <QTimer>
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QLocalSocket;
class QPushButton;
class QSettings;
class QSpinBox;

namespace radar::app {

// Owns only the optional child it starts. External simulators keep their own lifecycle.
class SimulationPanel final : public QWidget {
    Q_OBJECT

public:
    SimulationPanel(quint16 centerPort, quint16 radarPort, QSettings *settings, QWidget *parent,
                    int startupMs, int heartbeatMs, const QString &executable = {});
    ~SimulationPanel() override;

    void receiverReady();
    void receiverUnavailable(const QString &error);
    void statusReceived();
    void stop();
    void exportCsv(const QString &path);
    void protectInputs(const csv::InputFiles &inputs) { inputs_ = inputs; }

signals:
    void eventLogged(const QString &level, const QString &message);
    void processStatusChanged(const QString &message);

private:
    enum class State { BindingReceiver, ReceiverReady, StartingSimulator, AwaitingReady,
                       Running, Stopping, Error };
    void launch();
    void restore();
    void setState(State state);
    bool waitingForReady() const;
    void maybeRunning();
    void fail(const QString &reason);
    void closeControl();
    void report(const QString &message, const QString &level = QStringLiteral("INFO"));

    csv::InputFiles inputs_;
    std::shared_ptr<std::atomic_bool> exportCanceled_;
    quint16 centerPort_;
    quint16 radarPort_;
    QSettings *settings_;
    QLocalServer control_;
    QLocalSocket *child_ = nullptr;
    QProcess process_;
    QTimer startupTimer_;
    QTimer heartbeatTimer_;
    QTimer stopTimer_;
    QString executable_;
    QComboBox *scene_ = nullptr;
    QSpinBox *targets_ = nullptr;
    QLineEdit *seed_ = nullptr;
    QSpinBox *duration_ = nullptr;
    QPushButton *start_ = nullptr;
    QPushButton *stop_ = nullptr;
    QPushButton *defaults_ = nullptr;
    QPushButton *export_ = nullptr;
    QLabel *exportStatus_ = nullptr;
    QLabel *status_ = nullptr;
    State state_ = State::BindingReceiver;
    bool receiverBound_ = false;
    bool readySeen_ = false;
    bool statusSeen_ = false;
    QString diagnostic_;
    QByteArray pendingOutput_;
};

} // namespace radar::app
