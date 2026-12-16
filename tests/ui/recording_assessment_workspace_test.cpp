#include "command_center_window.h"
#include "recording_assessment_page.h"
#include "ui/radar_view.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QThread>
#include <QToolButton>
#include <QUdpSocket>
#include <iostream>

#define CHECK(test) do { if (!(test)) { std::cerr << __LINE__ << ": " #test "\n"; return 1; } } while (false)

namespace {
template <typename Predicate> bool waitFor(Predicate predicate) {
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < 5000) {
        QApplication::processEvents();
        QThread::msleep(2);
    }
    return predicate();
}

QByteArray bytes(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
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
    const auto localPort = port.localPort();
    port.close();
    radar::app::CommandCenterWindow window(localPort, peer.localPort(), &settings);
    window.resize(1360, 900);
    window.show();
    auto *page = window.findChild<radar::app::RecordingAssessmentPage *>("recordingAssessmentPage");
    auto *stack = window.findChild<QStackedWidget *>("workspacePages");
    const auto navigation = window.findChildren<QToolButton *>("workspaceNavigation");
    CHECK(page && stack && navigation.size() == 8);
    CHECK(navigation.at(6)->text() == QStringLiteral("观测评估"));
    navigation.at(6)->click();
    CHECK(stack->currentWidget() == page);
    auto *initialize = page->findChild<QPushButton *>("recordingInitialize");
    auto *cancel = page->findChild<QPushButton *>("recordingCancel");
    auto *evaluate = page->findChild<QPushButton *>("recordingEvaluate");
    auto *step = page->findChild<QPushButton *>("recordingStep");
    auto *play = page->findChild<QPushButton *>("recordingPlay");
    auto *defaults = page->findChild<QPushButton *>("recordingDefaults");
    auto *timeline = page->findChild<QSlider *>("recordingTimeline");
    auto *status = page->findChild<QLabel *>("recordingStatus");
    auto *explanation = page->findChild<QLabel *>("recordingExplanation");
    auto *comparison = page->findChild<QLabel *>("recordingComparison");
    auto *ranking = page->findChild<QTableWidget *>("recordingRanking");
    auto *groups = page->findChild<QTableWidget *>("recordingGroupTable");
    auto *radar = page->findChild<radar::ui::RadarView *>("recordingRadar");
    CHECK(initialize && cancel && evaluate && step && play && defaults && timeline && status &&
          explanation && comparison && ranking && groups && radar);
    CHECK(!step->isEnabled() && ranking->rowCount() == 0);
    initialize->click();
    CHECK(cancel->isEnabled() && !step->isEnabled());
    cancel->click();
    CHECK(waitFor([&] { return !cancel->isEnabled() && status->text().contains(QStringLiteral("已取消")); }));
    evaluate->click();
    CHECK(waitFor([&] { return !cancel->isEnabled() && ranking->rowCount() >= 4 && groups->rowCount() == 3; }));
    ranking->setCurrentCell(0, 0);
    CHECK(radar->selectedTrack() == ranking->item(0, 1)->text().toUShort());
    CHECK(explanation->text().contains(QStringLiteral("调度压力")));
    CHECK(!radar->tracks().isEmpty());
    const auto candidate = radar->tracks().last();
    const auto mapped = radar->trackScreenPosition(candidate);
    CHECK(mapped);
    QMouseEvent click(QEvent::MouseButtonPress, *mapped, radar->mapToGlobal(*mapped),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(radar, &click);
    CHECK(radar->selectedTrack() != 0 && ranking->currentRow() >= 0 &&
          radar->selectedTrack() == ranking->item(ranking->currentRow(), 1)->text().toUShort());
    groups->setCurrentCell(0, 0);
    CHECK(!radar->highlightedTracks().isEmpty());
    QString exportError;
    const auto exported = page->exportRun(temp.path(), &exportError);
    CHECK(!exported.isEmpty());
    const auto manifest = QJsonDocument::fromJson(bytes(QDir(exported).filePath("run.json"))).object();
    CHECK(manifest.value("seed").toInt() == 42 && manifest.value("dataset").toString().contains("fictional"));
    for (const auto *name : {"input.csv", "ranking.csv", "grouping.csv"}) {
        const auto payload = bytes(QDir(exported).filePath(QString::fromLatin1(name)));
        CHECK(!payload.isEmpty());
        CHECK(QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex() ==
              manifest.value("sha256").toObject().value(name).toString().toLatin1());
    }
    if (argc == 2) {
        CHECK(QDir().mkpath(app.arguments().at(1)));
        CHECK(window.grab().save(QDir(app.arguments().at(1)).filePath("recording-assessment.png")));
    }
    step->click();
    CHECK(timeline->value() == 1 && waitFor([&] { return !cancel->isEnabled(); }));
    timeline->setValue(0);
    CHECK(waitFor([&] { return !cancel->isEnabled() && timeline->value() == 0; }));
    play->click();
    CHECK(waitFor([&] { return timeline->value() > 0; }));
    navigation.front()->click();
    CHECK(play->text() == QStringLiteral("播放") && stack->currentWidget() != page);
    navigation.last()->click();
    auto *capacity = page->findChild<QSpinBox *>("recordingCapacity");
    CHECK(capacity);
    capacity->setValue(1);
    CHECK(waitFor([&] { return !cancel->isEnabled() && comparison->text().contains(QStringLiteral("总容量不足")); }));
    for (int j = 0; j < 3; ++j) {
        auto *weight = page->findChild<QDoubleSpinBox *>(QStringLiteral("recordingWeight%1").arg(j));
        CHECK(weight);
        weight->setValue(0);
    }
    CHECK(waitFor([&] { return !cancel->isEnabled() && status->text().contains(QStringLiteral("正权重")); }));
    defaults->click();
    CHECK(waitFor([&] { return !cancel->isEnabled() && groups->rowCount() == 3; }));
    step->click();
    window.close();
    return 0;
}
