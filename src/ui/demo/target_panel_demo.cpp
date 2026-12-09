#include "radar_view.h"
#include "target_detail.h"
#include "target_list.h"

#include <QApplication>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPixmap>
#include <QTimer>
#include <QVBoxLayout>
#include <cstdio>

namespace {

using radar::ui::TrackItem;

TrackItem makeTrack(quint16 id, quint8 type, quint8 size, quint8 trackType, quint8 pointType,
                    quint8 quality, float distance, float azimuth, float heading, float speed,
                    double longitude, double latitude, quint64 receivedAtMs) {
    TrackItem t;
    t.trackId = id;
    t.targetType = type;
    t.targetSize = size;
    t.trackType = trackType;
    t.pointType = pointType;
    t.quality = quality;
    t.distance = distance;
    t.azimuth = azimuth;
    t.heading = heading;
    t.speed = speed;
    t.insValid = 1;
    t.longitude = longitude;
    t.latitude = latitude;
    t.elevation = 15.0f;
    t.altitude = 300.0f;
    t.intensity = -62.5f;
    t.receivedAtMs = receivedAtMs;
    return t;
}

QVector<TrackItem> buildScene(quint64 nowMs) {
    QVector<TrackItem> scene;
    scene << makeTrack(101, 1, 1, 2, 0, 90, 1800.0f, 30.0f, 45.0f, 24.0f, 120.36212, 36.05123, nowMs);
    scene << makeTrack(202, 2, 2, 1, 0, 55, 3200.0f, 140.0f, 320.0f, 61.0f, 120.38345, 36.07211, nowMs);
    scene << makeTrack(303, 0, 0, 0, 0, 20, 900.0f, 255.0f, 0.0f, 0.0f, 120.35110, 36.03002, nowMs);
    scene << makeTrack(404, 3, 3, 2, 0, 75, 4200.0f, 10.0f, 90.0f, 33.0f, 120.34011, 36.04887, nowMs);
    scene << makeTrack(505, 5, 1, 1, 1, 35, 1500.0f, 200.0f, 180.0f, 18.0f, 120.37122, 36.06234, nowMs);
    scene << makeTrack(606, 4, 1, 2, 0, 80, 2600.0f, 320.0f, 0.0f, 41.0f, 120.39001, 36.04123, nowMs);
    return scene;
}

bool saveFrame(QWidget &window, const QString &path) {
    const QPixmap shot = window.grab();
    const bool saved = !shot.isNull() && !QFileInfo::exists(path) && shot.save(path, "PNG");
    std::printf("%s: %s (%dx%d)\n", saved ? "SAVED" : "SAVE FAILED", qPrintable(path),
                shot.width(), shot.height());
    return saved;
}

// 模拟左键点击雷达图（走真实 mousePressEvent → trackClicked 信号链路）
void clickView(radar::ui::RadarView &view, const QPointF &pos) {
    QMouseEvent press(QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &press);
}

// 双向同步自检（模拟真实用户操作，全链路走信号）：
//   1) 列表点选 101 → 地图高亮 + 详情刷新
//   2) 地图点击 404 符号 → 列表选中 + 详情刷新
//   3) 地图点击圆心空白 → 三处全部清除
bool checkSync(radar::ui::RadarView &view, radar::ui::TargetList &list,
               radar::ui::TargetDetail &detail) {
    bool ok = true;
    const auto fail = [&](const char *what) {
        std::fprintf(stderr, "SYNC FAIL: %s\n", what);
        ok = false;
    };

    // 1) 列表点选（selectRow 与用户单击等价：触发 itemSelectionChanged → targetSelected）
    int row101 = -1;
    for (int row = 0; row < list.tracks().size(); ++row) {
        if (list.tracks()[row].trackId == 101) {
            row101 = row;
        }
    }
    if (row101 < 0) {
        fail("track 101 missing in list");
    } else {
        list.selectRow(row101);
        if (view.selectedTrack() != 101) {
            fail("list click 101 -> view highlight");
        }
        if (detail.currentTrackId() != 101) {
            fail("list click 101 -> detail");
        }
    }

    // 2) 地图点击 404 符号
    const TrackItem *t404 = list.trackAt(404);
    const auto projected = t404 ? view.trackScreenPosition(*t404) : std::nullopt;
    if (!projected) {
        fail("track 404 missing from PPI");
    } else {
        clickView(view, *projected);
        if (list.selectedTrack() != 404) {
            fail("map click 404 -> list selection");
        }
        if (detail.currentTrackId() != 404) {
            fail("map click 404 -> detail");
        }
    }

    // 3) 圆心空白处点击（无目标在 18 px 内）→ 全部清除
    clickView(view, QPointF(view.width() / 2.0, view.height() / 2.0));
    if (view.selectedTrack() != 0) {
        fail("blank click -> view deselect");
    }
    if (list.selectedTrack() != 0) {
        fail("blank click -> list deselect");
    }
    if (detail.currentTrackId() != 0) {
        fail("blank click -> detail clear");
    }

    std::printf("%s\n", ok ? "SYNC PASS" : "SYNC FAIL");
    return ok;
}

} // namespace

