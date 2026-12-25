#include "simulation_panel.h"
#include "services/history_simulation_export.h"
#include <QFileDialog>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

#include <QComboBox>
#include <QCoreApplication>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocalSocket>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTimer>
#include <QUuid>

namespace radar::app {
namespace {
constexpr int kDefaultTargets = 8;
constexpr uint kDefaultSeed = 42;
constexpr int kDefaultDuration = 300;
constexpr int kStopTimeoutMs = 1500;
}

SimulationPanel::SimulationPanel(quint16 centerPort, quint16 radarPort,
                                 QSettings *settings, QWidget *parent, int startupMs,
                                 int heartbeatMs, const QString &executable)
    : QWidget(parent), centerPort_(centerPort), radarPort_(radarPort), settings_(settings),
      executable_(executable) {
    auto *grid = new QGridLayout(this);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    scene_ = new QComboBox(this);
    scene_->addItem(QStringLiteral("交叉航线"), QStringLiteral("crossing"));
    scene_->addItem(QStringLiteral("直线运动"), QStringLiteral("straight-line"));
    scene_->addItem(QStringLiteral("进出探测范围"), QStringLiteral("in-out-range"));
    targets_ = new QSpinBox(this);
    targets_->setRange(1, 100);
    seed_ = new QLineEdit(this);
    seed_->setMaxLength(10);
    seed_->setObjectName(QStringLiteral("scenarioSeed"));
    duration_ = new QSpinBox(this);
    duration_->setRange(5, 86400);
    duration_->setSuffix(QStringLiteral(" s"));
    const QList<QWidget *> fields{scene_, targets_, seed_, duration_};
    const QStringList names{QStringLiteral("场景"), QStringLiteral("目标数量"),
                            QStringLiteral("随机种子"), QStringLiteral("场景时长")};
    for (int i = 0; i < fields.size(); ++i) {
        auto *label = new QLabel(names.at(i), this);
        label->setBuddy(fields.at(i));
        label->setObjectName(QStringLiteral("minor"));
        grid->addWidget(label, 1, i);
        grid->addWidget(fields.at(i), 2, i);
        grid->setColumnStretch(i, 1);
    }
    start_ = new QPushButton(QStringLiteral("启动本地仿真"), this);
    start_->setObjectName(QStringLiteral("startSimulator"));
    stop_ = new QPushButton(QStringLiteral("停止本地仿真"), this);
    stop_->setObjectName(QStringLiteral("stopSimulator"));
    defaults_ = new QPushButton(QStringLiteral("恢复默认参数"), this);
    defaults_->setObjectName(QStringLiteral("restoreSimulationDefaults"));
    grid->addWidget(start_, 3, 0);
    grid->addWidget(stop_, 3, 1);
    grid->addWidget(defaults_, 3, 2, 1, 2);
    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("simulatorProcessStatus"));
    status_->setTextFormat(Qt::PlainText);
    status_->setWordWrap(true);
    grid->addWidget(status_, 4, 0, 1, 4);
    export_ = new QPushButton(QStringLiteral("导出场景 CSV…"), this);
    export_->setObjectName(QStringLiteral("exportSimulationHistory"));
    exportStatus_ = new QLabel(QStringLiteral("按当前配置每秒采样运动模型，供历史数据页导入。"), this);
    exportStatus_->setObjectName(QStringLiteral("simulationExportStatus"));
    exportStatus_->setTextFormat(Qt::PlainText);
    exportStatus_->setWordWrap(true);
    grid->addWidget(export_, 5, 0);
    grid->addWidget(exportStatus_, 5, 1, 1, 3);

