#include "history_page.h"
#include "command_center_window.h"
#include "history_heatmap_view.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QThread>
#include <QToolButton>
#include <QUdpSocket>
#include <iostream>

#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; return 1; } } while (false)

namespace {
bool waitEnabled(QPushButton *button) {
    QElapsedTimer elapsed;
    elapsed.start();
    while (!button->isEnabled() && elapsed.elapsed() < 5000) {
        QApplication::processEvents();
        QThread::msleep(5);
    }
    return button->isEnabled();
}
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QTemporaryDir temp;
    CHECK(temp.isValid());
    QUdpSocket local, peer;
    CHECK(local.bind(QHostAddress::LocalHost, 0) && peer.bind(QHostAddress::LocalHost, 0));
    const auto localPort = local.localPort(), peerPort = peer.localPort();
    local.close();
    peer.close();
    radar::app::CommandCenterWindow window(localPort, peerPort);
    window.resize(1400, 900);
    window.show();
    auto *history = window.findChild<radar::ui::HistoryPage *>();
    const auto navigation = window.findChildren<QToolButton *>("workspaceNavigation");
    CHECK(history && navigation.size() > 4);
    navigation.at(4)->click();
    auto &page = *history;
    auto *validate = page.findChild<QPushButton *>("validateHistory");
    auto *apply = page.findChild<QPushButton *>("applyHistory");
    auto *heat = page.findChild<QCheckBox *>("historyHeatmap");
    auto *scope = page.findChild<QComboBox *>("historyHeatScope");
    auto *grid = page.findChild<QComboBox *>("historyHeatGrid");
    auto *save = page.findChild<QPushButton *>("historyHeatExport");
    auto *filter = page.findChild<QLineEdit *>("historyFilter");
    auto *category = page.findChild<QLineEdit *>("historyCategory");
    auto *start = page.findChild<QDoubleSpinBox *>("historyStart");
    auto *end = page.findChild<QDoubleSpinBox *>("historyEnd");
    auto *seek = page.findChild<QSlider *>("historyTimeline");
    auto *estimate = page.findChild<QCheckBox *>("historyEstimate");
    auto *ppi = page.findChild<QWidget *>("historyPpi");
    auto *tracks = page.findChild<QTableWidget *>("historyTracks");
    auto *view = static_cast<radar::ui::HistoryHeatmapView *>(page.findChild<QWidget *>("historyHeatmapView"));
    CHECK(validate && apply && heat && scope && grid && save && view && tracks);
    CHECK(filter && category && start && end && seek && estimate && ppi);
    const auto load = [&](const QString &path) {
        page.openCsv(path);
        if (!waitEnabled(validate)) return false;
        validate->click();
        if (!waitEnabled(apply)) return false;
        apply->click();
        QApplication::processEvents();
        return true;
    };
    QFile csv(temp.filePath("sample.csv"));
    CHECK(csv.open(QIODevice::WriteOnly));
    csv.write("elapsed_ms,track_id,x_m,y_m,category\n0,a,-1,1,X\n1000,a,-1,1,X\n1000,b,1,-1,Y\n2000,b,1,1,Y\n");
    csv.close();
    CHECK(load(csv.fileName()));
    CHECK(ppi->isVisible() && !heat->isChecked() && !view->isVisible());
    heat->click();
    CHECK(view->isVisible() && !ppi->isVisible() && view->total() == 4);
    scope->setCurrentIndex(1);
    CHECK(view->total() == 1);
    seek->setValue(seek->maximum() / 2);
    CHECK(view->total() == 3);
    seek->setValue(seek->maximum());
    CHECK(view->total() == 4);
    seek->setValue(0);
    CHECK(view->total() == 1);
    scope->setCurrentIndex(0);
    start->setValue(1);
    end->setValue(1);
    CHECK(view->total() == 2);
    category->setText("X");
    CHECK(view->total() == 1);
    filter->setText("b");
    CHECK(view->total() == 0 && !save->isEnabled());
    CHECK(!view->savePng(temp.filePath("empty.png")));
    category->clear();
    CHECK(view->total() == 1 && save->isEnabled());
    grid->setCurrentIndex(2);
    estimate->click();
    CHECK(view->total() == 1);
    CHECK(load(":/history/ngsim/us101.csv"));
    CHECK(!heat->isChecked() && view->total() == 0 && ppi->isVisible());
    heat->click();
    grid->setCurrentIndex(1);
    QApplication::processEvents();
    CHECK(view->total() == 6189 && tracks->rowCount() > 70);
    const auto path = temp.filePath("map.png");
    CHECK(view->savePng(path));
    const QImage png(path);
    CHECK(!png.isNull());
    int hotPixels = 0;
    for (int y = png.height() / 6; y < png.height() * 5 / 6; ++y)
        for (int x = 0; x < png.width(); ++x)
            if (png.pixelColor(x, y).red() > 220 && png.pixelColor(x, y).blue() < 130) ++hotPixels;
    CHECK(hotPixels > 0);
    if (argc == 2) CHECK(window.grab().save(app.arguments().at(1)));
    filter->setText(tracks->item(0, 0)->text());
    CHECK(view->total() > 0 && view->total() < 6189);
    heat->click();
    CHECK(ppi->isVisible() && !view->isVisible() && tracks->rowCount() == 1);
    heat->click();
    page.findChild<QPushButton *>("historyClear")->click();
    CHECK(view->total() == 0 && !heat->isChecked());
    if (argc == 3) {
        CHECK(load(app.arguments().at(2)));
        heat->click();
        QApplication::processEvents();
        CHECK(view->total() > 0);
        std::cout << "Imported points: " << view->total() << "\n";
        CHECK(window.grab().save(app.arguments().at(1)));
    }
    window.close();
    return 0;
}
