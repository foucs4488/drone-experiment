#include "symbol_style.h"

#include <QPointF>
#include <QString>
#include <QVector>
#include <cmath>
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

void expectText(const char *actual, const char *expected, const char *what) {
    if (QString::fromUtf8(actual) != QString::fromUtf8(expected)) {
        std::printf("FAIL %s: actual=\"%s\" expected=\"%s\"\n", what, actual, expected);
        ++g_failures;
    } else {
        std::printf("ok   %s\n", what);
    }
}

} // namespace

int main() {
    using namespace radar::ui;
    using SymbolStyle::pickNearest;

    // 显示文本映射
    expectText(SymbolStyle::typeName(0), "未知", "typeName 0");
    expectText(SymbolStyle::typeName(1), "旋翼", "typeName 1");
    expectText(SymbolStyle::typeName(2), "固定翼", "typeName 2");
    expectText(SymbolStyle::typeName(3), "直升机", "typeName 3");
    expectText(SymbolStyle::typeName(4), "民航", "typeName 4");
    expectText(SymbolStyle::typeName(5), "车", "typeName 5");
    expectText(SymbolStyle::typeName(200), "未知", "typeName invalid -> unknown");

    expectText(SymbolStyle::sizeName(0), "小", "sizeName small");
    expectText(SymbolStyle::sizeName(3), "特大", "sizeName huge");
    expectText(SymbolStyle::sizeName(9), "—", "sizeName invalid");

    expectText(SymbolStyle::trackStateName(0), "模拟", "state simulated");
    expectText(SymbolStyle::trackStateName(1), "搜索", "state search");
    expectText(SymbolStyle::trackStateName(2), "跟踪", "state tracking");
    expectText(SymbolStyle::trackStateName(9), "—", "state invalid");

    expectText(SymbolStyle::pointTypeName(0), "检测", "point detection");
    expectText(SymbolStyle::pointTypeName(1), "外推", "point extrapolated");

    // 距离文本
    expectTrue(SymbolStyle::formatDistanceText(850.0f) == QStringLiteral("850 m"),
               "format 850 m");
    expectTrue(SymbolStyle::formatDistanceText(1800.0f) == QStringLiteral("1.8 km"),
               "format 1.8 km");
    expectTrue(SymbolStyle::formatDistanceText(10000.0f) == QStringLiteral("10 km"),
               "format 10 km");
    expectTrue(SymbolStyle::formatDistanceText(12500.0f) == QStringLiteral("13 km"),
               "format 12.5 km rounds to 13 km");

    // 命中拾取：三候选 (0,0)/(10,0)/(0,10)
    const QVector<QPointF> positions{QPointF(0, 0), QPointF(10, 0), QPointF(0, 10)};
    float distSq = 0.0f;
    expectTrue(pickNearest(QPointF(9.9, 0.1), positions, 18.0f, &distSq) == 1,
               "pick nearest -> index 1");
    expectTrue(distSq <= 0.02f + 1e-4f, "pick nearest distance squared");
    expectTrue(pickNearest(QPointF(0.2, 9.8), positions, 18.0f) == 2,
               "pick nearest -> index 2");
    expectTrue(pickNearest(QPointF(0.3, 0.3), positions, 18.0f) == 0,
               "pick nearest -> index 0");
    // 超半径无命中
    expectTrue(pickNearest(QPointF(5.0, 0.0), positions, 3.0f) == -1,
               "pick beyond radius -> -1");
    // 远点无命中
    expectTrue(pickNearest(QPointF(100.0, 100.0), positions, 18.0f) == -1,
               "pick far -> -1");
    // 空候选
    expectTrue(pickNearest(QPointF(0.0, 0.0), QVector<QPointF>{}, 18.0f) == -1,
               "pick empty -> -1");
    // 半径内优先最近：两个候选都命中时选更近的
    const QVector<QPointF> two{QPointF(0, 0), QPointF(6, 0)};
    expectTrue(pickNearest(QPointF(4.0, 0.0), two, 10.0f) == 1,
               "pick closest of two -> index 1");

    if (g_failures == 0) {
        std::printf("ALL PASS\n");
        return 0;
    }
    std::printf("%d FAILURE(S)\n", g_failures);
    return 1;
}
