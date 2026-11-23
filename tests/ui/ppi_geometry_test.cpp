#include "ppi_geometry.h"

#include <QPointF>
#include <cmath>
#include <cstdio>

namespace {

int g_failures = 0;

void expectNear(double actual, double expected, double tol, const char *what) {
    if (std::abs(actual - expected) > tol) {
        std::printf("FAIL %s: actual=%.4f expected=%.4f\n", what, actual, expected);
        ++g_failures;
    } else {
        std::printf("ok   %s\n", what);
    }
}

} // namespace

int main() {
    const QPointF center(100.0, 100.0);
    const qreal radius = 100.0;
    const float range = 10000.0f;
    using radar::ui::PpiGeometry;

    // 0.1 量程 → 半径 10px，四个基准方位
    const QPointF north = PpiGeometry::toScreen(1000.0f, 0.0f, center, radius, range);
    const QPointF east = PpiGeometry::toScreen(1000.0f, 90.0f, center, radius, range);
    const QPointF south = PpiGeometry::toScreen(1000.0f, 180.0f, center, radius, range);
    const QPointF west = PpiGeometry::toScreen(1000.0f, 270.0f, center, radius, range);

    expectNear(north.x(), 100.0, 1e-6, "azimuth 0 -> up (x)");
    expectNear(north.y(), 90.0, 1e-6, "azimuth 0 -> up (y)");
    expectNear(east.x(), 110.0, 1e-6, "azimuth 90 -> right (x)");
    expectNear(east.y(), 100.0, 1e-6, "azimuth 90 -> right (y)");
    expectNear(south.y(), 110.0, 1e-6, "azimuth 180 -> down (y)");
    expectNear(west.x(), 90.0, 1e-6, "azimuth 270 -> left (x)");

    // 超出量程的距离必须夹到圆周
    const QPointF farPoint = PpiGeometry::toScreen(3.0f * range, 90.0f, center, radius, range);
    expectNear(farPoint.x(), 200.0, 1e-6, "distance clamp -> rim");

    // 负方位归一化
    const QPointF negative = PpiGeometry::toScreen(1000.0f, -90.0f, center, radius, range);
    expectNear(negative.x(), 90.0, 1e-6, "azimuth -90 == 270 (x)");

    // 屏幕 → 极坐标的往返一致性
    const float az = PpiGeometry::azimuthFromScreen(east, center);
    const float dist = PpiGeometry::distanceFromScreen(east, center, radius, range);
    expectNear(az, 90.0, 1e-4, "screen -> azimuth");
    expectNear(dist, 1000.0, 1e-3, "screen -> distance");

    // 环形步长：量程 5km、5 环 → 1km；10km、5 环 → 2km
    expectNear(PpiGeometry::niceStep(5000.0f, 5), 1000.0, 1e-3, "niceStep(5000,5)");
    expectNear(PpiGeometry::niceStep(10000.0f, 5), 2000.0, 1e-3, "niceStep(10000,5)");
    expectNear(PpiGeometry::niceStep(65535.0f, 5), 20000.0, 1e-3, "niceStep(65535,5)");

    if (g_failures == 0) {
        std::printf("ALL PASS\n");
        return 0;
    }
    std::printf("%d FAILURE(S)\n", g_failures);
    return 1;
}
