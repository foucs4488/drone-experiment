#pragma once

#include <QLocalServer>
#include <QProcess>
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
    SimulationPanel(quint16 centerPort, quint16 radarPort, QSettings *settings, QWidget *parent);
    ~SimulationPanel() override;

    void stop();
    void exportCsv(const QString &path);

signals:
    void eventLogged(const QString &level, const QString &message);

private:
    void launch();
    void restore();
    void setRunning(bool running);
    void report(const QString &message, const QString &level = QStringLiteral("INFO"));

    quint16 centerPort_;
    quint16 radarPort_;
    QSettings *settings_;
    QLocalServer control_;
    QLocalSocket *child_ = nullptr;
    QProcess process_;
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
    bool stopping_ = false;
    QByteArray pendingOutput_;
};

} // namespace radar::app
