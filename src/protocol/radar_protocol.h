#pragma once

#include <QByteArray>
#include <QString>
#include <QtGlobal>
#include <optional>
#include <array>

namespace radar::protocol {

// The unspecified checksum algorithms are intentionally not implemented.
// Mode 0 is only for explicitly agreed simulation/testing.
struct FrameHeader {
    quint16 deviceModel = 6000;
    quint64 timestamp = 0;
    quint16 messageId = 0;
    quint16 externalMessageId = 0;
    quint16 deviceId = 0;
    quint16 externalDeviceId = 0;
    quint8 sequence = 0;
    quint32 counter = 0;
};

struct Frame {
    FrameHeader header;
    QByteArray payload;
};

struct CommandAck {
    quint16 commandId = 0;
    quint8 sequence = 0;
    qint8 result = 0; // 0 received, positive success, negative failure
};

// Wire-level models only; shared application models require team agreement.
struct TrackData {
    quint8 insValid=0; double radarLongitude=0, radarLatitude=0; float radarAltitude=0;
    quint16 trackId=0; double longitude=0, latitude=0;
    float altitude=0, distance=0, azimuth=0, elevation=0, speed=0, heading=0, intensity=0;
    quint8 targetType=0, targetSize=0, pointType=0, trackType=0, lostCount=0, quality=0;
    float rawDistance=0, rawAzimuth=0, rawElevation=0;
};
struct StatusData {
    std::array<quint8,4> faults{};
    quint8 state=0; quint16 range=0;
    quint8 insValid=0, simulated=0, stowed=0, moving=0;
    double longitude=0, latitude=0;
    float altitude=0, yaw=0, pitch=0, roll=0, frequency=0;
    quint8 antennaPower=0; quint16 silentStart=0, silentEnd=0;
};
struct TrackCommand {
    quint8 action=0;
    quint32 targetNumber=0; // The uint16 track-to-command mapping remains unconfirmed (P-07).
    float distance=0, azimuth=0, elevation=0, heading=0, speed=0;
};

struct SilentZoneConfig {
    quint16 startHundredths = 0;
    quint16 endHundredths = 0;
};

QByteArray encodeFrame(const Frame &frame, QString *error = nullptr);
std::optional<Frame> decodeFrame(const QByteArray &bytes, QString *error = nullptr);
// Fixtures may omit this stamp to build deterministic byte vectors.
struct SendStamp {
    quint64 utcMs = 0;
    quint32 counter = 0;
};
QByteArray makeSimpleCommand(quint16 id, quint8 taskType, quint8 sequence, QString *error = nullptr,
                             SendStamp stamp = {});
QByteArray makeTrackCommand(const TrackCommand &value, quint8 sequence, QString *error = nullptr);
std::optional<TrackCommand> parseTrackCommand(const Frame &frame, QString *error = nullptr);
QByteArray encodeSilentZoneConfig(const SilentZoneConfig &config, const FrameHeader &header,
                                 QString *error = nullptr);
std::optional<SilentZoneConfig> parseSilentZoneConfig(const Frame &frame, QString *error = nullptr);
bool isSupportedCommand(const Frame &frame, QString *error = nullptr);
QByteArray makeQuery(quint16 responseId, quint8 sequence, QString *error = nullptr);
QByteArray makeAck(quint16 commandId, quint8 sequence, qint8 result, QString *error = nullptr,
                   SendStamp stamp = {});
std::optional<CommandAck> parseAck(const Frame &frame, QString *error = nullptr);
QByteArray encodeTrack(const TrackData &value, const FrameHeader &header, QString *error = nullptr);
std::optional<TrackData> parseTrack(const Frame &frame, QString *error = nullptr);
QByteArray encodeStatus(const StatusData &value, const FrameHeader &header, QString *error = nullptr);
std::optional<StatusData> parseStatus(const Frame &frame, QString *error = nullptr);

} // namespace radar::protocol
