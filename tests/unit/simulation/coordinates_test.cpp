// coordinates 单元测试（零依赖，待 B 统一测试框架后可迁移）
//
// 运行：编译 src/simulation/coordinates.cpp 与本文件，执行生成的 exe。
// 返回码 0 表示全部通过，非 0 表示有失败用例。

#include "simulation/coordinates.h"

#include <cmath>
#include <cstdio>

namespace {

int g_checks = 0;
int g_failures = 0;

void checkNear(const char* name, double actual, double expected, double tol) {
    ++g_checks;
    const double diff = std::fabs(actual - expected);
    if (!(diff <= tol)) {
        ++g_failures;
        std::printf("FAIL %-42s actual=%.12f expected=%.12f diff=%.3e tol=%.1e\n",
                    name, actual, expected, diff, tol);
    } else {
        std::printf("ok   %-42s actual=%.9f\n", name, actual);
    }
}

void checkTrue(const char* name, bool condition) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    } else {
        std::printf("ok   %s\n", name);
    }
}

// 大圆距离（haversine），用于交叉验证斜距的量级
double greatCircleDistanceM(const drone::GeoPoint& a, const drone::GeoPoint& b) {
    constexpr double kEarthRadius = 6371008.8;
    constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
    const double lat1 = a.latitudeDeg * kDegToRad;
    const double lat2 = b.latitudeDeg * kDegToRad;
    const double dLat = (b.latitudeDeg - a.latitudeDeg) * kDegToRad;
    const double dLon = (b.longitudeDeg - a.longitudeDeg) * kDegToRad;
    const double h = std::sin(dLat / 2) * std::sin(dLat / 2) +
                     std::cos(lat1) * std::cos(lat2) * std::sin(dLon / 2) *
                         std::sin(dLon / 2);
    return 2.0 * kEarthRadius * std::asin(std::sqrt(h));
}

}  // namespace

int main() {
    using namespace drone;

    const GeoPoint origin{30.0, 120.0, 100.0};

    // 1. 正北 1000 m
    {
        const GeoPoint target = enuToGeodetic(origin, EnuPoint{0.0, 1000.0, 0.0});
        const PolarPoint polar = geodeticToPolar(origin, target);
        checkNear("north: azimuth", polar.azimuthDeg, 0.0, 1e-9);
        checkNear("north: elevation", polar.elevationDeg, 0.0, 1e-9);
        checkNear("north: distance", polar.distanceM, 1000.0, 1e-3);
    }

    // 2. 正东 1000 m
    {
        const GeoPoint target = enuToGeodetic(origin, EnuPoint{1000.0, 0.0, 0.0});
        const PolarPoint polar = geodeticToPolar(origin, target);
        checkNear("east: azimuth", polar.azimuthDeg, 90.0, 1e-9);
        checkNear("east: distance", polar.distanceM, 1000.0, 1e-3);
    }

    // 3. 正上方 1000 m（俯仰必须为 +90，不能因水平分量为 0 变成 NaN）
    {
        const GeoPoint target = enuToGeodetic(origin, EnuPoint{0.0, 0.0, 1000.0});
        const PolarPoint polar = geodeticToPolar(origin, target);
        checkNear("up: elevation", polar.elevationDeg, 90.0, 1e-9);
        checkNear("up: distance", polar.distanceM, 1000.0, 1e-3);
    }

    // 4. 3-4-5-12 组合：east=300, north=400, up=1200 -> 斜距 1300
    {
        const EnuPoint enu{300.0, 400.0, 1200.0};
        const PolarPoint polar = enuToPolar(enu);
        checkNear("slant: distance", polar.distanceM, 1300.0, 1e-9);
        checkNear("slant: azimuth", polar.azimuthDeg, 36.86989764584402, 1e-9);
        checkNear("slant: elevation", polar.elevationDeg, 67.38013505195957, 1e-9);

        const EnuPoint back = polarToEnu(polar);
        checkNear("slant: roundtrip east", back.eastM, 300.0, 1e-9);
        checkNear("slant: roundtrip north", back.northM, 400.0, 1e-9);
        checkNear("slant: roundtrip up", back.upM, 1200.0, 1e-9);
    }

    // 5. 地理 <-> ENU 往返（含南半球、西经、高纬）
    {
        const GeoPoint origins[] = {
            {30.0, 120.0, 100.0},
            {-33.86, 151.21, 58.0},
            {39.90, 116.40, 43.0},
            {-22.91, -43.17, 11.0},
            {64.13, -21.90, 30.0},
        };
        for (const GeoPoint& o : origins) {
            const EnuPoint enu{1234.5, -678.9, 321.0};
            const GeoPoint target = enuToGeodetic(o, enu);
            const EnuPoint back = geodeticToEnu(o, target);
            checkNear("roundtrip: east", back.eastM, enu.eastM, 1e-3);
            checkNear("roundtrip: north", back.northM, enu.northM, 1e-3);
            checkNear("roundtrip: up", back.upM, enu.upM, 1e-3);
            checkTrue("roundtrip: valid geo", isValidGeoPoint(target));
        }
    }

    // 6. 方位归一化
    {
        checkNear("normalize 0", normalizeAzimuthDeg(0.0), 0.0, 0.0);
        checkNear("normalize 360", normalizeAzimuthDeg(360.0), 0.0, 0.0);
        checkNear("normalize 370", normalizeAzimuthDeg(370.0), 10.0, 1e-12);
        checkNear("normalize -10", normalizeAzimuthDeg(-10.0), 350.0, 1e-12);
        checkNear("normalize 720", normalizeAzimuthDeg(720.0), 0.0, 0.0);
        checkNear("normalize -720.5", normalizeAzimuthDeg(-720.5), 359.5, 1e-12);
    }

    // 7. 校验函数
    {
        checkTrue("valid geo", isValidGeoPoint(GeoPoint{30.0, 120.0, 0.0}));
        checkTrue("invalid lat", !isValidGeoPoint(GeoPoint{91.0, 120.0, 0.0}));
        checkTrue("invalid lon", !isValidGeoPoint(GeoPoint{30.0, -181.0, 0.0}));
        checkTrue("nan lat", !isValidGeoPoint(GeoPoint{std::nan(""), 120.0, 0.0}));
    }

    // 8. 与 haversine 大圆距离交叉验证（同一高度、10 km 内）
    //
    // 注意：haversine 用的是球体模型（R=6371 km），本项目用 WGS84 椭球，
    // 两者在纬度 30° 附近存在约 0.1% 的系统性差异（10 km 约 12 m），
    // 这是模型差异，不是本实现的误差。这里只做量级交叉验证。
    {
        const GeoPoint target = enuToGeodetic(origin, EnuPoint{6000.0, 8000.0, 0.0});
        const double enuDistance = enuToPolar(EnuPoint{6000.0, 8000.0, 0.0}).distanceM;
        const double gcDistance = greatCircleDistanceM(origin, target);
        const double relDiff = std::fabs(enuDistance - gcDistance) / enuDistance;
        checkNear("cross-check: haversine rel diff", relDiff, 0.0, 2e-3);
    }

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
