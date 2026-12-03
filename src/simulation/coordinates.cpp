#include "simulation/coordinates.h"

#include <algorithm>
#include <cmath>

namespace drone {
namespace {

constexpr double kPi       = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;

// WGS84 椭球参数
constexpr double kSemiMajorAxis = 6378137.0;                 // a，米
constexpr double kFlattening    = 1.0 / 298.257223563;       // f
constexpr double kEccSquared    = kFlattening * (2.0 - kFlattening);  // e^2
constexpr double kSemiMinorAxis = kSemiMajorAxis * (1.0 - kFlattening);  // b

struct Ecef {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

Ecef geodeticToEcef(const GeoPoint& point) {
    const double lat = point.latitudeDeg * kDegToRad;
    const double lon = point.longitudeDeg * kDegToRad;
    const double sinLat = std::sin(lat);
    const double cosLat = std::cos(lat);
    const double sinLon = std::sin(lon);
    const double cosLon = std::cos(lon);

    // 卯酉圈曲率半径
    const double n = kSemiMajorAxis / std::sqrt(1.0 - kEccSquared * sinLat * sinLat);

    Ecef ecef;
    ecef.x = (n + point.altitudeM) * cosLat * cosLon;
    ecef.y = (n + point.altitudeM) * cosLat * sinLon;
    ecef.z = (n * (1.0 - kEccSquared) + point.altitudeM) * sinLat;
    return ecef;
}

GeoPoint ecefToGeodetic(const Ecef& ecef) {
    const double lon = std::atan2(ecef.y, ecef.x);
    const double p   = std::hypot(ecef.x, ecef.y);  // 到自转轴的距离

    GeoPoint point;

    // 极点附近 p 接近 0，直接按极点处理，避免除零
    if (p < 1e-9) {
        point.latitudeDeg  = ecef.z >= 0.0 ? 90.0 : -90.0;
        point.longitudeDeg = 0.0;
        point.altitudeM    = std::fabs(ecef.z) - kSemiMinorAxis;
        return point;
    }

    // 迭代求解纬度与高度（Bowring 初值 + 收敛迭代）
    double lat = std::atan2(ecef.z, p * (1.0 - kEccSquared));
    double height = 0.0;
    for (int i = 0; i < 12; ++i) {
        const double sinLat = std::sin(lat);
        const double n = kSemiMajorAxis / std::sqrt(1.0 - kEccSquared * sinLat * sinLat);
        height = p / std::cos(lat) - n;

        const double latNext =
            std::atan2(ecef.z, p * (1.0 - kEccSquared * n / (n + height)));
        if (std::fabs(latNext - lat) < 1e-15) {
            lat = latNext;
            break;
        }
        lat = latNext;
    }

    // 用最终纬度重算一次高度，减少迭代残差
    const double sinLat = std::sin(lat);
    const double n = kSemiMajorAxis / std::sqrt(1.0 - kEccSquared * sinLat * sinLat);
    height = p / std::cos(lat) - n;

    point.latitudeDeg  = lat * kRadToDeg;
    point.longitudeDeg = lon * kRadToDeg;
    point.altitudeM    = height;
    return point;
}

}  // namespace

bool isValidGeoPoint(const GeoPoint& point) {
    return std::isfinite(point.latitudeDeg) && std::isfinite(point.longitudeDeg) &&
           std::isfinite(point.altitudeM) && point.latitudeDeg >= -90.0 &&
           point.latitudeDeg <= 90.0 && point.longitudeDeg >= -180.0 &&
           point.longitudeDeg <= 180.0;
}

double normalizeAzimuthDeg(double degrees) {
    double result = std::fmod(degrees, 360.0);
    if (result < 0.0) {
        result += 360.0;
    }
    // 消除 -0.0
    if (result == 0.0) {
        result = 0.0;
    }
    return result;
}

EnuPoint geodeticToEnu(const GeoPoint& origin, const GeoPoint& target) {
    const Ecef originEcef = geodeticToEcef(origin);
    const Ecef targetEcef = geodeticToEcef(target);

    const double dx = targetEcef.x - originEcef.x;
    const double dy = targetEcef.y - originEcef.y;
    const double dz = targetEcef.z - originEcef.z;

    const double lat = origin.latitudeDeg * kDegToRad;
    const double lon = origin.longitudeDeg * kDegToRad;
    const double sinLat = std::sin(lat);
    const double cosLat = std::cos(lat);
    const double sinLon = std::sin(lon);
    const double cosLon = std::cos(lon);

    EnuPoint enu;
    enu.eastM  = -sinLon * dx + cosLon * dy;
    enu.northM = -sinLat * cosLon * dx - sinLat * sinLon * dy + cosLat * dz;
    enu.upM    =  cosLat * cosLon * dx + cosLat * sinLon * dy + sinLat * dz;
    return enu;
}

GeoPoint enuToGeodetic(const GeoPoint& origin, const EnuPoint& enu) {
    const double lat = origin.latitudeDeg * kDegToRad;
    const double lon = origin.longitudeDeg * kDegToRad;
    const double sinLat = std::sin(lat);
    const double cosLat = std::cos(lat);
    const double sinLon = std::sin(lon);
    const double cosLon = std::cos(lon);

    // ENU -> ECEF 的旋转矩阵是 geodeticToEnu 旋转矩阵的转置
    const double dx = -sinLon * enu.eastM - sinLat * cosLon * enu.northM +
                      cosLat * cosLon * enu.upM;
    const double dy =  cosLon * enu.eastM - sinLat * sinLon * enu.northM +
                      cosLat * sinLon * enu.upM;
    const double dz =  cosLat * enu.northM + sinLat * enu.upM;

    const Ecef originEcef = geodeticToEcef(origin);
    Ecef targetEcef;
    targetEcef.x = originEcef.x + dx;
    targetEcef.y = originEcef.y + dy;
    targetEcef.z = originEcef.z + dz;

    return ecefToGeodetic(targetEcef);
}

PolarPoint enuToPolar(const EnuPoint& enu) {
    const double horizontal = std::hypot(enu.eastM, enu.northM);

    PolarPoint polar;
    polar.distanceM = std::sqrt(enu.eastM * enu.eastM + enu.northM * enu.northM +
                                enu.upM * enu.upM);

    // atan2(east, north)：正北为 0，顺时针为正
    polar.azimuthDeg = normalizeAzimuthDeg(std::atan2(enu.eastM, enu.northM) * kRadToDeg);

    // 正上方/正下方时水平分量为 0，单独处理避免 atan2(0,0)
    if (horizontal < 1e-12) {
        polar.elevationDeg = enu.upM >= 0.0 ? 90.0 : -90.0;
    } else {
        polar.elevationDeg = std::atan2(enu.upM, horizontal) * kRadToDeg;
    }
    return polar;
}

EnuPoint polarToEnu(const PolarPoint& polar) {
    const double elevation = polar.elevationDeg * kDegToRad;
    const double azimuth   = polar.azimuthDeg * kDegToRad;

    const double horizontal = polar.distanceM * std::cos(elevation);

    EnuPoint enu;
    enu.eastM  = horizontal * std::sin(azimuth);
    enu.northM = horizontal * std::cos(azimuth);
    enu.upM    = polar.distanceM * std::sin(elevation);
    return enu;
}

PolarPoint geodeticToPolar(const GeoPoint& origin, const GeoPoint& target) {
    return enuToPolar(geodeticToEnu(origin, target));
}

}  // namespace drone
