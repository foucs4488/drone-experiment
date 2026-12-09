#include "command_center_window.h"
#include "history_page.h"
#include "simulation_panel.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QThread>
#include <QToolButton>
#include <QUdpSocket>
#include <iostream>

namespace {
bool waitFor(const std::function<bool()> &condition) {
    QElapsedTimer elapsed;
    elapsed.start();
    while (!condition() && elapsed.elapsed() < 7000) {
        QApplication::processEvents();
        QThread::msleep(5);
    }
    return condition();
}
}

#define CHECK(test) do { if (!(test)) { std::cerr << __LINE__ << ": " #test "\n"; return 1; } } while (false)

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QTemporaryDir dir;
    CHECK(dir.isValid());
    QUdpSocket center, radar;
    CHECK(center.bind(QHostAddress::LocalHost, 0) && radar.bind(QHostAddress::LocalHost, 0));
    const auto centerPort = center.localPort();
    const auto radarPort = radar.localPort();
    center.close();
    radar.close();
    radar::app::CommandCenterWindow window(centerPort, radarPort);
    window.show();
    auto *history = window.findChild<radar::ui::HistoryPage *>();
    auto *simulation = window.findChild<radar::app::SimulationPanel *>();
    auto *pages = window.findChild<QStackedWidget *>("workspacePages");
    CHECK(history && simulation && pages);
    const auto controls = window.findChildren<QToolButton *>("workspaceNavigation");
    CHECK(controls.size() == 5);
    controls.last()->click();
    CHECK(pages->currentWidget() == history);
    const auto path = dir.filePath("simulation.csv");
    CHECK(simulation->findChild<QPushButton *>("exportSimulationHistory") != nullptr);
    simulation->exportCsv(path);
    CHECK(waitFor([&] { return QFile::exists(path); }));
    const auto validate = history->findChild<QPushButton *>("validateHistory");
    const auto apply = history->findChild<QPushButton *>("applyHistory");
    const auto preview = history->findChild<QTableWidget *>("historyPreview");
    const auto active = history->findChild<QLabel *>("historyActive");
    const auto status = history->findChild<QLabel *>("historyImportStatus");
    CHECK(validate && apply && preview && active && status);
    history->openCsv(path);
    CHECK(waitFor([&] { return validate->isEnabled(); }));
    CHECK(preview->rowCount() == 20 && preview->horizontalHeaderItem(0)->text() == "elapsed_ms");
    validate->click();
    CHECK(waitFor([&] { return apply->isEnabled(); }));
    apply->click();
    CHECK(active->text().contains("simulation.csv"));
    CHECK(preview->item(0, 0)->text() == "0" && preview->horizontalHeaderItem(0)->text() == QStringLiteral("相对毫秒"));
    CHECK(!window.hasReceivedStatus());
    history->openCsv(dir.filePath("missing.csv"));
    CHECK(waitFor([&] { return status->text().contains(QStringLiteral("无法打开")); }));
    CHECK(!apply->isEnabled() && active->text().contains("simulation.csv"));
    window.close();
    std::cout << "Workspace entry, simulation export, CSV preview/validation/apply, and failed replacement passed\n";
    return 0;
}
