#include "radar_service_host.h"

#include "radar_service.h"

#include <QThread>

namespace radar::ui {

RadarServiceHost::RadarServiceHost(QObject *parent) : QObject(parent) {
    shutdownTimer_.setSingleShot(true);
    connect(&shutdownTimer_, &QTimer::timeout, this, [this] {
        if (state_ != State::Stopping) {
            return; // 迟到的超时：状态机守门
        }
        state_ = State::Failed;
        if (worker_) {
            worker_->requestInterruption();
            worker_->quit();
        }
        emit shutdownTimedOut();
    });
}

RadarServiceHost::~RadarServiceHost() {
    if (worker_) {
        if (state_ == State::Running || state_ == State::Stopping) {
            shutdown();
        }
        waitForFinished(3000);
    }
}

bool RadarServiceHost::start(const QHostAddress &local, quint16 localPort,
                             const QHostAddress &peer, quint16 peerPort, QString *error) {
    if (state_ == State::Starting || state_ == State::Running || state_ == State::Stopping) {
        if (error) {
            *error = QStringLiteral("host is already starting, running or stopping");
        }
        return false;
    }
    if (worker_) {
        // 上一周期已结束但线程对象尚未清理，先收尾再启动。
        if (error) {
            *error = QStringLiteral("previous worker not yet cleaned up");
        }
        return false;
    }
    if (error) {
        error->clear();
    }
    local_ = local;
    localPort_ = localPort;
    peer_ = peer;
    peerPort_ = peerPort;
    launchWorker();
    return true;
}

void RadarServiceHost::launchWorker() {
    state_ = State::Starting;
    worker_ = new QThread(this);
    workerContext_ = new QObject;
    workerContext_->moveToThread(worker_);

    connect(worker_, &QThread::finished, workerContext_, &QObject::deleteLater);
    connect(worker_, &QThread::started, workerContext_, [this] {
        // 服务必须在 worker 线程内 new：QUdpSocket 是 UdpTransport 的成员，moveToThread 带不走。
        auto *svc = new radar::network::RadarService(workerContext_);
        QString err;
        const bool ok = svc->start(local_, localPort_, peer_, peerPort_, &err);

        // 停止确认要尽早挂上：即使随后立刻 shutdown 也能走正常链路。
        QObject::connect(svc, &radar::network::RadarService::serviceStopped, this, [this] {
            if (state_ != State::Stopping) {
                return; // 迟到的确认：忽略
            }
            shutdownTimer_.stop();
            if (worker_) {
                worker_->quit();
            }
        });

        QMetaObject::invokeMethod(this, [this, svc, ok, err] {
            if (!worker_) {
                // 宿主在启动完成前就被析构，线程马上退出，svc 随 workerContext 清理。
                return;
            }
            if (ok && state_ == State::Starting) {
                service_ = svc;
                state_ = State::Running;
                emit serviceReady(service_);
            } else if (ok && state_ == State::Stopping) {
                // start 期间就收到 shutdown：立刻进入停止链路。
                service_ = svc;
                shutdownTimer_.start(1000);
                QMetaObject::invokeMethod(service_, &radar::network::RadarService::stop,
                                          Qt::QueuedConnection);
            } else {
                lastError_ = err;
                state_ = State::Failed;
                worker_->quit(); // finished 里统一发 serviceDown
            }
        }, Qt::QueuedConnection);
    });

    connect(worker_, &QThread::finished, this, [this] { finishCycle(); });
    worker_->start();
}

void RadarServiceHost::shutdown() {
    if (state_ == State::Idle || state_ == State::Stopped) {
        return;
    }
    if (state_ == State::Stopping) {
        return; // 重复请求共用一次确认（契约）
    }
    state_ = State::Stopping;
    shutdownTimer_.start(1000);
    if (service_ == nullptr) {
        // 服务尚未就绪：start 完成回调会看到 Stopping 并进入停止链路；
        // 若线程已经起来但回调还没到，让事件循环继续即可。
        return;
    }
    if (QThread::currentThread() == service_->thread()) {
        service_->stop();
    } else {
        QMetaObject::invokeMethod(service_, &radar::network::RadarService::stop,
                                  Qt::QueuedConnection);
    }
}

void RadarServiceHost::finishCycle() {
    shutdownTimer_.stop();
    if (state_ == State::Stopping) {
        state_ = State::Stopped;
    }
    service_ = nullptr;
    workerContext_ = nullptr;
    if (worker_) {
        worker_->deleteLater();
        worker_ = nullptr;
    }
    emit serviceDown();
}

void RadarServiceHost::waitForFinished(int timeoutMs) {
    if (worker_) {
        worker_->wait(timeoutMs);
    }
}

} // namespace radar::ui
