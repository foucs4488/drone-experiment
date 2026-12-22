#include "command_manager.h"

#include <QScopedValueRollback>
#include <QDateTime>
#include <QScopeGuard>
#include <algorithm>
#include <array>
#include <chrono>
#include <limits>
#include <map>
#include <mutex>
#include <tuple>
#include <utility>

namespace radar::network {
namespace {

// A replacement service can bind the same port and receive late packets from
// the old peer. Keep its recently used sequences outside the service lifetime.
using Endpoint = std::tuple<quint16, QString, quint16>;
struct SequenceWindow {
    std::array<qint64, 256> reusableAt{};
    int reserved = 0;
    qint64 latestExpiry = 0;
};

struct Reservation {
    quint8 sequence;
    std::function<void()> release;
};

qint64 sequenceClockMs() {
    using namespace std::chrono;
    static const auto epoch = steady_clock::now();
    return duration_cast<milliseconds>(steady_clock::now() - epoch).count();
}

std::optional<Reservation> reserveSequence(const UdpTransport &transport, int timeoutMs,
                                           std::optional<quint8> requested, quint8 &next) {
    static std::mutex mutex;
    static std::map<Endpoint, SequenceWindow> windows;

    const auto endpoint = Endpoint{transport.localPort(), transport.peerAddress().toString(),
                                   transport.peerPort()};
    const auto now = sequenceClockMs();
    const std::lock_guard lock(mutex);
    for (auto it = windows.begin(); it != windows.end();) {
        if (it->second.reserved == 0 && it->second.latestExpiry <= now) {
            it = windows.erase(it);
        } else {
            ++it;
        }
    }

    auto &window = windows[endpoint];
    const int candidates = requested ? 1 : int(window.reusableAt.size());
    for (int i = 0; i < candidates; ++i) {
        const auto seq = requested ? *requested : next++;
        if (window.reusableAt[seq] > now) {
            continue;
        }
        window.reusableAt[seq] = std::numeric_limits<qint64>::max();
        ++window.reserved;
        return Reservation{seq, [endpoint, seq, timeoutMs] {
            const std::lock_guard releaseLock(mutex);
            auto &released = windows.at(endpoint);
            const auto expiry = sequenceClockMs() + std::max(1000, timeoutMs);
            released.reusableAt[seq] = expiry;
            released.latestExpiry = std::max(released.latestExpiry, expiry);
            --released.reserved;
        }};
    }
    return std::nullopt;
}

} // namespace

CommandManager::CommandManager(UdpTransport &t, QObject *parent) : QObject(parent), transport_(t) {
    timer_.setSingleShot(true);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, [this] { timeout(); });
}

CommandManager::~CommandManager() {
    if (pending_) {
        pending_->releaseSequence();
    }
}

bool CommandManager::setRetryPolicy(int timeoutMs, int retries) {
    if (pending() || timeoutMs<=0 || retries<0) return false;
    timeoutMs_=timeoutMs; retries_=retries; return true;
}
CommandManager::StandbyStart CommandManager::startStandby(Report report, QString *error) {
    return startSimple(CommandType::Standby, std::move(report), error);
}

CommandManager::StartResult CommandManager::startSimple(CommandType type, Report report, QString *error) {
    if (pending()) {
        if (error) *error = QStringLiteral("command already pending");
        return StartResult::Busy;
    }
    auto lease = reserveSequence(transport_, timeoutMs_, std::nullopt, nextSequence_);
    if (!lease) {
        if (error) *error = QStringLiteral("all command sequence numbers are in use or cooling down");
        return StartResult::Busy;
    }
    const bool search = type == CommandType::Search;
    const quint16 id = search ? 0x1004 : 0x1003;
    auto bytes = protocol::makeSimpleCommand(id, search ? 1 : 0, lease->sequence, error,
                                                   {quint64(QDateTime::currentMSecsSinceEpoch()), ++commandCounter_});
    Pending command{std::move(bytes), id, lease->sequence, 0, {}, std::move(report),
                    std::move(lease->release), true};
    return startReserved(std::move(command), error) ? StartResult::Started : StartResult::TransportError;
}