    restore();
    if (settings_) {
        const auto scene = settings_->value(QStringLiteral("scenario/kind"), QStringLiteral("crossing"));
        scene_->setCurrentIndex(qMax(0, scene_->findData(scene)));
        targets_->setValue(settings_->value(QStringLiteral("scenario/targets"), kDefaultTargets).toInt());
        seed_->setText(settings_->value(QStringLiteral("scenario/seed"), kDefaultSeed).toString());
        duration_->setValue(settings_->value(QStringLiteral("scenario/seconds"), kDefaultDuration).toInt());
    }
    setState(State::BindingReceiver);
    status_->setText(QStringLiteral("正在绑定 UDP 接收端口 %1").arg(centerPort_));
    if (executable_.isEmpty()) {
        executable_ = QCoreApplication::applicationDirPath() +
#ifdef Q_OS_WIN
            QStringLiteral("/RadarSimulator.exe");
#else
            QStringLiteral("/RadarSimulator");
#endif
    }
    startupTimer_.setSingleShot(true);
    startupTimer_.setInterval(startupMs);
    heartbeatTimer_.setSingleShot(true);
    heartbeatTimer_.setInterval(heartbeatMs);
    stopTimer_.setSingleShot(true);
    stopTimer_.setInterval(kStopTimeoutMs);
    connect(&startupTimer_, &QTimer::timeout, this, [this] {
        fail(QStringLiteral("仿真启动超时 · PID %1 · READY %2 · 控制通道 %3 · UDP 状态帧 %4")
            .arg(process_.processId()).arg(readySeen_).arg(child_ != nullptr).arg(statusSeen_));
    });
    connect(&heartbeatTimer_, &QTimer::timeout, this, [this] {
        fail(QStringLiteral("仿真状态帧超时 · PID %1 · UDP %2")
            .arg(process_.processId()).arg(centerPort_));
    });
    connect(&stopTimer_, &QTimer::timeout, this, [this] {
        if (process_.state() != QProcess::NotRunning) process_.kill();
    });
    control_.setSocketOptions(QLocalServer::UserAccessOption);
    connect(start_, &QPushButton::clicked, this, &SimulationPanel::launch);
    connect(stop_, &QPushButton::clicked, this, &SimulationPanel::stop);
    connect(defaults_, &QPushButton::clicked, this, &SimulationPanel::restore);
    connect(export_, &QPushButton::clicked, this, [this] {
        if (exportCanceled_) {
            *exportCanceled_ = true;
            export_->setEnabled(false);
            exportStatus_->setText("正在取消场景导出…");
            return;
        }
        QFileDialog dialog(this, "导出场景 CSV", {}, "CSV (*.csv)");
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setDefaultSuffix("csv");
        dialog.selectFile("simulation.csv");
        if (dialog.exec() == QDialog::Accepted) exportCsv(dialog.selectedFiles().value(0));
    });
    connect(&control_, &QLocalServer::newConnection, this, [this] {
        while (auto *connection = control_.nextPendingConnection()) {
            if (!waitingForReady() || child_) {
                connection->disconnectFromServer();
                connection->deleteLater();
                continue;
            }
            child_ = connection;
            connect(child_, &QLocalSocket::disconnected, this, [this] {
                if (waitingForReady() || state_ == State::Running) {
                    fail(QStringLiteral("仿真进程控制通道已断开 · PID %1").arg(process_.processId()));
                }
            });
            if (child_->state() != QLocalSocket::ConnectedState) {
                fail(QStringLiteral("仿真进程控制通道已断开"));
            } else {
                maybeRunning();
            }
        }
    });
    connect(&process_, &QProcess::started, this, [this] {
        if (state_ != State::StartingSimulator) return;
        setState(State::AwaitingReady);
        report(QStringLiteral("等待仿真 READY 和首帧 · PID %1").arg(process_.processId()));
        maybeRunning();
    });
    connect(&process_, &QProcess::readyReadStandardOutput, this, [this] {
        const auto output = process_.readAllStandardOutput();
        if (!waitingForReady()) return;
        pendingOutput_ += output;
        const auto prefix = QStringLiteral("READY %1 -> %2 local UDP;")
            .arg(radarPort_).arg(centerPort_).toLatin1();
        qsizetype end = pendingOutput_.indexOf('\n');
        while (end >= 0) {
            const auto line = pendingOutput_.left(end).trimmed();
            pendingOutput_.remove(0, end + 1);
            if (line.startsWith("READY ")) {
                if (!line.startsWith(prefix)) {
                    fail(QStringLiteral("仿真 READY 端口不匹配 · %1").arg(QString::fromUtf8(line.left(256))));
                    return;
                }
                readySeen_ = true;
                maybeRunning();
                return;
            }
            end = pendingOutput_.indexOf('\n');
        }
        if (pendingOutput_.size() > 8192) {
            fail(QStringLiteral("仿真启动输出超过限制，尚未收到 READY"));
        }
    });
    connect(&process_, &QProcess::readyReadStandardError, this, [this] {
        const auto lines = QString::fromUtf8(process_.readAllStandardError().left(2048)).trimmed();
        if (!lines.isEmpty() && lines != diagnostic_) {
            diagnostic_ = lines;
            status_->setToolTip(lines);
            emit eventLogged(QStringLiteral("ERROR"), lines);
        }
    });
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            fail(QStringLiteral("无法启动 RadarSimulator · %1").arg(process_.errorString()));
        }
    });
    connect(&process_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this](int code, QProcess::ExitStatus status) {
        startupTimer_.stop();
        heartbeatTimer_.stop();
        stopTimer_.stop();
        closeControl();
        if (state_ == State::Error) {
            setState(State::Error);
        } else if (state_ == State::Stopping && receiverBound_) {
            setState(State::ReceiverReady);
            report(QStringLiteral("本地仿真已停止 · UDP %1 就绪").arg(centerPort_));
        } else {
            const auto detail = diagnostic_.isEmpty()
                ? (status == QProcess::CrashExit ? QStringLiteral("进程异常退出") : QStringLiteral("进程提前退出"))
                : diagnostic_;
            fail(QStringLiteral("仿真退出 · 退出码 %1 · %2 · 请检查 UDP 端口占用和日志")
                .arg(code).arg(detail));
        }
    });
}

