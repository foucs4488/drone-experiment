#include "radar_protocol.h"

#include <limits>
#include <cstring>
#include <cmath>

namespace radar::protocol {
namespace {
void fail(QString *error, const char *message) { if (error) *error = QString::fromLatin1(message); }
void u16(QByteArray &b, quint16 n) { b.append(char(n & 0xff)); b.append(char(n >> 8)); }
void u32(QByteArray &b, quint32 n) { for (int i=0; i<4; ++i) b.append(char((n >> (8*i)) & 0xff)); }
void u64(QByteArray &b, quint64 n) { for (int i=0; i<8; ++i) b.append(char((n >> (8*i)) & 0xff)); }
quint16 get16(const QByteArray &b, int p) { return quint16(quint8(b[p])) | (quint16(quint8(b[p+1])) << 8); }
quint32 get32(const QByteArray &b, int p) { quint32 n=0; for(int i=0;i<4;++i) n |= quint32(quint8(b[p+i])) << (8*i); return n; }
quint64 get64(const QByteArray &b, int p) { quint64 n=0; for(int i=0;i<8;++i) n |= quint64(quint8(b[p+i])) << (8*i); return n; }
bool allZero(const QByteArray &b, int start, int count) {
    for (int i = start; i < start + count; ++i) if (b[i] != '\0') return false;
    return true;
}
void f32(QByteArray &b, float x) { static_assert(sizeof(float)==4); quint32 n; std::memcpy(&n,&x,4); u32(b,n); }
void f64(QByteArray &b, double x) { static_assert(sizeof(double)==8); quint64 n; std::memcpy(&n,&x,8); u64(b,n); }
struct Reader {
    const QByteArray &b; int p=0;
    quint8 byte() { return quint8(b[p++]); }
    quint16 word() { auto n=get16(b,p); p+=2; return n; }
    float real32() { quint32 n=get32(b,p); p+=4; float x; std::memcpy(&x,&n,4); return x; }
    double real64() { quint64 n=get64(b,p); p+=8; double x; std::memcpy(&x,&n,8); return x; }
    bool zeros(int n) { bool ok=allZero(b,p,n); p+=n; return ok; }
};

bool validSimpleCommand(quint16 id, quint8 type) {
    return (id == 0x1003 && type == 0) ||
           (id == 0x1004 && type == 1) ||
           (id == 0x1008 && type <= 1);
}

bool validCoordinates(double longitude, double latitude) {
    return longitude >= -180.0 && longitude <= 180.0 &&
           latitude >= -90.0 && latitude <= 90.0;
}

bool validAzimuth(float value) {
    return value >= 0.0f && value <= 360.0f;
}

bool validTilt(float value) {
    return value >= -90.0f && value <= 90.0f;
}

bool validTrack(const TrackData &track) {
    return track.insValid <= 1 && track.targetType <= 5 && track.targetSize <= 3 &&
           track.pointType <= 1 && track.trackType <= 2 &&
           track.distance >= 0 && track.rawDistance >= 0 && track.speed >= 0 &&
           validCoordinates(track.radarLongitude, track.radarLatitude) &&
           validCoordinates(track.longitude, track.latitude) &&
           validAzimuth(track.azimuth) && validTilt(track.elevation) &&
           validAzimuth(track.heading) && validAzimuth(track.rawAzimuth) &&
           validTilt(track.rawElevation) && track.quality <= 100 &&
           std::isfinite(track.radarAltitude) && std::isfinite(track.altitude) &&
           std::isfinite(track.distance) && std::isfinite(track.speed) &&
           std::isfinite(track.intensity) && std::isfinite(track.rawDistance);
}

bool validStatus(const StatusData &status) {
    return status.state >= 0x11 && status.state <= 0x15 &&
           status.insValid <= 1 && status.simulated <= 1 && status.stowed <= 1 &&
           status.moving <= 1 && status.antennaPower <= 3 &&
           status.silentStart <= 36000 && status.silentEnd <= 36000 &&
           validCoordinates(status.longitude, status.latitude) &&
           validAzimuth(status.yaw) && validTilt(status.pitch) && validTilt(status.roll) &&
           std::isfinite(status.altitude) && std::isfinite(status.frequency);
}
}

QByteArray encodeFrame(const Frame &f, QString *error) {
    if (error) error->clear();
    if (f.payload.size() > std::numeric_limits<quint16>::max() - 34) {
        fail(error, "frame exceeds uint16 length"); return {};
    }
    QByteArray b("HRGK", 4);
    u16(b, quint16(32 + f.payload.size() + 2));
    u16(b, f.header.deviceModel); u64(b, f.header.timestamp);
    u16(b, f.header.messageId); u16(b, f.header.externalMessageId);
    u16(b, f.header.deviceId); u16(b, f.header.externalDeviceId);
    u16(b, 0); b.append(char(0)); b.append(char(f.header.sequence)); u32(b, f.header.counter);
    b.append(f.payload); u16(b, 0);
    return b;
}

std::optional<Frame> decodeFrame(const QByteArray &b, QString *error) {
    if (error) error->clear();
    if (b.size() < 34 || b.size() > std::numeric_limits<quint16>::max()) { fail(error, "invalid frame size"); return std::nullopt; }
    if (b.left(4) != QByteArray("HRGK", 4)) { fail(error, "invalid magic"); return std::nullopt; }
    if (get16(b, 4) != b.size()) { fail(error, "declared length mismatch"); return std::nullopt; }
    if (get16(b, 24) != 0) { fail(error, "nonzero reserved header"); return std::nullopt; }
    if (quint8(b[26]) != 0) { fail(error, "checksum mode not confirmed"); return std::nullopt; }
    if (get16(b, b.size()-2) != 0) { fail(error, "nonzero checksum in no-check mode"); return std::nullopt; }
    Frame f;
    f.header.deviceModel=get16(b,6); f.header.timestamp=get64(b,8); f.header.messageId=get16(b,16);
    f.header.externalMessageId=get16(b,18); f.header.deviceId=get16(b,20); f.header.externalDeviceId=get16(b,22);
    f.header.sequence=quint8(b[27]); f.header.counter=get32(b,28);
    f.payload=b.mid(32,b.size()-34);
    return f;
}

QByteArray makeSimpleCommand(quint16 id, quint8 type, quint8 seq, QString *error, SendStamp stamp) {
    if (!validSimpleCommand(id, type)) {
        fail(error, "unsupported command or task type"); return {};
    }
    Frame f; f.header.messageId=id; f.header.sequence=seq; f.payload=QByteArray(17,'\0'); f.payload[0]=char(type);
    f.header.timestamp = stamp.utcMs;
    f.header.counter = stamp.counter;
    return encodeFrame(f,error);
}
QByteArray makeQuery(quint16 responseId, quint8 seq, QString *error) {
    if (responseId!=0x2012) { fail(error,"response id not confirmed for this implementation"); return {}; }
    Frame f; f.header.messageId=0xf001; f.header.sequence=seq; u16(f.payload,responseId); f.payload.append(QByteArray(16,'\0'));
    return encodeFrame(f,error);
}
QByteArray makeTrackCommand(const TrackCommand &v, quint8 seq, QString *error) {
    if (v.action>1 || !std::isfinite(v.distance) || !std::isfinite(v.azimuth) || !std::isfinite(v.elevation) || !std::isfinite(v.heading) || !std::isfinite(v.speed)) {
        fail(error,"invalid tracking command"); return {};
    }
    Frame f; f.header.messageId=0x1005; f.header.sequence=seq;
    f.payload.append(char(v.action)); u32(f.payload,v.targetNumber);
    for(float n:{v.distance,v.azimuth,v.elevation,v.heading,v.speed}) f32(f.payload,n);
    f.payload.append(QByteArray(16,'\0')); return encodeFrame(f,error);
}
std::optional<TrackCommand> parseTrackCommand(const Frame &f, QString *error) {
    if(error) error->clear();
    if(f.header.messageId!=0x1005 || f.payload.size()!=41) { fail(error,"invalid tracking command length or id"); return std::nullopt; }
    Reader r{f.payload}; TrackCommand v; v.action=r.byte(); v.targetNumber=get32(f.payload,r.p); r.p+=4;
    v.distance=r.real32(); v.azimuth=r.real32(); v.elevation=r.real32(); v.heading=r.real32(); v.speed=r.real32();
    if (!r.zeros(16) || v.action>1 || !std::isfinite(v.distance) || !std::isfinite(v.azimuth) || !std::isfinite(v.elevation) || !std::isfinite(v.heading) || !std::isfinite(v.speed)) { fail(error,"invalid tracking command fields"); return std::nullopt; }
    return v;
}
QByteArray encodeSilentZoneConfig(const SilentZoneConfig &config, const FrameHeader &header,
                                 QString *error) {
    if (config.startHundredths > 36000 || config.endHundredths > 36000) {
        fail(error, "silent zone angle is out of range");
        return {};
    }
    Frame frame;
    frame.header = header;
    frame.header.messageId = 0x2091;
    u16(frame.payload, config.startHundredths);
    u16(frame.payload, config.endHundredths);
    frame.payload.append(QByteArray(16, '\0'));
    return encodeFrame(frame, error);
}

std::optional<SilentZoneConfig> parseSilentZoneConfig(const Frame &frame, QString *error) {
    if (error) {
        error->clear();
    }
    if (frame.header.messageId != 0x2091 || frame.payload.size() != 20 ||
        !allZero(frame.payload, 4, 16)) {
        fail(error, "invalid silent zone configuration payload");
        return std::nullopt;
    }
    const SilentZoneConfig config{get16(frame.payload, 0), get16(frame.payload, 2)};
    if (config.startHundredths > 36000 || config.endHundredths > 36000) {
        fail(error, "silent zone angle is out of range");
        return std::nullopt;
    }
    return config;
}

bool isSupportedCommand(const Frame &f, QString *error) {
    if (error) {
        error->clear();
    }
    switch (f.header.messageId) {
    case 0x1005:
        return parseTrackCommand(f, error).has_value();
    case 0xf001:
        if (f.payload.size() == 18 && get16(f.payload, 0) == 0x2012 &&
            allZero(f.payload, 2, 16)) {
            return true;
        }
        break;
    case 0x1003:
    case 0x1004:
    case 0x1008:
        if (f.payload.size() == 17 &&
            validSimpleCommand(f.header.messageId, quint8(f.payload[0])) &&
            allZero(f.payload, 1, 16)) {
            return true;
        }
        break;
    }
    fail(error, "invalid or unconfirmed command payload");
    return false;
}
QByteArray makeAck(quint16 id, quint8 seq, qint8 result, QString *error, SendStamp stamp) {
    Frame f; f.header.messageId=0xf000; f.header.sequence=seq; u16(f.payload,id); f.payload.append(char(result)); f.payload.append(QByteArray(16,'\0'));
    f.header.timestamp = stamp.utcMs;
    f.header.counter = stamp.counter;
    return encodeFrame(f,error);
}
std::optional<CommandAck> parseAck(const Frame &f, QString *error) {
    if (error) error->clear();
    if (f.header.messageId!=0xf000 || f.payload.size()!=19 || !allZero(f.payload,3,16)) { fail(error,"invalid ack payload"); return std::nullopt; }
    return CommandAck{get16(f.payload,0),f.header.sequence,qint8(f.payload[2])};
}
QByteArray encodeTrack(const TrackData &v, const FrameHeader &header, QString *error) {
    if (!validTrack(v)) {
        fail(error, "track contains an invalid numeric field");
        return {};
    }
    Frame f; f.header=header; f.header.messageId=0x3001; auto &b=f.payload;
    b.append(char(v.insValid)); f64(b,v.radarLongitude); f64(b,v.radarLatitude); f32(b,v.radarAltitude);
    u16(b,v.trackId); f64(b,v.longitude); f64(b,v.latitude);
    for (float n : {v.altitude,v.distance,v.azimuth,v.elevation,v.speed,v.heading,v.intensity}) f32(b,n);
    b.append(QByteArray(4,'\0')); for (quint8 n : {v.targetType,v.targetSize,v.pointType,v.trackType,v.lostCount,v.quality}) b.append(char(n));
    f32(b,v.rawDistance); f32(b,v.rawAzimuth); f32(b,v.rawElevation); b.append(QByteArray(19,'\0'));
    return encodeFrame(f,error);
}
std::optional<TrackData> parseTrack(const Frame &f, QString *error) {
    if(error) error->clear();
    if(f.header.messageId!=0x3001 || f.payload.size()!=108) { fail(error,"invalid track length or id"); return std::nullopt; }
    Reader r{f.payload}; TrackData v;
    v.insValid=r.byte(); v.radarLongitude=r.real64(); v.radarLatitude=r.real64(); v.radarAltitude=r.real32();
    v.trackId=r.word(); v.longitude=r.real64(); v.latitude=r.real64();
    v.altitude=r.real32(); v.distance=r.real32(); v.azimuth=r.real32(); v.elevation=r.real32(); v.speed=r.real32(); v.heading=r.real32(); v.intensity=r.real32();
    if(!r.zeros(4)) {fail(error,"nonzero track reserved bytes");return std::nullopt;}
    v.targetType=r.byte(); v.targetSize=r.byte(); v.pointType=r.byte(); v.trackType=r.byte(); v.lostCount=r.byte(); v.quality=r.byte();
    v.rawDistance=r.real32(); v.rawAzimuth=r.real32(); v.rawElevation=r.real32();
    if(!r.zeros(19)) {fail(error,"nonzero track reserved bytes");return std::nullopt;}
    if (!validTrack(v)) {
        fail(error, "track contains an invalid numeric field");
        return std::nullopt;
    }
    return v;
}
QByteArray encodeStatus(const StatusData &v, const FrameHeader &header, QString *error) {
    if (!validStatus(v)) {
        fail(error, "status contains an invalid numeric field");
        return {};
    }
    Frame f; f.header=header; f.header.messageId=0x3002; auto &b=f.payload;
    for(auto n:v.faults) b.append(char(n)); b.append(char(v.state)); b.append(char(0)); u16(b,v.range);
    for(quint8 n:{v.insValid,v.simulated,v.stowed,v.moving}) b.append(char(n));
    f64(b,v.longitude); f64(b,v.latitude); for(float n:{v.altitude,v.yaw,v.pitch,v.roll}) f32(b,n);
    b.append(QByteArray(61,'\0')); f32(b,v.frequency); b.append(char(v.antennaPower)); b.append(QByteArray(40,'\0'));
    u16(b,v.silentStart); u16(b,v.silentEnd); b.append(QByteArray(12,'\0')); return encodeFrame(f,error);
}
std::optional<StatusData> parseStatus(const Frame &f, QString *error) {
    if(error) error->clear();
    if(f.header.messageId!=0x3002 || f.payload.size()!=166) { fail(error,"invalid status length or id"); return std::nullopt; }
    Reader r{f.payload}; StatusData v;
    for(auto &n:v.faults) n=r.byte(); v.state=r.byte();
    if(!r.zeros(1)) {fail(error,"nonzero status reserved bytes");return std::nullopt;}
    v.range=r.word(); v.insValid=r.byte(); v.simulated=r.byte(); v.stowed=r.byte(); v.moving=r.byte();
    v.longitude=r.real64(); v.latitude=r.real64(); v.altitude=r.real32(); v.yaw=r.real32(); v.pitch=r.real32(); v.roll=r.real32();
    if(!r.zeros(61)) {fail(error,"nonzero status reserved bytes");return std::nullopt;}
    v.frequency=r.real32(); v.antennaPower=r.byte();
    if(!r.zeros(40)) {fail(error,"nonzero status reserved bytes");return std::nullopt;}
    v.silentStart=r.word(); v.silentEnd=r.word();
    if(!r.zeros(12)) {fail(error,"nonzero status reserved bytes");return std::nullopt;}
    if (!validStatus(v)) {
        fail(error, "status contains an invalid numeric field");
        return std::nullopt;
    }
    return v;
}
}
