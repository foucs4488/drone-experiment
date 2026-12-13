#include "history_page.h"
#include "services/history_replay.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QTextStream>
#include <algorithm>
#include <functional>
#include <iostream>

#ifdef Q_OS_WIN
#  define WIN32_LEAN_AND_MEAN
#  define NOMINMAX
#  include <windows.h>
#  include <psapi.h>
#endif

namespace {
bool waitFor(const std::function<bool()> &predicate, int timeout = 10000) {
    QElapsedTimer time;
    time.start();
    while (!predicate() && time.elapsed() < timeout) {
        QApplication::processEvents();
        QThread::msleep(1);
    }
    return predicate();
}

class PaintCount : public QObject {
public:
    int frames = 0;
    bool eventFilter(QObject *, QEvent *event) override {
        if (event->type() == QEvent::Paint) ++frames;
        return false;
    }
};

qint64 peakBytes() {
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS info{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &info, sizeof(info))) return qint64(info.PeakWorkingSetSize);
#endif
    return -1;
}
}

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr "\n"; return 1; } } while (false)

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("OUC-Radar-Tests");
    QCoreApplication::setApplicationName("History-Benchmark");
    const auto args = app.arguments();
    const int rowCount = args.value(1).toInt();
    CHECK(rowCount == 10000 || rowCount == 50000 || rowCount == 100000);
    QTemporaryDir directory;
    CHECK(directory.isValid());
    QFile file(directory.filePath("benchmark.csv"));
    CHECK(file.open(QIODevice::WriteOnly));
    {
        QTextStream stream(&file);
        stream << "elapsed_ms,id,x_m,y_m\n";
        for (int i = 0; i < rowCount; ++i)
            stream << (i / 96) * 100 << ',' << i % 96 << ',' << i % 96 << ',' << i / 96 << '\n';
    }
    file.close();

    radar::ui::HistoryPage workspace;
    workspace.resize(1280, 800);
    workspace.show();
    auto *validate = workspace.findChild<QPushButton *>("validateHistory");
    auto *apply = workspace.findChild<QPushButton *>("applyHistory");
    auto *play = workspace.findChild<QPushButton *>("historyPlay");
    auto *timeline = workspace.findChild<QSlider *>("historyTimeline");
    auto *cancel = workspace.findChild<QPushButton *>("cancelHistory");
    auto *status = workspace.findChild<QLabel *>("historyImportStatus");
    auto *canvas = workspace.findChild<QWidget *>("historyPpi");
    CHECK(validate && apply && play && timeline && cancel && status && canvas);
    PaintCount paint;
    canvas->installEventFilter(&paint);
    QElapsedTimer timer;
    timer.start();
    workspace.openCsv(file.fileName());
    CHECK(waitFor([&] { return validate->isEnabled(); }));
    const auto previewMs = timer.elapsed();
    validate->click();
    CHECK(waitFor([&] { return apply->isEnabled(); }));
    apply->click();
    CHECK(waitFor([&] { return paint.frames > 0; }));
    const auto firstFrameMs = timer.elapsed();
    QTimer heartbeat;
    heartbeat.setInterval(20);
    heartbeat.setTimerType(Qt::PreciseTimer);
    QElapsedTimer sinceBeat;
    qint64 maxIntervalMs = 0;
    QObject::connect(&heartbeat, &QTimer::timeout, [&] {
        maxIntervalMs = std::max(maxIntervalMs, sinceBeat.restart());
    });
    sinceBeat.start();
    timer.restart();
    heartbeat.start();
    paint.frames = 0;
    play->click();
    CHECK(waitFor([&] { return timer.elapsed() >= 2000; }, 3500));
    const auto fps = paint.frames * 1000.0 / timer.elapsed();
    CHECK(timeline->value() > 0 && paint.frames > 0);
    play->click();
    heartbeat.stop();

    workspace.openCsv(file.fileName());
    CHECK(waitFor([&] { return validate->isEnabled(); }));
    validate->click();
    timer.restart();
    cancel->click();
    CHECK(waitFor([&] { return validate->isEnabled() && !apply->isEnabled(); }));
    const auto cancelMs = timer.elapsed();

    using namespace radar::history;
    const auto preview = previewCsv(file.fileName());
    const auto imported = importCsv(file.fileName(), preview.header, suggestMapping(preview.header));
    CHECK(imported.error.isEmpty() && imported.rows.size() == rowCount);
    ReplayIndex index;
    timer.restart();
    index.build(imported.rows);
    const auto indexingUs = timer.nsecsElapsed() / 1000;
    QVector<qint64> queries;
    for (int i = 0; i < 301; ++i) queries.append(imported.rows.last().timeMs * i / 300);
    timer.restart();
    QVector<qsizetype> indexed;
    for (const auto query : queries) indexed.append(index.frame(imported.rows, query).indices.size());
    const auto indexedUs = timer.nsecsElapsed() / 1000;
    timer.restart();
    QVector<qsizetype> scan;
    for (const auto query : queries) {
        QHash<QString, qsizetype> recent;
        for (qsizetype i = 0; i < imported.rows.size(); ++i) {
            const auto &row = imported.rows.at(i);
            if (row.timeMs <= query && row.timeMs >= query - kActiveHistoryMs)
                recent.insert(row.id, i);
        }
        scan.append(recent.size());
    }
    const auto scanUs = timer.nsecsElapsed() / 1000;
    CHECK(indexed == scan);
    std::cout << rowCount << ',' << previewMs << ',' << imported.parseMs << ',' << imported.normalizeMs
              << ',' << indexingUs << ',' << firstFrameMs << ',' << fps << ',' << maxIntervalMs << ','
              << cancelMs << ',' << peakBytes() << ',' << scanUs << ',' << indexedUs << '\n';
    return 0;
}
