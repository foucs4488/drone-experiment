#include "history_page.h"
#include "command_center_window.h"
#include "history_heatmap_view.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QHelpEvent>
#include <QLabel>
#include <QToolTip>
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
    {
        // Non-integral cell widths, including the minimum display size.
        radar::ui::HistoryHeatmapView map(nullptr);
        map.resize(330, 300);
        map.show();
        QApplication::processEvents();
        const auto hover = [&](QPoint pos) {
            QHelpEvent help(QEvent::ToolTip, pos, map.mapToGlobal(pos));
            QApplication::sendEvent(&map, &help);
            return QToolTip::text();
        };
        QVector<radar::history::Record> rows(2);
        rows[0].horizontal = rows[1].horizontal = QPointF(-0.96, 0.99);
        rows[1].timeMs = 1000;
        for (int n : {32, 64, 128}) {
            map.reset(1, n, 0, {}, {});
            map.showUntil(rows, 0, nullptr);
            const auto pixels = map.grab().toImage();
            const auto dpr = pixels.devicePixelRatio();
            QPoint hit;
            // Locate the cell independently of font-dependent caption wrapping.
            const auto painted = [&](int x, int y) {
                return pixels.pixelColor(int((x + 0.5) * dpr), int((y + 0.5) * dpr)).name() == "#357be6";
            };
            for (int y = 30; y < 110 && hit.isNull(); ++y)
                for (int x = 60; x < 110; ++x)
                    if (painted(x, y)) { hit = {x, y}; break; }
            CHECK(!hit.isNull());
            for (int y = hit.y(); y < hit.y() + 9; ++y) for (int x = hit.x(); x < hit.x() + 10; ++x) {
                const bool blue = painted(x, y);
                const auto text = hover({x, y});
                CHECK(text.startsWith(blue ? QStringLiteral("本格 1 点") : QStringLiteral("本格 0 点")));
            }
            CHECK(hover(hit).startsWith(QStringLiteral("本格 1 点")));
            map.showUntil(rows, 1000, nullptr);
            CHECK(QToolTip::text().startsWith(QStringLiteral("本格 2 点")));
            map.showUntil(rows, 0, nullptr);
            CHECK(QToolTip::text().startsWith(QStringLiteral("本格 1 点")));
        }
        const auto wrongPath = temp.filePath("data.csv");
        CHECK(!map.savePng(wrongPath) && !QFile::exists(wrongPath));
        CHECK(map.savePng(temp.filePath("test.PNG")));
        // Force a wide caption even on systems with narrow default fonts.
        auto wide = map.font();
        wide.setLetterSpacing(QFont::AbsoluteSpacing, 2);
        map.setFont(wide);
        rows[1].timeMs = 2592000000LL;
        rows[1].id = QString(180, QChar('a')) + QStringLiteral("甲");
        rows[1].category = QStringLiteral("车辆");
        map.reset(3552000, 64, 1512000000, rows[1].id, rows[1].category, QStringLiteral("folder/样本.csv"));
        map.showUntil(rows, rows[1].timeMs, nullptr);
        const auto narrow = map.grab().toImage();
        const auto ratio = narrow.devicePixelRatio();
        const int backgroundGreen = narrow.pixelColor(0, 0).green();
        bool secondLine = false;
        for (int y = 0; y < int(48 * ratio); ++y) {
            for (int x = 0; x < narrow.width(); ++x) {
                if (qAbs(narrow.pixelColor(x, y).green() - backgroundGreen) < 70) continue;
                CHECK(x >= int(5 * ratio) && x < narrow.width() - int(5 * ratio));
                if (y >= int(26 * ratio)) secondLine = true;
            }
        }
        CHECK(secondLine);
        const auto longPath = temp.filePath("long.png");
        CHECK(map.savePng(longPath));
        const QImage saved(longPath);
        CHECK(saved.text("Source") == QStringLiteral("样本.csv"));
        CHECK(saved.text("Category") == rows[1].category && saved.text("TrackId") == rows[1].id);
        CHECK(saved.text("Caption").contains("1512000.000") && saved.text("Caption").contains("2592000.000"));
    }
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
    auto *play = page.findChild<QPushButton *>("historyPlay");
    auto *position = page.findChild<QLabel *>("historyPosition");
    auto *back = page.findChild<QPushButton *>("historyImportSettings");
    auto *resume = page.findChild<QPushButton *>("historyReturnPlayback");
    CHECK(play && position && back && resume);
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
    play->click();
    seek->setValue(seek->maximum() / 2);
    CHECK(position->text().contains(QStringLiteral("播放中")));
    back->click();
    resume->click();
    CHECK(position->text().contains(QStringLiteral("已暂停")) && play->text() == QStringLiteral("继续"));
    CHECK(view->total() == 3 && seek->value() == seek->maximum() / 2);
    end->setValue(1);
    CHECK(position->text().contains(QStringLiteral("已结束")) && play->text() == QStringLiteral("播放"));
    end->setValue(2);
    CHECK(play->text() == QStringLiteral("继续"));
    back->click();
    CHECK(load(csv.fileName()));
    CHECK(seek->value() == 0 && play->text() == QStringLiteral("播放") && !heat->isChecked());
    heat->click();
    end->setValue(0.001);
    play->click();
    seek->setValue(seek->maximum());
    CHECK(position->text().contains("0.001 / 2.000") && play->text() == QStringLiteral("播放"));
    end->setValue(2);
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
    // Same samples and rendered cells, but distinct filter and scope labels.
    const auto filteredPath = temp.filePath("filtered.png");
    const auto unfilteredPath = temp.filePath("unfiltered.png");
    const auto cumulativePath = temp.filePath("cumulative.png");
    CHECK(view->savePng(unfilteredPath));
    category->setText("Y");
    CHECK(view->savePng(filteredPath));
    scope->setCurrentIndex(1);
    CHECK(view->savePng(cumulativePath));
    const QImage filtered(filteredPath), cumulative(cumulativePath);
    CHECK(!filtered.isNull() && !cumulative.isNull());
    CHECK(filtered.text("Source") == "sample.csv" && filtered.text("TrackId") == "b");
    CHECK(filtered.text("Category") == "Y" && filtered.text("Grid") == "128");
    CHECK(filtered.text("Scope") == "interval" && cumulative.text("Scope") == "cumulative");
    CHECK(filtered.text("Caption").contains(QStringLiteral("估计")));
    CHECK(filtered != QImage(unfilteredPath) && filtered != cumulative);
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
    CHECK(png.text("Source") == "us101.csv" && png.text("Scope") == "interval");
    CHECK(png.text("SampleCount") == "6189" && png.text("PeakCount").toInt() > 0);
    CHECK(png.text("TrackId").isEmpty() && png.text("Category").isEmpty() && png.text("Grid") == "64");
    int hotPixels = 0;
    for (int y = png.height() / 6; y < png.height() * 5 / 6; ++y)
        for (int x = 0; x < png.width(); ++x)
            if (png.pixelColor(x, y).red() > 220 && png.pixelColor(x, y).blue() < 130) ++hotPixels;
    CHECK(hotPixels > 0);
    radar::ui::HistoryHeatmapView cleared(nullptr);
    cleared.reset(10, 32, 0, {}, {});
    QVector<radar::history::Record> samples(1);
    samples[0].timeMs = 0;
    samples[0].horizontal = QPointF(0,0);
    cleared.showUntil(samples, 0, nullptr);
    CHECK(cleared.total() == 1);
    cleared.showUntil({}, 0, nullptr);
    CHECK(cleared.total() == 0 && !cleared.savePng(temp.filePath("stale.png")));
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
