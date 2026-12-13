#include "command_center_window.h"
#include "radar_view.h"
#include "radar_protocol.h"
#include "target_detail.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QThread>
#include <QToolButton>
#include <QUdpSocket>
#include <QWindow>
#include <functional>
#include <iostream>

#define CHECK(test) do { if (!(test)) { std::cerr << __LINE__ << ": " #test "\n"; return 1; } } while (false)

namespace {
bool waitFor(const std::function<bool()> &test) {
    QElapsedTimer timer;
    timer.start();
    while (!test() && timer.elapsed() < 2500) {
        QApplication::processEvents();
        QThread::msleep(3);
    }
    return test();
}
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QTemporaryDir temp;
    CHECK(temp.isValid());
    QSettings settings(temp.filePath("test.ini"), QSettings::IniFormat);
    QUdpSocket peer, port;
    CHECK(peer.bind(QHostAddress::LocalHost, 0));
    CHECK(port.bind(QHostAddress::LocalHost, 0));
    const auto centerPort = port.localPort();
    port.close();
    radar::app::CommandCenterWindow window(centerPort, peer.localPort(), &settings);
    window.resize(1360, 840);
    window.show();

    auto *page = window.findChild<QWidget *>("courseReviewPage");
    auto *stack = window.findChild<QStackedWidget *>("workspacePages");
    const auto navigation = window.findChildren<QToolButton *>("workspaceNavigation");
    CHECK(page && stack && navigation.size() == 6);
    CHECK(navigation.at(5)->text() == QStringLiteral("仿真复核"));
    navigation.at(5)->click();
    CHECK(stack->currentWidget() == page);
    auto *tabs = page->findChild<QTabWidget *>();
    auto *reset = page->findChild<QPushButton *>("courseReset");
    auto *step = page->findChild<QPushButton *>("courseStep");
    auto *play = page->findChild<QPushButton *>("coursePlay");
    auto *generate = page->findChild<QPushButton *>("courseGenerateGroups");
    auto *count = page->findChild<QSpinBox *>("courseGroupCount");
    auto *capacity = page->findChild<QSpinBox *>("courseGroupCapacity");
    auto *summary = page->findChild<QLabel *>("courseSummary");
    auto *groupStatus = page->findChild<QLabel *>("courseGroupStatus");
    auto *observations = page->findChild<QTableWidget *>("courseObservationTable");
    auto *groups = page->findChild<QTableWidget *>("courseGroups");
    auto *radar = page->findChild<radar::ui::RadarView *>("courseRadar");
    auto *detail = page->findChild<radar::ui::TargetDetail *>("courseDetail");
    CHECK(tabs && reset && step && play && generate && count && capacity &&
        summary && groupStatus && observations && groups && radar && detail);
    CHECK(observations->rowCount() == 0 && !step->isEnabled() && !generate->isEnabled());
    reset->click();
    CHECK(step->isEnabled() && observations->rowCount() >= 4);
    observations->setCurrentCell(0, 0);
    const auto first = observations->item(0, 1)->text().toUShort();
    CHECK(radar->selectedTrack() == first && detail->currentTrackId() == first);
    const auto &mapTracks = radar->tracks();
    CHECK(mapTracks.size() >= 4);
    const auto candidate = mapTracks.last();
    const auto position = radar->trackScreenPosition(candidate);
    CHECK(position);
    QMouseEvent click(QEvent::MouseButtonPress, *position, radar->mapToGlobal(*position),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(radar, &click);
    CHECK(radar->selectedTrack() != 0 && detail->currentTrackId() == radar->selectedTrack());

    const auto arguments = app.arguments();
    const auto capture = [&](const QString &name) {
        if (arguments.size() != 2) return true;
        if (app.platformName() != "windows" || !QDir().mkpath(arguments.at(1))) return false;
        if (!waitFor([&] { return window.windowHandle()->isExposed(); })) return false;
        QApplication::processEvents();
        return window.grab().save(QDir(arguments.at(1)).filePath(name + ".png"));
    };
    CHECK(capture("course-observations"));

    // Normal localhost telemetry stays on the live view even when its type is
    // labelled simulated by the sender.
    radar::ui::RadarView *live = nullptr;
    for (auto *view : window.findChildren<radar::ui::RadarView *>()) {
        if (view != radar) live = view;
    }
    const auto *search = window.findChild<QPushButton *>("searchButton");
    CHECK(live && search && waitFor([&] { return search->isEnabled(); }));
    radar::protocol::TrackData wire;
    wire.trackId = 30501;
    wire.distance = 100;
    wire.quality = 90;
    const auto datagram = radar::protocol::encodeTrack(wire, {});
    CHECK(!datagram.isEmpty() && peer.writeDatagram(datagram, QHostAddress::LocalHost, centerPort) == datagram.size());
    CHECK(waitFor([&] { return !live->tracks().isEmpty() && live->tracks().first().trackId == wire.trackId; }));
    for (const auto &entry : radar->tracks()) CHECK(entry.trackId != wire.trackId);

    tabs->setCurrentIndex(1);
    count->setValue(1);
    capacity->setValue(1);
    generate->click();
    CHECK(groups->rowCount() == 0 && groupStatus->text().contains(QStringLiteral("容量不足")));
    count->setValue(3);
    capacity->setValue(4);
    generate->click();
    CHECK(groups->rowCount() == 3 && groupStatus->text().contains(QStringLiteral("容量检查通过")));
    groups->setCurrentCell(0, 0);
    CHECK(!radar->highlightedTracks().isEmpty());
    CHECK(capture("course-review-groups"));

    capacity->setValue(5);
    CHECK(groups->rowCount() == 0 && radar->highlightedTracks().isEmpty());
    generate->click();
    CHECK(groups->rowCount() == 3);
    step->click();
    CHECK(groups->rowCount() == 0 && summary->text().contains("500 ms"));
    for (int i = 0; i < 10; ++i) step->click();
    CHECK(summary->text().contains("5500 ms"));
    play->click();
    CHECK(waitFor([&] { return summary->text().contains("6000 ms"); }));
    navigation.at(0)->click();
    CHECK(play->text() == QStringLiteral("播放"));
    QApplication::processEvents();
    CHECK(!peer.hasPendingDatagrams() && !window.hasReceivedStatus());
    window.close();
    std::cout << "PASS formal workspace, synthetic source, PPI/list/details, capacity, grouping, stale results and UDP isolation\n";
    return 0;
}
