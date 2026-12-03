#pragma once

#include <QMetaType>
#include <QtGlobal>

#include <chrono>

namespace radar::network {

inline qint64 monotonicNowMs() noexcept {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

struct FrameMeta {
    quint32 counter = 0;
    quint8 sequence = 0;
    quint16 messageId = 0;
    quint64 deviceTimestamp = 0;
    qint64 receivedAtMs = 0;
};

} // namespace radar::network

Q_DECLARE_METATYPE(radar::network::FrameMeta)