SimulationPanel::~SimulationPanel() {
    if (exportCanceled_) *exportCanceled_ = true;
    disconnect(&process_, nullptr, this, nullptr);
    closeControl();
    if (process_.state() != QProcess::NotRunning && !process_.waitForFinished(kStopTimeoutMs)) {
        process_.kill();
        process_.waitForFinished(kStopTimeoutMs);
    }
}

void SimulationPanel::report(const QString &message, const QString &level) {
    status_->setText(message);
    emit processStatusChanged(message);
    emit eventLogged(level, message);
}

void SimulationPanel::restore() {
    scene_->setCurrentIndex(0);
    targets_->setValue(kDefaultTargets);
    seed_->setText(QString::number(kDefaultSeed));
    duration_->setValue(kDefaultDuration);
    if (settings_ && sender() == defaults_) {
        settings_->remove(QStringLiteral("scenario"));
        settings_->sync();
    }
}

void SimulationPanel::setState(State state) {
    state_ = state;
    const bool idle = process_.state() == QProcess::NotRunning &&
        (state == State::ReceiverReady || state == State::BindingReceiver || state == State::Error);
    start_->setEnabled(idle && receiverBound_);
    start_->setText(state == State::Error && receiverBound_ ? QStringLiteral("重试本地仿真")
                                                             : QStringLiteral("启动本地仿真"));
    stop_->setEnabled(waitingForReady() || state == State::Running);
    defaults_->setEnabled(idle);
    scene_->setEnabled(idle);
    seed_->setEnabled(idle);
    targets_->setEnabled(idle);
    duration_->setEnabled(idle);
}

bool SimulationPanel::waitingForReady() const {
    return state_ == State::StartingSimulator || state_ == State::AwaitingReady;
}

void SimulationPanel::receiverReady() {
    receiverBound_ = true;
    setState(State::ReceiverReady);
    report(QStringLiteral("UDP %1 已绑定 · 可启动本地仿真或接收外部仿真").arg(centerPort_));
}

void SimulationPanel::receiverUnavailable(const QString &error) {
    receiverBound_ = false;
    fail(error);
}

void SimulationPanel::statusReceived() {
    if (state_ == State::AwaitingReady && readySeen_) {
        statusSeen_ = true;
        maybeRunning();
    } else if (state_ == State::Running) {
        heartbeatTimer_.start();
    }
}

void SimulationPanel::maybeRunning() {
    if (state_ != State::AwaitingReady || !readySeen_ || !statusSeen_ || !child_ ||
        child_->state() != QLocalSocket::ConnectedState) return;
    startupTimer_.stop();
    heartbeatTimer_.start();
    setState(State::Running);
    report(QStringLiteral("本地仿真运行中 · PID %1 · UDP %2 → %3")
        .arg(process_.processId()).arg(radarPort_).arg(centerPort_));
    if (settings_) {
        settings_->setValue(QStringLiteral("scenario/kind"), scene_->currentData());
        settings_->setValue(QStringLiteral("scenario/targets"), targets_->value());
        settings_->setValue(QStringLiteral("scenario/seed"), seed_->text());
        settings_->setValue(QStringLiteral("scenario/seconds"), duration_->value());
    }
}

void SimulationPanel::closeControl() {
    control_.close();
    if (child_) {
        disconnect(child_, nullptr, this, nullptr);
        child_->disconnectFromServer();
        child_->deleteLater();
        child_ = nullptr;
    }
}

