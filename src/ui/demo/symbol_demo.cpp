#include "radar_view.h"

#include <QApplication>
#include <QFileInfo>
#include <QPixmap>
#include <QTimer>
#include <cstdio>

namespace {

using radar::ui::TrackItem;

TrackItem makeTrack(quint16 id, quint8 type, quint8 size, quint8 trackType, quint8 pointType,
                    quint8 quality, float distance, float azimuth, float heading,
                    quint64 receivedAtMs) {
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
    t.receivedAtMs = receivedAtMs;
    return t;
}

bool saveFrame(radar::ui::RadarView &view, const QString &path) {
    const QPixmap shot = view.grab();
    const bool saved = !shot.isNull() && !QFileInfo::exists(path) && shot.save(path, "PNG");
    std::printf("%s: %s (%dx%d)\n", saved ? "SAVED" : "SAVE FAILED", qPrintable(path),
                shot.width(), shot.height());
    return saved;
}

// 6 类目标各一：旋翼/固定翼/直升机/民航/车/未知，含大小、状态、质量档位差异
QVector<TrackItem> buildScene(quint64 nowMs) {
    QVector<TrackItem> scene;
    scene << makeTrack(101, 1, 1, 2, 0, 90, 1800.0f, 30.0f, 45.0f, nowMs);    // 旋翼·中·跟踪·实心·绿弧
    scene << makeTrack(202, 2, 2, 1, 0, 55, 3200.0f, 140.0f, 320.0f, nowMs);  // 固定翼·大·搜索·空心·琥珀弧
    scene << makeTrack(303, 0, 0, 0, 0, 20, 900.0f, 255.0f, 0.0f, nowMs - 6000); // 未知·小·检测·渐隐中
    scene << makeTrack(404, 3, 3, 2, 0, 75, 4200.0f, 10.0f, 90.0f, nowMs);    // 直升机·特大·跟踪·实心
    scene << makeTrack(505, 5, 1, 1, 1, 35, 1500.0f, 200.0f, 180.0f, nowMs);  // 车·中·外推点·空心·红弧
    scene << makeTrack(606, 4, 1, 2, 0, 80, 2600.0f, 320.0f, 0.0f, nowMs);    // 民航·中·跟踪·实心
    return scene;
}

} // namespace

// S3 自测：目标符号层 + 扫描线。--render 保存单帧；无参数进入动画窗口。
int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    const QStringList args = app.arguments();
    const bool render = args.value(1) == QStringLiteral("--render");
    if (args.size() != 1 && (!render || args.size() != 3)) {
        std::fprintf(stderr, "Usage: symbol_demo [--render <png>]\n");
        return 2;
    }

    radar::ui::RadarView view;
    view.setWindowTitle(QStringLiteral("S3 目标符号层自测 —— 类型/质量弧/尾迹/渐隐/选中/扫描线"));
    view.resize(820, 860);

    const quint64 now = radar::ui::SymbolStyle::monotonicNowMs();
    QVector<TrackItem> scene = buildScene(now);
    // 尾迹：先按历史位置喂 6 帧，让 101/202/606 留下轨迹
    for (int step = 1; step <= 6; ++step) {
        QVector<TrackItem> history;
        for (const TrackItem &t : scene) {
            TrackItem h = t;
            if (h.trackId == 101) {
                h.azimuth += step * 1.5f; // 顺时针漂移
            } else if (h.trackId == 202) {
                h.distance -= step * 40.0f; // 靠近
            } else if (h.trackId == 606) {
                h.azimuth -= step * 1.0f;
            }
            h.receivedAtMs = now;
            history << h;
        }
        view.setTracks(history);
    }
    view.setTracks(scene);
    view.setSweepVisible(true);
    view.setSweepAzimuth(45.0f);
    view.setSelectedTrack(202);
    view.show();

    // 映射自检：方位 0 必须在上方、90 在右方（与 S2 同口径）
    const QPointF north = view.mapToScreen(0.5f * view.maxRangeMeters(), 0.0f);
    const QPointF east = view.mapToScreen(0.5f * view.maxRangeMeters(), 90.0f);
    const QPointF center(view.width() / 2.0, view.height() / 2.0);
    const bool ok = north.y() < center.y() && std::abs(north.x() - center.x()) < 0.5 &&
                    east.x() > center.x() && std::abs(east.y() - center.y()) < 0.5;
    std::printf("center=(%.1f,%.1f) north=(%.1f,%.1f) east=(%.1f,%.1f)\n", center.x(),
                center.y(), north.x(), north.y(), east.x(), east.y());
    std::printf("SYMBOLS=%d SELECTED=%d SWEEP=45\n", static_cast<int>(scene.size()),
                static_cast<int>(view.selectedTrack()));
    std::printf("%s\n", ok ? "MAPPING PASS" : "MAPPING FAIL");
    std::fflush(stdout);
    if (!ok) {
        return 1;
    }

    if (render) {
        QTimer::singleShot(400, &app, [&] {
            const bool saved = saveFrame(view, args[2]);
            app.exit(saved ? 0 : 1);
        });
        return app.exec();
    }

    // 动画：扫描线旋转 + 目标缓慢移动（尾迹随时间更新）
    float sweep = 0.0f;
    int tick = 0;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&] {
        sweep = std::fmod(sweep + 3.0f, 360.0f);
        view.setSweepAzimuth(sweep);
        if (++tick % 6 == 0) {
            QVector<TrackItem> live = view.tracks();
            for (TrackItem &t : live) {
                if (t.trackId == 101) {
                    t.azimuth = std::fmod(t.azimuth + 2.0f, 360.0f);
                } else if (t.trackId == 404) {
                    t.azimuth = std::fmod(t.azimuth + 1.0f, 360.0f);
                }
                t.receivedAtMs = radar::ui::SymbolStyle::monotonicNowMs();
            }
            view.setTracks(live);
        }
    });
    timer.start(50);
    return app.exec();
}
