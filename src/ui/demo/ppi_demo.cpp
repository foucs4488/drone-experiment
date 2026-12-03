#include "radar_view.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QPixmap>
#include <QPointF>
#include <QTimer>
#include <QVector>
#include <QWheelEvent>
#include <cmath>
#include <cstdio>

namespace {

bool saveFrame(radar::ui::RadarView &view, const QString &path) {
    const QPixmap shot = view.grab();
    const bool saved = !shot.isNull() && !QFileInfo::exists(path) && shot.save(path, "PNG");
    std::printf("%s: %s (%dx%d)\n", saved ? "SAVED" : "SAVE FAILED",
                qPrintable(path), shot.width(), shot.height());
    return saved;
}

bool checkRanges(radar::ui::RadarView &view, const QDir &output,
                 const QVector<QPointF> &probes) {
    auto wheel = [&view](int delta) {
        const QPoint pos = view.rect().center();
        QWheelEvent event(pos, view.mapToGlobal(pos), {}, QPoint(0, delta),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&view, &event);
        return event.isAccepted();
    };
    if (!wheel(120) || view.maxRangeMeters() != 2000.0f || !wheel(120)) {
        std::fprintf(stderr, "PPI zoom-in failed\n");
        return false;
    }
    for (const int km : {1, 2, 5, 10, 20, 50}) {
        const float expectedRange = static_cast<float>(km * 1000);
        if ((km != 1 && !wheel(-120)) || view.maxRangeMeters() != expectedRange) {
            std::fprintf(stderr, "PPI wheel did not reach %d km\n", km);
            return false;
        }
        std::printf("RANGE PASS: %d km\n", km);
        for (const QPointF &probe : probes) {
            // Probes outside the display range are clamped by S2. Check the inverse
            // where the fixture is inside the circle.
            if (probe.x() >= expectedRange) {
                continue;
            }
            float distance = 0.0f;
            float azimuth = 0.0f;
            const QPointF pos = view.mapToScreen(static_cast<float>(probe.x()),
                                                static_cast<float>(probe.y()));
            if (!view.polarAt(pos, &distance, &azimuth) ||
                std::abs(distance - probe.x()) > 0.05 ||
                std::abs(std::remainder(azimuth - probe.y(), 360.0)) > 0.01) {
                std::fprintf(stderr, "PPI probe round-trip failed at %d km\n", km);
                return false;
            }
        }
        if (!saveFrame(view, output.filePath(QStringLiteral("ppi-%1km.png").arg(km)))) {
            return false;
        }
    }
    return true;
}

} // namespace

// S2 自测：独立 PPI，可用 --render 或 --check-ranges 自动保存 PNG。
int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    const QStringList args = app.arguments();
    const bool render = args.value(1) == QStringLiteral("--render");
    const bool ranges = args.value(1) == QStringLiteral("--check-ranges");
    if (args.size() != 1 && (!(render || ranges) || args.size() != 3)) {
        std::fprintf(stderr, "Usage: ppi_demo [--render <png> | --check-ranges <directory>]\n");
        return 2;
    }

    radar::ui::RadarView view;
    view.setWindowTitle(QStringLiteral("PPI 底图自测 —— 滚轮切换量程"));
    view.resize(820, 860);

    const float range = view.maxRangeMeters();
    QVector<QPointF> probes;
    probes << QPointF(0.85f * range, 0.0f) << QPointF(0.70f * range, 45.0f)
           << QPointF(0.55f * range, 90.0f) << QPointF(0.85f * range, 135.0f)
           << QPointF(0.40f * range, 180.0f) << QPointF(0.60f * range, 225.0f)
           << QPointF(0.65f * range, 270.0f) << QPointF(0.25f * range, 315.0f);
    view.setProbes(probes);
    view.show();

    // 映射自检：方位 0 必须在圆心正上方，方位 90 必须在圆心正右方
    const QPointF north = view.mapToScreen(0.5f * range, 0.0f);
    const QPointF east = view.mapToScreen(0.5f * range, 90.0f);
    const QPointF center(view.width() / 2.0, view.height() / 2.0);
    const bool ok = north.y() < center.y() && std::abs(north.x() - center.x()) < 0.5 &&
                    east.x() > center.x() && std::abs(east.y() - center.y()) < 0.5;
    std::printf("center=(%.1f,%.1f) north=(%.1f,%.1f) east=(%.1f,%.1f)\n", center.x(),
                center.y(), north.x(), north.y(), east.x(), east.y());
    std::printf("%s\n", ok ? "MAPPING PASS" : "MAPPING FAIL");
    std::fflush(stdout);
    if (!ok) {
        return 1;
    }

    if (render || ranges) {
        QTimer::singleShot(400, &app, [&] {
            const bool saved = render ? saveFrame(view, args[2])
                                      : checkRanges(view, QDir(args[2]), probes);
            app.exit(saved ? 0 : 1);
        });
    }

    return app.exec();
}