void SimulationPanel::fail(const QString &reason) {
    startupTimer_.stop();
    heartbeatTimer_.stop();
    setState(State::Error);
    closeControl();
    if (process_.state() != QProcess::NotRunning) stopTimer_.start();
    report(reason, QStringLiteral("ERROR"));
}

void SimulationPanel::launch() {
    if (!receiverBound_ || process_.state() != QProcess::NotRunning ||
        (state_ != State::ReceiverReady && state_ != State::Error)) {
        return;
    }
    setState(State::ReceiverReady); // A user retry begins after the previous process has exited.
    bool validSeed = false;
    const auto seed = seed_->text().toUInt(&validSeed);
    if (!validSeed) {
        report(QStringLiteral("随机种子须为 0 到 4294967295 的整数"), QStringLiteral("WARN"));
        return;
    }
    if (!QFileInfo(executable_).isFile()) {
        fail(QStringLiteral("找不到 RadarSimulator · %1").arg(executable_));
        return;
    }
    const auto session = QStringLiteral("radar-sim-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!control_.listen(session)) {
        fail(QStringLiteral("本地进程控制不可用 · %1").arg(control_.errorString()));
        return;
    }
    readySeen_ = false;
    statusSeen_ = false;
    diagnostic_.clear();
    pendingOutput_.clear();
    status_->setToolTip({});
    setState(State::StartingSimulator);
    startupTimer_.start();
    report(QStringLiteral("正在启动本地仿真"));
    process_.start(executable_, {QStringLiteral("--radar-port"), QString::number(radarPort_),
                          QStringLiteral("--center-port"), QString::number(centerPort_),
                          QStringLiteral("--scene"), scene_->currentData().toString(),
                          QStringLiteral("--targets"), QString::number(targets_->value()),
                          QStringLiteral("--seed"), QString::number(seed),
                          QStringLiteral("--scene-seconds"), QString::number(duration_->value()),
                          QStringLiteral("--local-controller"), session});
}

void SimulationPanel::stop() {
    if (!waitingForReady() && state_ != State::Running) {
        return;
    }
    startupTimer_.stop();
    heartbeatTimer_.stop();
    setState(State::Stopping);
    report(QStringLiteral("正在停止本地仿真"));
    closeControl();
    stopTimer_.start();
}

void SimulationPanel::exportCsv(const QString &path) {
    if (exportCanceled_ || !export_->isEnabled() || path.isEmpty()) {
        return;
    }
    if (inputs_ && inputs_->matches(path)) {
        exportStatus_->setText(QStringLiteral("不能覆盖导入原件，请另选文件名。"));
        return;
    }
    bool validSeed = false;
    drone::ScenarioConfig config;
    config.seed = seed_->text().toUInt(&validSeed);
    if (!validSeed) {
        exportStatus_->setText(QStringLiteral("随机种子须为 0 到 4294967295 的整数。"));
        return;
    }
    const auto kind = scene_->currentData().toString();
    if (kind == QStringLiteral("crossing")) {
        config.kind = drone::ScenarioKind::Crossing;
    } else if (kind == QStringLiteral("in-out-range")) {
        config.kind = drone::ScenarioKind::InOutRange;
    }
    config.targetCount = targets_->value();
    config.durationSeconds = duration_->value();
    config.detectionRangeM = 5000.0;
    config.samplePeriodSeconds = 1.0;
    exportCanceled_ = std::make_shared<std::atomic_bool>(false);
    export_->setText("取消导出");
    exportStatus_->setText(QStringLiteral("正在导出场景…"));
    auto *watcher = new QFutureWatcher<history::ExportResult>(this);
    connect(watcher, &QFutureWatcher<history::ExportResult>::finished, this, [this, watcher, path] {
        const auto result = watcher->result();
        watcher->deleteLater();
        exportCanceled_.reset();
        export_->setText("导出场景 CSV…");
        export_->setEnabled(true);
        exportStatus_->setText(result.error.isEmpty() ? QStringLiteral("已保存 %1 条 · %2")
                .arg(result.rows).arg(QFileInfo(path).fileName())
            : result.error);
    });
    watcher->setFuture(QtConcurrent::run([path, config, cancel = exportCanceled_] {
        return history::exportSimulationCsv(path, config, cancel.get());
    }));
}

} // namespace radar::app