// S4 自测：目标列表 + 详情 + 与雷达图的双向选中同步。
// 无参数：交互窗口（扫描线动画 + 目标移动）；--render <png>：出图；--check-sync：API 层同步自检。
int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    const QStringList args = app.arguments();
    const bool render = args.value(1) == QStringLiteral("--render");
    const bool sync = args.value(1) == QStringLiteral("--check-sync");
    if (args.size() != 1 && !(render && args.size() == 3) && !(sync && args.size() == 2)) {
        std::fprintf(stderr, "Usage: target_panel_demo [--render <png> | --check-sync]\n");
        return 2;
    }

    QWidget window;
    window.setWindowTitle(QStringLiteral("S4 目标列表/详情/双向选中自测"));
    window.resize(1280, 860);

    auto *view = new radar::ui::RadarView(&window);
    auto *list = new radar::ui::TargetList(&window);
    auto *detail = new radar::ui::TargetDetail(&window);

    auto *right = new QVBoxLayout();
    right->addWidget(list, 0);
    right->addWidget(detail, 1);
    right->addStretch(0);
    auto *layout = new QHBoxLayout(&window);
    layout->addWidget(view, 2);
    layout->addLayout(right, 1);

    const quint64 now = radar::ui::SymbolStyle::monotonicNowMs();
    QVector<TrackItem> scene = buildScene(now);
    view->setTracks(scene);
    list->setTracks(scene);
    view->setSweepVisible(true);
    view->setSweepAzimuth(45.0f);
    view->setSelectedTrack(202);
    list->setSelectedTrack(202);
    detail->setTrack(scene[1]);

    // 双向同步接线
    QObject::connect(view, &radar::ui::RadarView::trackClicked, [&](quint16 id) {
        list->setSelectedTrack(id);
        const TrackItem *t = list->trackAt(id);
        if (t) {
            detail->setTrack(*t);
        } else {
            detail->clearTrack();
        }
    });
    QObject::connect(list, &radar::ui::TargetList::targetSelected, [&](quint16 id) {
        view->setSelectedTrack(id);
        const TrackItem *t = list->trackAt(id);
        if (t) {
            detail->setTrack(*t);
        } else {
            detail->clearTrack();
        }
    });
    QObject::connect(list, &radar::ui::TargetList::targetActivated, [&](quint16 id) {
        const TrackItem *t = list->trackAt(id);
        if (t) {
            detail->setTrack(*t);
        }
    });

    window.show();

    if (sync) {
        QTimer::singleShot(200, &app, [&] {
            const bool ok = checkSync(*view, *list, *detail);
            app.exit(ok ? 0 : 1);
        });
        return app.exec();
    }

    if (render) {
        QTimer::singleShot(400, &app, [&] {
            const bool saved = saveFrame(window, args[2]);
            app.exit(saved ? 0 : 1);
        });
        return app.exec();
    }

    // 动画：扫描线旋转 + 101 目标移动，列表/详情随 setTracks 刷新
    float sweep = 0.0f;
    int tick = 0;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&] {
        sweep = std::fmod(sweep + 3.0f, 360.0f);
        view->setSweepAzimuth(sweep);
        if (++tick % 6 == 0) {
            for (TrackItem &t : scene) {
                if (t.trackId == 101) {
                    t.azimuth = std::fmod(t.azimuth + 2.0f, 360.0f);
                    t.receivedAtMs = radar::ui::SymbolStyle::monotonicNowMs();
                } else if (t.trackId == 606) {
                    t.azimuth = std::fmod(t.azimuth + 359.0f, 360.0f);
                    t.receivedAtMs = radar::ui::SymbolStyle::monotonicNowMs();
                }
            }
            view->setTracks(scene);
            list->setTracks(scene);
            if (view->selectedTrack() != 0) {
                const TrackItem *t = list->trackAt(view->selectedTrack());
                if (t) {
                    detail->setTrack(*t);
                }
            }
        }
    });
    timer.start(50);
    return app.exec();
}
