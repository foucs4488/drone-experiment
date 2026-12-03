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
        shutdown();
        // 退出确认在 worker 线程内结束事件循环，析构期间无需 GUI 分发消息。
        worker_->wait();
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
    lastError_.clear();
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
    auto *const worker = worker_;
    auto *const context = workerContext_;

    connect(worker, &QThread::finished, context, &QObject::deleteLater);
    connect(worker, &QThread::started, context, [this, worker, context] {
        // 服务必须在 worker 线程内 new：QUdpSocket 是 UdpTransport 的成员，moveToThread 带不走。
        auto *svc = new radar::network::RadarService(context);
        QString err;
        const bool ok = svc->start(local_, localPort_, peer_, peerPort_, &err);

        QMetaObject::invokeMethod(this, [this, worker, svc, ok, err] {
            if (worker_ != worker || state_ != State::Starting) {
                return;
            }
            if (ok) {
                service_ = svc;
                state_ = State::Running;
                emit serviceReady(service_);
            } else {
                lastError_ = err;
                state_ = State::Failed;
                worker->quit();
            }
        }, Qt::QueuedConnection);
    });

    connect(worker_, &QThread::finished, this, [this] { finishCycle(); });
    worker_->start();
}

void RadarServiceHost::shutdown() {
    if (state_ != State::Starting && state_ != State::Running) {
        return;
    }
    state_ = State::Stopping;
    service_ = nullptr;
    shutdownTimer_.start(1000);
    // started 在 worker 事件循环启动前创建服务，启动期间也可以排队停机。
    auto *const worker = worker_;
    auto *const context = workerContext_;
    QMetaObject::invokeMethod(context, [this, worker, context] {
        auto *service = context->findChild<radar::network::RadarService *>();
        Q_ASSERT(service);
        connect(service, &radar::network::RadarService::serviceStopped, this,
                [this] { shutdownTimer_.stop(); }, Qt::QueuedConnection);
        connect(service, &radar::network::RadarService::serviceStopped, context,
                [worker] { worker->quit(); }, Qt::DirectConnection);
        service->stop();
    }, Qt::QueuedConnection);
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
