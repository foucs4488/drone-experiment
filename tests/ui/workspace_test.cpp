#include "command_center_window.h"
#include "ui/radar_view.h"
#include "ui/target_list.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <cmath>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QLabel>
#include <QLineEdit>
#include <QHeaderView>
#include <QTabWidget>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QUdpSocket>

#include <iostream>

namespace {

template<typename Predicate>
bool waitFor(Predicate predicate, int ms = 5000) {
    QElapsedTimer elapsed;
    elapsed.start();
    while (!predicate() && elapsed.elapsed() < ms) {
        QEventLoop step;
        QTimer::singleShot(25, &step, &QEventLoop::quit);
        step.exec();
    }
    return predicate();
}

void settle() {
    QEventLoop loop;
    QTimer::singleShot(180, &loop, &QEventLoop::quit);
    loop.exec();
}

} // namespace

#define CHECK(condition) do { if (!(condition)) { std::cerr << "Failed at line " << __LINE__ \
    << ": " #condition "\n"; return 1; } } while (false)

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setStyle(QStringLiteral("Fusion"));
    app.setQuitOnLastWindowClosed(false);
    QTemporaryDir temp;
    CHECK(temp.isValid());
    QSettings settings(temp.filePath(QStringLiteral("settings.ini")), QSettings::IniFormat);
    QUdpSocket radarReserve, centerReserve;
    CHECK(radarReserve.bind(QHostAddress::LocalHost, 0, QAbstractSocket::DontShareAddress));
    CHECK(centerReserve.bind(QHostAddress::LocalHost, 0, QAbstractSocket::DontShareAddress));
    const auto radarPort = radarReserve.localPort();
    const auto centerPort = centerReserve.localPort();
    radarReserve.close();
    centerReserve.close();

    const QString captureDirectory = qEnvironmentVariable("RADAR_WORKSPACE_CAPTURE");
    if (!captureDirectory.isEmpty()) {
        CHECK(QDir().mkpath(captureDirectory));
    }
    {
        radar::app::CommandCenterWindow window(centerPort, radarPort, &settings);
        if (!captureDirectory.isEmpty() && qEnvironmentVariableIsSet("RADAR_WORKSPACE_COMPACT")) {
            window.resize(1024, 640);
        }
        window.show();
        auto *tabs = window.findChild<QStackedWidget *>("workspacePages");
        auto *start = window.findChild<QPushButton *>("startSimulator");
        auto *stop = window.findChild<QPushButton *>("stopSimulator");
        auto *seed = window.findChild<QLineEdit *>("scenarioSeed");
        auto *status = window.findChild<QLabel *>("simulatorProcessStatus");
        auto *rates = window.findChild<QLabel *>("receiveRates");
        auto *link = window.findChild<QLabel *>("linkStatus");
        auto *review = window.findChild<QTableWidget *>("reviewTable");
        auto *history = window.findChild<QTableWidget *>("historyTable");
        auto *events = window.findChild<QPlainTextEdit *>("eventLog");
        auto *list = window.findChild<radar::ui::TargetList *>();
        auto *view = window.findChild<radar::ui::RadarView *>("liveRadar");
        CHECK(tabs && start && stop && seed && status && rates && link && review &&
              history && events && list && view);
        auto *theme = window.findChild<QComboBox *>("workspaceTheme");
        auto *inspector = window.findChild<QPushButton *>("toggleLiveInspector");
        CHECK(theme && inspector && theme->currentIndex() == 0);
        const auto luminance = [](const QColor &color) {
            const auto toLinear = [](double component) {
                return component <= 0.04045 ? component / 12.92 : std::pow((component + 0.055) / 1.055, 2.4);
            };
            return 0.2126 * toLinear(color.redF()) + 0.7152 * toLinear(color.greenF()) + 0.0722 * toLinear(color.blueF());
        };
        const auto contrast = [&](const QColor &text, const QColor &background) {
            const auto a = luminance(text), b = luminance(background);
            return (qMax(a, b) + 0.05) / (qMin(a, b) + 0.05);
        };
        const auto *title = window.findChild<QLabel *>("productName");
        const auto *navigation = window.findChild<QToolButton *>("workspaceNavigation");
        CHECK(title && navigation);
        CHECK(!window.windowIcon().isNull());
        CHECK(!window.findChild<QLabel *>("productMark")->pixmap().isNull());
        const auto legible = [&] {
            return contrast(title->palette().windowText().color(), title->palette().window().color()) >= 4.5 &&
                   contrast(navigation->palette().windowText().color(), navigation->palette().highlight().color()) >= 4.5 &&
                   contrast(list->palette().text().color(), list->palette().base().color()) >= 4.5 &&
                   contrast(events->palette().text().color(), events->palette().base().color()) >= 4.5;
        };
        CHECK(theme->count() == 3 && view->palette().base().color() == QColor("#232427") && legible());
        CHECK(view->palette().window().color() == QColor("#1E1F22"));
        theme->setCurrentIndex(2);
        CHECK(settings.value("window/themeId").toInt() == 2);
        CHECK(view->palette().base().color() == QColor("#1E293B") && legible());
        theme->setCurrentIndex(1);
        CHECK(settings.value(QStringLiteral("window/lightTheme")).toBool());
        CHECK(view->palette().base().color() == QColor("#FFFFFF") && legible());
        inspector->click();
        CHECK(list->isHidden() || !list->isVisibleTo(&window));
        inspector->click();
        CHECK(list->isVisibleTo(&window));
        theme->setCurrentIndex(0);
        auto *editorTabs = window.findChild<QTabBar *>("workspaceTabs");
        auto *jump = window.findChild<QPushButton *>("workspaceQuickJump");
        auto *jumpDialog = window.findChild<QDialog *>("workspaceJumpDialog");
        auto *jumpFilter = window.findChild<QLineEdit *>("workspaceJumpFilter");
        auto *jumpResults = window.findChild<QListWidget *>("workspaceJumpResults");
        auto *compact = window.findChild<QAction *>("workspaceCompactMode");
        auto *toggleLog = window.findChild<QToolButton *>("toggleRuntimeLog");
        CHECK(editorTabs && jump && jumpDialog && jumpFilter && jumpResults && compact && toggleLog);
        CHECK(editorTabs->count() == 1 && editorTabs->isVisibleTo(&window));
        compact->trigger();
        CHECK(!editorTabs->isVisibleTo(&window) && !settings.value(QStringLiteral("workspace/compactNavigation")).toBool());
        compact->trigger();
        CHECK(editorTabs->isVisibleTo(&window));
        jump->click();
        CHECK(jumpDialog->isVisible() && jumpResults->count() == 8);
        jumpFilter->setText(QStringLiteral("校验"));
        CHECK(jumpResults->count() == 1);
        if (!captureDirectory.isEmpty())
            CHECK(jumpDialog->grab().save(QDir(captureDirectory).filePath(QStringLiteral("quick-jump.png"))));
        CHECK(QMetaObject::invokeMethod(jumpFilter, "returnPressed"));
        CHECK(!jumpDialog->isVisible() && tabs->currentIndex() == 7 && editorTabs->count() == 2);
        editorTabs->setCurrentIndex(0);
        CHECK(tabs->currentIndex() == 0);
        auto *closeTab = qobject_cast<QToolButton *>(editorTabs->tabButton(1, QTabBar::RightSide));
        CHECK(closeTab);
        closeTab->click();
        CHECK(editorTabs->count() == 1);
        CHECK(!events->isVisibleTo(&window));
        toggleLog->click();
        CHECK(events->isVisibleTo(&window) && tabs->currentIndex() == 0);
        toggleLog->click();
        CHECK(!events->isVisibleTo(&window));
        const auto capture = [&](int page, const QString &name) {
            if (captureDirectory.isEmpty()) {
                return true;
            }
            tabs->setCurrentIndex(page);
            settle();
            const auto pixmap = window.grab();
            std::cout << qPrintable(name) << ' ' << pixmap.width() << 'x' << pixmap.height()
                      << " dpr=" << pixmap.devicePixelRatio() << ' '
                      << qPrintable(QApplication::platformName()) << '\n';
            return pixmap.save(QDir(captureDirectory).filePath(name + QStringLiteral(".png")));
        };
        auto *openSetup = window.findChild<QPushButton *>("openSetup");
        CHECK(openSetup && openSetup->isVisible());
        openSetup->click();
        CHECK(tabs->currentIndex() == 1);
        CHECK(waitFor([&] { return start->isEnabled(); }));
        seed->setText(QStringLiteral("4294967296"));
        start->click();
        CHECK(status->text().contains(QStringLiteral("整数")) && !stop->isEnabled());
        seed->setText(QStringLiteral("2026"));
        start->click();
        CHECK(waitFor([&] { return window.hasReceivedStatus() && review->rowCount() == 8; }));
        CHECK(openSetup->isHidden());
        CHECK(settings.value(QStringLiteral("scenario/seed")).toUInt() == 2026);

        tabs->setCurrentIndex(2);
        review->selectRow(2);
        const auto id = review->item(2, 0)->text().toUShort();
        CHECK(id != 0 && list->selectedTrack() == id && view->selectedTrack() == id);
        auto *filter = window.findChild<QLineEdit *>("liveTrackFilter");
        CHECK(filter && window.findChild<QToolButton *>("workspaceHelp"));
        list->horizontalHeader()->setSortIndicator(2, Qt::DescendingOrder);
        for (int i = 1; i < list->rowCount(); ++i)
            CHECK(list->tracks()[i - 1].distance >= list->tracks()[i].distance);
        filter->setText(QStringLiteral("999999"));
        CHECK(!list->rowCount() && list->selectedTrack() == id && view->selectedTrack() == id);
        filter->setText(QString::number(id));
        CHECK(list->rowCount() && list->item(list->currentRow(), 0)->text().toUShort() == id);
        filter->clear();
        CHECK(list->rowCount() == 8);
        CHECK(capture(0, QStringLiteral("live")));
        CHECK(capture(2, QStringLiteral("track-review")));
        CHECK(waitFor([&] { return rates->text().contains(QStringLiteral("帧/s")); }));
        CHECK(events->toPlainText().contains(QStringLiteral("雷达状态")));
        tabs->setCurrentIndex(1);
        auto *standby = window.findChild<QPushButton *>("standbyButton");
        auto *search = window.findChild<QPushButton *>("searchButton");
        CHECK(standby && search && standby->isEnabled());
        standby->click();
        CHECK(waitFor([&] { return history->rowCount() == 1 &&
                                   history->item(0, 4)->text() == QStringLiteral("1"); }));
        search->click();
        CHECK(waitFor([&] { return history->rowCount() == 2 &&
                                   history->item(1, 4)->text() == QStringLiteral("1"); }));
        CHECK(capture(1, QStringLiteral("configuration")));
        if (!captureDirectory.isEmpty()) {
            toggleLog->click();
            CHECK(capture(3, QStringLiteral("monitor")));
            toggleLog->click();
        }
        if (!captureDirectory.isEmpty()) {
            CHECK(capture(4, QStringLiteral("history")));
            CHECK(capture(5, QStringLiteral("simulation-review")));
            CHECK(capture(6, QStringLiteral("recording-assessment")));
            CHECK(capture(7, QStringLiteral("observation")));
            auto *evaluation = window.findChild<QTabWidget *>("evaluationTabs");
            evaluation->setCurrentIndex(1);
            window.findChild<QPushButton *>("planRun")->click();
            CHECK(waitFor([&] { return window.findChild<QPushButton *>("planConfirm")->isEnabled(); }));
            CHECK(capture(7, QStringLiteral("plan")));
            evaluation->setCurrentIndex(0);
            theme->setCurrentIndex(1);
            CHECK(capture(0, QStringLiteral("live-light")));
            CHECK(capture(1, QStringLiteral("configuration-light")));
            CHECK(capture(3, QStringLiteral("monitor-light")));
            CHECK(capture(7, QStringLiteral("observation-light")));
            compact->trigger();
            CHECK(capture(0, QStringLiteral("classic-layout-light")));
            compact->trigger();
            theme->setCurrentIndex(0);
            CHECK(capture(0, QStringLiteral("live-restored")));
            toggleLog->click();
            CHECK(capture(0, QStringLiteral("live-with-output")));
            toggleLog->click();
        }
        stop->click();
        CHECK(waitFor([&] { return start->isEnabled() &&
                                   status->text().contains(QStringLiteral("已停止")); }));
        CHECK(waitFor([&] { return link->text().contains(QStringLiteral("超时")); }));
        CHECK(capture(0, QStringLiteral("disconnected")));
        CHECK(radarReserve.bind(QHostAddress::LocalHost, radarPort, QAbstractSocket::DontShareAddress));
        start->click();
        CHECK(waitFor([&] { return start->isEnabled() &&
                                   status->text().contains(QStringLiteral("端口占用")); }));
        radarReserve.close();
        start->click();
        CHECK(waitFor([&] { return status->text().contains(QStringLiteral("运行中 · PID")); }));
        CHECK(settings.value(QStringLiteral("workspace/openTabs")).toStringList().size() >= 2);
        window.close();
        CHECK(settings.contains(QStringLiteral("window/ppiSplit")) &&
              settings.contains(QStringLiteral("window/sidebarSplit")));
    }
    CHECK(radarReserve.bind(QHostAddress::LocalHost, radarPort, QAbstractSocket::DontShareAddress));
    {
        radar::app::CommandCenterWindow next(centerPort, radarPort, &settings);
        auto *seed = next.findChild<QLineEdit *>("scenarioSeed");
        CHECK(seed && seed->text() == QStringLiteral("2026"));
        next.findChild<QPushButton *>("restoreSimulationDefaults")->click();
        CHECK(seed->text() == QStringLiteral("42") && !settings.contains(QStringLiteral("scenario/seed")));
        next.close();
    }
    std::cout << "Managed simulator, selection, telemetry, settings, ACK history, disconnect and port conflicts passed\n";
}
