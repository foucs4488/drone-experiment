#include "radar_view.h"

#include <QApplication>
#include <QPixmap>
#include <QPointF>
#include <QTimer>
#include <QVector>
#include <cmath>
#include <cstdio>

// S2 自测程序：验证底图绘制与极坐标映射。不依赖 B 的 network 库。
// 用法：ppi_demo.exe [--render <out.png>]
//   --render 无窗口截图模式：渲染一帧后保存 PNG 并退出，便于 CI/交付留证。
int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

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

    if (argc >= 3 && QByteArray(argv[1]) == "--render") {
        const QString outPath = QString::fromLocal8Bit(argv[2]);
        QTimer::singleShot(400, &app, [&view, outPath]() {
            const QPixmap shot = view.grab();
            const bool saved = shot.save(outPath, "PNG");
            std::printf("%s: %s (%dx%d)\n", saved ? "SAVED" : "SAVE FAILED",
                        outPath.toLocal8Bit().constData(), shot.width(), shot.height());
            std::fflush(stdout);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
