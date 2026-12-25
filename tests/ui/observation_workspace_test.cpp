#include "observation_page.h"
#include "plan_panel.h"
#include <QTabWidget>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QDir>
#include <QEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QDialogButtonBox>
#include <algorithm>
#include <functional>
#include <iostream>

#ifdef Q_OS_WIN
#  define NOMINMAX
#  include <windows.h>
#  include <psapi.h>
#else
#  include <sys/resource.h>
#endif

namespace {
bool waitFor(const std::function<bool()> &predicate, int timeout = 15000) {
    QElapsedTimer time;
    time.start();
    do {
        QApplication::processEvents();
        if (predicate()) return true;
        QThread::msleep(1);
    } while (time.elapsed() < timeout);
    return false;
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
#else
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) == 0) {
#  ifdef Q_OS_MACOS
        return usage.ru_maxrss;
#  else
        return qint64(usage.ru_maxrss) * 1024;
#  endif
    }
#endif
    return -1;
}
}

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr "\n"; return 1; } } while (false)

int main(int argc, char **argv) {
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    QTemporaryDir temp;
    CHECK(temp.isValid());
    const int records = app.arguments().value(1).toInt();
    const auto path = temp.filePath("observations.csv");
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly));
    {
        QTextStream out(&file);
        out << "timestamp_ms,track_id,distance_m,azimuth_deg,speed_mps\n";
        if (records) {
            for (int i = records - 1; i >= 0; --i)
                out << 1735689600000LL + (i / 10000) * 500 << ',' << i % 10000
                    << ',' << i % 1000 << ',' << i % 360 << ",12.5\n";
        } else {
            out << "1735689600500,65535,80,90,3\n1735689600000,0,0,0,0\n"
                   "1735689600000,65535,100,90,4\n";
        }
    }
    file.close();
    radar::app::ObservationPage page;
    page.resize(1024, 640);
    page.show();
    auto *source = page.findChild<QComboBox *>("observationSource");
    auto *frame = page.findChild<QSpinBox *>("observationFrame");
    auto *apply = page.findChild<QPushButton *>("applyObservationCsv");
    auto *detail = page.findChild<QPlainTextEdit *>("observationReading");
    auto *report = page.findChild<QPlainTextEdit *>("observationValidationReport");
    auto *table = page.findChild<QTableView *>("observationTable");
    auto *canvas = page.findChild<QWidget *>("observationPpi");
    auto *dialog = page.findChild<QDialog *>();
    CHECK(source && frame && apply && detail && report && table && canvas && dialog);
    CHECK(table->model()->rowCount() == 8);
    table->selectRow(0);
    CHECK(!table->selectionModel()->selectedRows().isEmpty());
    PaintCount paint;
    canvas->installEventFilter(&paint);

    QTimer heartbeat;
    QElapsedTimer timer, sinceBeat;
    qint64 maxBeat = 0;
    int beats = 0;
    heartbeat.setTimerType(Qt::PreciseTimer);
    QObject::connect(&heartbeat, &QTimer::timeout, [&] {
        ++beats;
        maxBeat = std::max(maxBeat, sinceBeat.restart());
    });
    timer.start();
    sinceBeat.start();
    heartbeat.start(20);
    page.openCsv(path);
    CHECK(waitFor([&] { return apply->isEnabled(); }));
    const auto validationMs = timer.elapsed();
    CHECK(source->currentIndex() == 0 && table->model()->rowCount() == 8);
    const auto validationReport = report->toPlainText();
    timer.restart();
    paint.frames = 0;
    apply->click();
    CHECK(waitFor([&] { return paint.frames > 0; }));
    const auto firstPaintMs = timer.elapsed();
    CHECK(source->currentIndex() == 1);
    CHECK(table->selectionModel()->selectedRows().isEmpty());
    if (records) {
        CHECK(table->model()->rowCount() == std::min(records, 10000));
        QElapsedTimer refresh;
        refresh.start();
        paint.frames = 0;
        for (int i = 0; i < 50; ++i) {
            frame->setValue(1 + i % frame->maximum());
            table->selectRow(i);
            QCoreApplication::processEvents();
        }
        const double fps = paint.frames * 1000.0 / std::max<qint64>(1, refresh.elapsed());
        heartbeat.stop();
        const auto sortLine = validationReport.split(u'\n').filter(QStringLiteral("μs")).join(' ');
        std::cout << "rows=" << records << " validated_ms=" << validationMs << " first_paint_ms=" << firstPaintMs
                  << " peak_rss_bytes=" << peakBytes() << " beats=" << beats << " max_beat_ms=" << maxBeat
                  << " paint_fps_in_50_selection_updates=" << fps << " " << qPrintable(sortLine) << '\n';
        return 0;
    }
    heartbeat.stop();
    auto *tabs = page.findChild<QTabWidget *>("evaluationTabs");
    auto *run = page.findChild<QPushButton *>("planRun");
    auto *confirm = page.findChild<QPushButton *>("planConfirm");
    auto *undo = page.findChild<QPushButton *>("planUndo");
    auto *move = page.findChild<QPushButton *>("planMove");
    auto *save = page.findChild<QPushButton *>("planExport");
    auto *targets = page.findChild<QTableView *>("planTable");
    auto *status = page.findChild<QLabel *>("planStatus");
    CHECK(tabs && run && confirm && undo && move && save && targets && status);
    auto *panel = static_cast<radar::app::PlanPanel *>(tabs->widget(1));
    tabs->setCurrentIndex(1);
    run->click();
    CHECK(waitFor([&]{ return confirm->isEnabled(); }));
    CHECK(targets->model()->rowCount() == 2 && !save->isEnabled());
    panel->pick(65535);
    CHECK(targets->currentIndex().row() == 1);
    targets->selectRow(0);
    move->click();
    CHECK(targets->model()->index(0,3).data().toInt() == 2);
    undo->click();
    CHECK(targets->model()->index(0,3).data().toInt() == 1);
    auto *redo = page.findChild<QPushButton *>("planRedo");
    CHECK(redo && redo->isEnabled());
    redo->click();
    CHECK(targets->model()->index(0,3).data().toInt() == 2 && !redo->isEnabled());
    undo->click();
    bool inspected = false;
    QTimer::singleShot(0, [&] {
        auto *modal = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!modal) return;
        const auto *summary = modal->findChild<QLabel *>("groupSummary");
        inspected = summary && summary->text().contains("2 / 3") && summary->text().contains("二维近似");
        modal->accept();
    });
    page.findChild<QPushButton *>("planGroups")->click();
    CHECK(inspected);
    confirm->click();
    CHECK(save->isEnabled() && !move->isEnabled());
    undo->click();
    CHECK(!save->isEnabled() && move->isEnabled());
    confirm->click();
    const auto json = temp.filePath("plan.json");
    panel->exportTo(json);
    CHECK(waitFor([&]{ return save->isEnabled(); }));
    QFile output(json);
    CHECK(output.open(QIODevice::ReadOnly));
    const auto doc = QJsonDocument::fromJson(output.readAll()).object();
    CHECK(doc.value("source") == "UserCsvImport" && doc.value("clock") == "unix_utc_ms");
    CHECK(doc.value("schema") == "course-simulation-v2" && doc.value("window_ms").toInt() == 5000);
    CHECK(doc.value("scoring") == "weighted" && doc.value("grouping") == "round_robin");
    CHECK(doc.value("targets").toArray().size() == 2 && doc.value("events").toArray().size() >= 6);
    QFile scores(temp.filePath("scores.csv"));
    panel->exportTo(scores.fileName());
    CHECK(waitFor([&]{ return save->isEnabled(); }));
    CHECK(scores.open(QIODevice::ReadOnly));
    const auto lines = scores.readAll().trimmed().split('\n');
    CHECK(lines.size() == 3 && lines.at(1).startsWith("unix_utc_ms,1735689600000,1,0,1,"));
    panel->exportTo(temp.filePath("./observations.csv"));
    CHECK(waitFor([&]{ return save->isEnabled() && status->text().contains(QStringLiteral("原件")); }));
    CHECK(file.open(QIODevice::ReadOnly) && file.readLine().startsWith("timestamp_ms,track_id,"));
    file.close();
    CHECK(!doc.contains("inputFile") && !doc.contains("path"));
    panel->exportTo(temp.filePath("missing/result.json"));
    CHECK(waitFor([&]{ return save->isEnabled() && status->text().startsWith(QStringLiteral("未导出")); }));
    tabs->setCurrentIndex(0);
    CHECK(frame->maximum() == 2 && table->model()->rowCount() == 2);
    table->sortByColumn(0, Qt::DescendingOrder);
    CHECK(table->model()->index(0,0).data().toInt() == 65535);
    table->sortByColumn(0, Qt::AscendingOrder);
    CHECK(table->model()->index(0,0).data().toInt() == 0);
    table->selectRow(0);
    CHECK(detail->toPlainText().contains(QStringLiteral("批号 0")) &&
          detail->toPlainText().contains(QStringLiteral("elevation_deg  缺失")));
    frame->setValue(2);
    CHECK(table->model()->rowCount() == 1 && table->selectionModel()->selectedRows().isEmpty());
    CHECK(!save->isEnabled() && !undo->isEnabled() && !targets->model()->rowCount());
    run->click();
    CHECK(waitFor([&]{ return confirm->isEnabled(); }));
    CHECK(targets->model()->rowCount() == 1 && targets->model()->index(0,1).data().toInt() == 65535);
    CHECK(targets->model()->index(0,7).data().toDouble() == 40);
    // A rejected or canceled preview cannot clear an existing confirmed plan.
    confirm->click();
    CHECK(save->isEnabled());
    auto *reopen = page.findChild<QPushButton *>("planReopen");
    CHECK(reopen && reopen->isEnabled());
    panel->reopenFrom(scores.fileName());
    CHECK(waitFor([&]{ return save->isEnabled() && status->text().contains("未读回"); }));
    CHECK(frame->value() == 2 && targets->model()->rowCount() == 1);
    panel->reopenFrom(json);
    run->click();
    CHECK(waitFor([&]{ return save->isEnabled() && status->text().contains("取消"); }));
    CHECK(frame->value() == 2 && targets->model()->rowCount() == 1);
    const auto preview = [&]() -> QDialog * {
        for (auto *d : page.findChildren<QDialog *>("planPreview")) if (d->isVisible()) return d;
        return nullptr;
    };
    panel->reopenFrom(json);
    CHECK(waitFor([&]{ return preview() != nullptr; }));
    CHECK(preview()->findChild<QLabel *>("planPreviewSummary")->text().contains("第 1 帧"));
    CHECK(frame->value() == 2 && targets->model()->rowCount() == 1 && !save->isEnabled());
    preview()->reject();
    CHECK(save->isEnabled() && frame->value() == 2 && targets->model()->rowCount() == 1);
    bool selectedPath = false;
    QTimer::singleShot(0, [&] {
        auto *chooser = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        if (!chooser) return;
        chooser->setDirectory(temp.path());
        chooser->selectFile("plan.json");
        selectedPath = chooser->selectedFiles() == QStringList{json};
        if (selectedPath) QMetaObject::invokeMethod(chooser, "accept");
        else chooser->reject();
    });
    reopen->click();
    CHECK(selectedPath && waitFor([&]{ return preview() != nullptr; }));
    const auto capture = qEnvironmentVariable("RADAR_TOOLS_CAPTURE");
    if (!capture.isEmpty()) {
        QApplication::processEvents();
        CHECK(QDir().mkpath(capture) && preview()->grab().save(QDir(capture).filePath("restore.png")));
    }
    preview()->findChild<QPushButton *>("planApplyDraft")->click();
    CHECK(frame->value() == 1 && targets->model()->rowCount() == 2);
    CHECK(confirm->isEnabled() && !save->isEnabled() && !undo->isEnabled());
    CHECK(targets->model()->index(0,3).data().toInt() == 1);
    confirm->click();
    CHECK(save->isEnabled());
    panel->exportTo(json);
    CHECK(status->text().contains("原件"));
    const auto next = temp.filePath("copy.json");
    panel->exportTo(next);
    CHECK(waitFor([&]{ return save->isEnabled() && QFile::exists(next); }));
    QFile revised(next);
    CHECK(revised.open(QIODevice::ReadOnly));
    const auto updated = QJsonDocument::fromJson(revised.readAll()).object();
    CHECK(updated["events"].toArray().size() == 3 && updated["confirmed"].toBool());
    CHECK(updated["targets"] == doc["targets"]);
    panel->reopenFrom(json);
    source->setCurrentIndex(0);
    QApplication::processEvents();
    CHECK(!preview() && !save->isEnabled() && !undo->isEnabled());
    CHECK(table->model()->rowCount() == 8 && !targets->model()->rowCount());
    run->click();
    CHECK(waitFor([&]{ return confirm->isEnabled(); }));
    CHECK(targets->model()->rowCount() == 8);
    run->click();
    run->click();
    CHECK(waitFor([&]{ return run->isEnabled() && !targets->model()->rowCount(); }));
    run->click();
    source->setCurrentIndex(1);
    CHECK(table->model()->rowCount() == 2);
    CHECK(!targets->model()->rowCount());
    run->click();
    CHECK(waitFor([&]{ return confirm->isEnabled(); }));
    confirm->click();
    const auto invalidPath = temp.filePath("bad.csv");
    QFile invalid(invalidPath);
    CHECK(invalid.open(QIODevice::WriteOnly));
    invalid.write("timestamp_ms,track_id,distance_m,azimuth_deg,speed_mps\n123,9,0,0,NaN\n");
    invalid.close();
    page.openCsv(invalidPath);
    CHECK(waitFor([&] { return report->toPlainText().contains(QStringLiteral("第 2 行")); }));
    CHECK(!apply->isEnabled() && table->model()->rowCount() == 2);
    auto *previewRows = dialog->findChild<QTableWidget *>();
    CHECK(previewRows && previewRows->verticalHeaderItem(0));
    CHECK(previewRows->verticalHeaderItem(0)->text().contains("2") && previewRows->currentRow() == 0);
    auto *reload = dialog->findChild<QPushButton *>("recheckObservationFile");
    CHECK(reload && reload->isEnabled());
    CHECK(invalid.open(QIODevice::WriteOnly));
    invalid.write("timestamp_ms,track_id,distance_m,azimuth_deg,speed_mps\n\n123,9,0,0,4\n");
    invalid.close();
    reload->click();
    CHECK(!apply->isEnabled() && !reload->isEnabled());
    CHECK(waitFor([&] { return apply->isEnabled() && reload->isEnabled(); }));
    CHECK(previewRows->verticalHeaderItem(0)->text().contains("3"));
    CHECK(previewRows->item(0,4)->text() == "4" && table->model()->rowCount() == 2);
    CHECK(invalid.open(QIODevice::WriteOnly));
    invalid.write("timestamp_ms,track_id,distance_m,azimuth_deg,speed_mps\n\n123,9,0,0,NaN\n\n124,9,0,360,2\n");
    for (int n = 0; n < 8; ++n)
        invalid.write(QByteArray::number(n) + ",1,3,6,9\n");
    invalid.write("132,65536,1,7,1\n");
    invalid.close();
    reload->click();
    CHECK(!apply->isEnabled() && waitFor([&] { return reload->isEnabled(); }));
    CHECK(!apply->isEnabled() && report->toPlainText().contains("第 3 行"));
    auto *nextIssue = dialog->findChild<QPushButton *>("nextObservationIssue");
    CHECK(nextIssue && nextIssue->isEnabled() && nextIssue->shortcut() == QKeySequence(Qt::Key_F8));
    CHECK(report->textCursor().selectedText().contains("第 3 行"));
    nextIssue->click();
    CHECK(report->textCursor().selectedText().contains("第 5 行") && previewRows->currentRow() == 1);
    nextIssue->click();
    CHECK(report->textCursor().selectedText().contains("第 14 行") && previewRows->selectedItems().empty());
    nextIssue->click();
    CHECK(report->textCursor().selectedText().contains("第 3 行") && previewRows->currentRow() == 0);
    if (!capture.isEmpty()) CHECK(dialog->grab().save(QDir(capture).filePath("issues.png")));
    dialog->reject();
    page.openCsv(path);
    dialog->reject();
    CHECK(waitFor([&] { return !dialog->isVisible(); }));
    CHECK(!apply->isEnabled() && table->model()->rowCount() == 2);
    CHECK(save->isEnabled() && targets->model()->rowCount() == 2);
    auto *play = page.findChild<QPushButton *>("observationPlay");
    auto *step = page.findChild<QPushButton *>("observationStep");
    auto *rewind = page.findChild<QPushButton *>("observationRewind");
    auto *scene = page.findChild<QPushButton *>("configureObservationScene");
    CHECK(play && step && rewind && scene && !scene->isEnabled());
    play->click();
    CHECK(waitFor([&] { return frame->value() == 2; }));
    CHECK(!save->isEnabled() && !step->isEnabled());
    rewind->click();
    CHECK(frame->value() == 1);
    step->click();
    CHECK(frame->value() == 2);
    source->setCurrentIndex(0);
    CHECK(scene->isEnabled());
    QTimer::singleShot(0, [&] {
        auto *modal = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!modal) return;
        modal->findChild<QSpinBox *>("observationCount")->setValue(17);
        modal->findChild<QSpinBox *>("observationSeed")->setValue(79);
        modal->findChild<QComboBox *>("observationKind")->setCurrentIndex(1);
        modal->accept();
    });
    scene->click();
    CHECK(waitFor([&] { return table->model()->rowCount() == 17; }));
    play->click();
    play->click();
    CHECK(play->text() == QStringLiteral("播放"));
    QTimer::singleShot(0, [&] {
        auto *modal = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!modal) return;
        modal->findChild<QComboBox *>("groupMethod")->setCurrentIndex(1);
        modal->findChild<QComboBox *>("scoreMethod")->setCurrentIndex(2);
        modal->findChild<QSpinBox *>("groupCount")->setValue(6);
        auto *box = modal->findChild<QDialogButtonBox *>();
        for (auto *b : box->buttons()) if (box->buttonRole(b) == QDialogButtonBox::AcceptRole) b->click();
    });
    page.findChild<QPushButton *>("planSettings")->click();
    run->click();
    CHECK(waitFor([&]{ return confirm->isEnabled(); }));
    CHECK(status->text().contains("TOPSIS") && status->text().contains("空间聚类"));
    CHECK(targets->model()->rowCount() == 17);
    confirm->click();
    source->setCurrentIndex(1);
    CHECK(!save->isEnabled() && table->model()->rowCount() == 2);
    std::cout << "Import confirmation, exact snapshots, selection, source switches, rejection and cancellation passed\n";
    return 0;
}
