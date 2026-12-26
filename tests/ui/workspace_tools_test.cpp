#include "command_center_window.h"
#include "history_page.h"
#include "simulation_panel.h"
#include "services/observation_dataset.h"
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QSet>
#include <QRegularExpression>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QStackedWidget>
#include <QTableView>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QUdpSocket>
#include <QUrl>
#include <iostream>

#define CHECK(x) do { if (!(x)) { std::cerr << "Line " << __LINE__ << ": " #x << '\n'; return 1; } } while(false)

namespace {
template<class Ready> bool waitFor(Ready ready) {
    QElapsedTimer timer;
    timer.start();
    do {
        QApplication::processEvents();
        if (ready()) return true;
        QThread::msleep(10);
    } while (timer.elapsed() < 8000);
    return false;
}
}

int main(int argc, char **argv) {
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    QCoreApplication::setApplicationVersion(QStringLiteral(RADAR_VERSION));
    app.setQuitOnLastWindowClosed(false);
    app.setStyle("Fusion");
    QTemporaryDir temp;
    CHECK(temp.isValid());
    QUdpSocket a, b;
    CHECK(a.bind(QHostAddress::LocalHost, 0) && b.bind(QHostAddress::LocalHost, 0));
    const auto center = a.localPort(), radar = b.localPort();
    a.close();
    b.close();
    radar::app::CommandCenterWindow window(center, radar);
    window.resize(1024, 640);
    window.show();
    const auto folder = qEnvironmentVariable("RADAR_TOOLS_CAPTURE");
    const auto capture = [&](QWidget *widget, QString name) {
        if (folder.isEmpty()) return true;
        QApplication::processEvents();
        return QDir().mkpath(folder) && widget->grab().save(QDir(folder).filePath(name + ".png"));
    };
    auto *pages = window.findChild<QStackedWidget *>("workspacePages");
    auto *help = window.findChild<QToolButton *>("workspaceHelp");
    auto *log = window.findChild<QToolButton *>("toggleRuntimeLog");
    auto *actions = window.findChild<QShortcut *>("workspaceCommands");
    auto *open = window.findChild<QShortcut *>("workspaceOpenData");
    auto *jump = window.findChild<QDialog *>("workspaceJumpDialog");
    auto *input = window.findChild<QLineEdit *>("workspaceJumpFilter");
    auto *options = window.findChild<QListWidget *>("workspaceJumpResults");
    auto *source = window.findChild<QComboBox *>("observationSource");
    auto *apply = window.findChild<QPushButton *>("applyObservationCsv");
    auto *report = window.findChild<QPlainTextEdit *>("observationValidationReport");
    auto *table = window.findChild<QTableView *>("observationTable");
    CHECK(help && pages && log && actions && open && jump && input && options && source && apply && report && table);
    CHECK(actions->key() == QKeySequence("Ctrl+Shift+P") && open->key() == QKeySequence::Open);
    const auto palette = [&](const QString &term) {
        actions->activated();
        input->setText("> " + term);
        return jump->isVisible() && options->count() == 1 &&
               QMetaObject::invokeMethod(input, "returnPressed") && !jump->isVisible();
    };
    actions->activated();
    CHECK(options->count() >= 9 && input->text().startsWith('>') && capture(jump, "commands"));
    input->setText("> invalid");
    CHECK(options->count() == 0 && QMetaObject::invokeMethod(input, "returnPressed") && jump->isVisible());
    jump->reject();
    CHECK(palette("日志") && log->isChecked());
    log->toggle();
    CHECK(palette("测试手册"));
    auto *guide = window.findChild<QDialog *>("workspaceGuide");
    auto *search = window.findChild<QLineEdit *>("guideSearch");
    auto *topics = window.findChild<QListWidget *>("guideTopics");
    auto *content = window.findChild<QTextBrowser *>("guideContent");
    CHECK(guide && search && topics && content && guide->isVisible());
    CHECK(content->toPlainText().contains("Ctrl+2"));
    QSet<QString> ids;
    const QRegularExpression caseId("^[A-Z]+-[0-9]{2}$");
    for (int i = 0; i < topics->count(); ++i) {
        const auto title = topics->item(i)->text();
        const auto id = title.section(' ', 0, 0);
        if (!caseId.match(id).hasMatch()) continue;
        CHECK(!ids.contains(id) && !title.mid(id.size()).trimmed().isEmpty());
        ids.insert(id);
        search->setText(id.toLower());
        CHECK(topics->currentRow() == i && content->toPlainText().contains("预期结果"));
    }
    CHECK(ids.size() >= 43);
    if (app.arguments().size() > 1) {
        QFile inventory(app.arguments().at(1));
        CHECK(inventory.open(QIODevice::ReadOnly));
        QSet<QString> catalog;
        for (const auto &line : QString::fromUtf8(inventory.readAll()).split('\n')) {
            const auto key = line.section('|', 1, 1).trimmed();
            if (!caseId.match(key).hasMatch()) continue;
            CHECK(!catalog.contains(key));
            catalog.insert(key);
        }
        CHECK(catalog == ids);
    }
    search->setText("PLAN-05");
    CHECK(content->toPlainText().contains("499") && content->toPlainText().contains("500"));
    search->setText("FILE-01");
    CHECK(content->toPlainText().contains("48.68") && !content->toPlainText().contains("../"));
    CHECK(capture(guide, "manual"));
    auto *save = guide->findChild<QPushButton *>("guideExport");
    auto *status = guide->findChild<QLabel *>("guideStatus");
    CHECK(save && status);
    const auto showExport = [&]() -> QFileDialog * {
        save->click();
        QApplication::processEvents();
        for (auto *dialog : guide->findChildren<QFileDialog *>("guideExportDialog"))
            if (dialog->isVisible()) return dialog;
        return nullptr;
    };
    const auto output = temp.filePath("记录.md");
    auto *dialog = showExport();
    CHECK(dialog);
    dialog->selectFile(output);
    dialog->reject();
    CHECK(!QFile::exists(output) && status->text().isEmpty());
    dialog = showExport();
    CHECK(dialog);
    auto *nameEdit = dialog->findChild<QLineEdit *>("fileNameEdit");
    CHECK(nameEdit);
    dialog->setDirectory(temp.path());
    nameEdit->setText("记录.md");
    QApplication::processEvents();
    CHECK(dialog->selectedFiles() == QStringList{output});
    CHECK(QMetaObject::invokeMethod(dialog, "accept"));
    if (!QFile::exists(output)) std::cerr << status->text().toStdString() << '\n';
    CHECK(QFile::exists(output));
    QFile saved(output);
    CHECK(saved.open(QIODevice::ReadOnly) && status->text().contains("已导出"));
    const auto worksheet = QString::fromUtf8(saved.readAll());
    CHECK(worksheet.contains(QCoreApplication::applicationVersion()) && !worksheet.contains("../") && !worksheet.contains(temp.path()));
    CHECK(worksheet.count("**判定**　未测试") == ids.size());
    for (const auto &id : ids) CHECK(worksheet.count("## " + id + " ") == 1);
    search->setText("zz_not_present");
    CHECK(topics->currentRow() < 0 && content->toPlainText().contains("没有匹配"));
    search->clear();
    CHECK(capture(guide, "help"));
    guide->reject();
    for (const QString suffix : {"csv", "tsv"}) {
        const auto name = "我的航迹." + suffix;
        const auto path = temp.filePath(name);
        bool selected = false;
        QTimer::singleShot(0, [&] {
            auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            dialog->setDirectory(temp.path());
            dialog->selectNameFilter(suffix == "tsv" ? "TSV (*.tsv)" : "CSV (*.csv)");
            auto *edit = dialog->findChild<QLineEdit *>("fileNameEdit");
            if (edit) edit->setText(name);
            selected = dialog->selectedFiles() == QStringList{path};
            if (selected) QMetaObject::invokeMethod(dialog, "accept");
            else dialog->reject();
        });
        CHECK(palette("保存航迹模板") && selected);
        const auto validation = radar::observation::validateCsv(path);
        CHECK(validation.candidate && validation.passed == 3 && validation.header.size() == 20);
        CHECK(validation.candidate->inputFormat == suffix.toUpper());
    }
    CHECK(palette("五列"));
    CHECK(waitFor([&]{ return apply->isEnabled(); }));
    CHECK(pages->currentIndex() == 7 && source->currentIndex() == 0 && table->model()->rowCount() == 8);
    CHECK(report->toPlainText().contains("SHA-256") && report->toPlainText().contains("2 帧"));
    apply->click();
    CHECK(source->currentIndex() == 1 && table->model()->rowCount() == 2);
    auto *evaluation = window.findChild<QTabWidget *>("evaluationTabs");
    auto *step = window.findChild<QPushButton *>("observationStep");
    auto *run = window.findChild<QPushButton *>("planRun");
    auto *confirm = window.findChild<QPushButton *>("planConfirm");
    auto *scores = window.findChild<QTableView *>("planTable");
    CHECK(evaluation && step && run && confirm && scores);
    evaluation->setCurrentIndex(1);
    run->click();
    CHECK(waitFor([&]{ return confirm->isEnabled(); }));
    CHECK(scores->model()->rowCount() == 2 && scores->model()->index(0,2).data() == "27.50" &&
          scores->model()->index(1,2).data() == "14.33");
    CHECK(capture(&window, "example-first"));
    step->click();
    CHECK(!confirm->isEnabled() && scores->model()->rowCount() == 0);
    run->click();
    CHECK(waitFor([&]{ return confirm->isEnabled(); }));
    CHECK(scores->model()->rowCount() == 1 && scores->model()->index(0,1).data().toInt() == 1001);
    CHECK(scores->model()->index(0,2).data() == "48.68" && scores->model()->index(0,6).data() == "21.00");
    CHECK(capture(&window, "example-second"));
    confirm->click();
    CHECK(window.findChild<QPushButton *>("planExport")->isEnabled());
    auto *validation = qobject_cast<QDialog *>(apply->window());
    CHECK(validation && palette("重复行"));
    CHECK(waitFor([&]{ return report->toPlainText().contains("第 5 行"); }));
    CHECK(report->textCursor().selectedText().contains("第 5 行"));
    CHECK(!window.findChild<QPushButton *>("recheckObservationFile")->isVisible());
    CHECK(!apply->isEnabled() && table->model()->rowCount() == 1 && capture(validation, "rejected"));
    validation->reject();
    CHECK(window.findChild<QPushButton *>("planExport")->isEnabled() &&
          scores->model()->index(0,2).data() == "48.68");
    evaluation->setCurrentIndex(0);
    CHECK(palette("制表符"));
    CHECK(waitFor([&]{ return apply->isEnabled() && report->toPlainText().contains("TSV"); }));
    CHECK(capture(validation, "preview"));
    validation->reject();
    open->activated();
    const auto route = [&]() -> QDialog * {
        for (auto *dialog : window.findChildren<QDialog *>("dataRouteDialog"))
            if (dialog->isVisible()) return dialog;
        return nullptr;
    };
    CHECK(route() && capture(route(), "routes"));
    route()->reject();
    const auto fileName = temp.filePath("课堂数据.tsv");
    QFile data(fileName);
    CHECK(data.open(QIODevice::WriteOnly));
    data.write("timestamp_ms\ttrack_id\tdistance_m\tazimuth_deg\tspeed_mps\n"
               "1735689600000\t1\t85\t60\t3\n1735689600001\t2\t84\t61\t4\n");
    data.close();
    const auto drop = [&](QList<QUrl> urls) {
        QMimeData mime;
        mime.setUrls(urls);
        QDragEnterEvent enter(QPointF(5, 5), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&window, &enter);
        if (!enter.isAccepted()) return false;
        QDropEvent event(QPointF(5, 5), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&window, &event);
        return event.isAccepted() && waitFor([&]{ return route() != nullptr; });
    };
    const auto file = QUrl::fromLocalFile(fileName);
    CHECK(!drop({QUrl("https://example.invalid/file.csv")}));
    CHECK(!drop({file, file}) && !route());
    CHECK(drop({file}));
    auto *strict = route()->findChild<QPushButton *>("openStrictRoute");
    CHECK(strict && strict->shortcut() == QKeySequence("Ctrl+8"));
    strict->click();
    CHECK(waitFor([&]{ return apply->isEnabled() && report->toPlainText().contains("每帧仅 1 个目标"); }));
    CHECK(table->model()->rowCount() == 1 && table->model()->index(0,0).data().toString().contains("1001"));
    apply->click();
    CHECK(table->model()->rowCount() == 1);
    table->selectRow(0);
    auto *detail = window.findChild<QPlainTextEdit *>("observationReading");
    CHECK(detail && detail->toPlainText().contains("TSV 第 2 行"));
    CHECK(drop({file}));
    auto *history = route()->findChild<QPushButton *>("openHistoryRoute");
    CHECK(history && history->shortcut() == QKeySequence("Ctrl+5"));
    history->click();
    CHECK(pages->currentIndex() == 4 && !window.hasReceivedStatus());
    CHECK(waitFor([&]{ return window.findChild<QPushButton *>("validateHistory")->isEnabled(); }));
    CHECK(table->model()->rowCount() == 1 && source->currentIndex() == 1);
    auto *historyPage = window.findChild<radar::ui::HistoryPage *>();
    auto *load = window.findChild<QPushButton *>("applyHistory");
    auto *simulation = window.findChild<radar::app::SimulationPanel *>();
    CHECK(historyPage && load && simulation);
    window.findChild<QPushButton *>("validateHistory")->click();
    CHECK(waitFor([&]{ return window.findChild<QPushButton *>("validateHistory")->isEnabled(); }));
    CHECK(load->isEnabled());
    load->click();
    CHECK(historyPage->findChild<QLabel *>("historyActive")->text().contains("2 条"));
    const auto other = temp.filePath("原始内容备份.tsv");
    CHECK(QFile::copy(fileName, other));
    historyPage->openCsv(other);
    CHECK(waitFor([&]{ return window.findChild<QPushButton *>("validateHistory")->isEnabled(); }));
    window.findChild<QPushButton *>("validateHistory")->click();
    CHECK(waitFor([&]{ return load->isEnabled(); }));
    load->click();
    source->setCurrentIndex(0);
    historyPage->exportTo(fileName, false);
    auto *historyMessage = historyPage->findChild<QLabel *>("historyImportStatus");
    CHECK(waitFor([&]{ return historyMessage->text().contains("原件") || historyMessage->text().contains("完成"); }));
    CHECK(historyMessage->text().contains("原件"));
    simulation->exportCsv(fileName);
    CHECK(simulation->findChild<QLabel *>("simulationExportStatus")->text().contains("原件"));
    QFile copy(other);
    CHECK(data.open(QIODevice::ReadOnly) && copy.open(QIODevice::ReadOnly) && data.readAll() == copy.readAll());
    window.close();
    std::cout << "PASS command palette, offline help, strict examples, drop routes and data isolation\n";
    return 0;
}