bool CommandManager::start(const QByteArray &bytes, QString *error) {
    if (error) error->clear();
    if (pending()) { if(error) *error="command already pending"; return false; }
    auto f=protocol::decodeFrame(bytes,error);
    if (!f) return false;
    // Parameter queries return a data message rather than a command ACK.
    // Their feedback structure/correlation is not implemented yet.
    if (f->header.messageId==0xf001) { if(error) *error="query feedback is not implemented"; return false; }
    if(!protocol::isSupportedCommand(*f,error)) return false;
    auto lease = reserveSequence(transport_, timeoutMs_, f->header.sequence, nextSequence_);
    if (!lease) {
        if (error) {
            *error = QStringLiteral("command sequence was used recently");
        }
        return false;
    }
    return startReserved(Pending{bytes, f->header.messageId, lease->sequence, 0, {}, {},
                                 std::move(lease->release)}, error);
}

bool CommandManager::startReserved(Pending command, QString *error) {
    auto releaseOnFailure = qScopeGuard([&command] { command.releaseSequence(); });
    if (command.bytes.isEmpty() || !transmit(command.bytes, error)) return false;
    releaseOnFailure.dismiss();
    pending_ = std::move(command);
    timer_.start(timeoutMs_); return true;
}
void CommandManager::acceptAck(const protocol::CommandAck &ack) {
    if (!pending_ || ack.commandId!=pending_->id || ack.sequence!=pending_->seq) return;
    // Section 3.2 defines the entire signed byte by sign. Zero is receipt only.
    if (ack.result == 0) {
        if (!pending_->ack) {
            pending_->ack = 0;
            timer_.start(timeoutMs_);
            if (auto report = pending_->report) {
                report(CommandState::ReceivedByRadar, 0, pending_->retries, {});
            } else if (onState) {
                onState(State::Received);
            }
        }
        return;
    }
    pending_->ack = ack.result;
    if (ack.result > 0) {
        finish(CommandState::Succeeded, State::Succeeded);
    } else {
        finish(CommandState::Failed, State::Failed);
    }
}

void CommandManager::finish(CommandState state, std::optional<State> legacy, const QString &error) {
    timer_.stop();
    auto finished = std::move(*pending_);
    finished.releaseSequence();
    pending_.reset();
    if (finished.report) {
        finished.report(state, finished.ack, finished.retries, error);
    } else if (legacy && onState) {
        onState(*legacy);
    }
}

void CommandManager::cancelPending() {
    if (pending_) {
        finish(CommandState::Cancelled, {}, QStringLiteral("service stopped"));
    }
}

bool CommandManager::transmit(const QByteArray &bytes, QString *error) {
    const QScopedValueRollback<bool> sending(sending_, true);
    return transport_.send(bytes, error);
}

void CommandManager::timeout() {
    if (!pending_) return;
    if (pending_->ack) {
        finish(CommandState::ResultUnconfirmed, State::TimedOut);
        return;
    }
    if (pending_->retries == retries_) {
        finish(CommandState::Timeout, State::TimedOut);
        return;
    }
    // Each retransmission has its own wire sequence (section 2.3, Fig. 3).
    // The logical request ID remains stable. Quarantine old sequences so that
    // a late ACK from an earlier attempt cannot complete the current attempt.
    auto next = quint8(pending_->seq + 1);
    auto lease = reserveSequence(transport_, timeoutMs_, std::nullopt, next);
    if (!lease) {
        finish(CommandState::TransportError, State::TransportError,
               QStringLiteral("no free sequence for retry"));
        return;
    }
    pending_->releaseSequence();
    pending_->releaseSequence = std::move(lease->release);
    pending_->seq = lease->sequence;
    nextSequence_ = next;
    auto frame = protocol::decodeFrame(pending_->bytes);
    if (!frame) {
        finish(CommandState::TransportError, State::TransportError, QStringLiteral("invalid retry frame"));
        return;
    }
    frame->header.sequence = pending_->seq;
    frame->header.timestamp = quint64(QDateTime::currentMSecsSinceEpoch());
    ++frame->header.counter;
    if (pending_->managed) commandCounter_ = frame->header.counter;
    pending_->bytes = protocol::encodeFrame(*frame);
    ++pending_->retries;
    const auto bytes = pending_->bytes;
    QString error;
    const bool sent = transmit(bytes, &error);
    if (!pending_) {
        return; // A synchronous transport error handler may have stopped the service.
    }
    if (!sent) {
        finish(CommandState::TransportError, State::TransportError, error);
        return;
    }
    timer_.start(timeoutMs_);
}
}
