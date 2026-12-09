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
                                 QSettings *settings, QWidget *parent)
    : QWidget(parent), centerPort_(centerPort), radarPort_(radarPort), settings_(settings) {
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
    setRunning(false);
    status_->setText(QStringLiteral("未启动本窗口管理的仿真。外部启动的仿真仍可通过本机端口接入。"));
    control_.setSocketOptions(QLocalServer::UserAccessOption);
    connect(start_, &QPushButton::clicked, this, &SimulationPanel::launch);
    connect(stop_, &QPushButton::clicked, this, &SimulationPanel::stop);
    connect(defaults_, &QPushButton::clicked, this, &SimulationPanel::restore);
    connect(export_, &QPushButton::clicked, this, [this] {
        const auto path = QFileDialog::getSaveFileName(this, QStringLiteral("导出场景 CSV"),
            QStringLiteral("simulation.csv"), QStringLiteral("CSV (*.csv)"));
        if (!path.isEmpty()) {
            exportCsv(path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive)
                         ? path : path + QStringLiteral(".csv"));
        }
    });
    connect(&control_, &QLocalServer::newConnection, this, [this] {
        auto *connection = control_.nextPendingConnection();
        if (stopping_ || child_) {
            connection->disconnectFromServer();
            connection->deleteLater();
            return;
        }
        child_ = connection;
    });
    connect(&process_, &QProcess::readyReadStandardOutput, this, [this] {
        pendingOutput_ += process_.readAllStandardOutput();
        qsizetype end = pendingOutput_.indexOf('\n');
        while (end >= 0) {
            const auto line = pendingOutput_.left(end).trimmed();
            pendingOutput_.remove(0, end + 1);
            if (line.startsWith("READY ") && !stopping_) {
                report(QStringLiteral("仿真已绑定端口 · %1").arg(QString::fromUtf8(line.mid(6))));
                if (settings_) {
                    settings_->setValue(QStringLiteral("scenario/kind"), scene_->currentData());
                    settings_->setValue(QStringLiteral("scenario/targets"), targets_->value());
                    settings_->setValue(QStringLiteral("scenario/seed"), seed_->text());
                    settings_->setValue(QStringLiteral("scenario/seconds"), duration_->value());
                    settings_->sync();
                }
            }
            end = pendingOutput_.indexOf('\n');
        }
    });
    connect(&process_, &QProcess::readyReadStandardError, this, [this] {
        const auto lines = QString::fromUtf8(process_.readAllStandardError()).trimmed();
        if (!lines.isEmpty()) {
            status_->setToolTip(lines);
            report(lines, QStringLiteral("ERROR"));
        }
    });
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            control_.close();
            setRunning(false);
            report(QStringLiteral("无法启动 RadarSimulator · %1").arg(process_.errorString()),
                   QStringLiteral("ERROR"));
        }
    });
    connect(&process_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this](int code, QProcess::ExitStatus status) {
        if (child_) {
            child_->deleteLater();
            child_ = nullptr;
        }
        control_.close();
        setRunning(false);
        if (status == QProcess::NormalExit && code == 0) {
            report(QStringLiteral("本地仿真已正常退出"));
        } else {
            report(QStringLiteral("仿真退出 · 退出码 %1。请检查端口占用和运行日志。").arg(code),
                   QStringLiteral("ERROR"));
        }
    });
}

SimulationPanel::~SimulationPanel() {
    disconnect(&process_, nullptr, this, nullptr);
    control_.close();
    if (child_) {
        child_->abort();
    }
    if (process_.state() != QProcess::NotRunning && !process_.waitForFinished(kStopTimeoutMs)) {
        process_.kill();
        process_.waitForFinished(kStopTimeoutMs);
    }
}

void SimulationPanel::report(const QString &message, const QString &level) {
    status_->setText(message);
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

void SimulationPanel::setRunning(bool running) {
    start_->setEnabled(!running);
    stop_->setEnabled(running);
    defaults_->setEnabled(!running);
    scene_->setEnabled(!running);
    seed_->setEnabled(!running);
    targets_->setEnabled(!running);
    duration_->setEnabled(!running);
}

void SimulationPanel::launch() {
    if (process_.state() != QProcess::NotRunning) {
        return;
    }
    bool validSeed = false;
    const auto seed = seed_->text().toUInt(&validSeed);
    if (!validSeed) {
        report(QStringLiteral("随机种子须为 0 到 4294967295 的整数"), QStringLiteral("WARN"));
        return;
    }
    const auto path = QCoreApplication::applicationDirPath() +
#ifdef Q_OS_WIN
        QStringLiteral("/RadarSimulator.exe");
#else
        QStringLiteral("/RadarSimulator");
#endif
    if (!QFileInfo(path).isFile()) {
        report(QStringLiteral("请将 RadarSimulator 与 CommandCenter 放在同一个目录"), QStringLiteral("ERROR"));
        return;
    }
    const auto session = QStringLiteral("radar-sim-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!control_.listen(session)) {
        report(QStringLiteral("本地进程控制不可用 · %1").arg(control_.errorString()), QStringLiteral("ERROR"));
        return;
    }
    stopping_ = false;
    pendingOutput_.clear();
    status_->setToolTip({});
    setRunning(true);
    report(QStringLiteral("正在启动本地仿真"));
    process_.start(path, {QStringLiteral("--radar-port"), QString::number(radarPort_),
                          QStringLiteral("--center-port"), QString::number(centerPort_),
                          QStringLiteral("--scene"), scene_->currentData().toString(),
                          QStringLiteral("--targets"), QString::number(targets_->value()),
                          QStringLiteral("--seed"), QString::number(seed),
                          QStringLiteral("--scene-seconds"), QString::number(duration_->value()),
                          QStringLiteral("--local-controller"), session});
}

void SimulationPanel::stop() {
    if (process_.state() == QProcess::NotRunning || stopping_) {
        return;
    }
    stopping_ = true;
    stop_->setEnabled(false);
    report(QStringLiteral("正在停止本地仿真"));
    control_.close();
    if (child_) {
        child_->disconnectFromServer();
    }
    const qint64 processId = process_.processId();
    QTimer::singleShot(kStopTimeoutMs, this, [this, processId] {
        if (stopping_ && process_.state() != QProcess::NotRunning && process_.processId() == processId) {
            process_.kill();
        }
    });
}

void SimulationPanel::exportCsv(const QString &path) {
    if (!export_->isEnabled() || path.isEmpty()) {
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
    export_->setEnabled(false);
    exportStatus_->setText(QStringLiteral("正在导出场景…"));
    auto *watcher = new QFutureWatcher<history::ExportResult>(this);
    connect(watcher, &QFutureWatcher<history::ExportResult>::finished, this, [this, watcher, path] {
        const auto result = watcher->result();
        watcher->deleteLater();
        export_->setEnabled(true);
        exportStatus_->setText(result.error.isEmpty() ? QStringLiteral("已保存 %1 条 · %2")
                .arg(result.rows).arg(QFileInfo(path).fileName())
            : QStringLiteral("导出失败 · %1").arg(result.error));
    });
    watcher->setFuture(QtConcurrent::run(history::exportSimulationCsv, path, config));
}

} // namespace radar::app
