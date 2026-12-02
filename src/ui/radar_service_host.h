#pragma once

#include <QHostAddress>
#include <QObject>
#include <QString>
#include <QTimer>

namespace radar::network {
class RadarService;
} // namespace radar::network

namespace radar::ui {

// S1.5：RadarService 的宿主对象——把 "worker 线程 + 服务生命周期 + 关窗停止"
// 全部封在一个类里，调用方不需要记住任何销毁顺序。
//
// 线程约定：
//   - 本对象在 GUI 线程创建与使用；
//   - RadarService（含 QUdpSocket）在 worker 线程内 new（socket 亲和性）；
//   - 停止链路：invokeMethod(stop, Queued) → 等 serviceStopped → thread.quit()
//     → finished → deleteLater(service) → delete thread → emit serviceDown()。
class RadarServiceHost : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Starting, Running, Stopping, Stopped, Failed };

    explicit RadarServiceHost(QObject *parent = nullptr);
    ~RadarServiceHost() override;

    // 异步启动：接受参数后立即返回 true；结果通过 serviceReady / serviceDown 通知。
    // 失败时 state() == Failed，随后也发 serviceDown。
    bool start(const QHostAddress &local, quint16 localPort, const QHostAddress &peer,
               quint16 peerPort, QString *error = nullptr);

    // 幂等、非阻塞：重复调用只合并为一次停止。
    // 1 s 内未收到 serviceStopped 则 requestInterruption + quit，并发 shutdownTimedOut()。
    void shutdown();

    // 进程退出兜底：exec() 返回后调用，最多等 timeoutMs。禁止 terminate()。
    void waitForFinished(int timeoutMs);

    State state() const { return state_; }
    radar::network::RadarService *service() const { return service_; }
    QString lastError() const { return lastError_; }

signals:
    void serviceReady(radar::network::RadarService *service);
    void serviceDown();      // 每个启停周期恰好一次（成功停止 / 启动失败 / 超时）
    void shutdownTimedOut(); // stop() 请求发出 1 s 后仍未确认

private:
    void launchWorker();
    void finishCycle();

    QThread *worker_ = nullptr;
    QObject *workerContext_ = nullptr;
    radar::network::RadarService *service_ = nullptr;
    State state_ = State::Idle;
    QTimer shutdownTimer_;
    QHostAddress local_;
    QHostAddress peer_;
    quint16 localPort_ = 0;
    quint16 peerPort_ = 0;
    QString lastError_;
};

} // namespace radar::ui
