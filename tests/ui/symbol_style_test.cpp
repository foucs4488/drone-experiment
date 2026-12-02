#include "symbol_style.h"

#include <QColor>
#include <cstdio>

namespace {

int g_failures = 0;

void expectTrue(bool condition, const char *what) {
    if (!condition) {
        std::printf("FAIL %s\n", what);
        ++g_failures;
    } else {
        std::printf("ok   %s\n", what);
    }
}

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
    using namespace radar::ui;
    using Shape = SymbolStyle::Shape;

    // 类型 → 图标形状
    expectTrue(SymbolStyle::shapeForType(0) == Shape::Triangle, "type 0 unknown -> triangle");
    expectTrue(SymbolStyle::shapeForType(1) == Shape::Circle, "type 1 rotor -> circle");
    expectTrue(SymbolStyle::shapeForType(2) == Shape::Dart, "type 2 fixed wing -> dart");
    expectTrue(SymbolStyle::shapeForType(3) == Shape::Square, "type 3 helicopter -> square");
    expectTrue(SymbolStyle::shapeForType(4) == Shape::Diamond, "type 4 civil -> diamond");
    expectTrue(SymbolStyle::shapeForType(5) == Shape::Rect, "type 5 vehicle -> rect");
    expectTrue(SymbolStyle::shapeForType(9) == Shape::Triangle, "type 9 unknown -> triangle");

    // 尺寸 → 符号半径
    expectNear(SymbolStyle::symbolRadiusPx(0), 4.5, 1e-6, "size small radius");
    expectNear(SymbolStyle::symbolRadiusPx(1), 6.0, 1e-6, "size medium radius");
    expectNear(SymbolStyle::symbolRadiusPx(2), 8.0, 1e-6, "size large radius");
    expectNear(SymbolStyle::symbolRadiusPx(3), 10.5, 1e-6, "size huge radius");
    expectNear(SymbolStyle::symbolRadiusPx(9), 6.0, 1e-6, "size invalid -> medium radius");

    // 实心/空心
    expectTrue(SymbolStyle::isFilled(2, 0), "tracking detection point filled");
    expectTrue(!SymbolStyle::isFilled(1, 0), "search hollow");
    expectTrue(!SymbolStyle::isFilled(2, 1), "extrapolated hollow");
    expectTrue(!SymbolStyle::isFilled(0, 0), "simulated hollow");

    // 质量弧跨度与夹取
    expectNear(SymbolStyle::qualityArcSpanDeg(0), 0.0, 1e-4, "quality 0 -> 0 deg");
    expectNear(SymbolStyle::qualityArcSpanDeg(50), 180.0, 1e-4, "quality 50 -> 180 deg");
    expectNear(SymbolStyle::qualityArcSpanDeg(100), 360.0, 1e-4, "quality 100 -> 360 deg");
    expectNear(SymbolStyle::qualityArcSpanDeg(200), 360.0, 1e-4, "quality >100 clamped");

    // 质量弧颜色分档
    expectTrue(SymbolStyle::qualityColor(80).green() > 200, "quality 80 -> green arc");
    expectTrue(SymbolStyle::qualityColor(50).red() > 200, "quality 50 -> amber arc");
    expectTrue(SymbolStyle::qualityColor(20).red() > 200 && SymbolStyle::qualityColor(20).green() < 130,
               "quality 20 -> red arc");

    // 丢失渐隐
    expectNear(SymbolStyle::fadeFactor(0, 3000, 10000), 1.0, 1e-6, "fade fresh -> 1");
    expectNear(SymbolStyle::fadeFactor(3000, 3000, 10000), 1.0, 1e-6, "fade at stale edge -> 1");
    expectNear(SymbolStyle::fadeFactor(8000, 3000, 10000), 0.5, 1e-6, "fade half -> 0.5");
    expectNear(SymbolStyle::fadeFactor(12900, 3000, 10000), 0.01, 1e-2, "fade near end");
    expectNear(SymbolStyle::fadeFactor(13000, 3000, 10000), 0.0, 1e-6, "fade end -> 0");
    expectNear(SymbolStyle::fadeFactor(20000, 3000, 10000), 0.0, 1e-6, "fade over -> 0");

    // 尾迹缓冲：数量截断 + 超龄过滤
    SymbolStyle::TrailBuffer trail;
    for (int i = 0; i < 20; ++i) {
        trail.add(static_cast<float>(i) * 100.0f, static_cast<float>(i), 1000 + i);
    }
    // now=1019：最新 12 点时间戳 1008..1019，全部在 3 s 窗口内，且数量已被截断
    const QVector<SymbolStyle::TrailPoint> all = trail.points(1019);
    expectTrue(all.size() == SymbolStyle::kTrailMaxPoints, "trail pruned to 12 points");
    expectNear(all.last().distanceM, 1900.0, 1e-4, "trail keeps newest point");
    // now=4010：窗口下限 1010，应剩 1010..1019 共 10 点
    const QVector<SymbolStyle::TrailPoint> aged = trail.points(4010);
    expectTrue(aged.size() == 10, "trail age filter kept 10 of 12");
    for (const SymbolStyle::TrailPoint &p : aged) {
        expectTrue(p.atMs >= 1010, "trail aged point filtered");
    }

    // 单调时钟：两次调用非递减
    const quint64 t1 = SymbolStyle::monotonicNowMs();
    const quint64 t2 = SymbolStyle::monotonicNowMs();
    expectTrue(t2 >= t1, "monotonic clock non-decreasing");

    if (g_failures == 0) {
        std::printf("ALL PASS\n");
        return 0;
    }
    std::printf("%d FAILURE(S)\n", g_failures);
    return 1;
}
