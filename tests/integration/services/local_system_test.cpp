#include "command_center_window.h"
#include "ui/radar_view.h"
#include "ui/target_detail.h"
#include "ui/target_list.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QLabel>
#include <QMouseEvent>
#include <QProcess>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QUdpSocket>

#include <functional>
#include <iostream>

namespace {

bool waitUntil(const std::function<bool()> &predicate, int timeoutMs) {
    if (predicate()) {
        return true;
    }
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (predicate()) {
            loop.quit();
        }
    });
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    poll.start(20);
    loop.exec();
    return predicate();
}

struct SimulatorProcess {
    QProcess process;

    ~SimulatorProcess() {
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(2000);
        }
    }

    bool start(const QString &path, quint16 radar, quint16 center, const QString &mode, int runMs) {
        process.start(path, {"--radar-port", QString::number(radar), "--center-port", QString::number(center),
                             "--ack", mode, "--ack-delay-ms", "180", "--exit-after-ms", QString::number(runMs)});
        QByteArray output;
        const bool ready = process.waitForStarted(5000) && waitUntil([&] {
            output += process.readAllStandardOutput();
            return output.startsWith("READY ") || process.state() == QProcess::NotRunning;
        }, 5500) && output.startsWith("READY ");
        if (!ready) {
            std::cerr << "Simulator readiness failed: " << process.readAllStandardError().constData() << '\n';
        }
        return ready;
    }

    bool exitedNormally() const {
        return process.state() == QProcess::NotRunning &&
               process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    }
};

} // namespace

#define CHECK(condition) do { if (!(condition)) { std::cerr << "Failed at line " << __LINE__ \
    << ": " #condition "\n"; return 1; } } while (false)

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    CHECK(app.arguments().size() == 2);
    const auto simulatorPath = app.arguments().at(1);
    QUdpSocket portA, portB;
    CHECK(portA.bind(QHostAddress::LocalHost, 0));
    CHECK(portB.bind(QHostAddress::LocalHost, 0));
    const auto radarPort = portA.localPort();
    const auto centerPort = portB.localPort();
    portA.close();
    portB.close();

    {
        SimulatorProcess simulator;
        radar::app::CommandCenterWindow window(centerPort, radarPort);
        window.show();
        auto *view = window.findChild<radar::ui::RadarView *>("liveRadar");
        auto *list = window.findChild<radar::ui::TargetList *>();
        auto *detail = window.findChild<radar::ui::TargetDetail *>("detailContent");
        auto *state = window.findChild<QLabel *>("radarStatus");
        auto *link = window.findChild<QLabel *>("linkStatus");
        auto *button = window.findChild<QPushButton *>("standbyButton");
        auto *search = window.findChild<QPushButton *>("searchButton");
        auto *history = window.findChild<QTableWidget *>("historyTable");
        auto *tabs = window.findChild<QStackedWidget *>("workspacePages");
        CHECK(view && list && detail && state && link && button && search && history && tabs);
        CHECK(waitUntil([&] { return search->isEnabled(); }, 5000));
        CHECK(simulator.start(simulatorPath, radarPort, centerPort, "normal", 9500));
        CHECK(waitUntil([&] { return list->rowCount() >= 4 && state->text().contains(QStringLiteral("搜索")); }, 5000));
        CHECK(view->tracks().size() == list->tracks().size());
        const auto original = list->tracks().first();
        CHECK(waitUntil([&] {
            const auto *track = list->trackAt(original.trackId);
            return track && track->distance != original.distance;
        }, 1800));

        list->selectRow(0);
        CHECK(detail->currentTrackId() == original.trackId && view->selectedTrack() == original.trackId);
        const auto second = list->tracks().at(1);
        const auto projected = view->trackScreenPosition(second);
        CHECK(projected.has_value());
        const auto point = *projected;
        QMouseEvent press(QEvent::MouseButtonPress, point, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(view, &press);
        CHECK(list->selectedTrack() == second.trackId && detail->currentTrackId() == second.trackId);

        tabs->setCurrentIndex(1);
        bool receiptShown = false;
        QObject historyObserver;
        QObject::connect(history, &QTableWidget::itemChanged, &historyObserver, [&](const QTableWidgetItem *item) {
            if (item->row() == 0 && item->column() == 4 && item->text() == QStringLiteral("0")) {
                receiptShown = true;
            }
        });
        button->click();
        CHECK(waitUntil([&] {
            return history->rowCount() == 1 && history->item(0, 4)->text() == QStringLiteral("1") &&
                   state->text().contains(QStringLiteral("待机"));
        }, 3000));
        CHECK(history->item(0, 3)->text() == QStringLiteral("执行成功"));
        CHECK(receiptShown);
        CHECK(!window.findChild<QPushButton *>("trackButton")->isEnabled());
        CHECK(search->isEnabled());
        search->click();
        CHECK(waitUntil([&] {
            return history->rowCount() == 2 && history->item(1, 4)->text() == QStringLiteral("1") &&
                   state->text().contains(QStringLiteral("搜索"));
        }, 3000));
        CHECK(history->item(1, 1)->text() == QStringLiteral("搜索"));
        tabs->setCurrentIndex(0);
        CHECK(waitUntil([&] { return simulator.exitedNormally() && link->text().contains(QStringLiteral("超时")); }, 13000));
        CHECK(waitUntil([&] { return list->rowCount() == 0 && detail->currentTrackId() == 0 &&
                                     view->selectedTrack() == 0 && view->tracks().isEmpty(); }, 14000));
        window.close();
    }

    // Immediately close and rebind the same pair of local endpoints.
    { radar::app::CommandCenterWindow fast(centerPort, radarPort); fast.show(); fast.close(); }
    SimulatorProcess silent;
    radar::app::CommandCenterWindow again(centerPort, radarPort);
    again.show();
    auto *state = again.findChild<QLabel *>("radarStatus");
    auto *history = again.findChild<QTableWidget *>("historyTable");
    auto *search = again.findChild<QPushButton *>("searchButton");
    CHECK(waitUntil([&] { return search->isEnabled(); }, 5000));
    CHECK(silent.start(simulatorPath, radarPort, centerPort, "silent", 9000));
    CHECK(waitUntil([&] { return state->text().contains(QStringLiteral("搜索")); }, 5000));
    again.findChild<QStackedWidget *>("workspacePages")->setCurrentIndex(1);
    again.findChild<QPushButton *>("standbyButton")->click();
    CHECK(waitUntil([&] { return history->rowCount() == 1 &&
                                history->item(0, 3)->text() == QStringLiteral("未收到雷达应答"); }, 6000));
    CHECK(history->item(0, 5)->text() == QStringLiteral("3"));
    CHECK(state->text().contains(QStringLiteral("搜索")));
    again.close();
    CHECK(waitUntil([&] { return silent.exitedNormally(); }, 8500));
    std::cout << "Moving tracks, PPI/list selection, standby/search ACKs, expiry, timeout and endpoint restart passed\n";
    return 0;
}
