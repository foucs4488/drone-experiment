#include "command_center_window.h"
#include "history_page.h"
#include "simulation_panel.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QLineEdit>
#include <QSlider>
#include <QWindow>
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
    window.resize(1360, 860);
    window.show();
    auto *history = window.findChild<radar::ui::HistoryPage *>();
    auto *simulation = window.findChild<radar::app::SimulationPanel *>();
    auto *pages = window.findChild<QStackedWidget *>("workspacePages");
    CHECK(history && simulation && pages);
    const auto controls = window.findChildren<QToolButton *>("workspaceNavigation");
    CHECK(controls.size() == 8 && controls.at(4)->text() == QStringLiteral("历史数据"));
    controls.at(4)->click();
    CHECK(pages->currentWidget() == history);
    const auto path = dir.filePath("simulation.csv");
    auto *exportButton = simulation->findChild<QPushButton *>("exportSimulationHistory");
    auto *exportStatus = simulation->findChild<QLabel *>("simulationExportStatus");
    auto *defaults = simulation->findChild<QPushButton *>("restoreSimulationDefaults");
    CHECK(exportButton && exportStatus && defaults);
    for (auto *spin : simulation->findChildren<QSpinBox *>())
        spin->setValue(spin->maximum() == 100 ? 100 : 4900);
    simulation->exportCsv(path);
    CHECK(exportButton->text().contains("取消"));
    exportButton->click();
    CHECK(waitFor([&] { return exportStatus->text().contains("已取消") && exportButton->isEnabled(); }));
    CHECK(!QFile::exists(path));
    defaults->click();
    simulation->exportCsv(path);
    CHECK(waitFor([&] { return exportStatus->text().contains("已保存 2408") && QFile::exists(path); }));
    const auto validate = history->findChild<QPushButton *>("validateHistory");
    const auto apply = history->findChild<QPushButton *>("applyHistory");
    const auto preview = history->findChild<QTableWidget *>("historyPreview");
    const auto active = history->findChild<QLabel *>("historyActive");
    const auto status = history->findChild<QLabel *>("historyImportStatus");
    CHECK(validate && apply && preview && active && status);
    history->openCsv(path);
    CHECK(waitFor([&] { return validate->isEnabled(); }));
    CHECK(preview->rowCount() == 20 && preview->horizontalHeaderItem(0)->text() == "elapsed_ms");
    CHECK(preview->verticalHeaderItem(0) && preview->verticalHeaderItem(0)->text().contains("2"));
    auto *column = history->findChild<QComboBox *>("historyColumn0");
    auto *clearButton = history->findChild<QPushButton *>("historyClear");
    CHECK(column && column->count() > 1 && clearButton && clearButton->isEnabled());
    history->openCsv(dir.filePath("missing.csv"));
    CHECK(waitFor([&] { return clearButton->isEnabled(); }));
    CHECK(column->count() == 0 && !validate->isEnabled() && !apply->isEnabled());
    clearButton->click();
    CHECK(!clearButton->isEnabled() && preview->rowCount() == 0);
    history->openCsv(path);
    CHECK(waitFor([&] { return validate->isEnabled(); }));
    validate->click();
    CHECK(waitFor([&] { return apply->isEnabled(); }));
    apply->click();
    CHECK(active->text().contains("simulation.csv"));
    CHECK(preview->item(0, 0)->text() == "0" && preview->horizontalHeaderItem(0)->text() == QStringLiteral("相对毫秒"));
    CHECK(!window.hasReceivedStatus());
    // A preview is a snapshot. A file changed in place must be previewed again,
    // even if the header and length are identical.
    const auto changed = dir.filePath("changed.csv");
    QFile input(changed);
    CHECK(input.open(QIODevice::WriteOnly));
    input.write("elapsed_ms,id,x,y\n\n0,A,1,2\n");
    input.close();
    history->openCsv(changed);
    CHECK(waitFor([&] { return validate->isEnabled() && preview->rowCount() == 1; }));
    CHECK(preview->verticalHeaderItem(0) && preview->verticalHeaderItem(0)->text().contains("3"));
    CHECK(input.open(QIODevice::WriteOnly));
    input.write("elapsed_ms,id,x,y\n\n0,B,3,4\n");
    input.close();
    validate->click();
    CHECK(waitFor([&] { return validate->isEnabled(); }));
    CHECK(!apply->isEnabled() && status->text().contains(QStringLiteral("已变化")));
    CHECK(active->text().contains("simulation.csv"));
    simulation->exportCsv(path);
    const auto exportMessage = simulation->findChild<QLabel *>("simulationExportStatus");
    CHECK(exportMessage && exportMessage->text().contains(QStringLiteral("原件")));
    history->openCsv(dir.filePath("missing.csv"));
    CHECK(waitFor([&] { return status->text().contains(QStringLiteral("无法打开")); }));
    CHECK(!apply->isEnabled() && active->text().contains("simulation.csv"));
    const auto example = history->findChild<QPushButton *>("historyExample");
    const auto play = history->findChild<QPushButton *>("historyPlay");
    const auto clock = history->findChild<QLabel *>("historyPosition");
    const auto timeline = history->findChild<QSlider *>("historyTimeline");
    const auto speed = history->findChild<QComboBox *>("historySpeed");
    const auto estimate = history->findChild<QCheckBox *>("historyEstimate");
    const auto tracks = history->findChild<QTableWidget *>("historyTracks");
    const auto filter = history->findChild<QLineEdit *>("historyFilter");
    const auto details = history->findChild<QLabel *>("historyDetails");
    const auto cancel = history->findChild<QPushButton *>("cancelHistory");
    CHECK(example && play && clock && timeline && speed && estimate && tracks && filter && details && cancel);

    example->click();
    CHECK(waitFor([&] { return validate->isEnabled(); }));
    CHECK(preview->horizontalHeaderItem(0)->text() == "vehicle_id");
    validate->click();
    CHECK(waitFor([&] { return apply->isEnabled(); }));
    CHECK(status->text().contains(QStringLiteral("有效 6189")) && status->text().contains(QStringLiteral("拒收 0")));
    const auto args = app.arguments();
    QString capture;
    if (args.size() == 2) {
        capture = args.at(1);
        CHECK(app.platformName() == "windows");
        CHECK(waitFor([&] { return window.windowHandle()->isExposed(); }));
        CHECK(window.grab().save(capture + "/ngsim-validation.png"));
    }
    apply->click();
    CHECK(active->text().contains(QStringLiteral("公开车辆历史轨迹（视频提取）")));
    CHECK(tracks->rowCount() > 70 && timeline->value() == 0);
    speed->setCurrentIndex(3);
    play->click();
    CHECK(waitFor([&] { return timeline->value() > 3000; }));
    play->click();
    CHECK(clock->text().contains(QStringLiteral("已暂停")));
    timeline->setValue(55000);
    CHECK(tracks->rowCount() > 70);
    const QString id = tracks->item(0, 0)->text();
    filter->setText(id);
    CHECK(tracks->rowCount() == 1 && tracks->item(0, 0)->text() == id);
    tracks->cellClicked(0, 0);
    CHECK(details->text().contains(id) && details->text().contains(QStringLiteral("观测位置")));
    estimate->setChecked(true);
    CHECK(details->text().contains(QStringLiteral("估计")));
    estimate->setChecked(false);
    filter->clear();
    CHECK(tracks->rowCount() > 70);
    tracks->cellClicked(0, 0);
    if (!capture.isEmpty()) CHECK(window.grab().save(capture + "/ngsim-replay.png"));
    timeline->setValue(timeline->maximum());
    CHECK(clock->text().contains(QStringLiteral("已结束")));
    play->click();
    CHECK(waitFor([&] { return timeline->value() > 0 && timeline->value() < timeline->maximum(); }));
    controls.first()->click();
    CHECK(clock->text().contains(QStringLiteral("播放中")) == false || !play->isVisible());
    controls.at(4)->click();
    CHECK(!window.hasReceivedStatus());
    history->findChild<QPushButton *>("historyClear")->click();
    CHECK(preview->rowCount() == 0 && !validate->isEnabled() && !apply->isEnabled());
    CHECK(tracks->rowCount() == 0 && details->text().isEmpty());

    example->click();
    CHECK(waitFor([&] { return validate->isEnabled(); }));
    validate->click();
    cancel->click();
    CHECK(waitFor([&] { return status->text().contains(QStringLiteral("已取消导入")); }));
    CHECK(!apply->isEnabled());

    auto *closing = new radar::ui::HistoryPage;
    closing->openCsv(":/history/ngsim/us101.csv");
    delete closing;
    history->openCsv(":/history/overhead-crossing.csv");
    CHECK(waitFor([&] { return validate->isEnabled(); }));
    validate->click();
    CHECK(waitFor([&] { return apply->isEnabled(); }));
    apply->click();
    CHECK(tracks->rowCount() == 1);
    timeline->setValue(timeline->maximum() / 2);
    tracks->cellClicked(0, 0);
    CHECK(tracks->item(0, 1)->text() == "0.00" && tracks->item(0, 2)->text() == "0.00");
    CHECK(details->text().contains(QStringLiteral("原始斜距 600.00")));
    if (!capture.isEmpty()) CHECK(window.grab().save(capture + "/center-crossing.png"));
    const auto start = history->findChild<QDoubleSpinBox *>("historyStart");
    const auto end = history->findChild<QDoubleSpinBox *>("historyEnd");
    CHECK(start && end);
    start->setValue(4.0);
    end->setValue(5.0);
    CHECK(timeline->value() > 65000 && timeline->value() < 70000);
    timeline->setValue(100000);
    CHECK(clock->text().contains(QStringLiteral("已结束")) && timeline->value() < timeline->maximum());
    QFile filtered(dir.filePath("interval.csv"));
    history->exportTo(filtered.fileName(), false);
    CHECK(waitFor([&] { return status->text().contains(QStringLiteral("导出完成")); }));
    CHECK(filtered.open(QIODevice::ReadOnly));
    const auto points = filtered.readAll().trimmed().split('\n');
    CHECK(points.size() == 3 && points.at(1).startsWith("4000,") && points.at(2).startsWith("5000,"));
    history->findChild<QPushButton *>("historyReturnPlayback")->click();
    const auto leica = history->findChild<QPushButton *>("historyLeicaExample");
    CHECK(leica && leica->isEnabled());
    leica->click();
    CHECK(waitFor([&] { return validate->isEnabled(); }));
    CHECK(preview->horizontalHeaderItem(0)->text() == "elapsed_ms" && preview->item(0, 1)->text() == "uzh-leica-01");
    validate->click();
    CHECK(waitFor([&] { return apply->isEnabled(); }));
    CHECK(status->text().contains(QStringLiteral("有效 1545")) && status->text().contains(QStringLiteral("拒收 0")));
    if (!capture.isEmpty()) CHECK(window.grab().save(capture + "/uzh-leica-validation.png"));
    apply->click();
    CHECK(active->text().contains(QStringLiteral("UZH-FPV Leica")) && active->text().contains(QStringLiteral("轨迹 8")));
    CHECK(tracks->rowCount() == 1 && tracks->item(0, 0)->text() == "uzh-leica-01");
    play->click();
    CHECK(waitFor([&] { return timeline->value() > 0; }));
    play->click();
    timeline->setValue(50000);
    CHECK(tracks->rowCount() > 0);
    tracks->cellClicked(0, 0);
    CHECK(!details->text().isEmpty() && !window.hasReceivedStatus());
    if (!capture.isEmpty()) CHECK(window.grab().save(capture + "/uzh-leica-replay.png"));
    std::cout << "PASS UZH-FPV Leica history UI: accepted=1545 rejected=0 trajectories=8\n";
    window.close();
    std::cout << "PASS workspace import, NGSIM preview and validation, replay/seek/speed/filter, cancellation and worker shutdown\n";
    return 0;
}
