// 坐标换算：WGS84 地理坐标 <-> 局部 ENU <-> 极坐标
//
// 用途：把仿真目标的“真实位置”换算成 0x3001 航迹报文需要的距离/方位/俯仰，
//       以及反向由极坐标恢复经纬度。纯 C++17，无 Qt 依赖。
//
// 坐标系与基准（与协议一致）：
//  - 地理坐标：WGS84，纬度 [-90,90] 北正南负，经度 [-180,180] 东正西负，高度为椭球高（米）
//  - ENU：以雷达为原点，East/North/Up 三轴，单位米
//  - 方位角：相对正北，顺时针，[0,360)
//  - 俯仰角：相对水平面，向上为正，[-90,90]
//  - 距离：雷达与目标的直线（斜距），米
//
// 精度说明：内部用 ECEF 双向转换，避免平面近似在远距离下的曲率误差；
//           典型 100 km 内往返误差在毫米级以下。

#pragma once

namespace drone {

// WGS84 地理点
struct GeoPoint {
    double latitudeDeg  = 0.0;  // 纬度，度，[-90, 90]
    double longitudeDeg = 0.0;  // 经度，度，[-180, 180]
    double altitudeM    = 0.0;  // 椭球高，米
};

// 局部东-北-上坐标，单位米
struct EnuPoint {
    double eastM  = 0.0;
    double northM = 0.0;
    double upM    = 0.0;
};

// 相对雷达的极坐标
struct PolarPoint {
    double distanceM    = 0.0;  // 斜距，米
    double azimuthDeg   = 0.0;  // 方位，度，[0, 360)
    double elevationDeg = 0.0;  // 俯仰，度，[-90, 90]
};

// 基本校验：经纬度在合法范围内
bool isValidGeoPoint(const GeoPoint& point);

// 把任意角度归一化到 [0, 360)
double normalizeAzimuthDeg(double degrees);

// 地理坐标 -> 以 origin 为原点的 ENU
EnuPoint geodeticToEnu(const GeoPoint& origin, const GeoPoint& target);

// ENU -> 地理坐标（以 origin 为原点）
GeoPoint enuToGeodetic(const GeoPoint& origin, const EnuPoint& enu);

// ENU -> 极坐标
PolarPoint enuToPolar(const EnuPoint& enu);

// 极坐标 -> ENU
EnuPoint polarToEnu(const PolarPoint& polar);

// 便捷组合：地理坐标 -> 极坐标
PolarPoint geodeticToPolar(const GeoPoint& origin, const GeoPoint& target);

}  // namespace drone
