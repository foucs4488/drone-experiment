#include "command_manager.h"
#include <algorithm>

namespace radar::network {
CommandManager::CommandManager(UdpTransport &t, QObject *parent) : QObject(parent), transport_(t) {
    timer_.setSingleShot(true);
    timer_.setTimerType(Qt::PreciseTimer);
    clock_.start();
    connect(&timer_, &QTimer::timeout, this, [this] { timeout(); });
}
bool CommandManager::setRetryPolicy(int timeoutMs, int retries) {
    if (pending_ || timeoutMs<=0 || retries<0) return false;
    timeoutMs_=timeoutMs; retries_=retries; return true;
}
bool CommandManager::start(const QByteArray &bytes, QString *error) {
    if (error) error->clear();
    if (pending_) { if(error) *error="command already pending"; return false; }
    auto f=protocol::decodeFrame(bytes,error);
    if (!f) return false;
    // Parameter queries return a data message rather than a command ACK.
    // Their feedback structure/correlation is not implemented yet.
    if (f->header.messageId==0xf001) { if(error) *error="query feedback is not implemented"; return false; }
    if(!protocol::isSupportedCommand(*f,error)) return false;
    const auto sequence = f->header.sequence;
    if (sequenceReusableAt_[sequence] > clock_.elapsed()) {
        if (error) {
            *error = QStringLiteral("command sequence was used recently");
        }
        return false;
    }
    if (!transport_.send(bytes,error)) return false;
    pending_ = Pending{bytes, f->header.messageId, sequence, retries_, false};
    timer_.start(timeoutMs_); return true;
}
void CommandManager::acceptAck(const protocol::CommandAck &ack) {
    if (!pending_ || ack.commandId!=pending_->id || ack.sequence!=pending_->seq) return;
    if (ack.result==0) {
        if (!pending_->received) { pending_->received=true; timer_.start(timeoutMs_); if(onState) onState(State::Received); }
        return;
    }
    finish(ack.result > 0 ? State::Succeeded : State::Failed);
}

void CommandManager::finish(State state) {
    cancelPending();
    if (onState) {
        onState(state);
    }
}

void CommandManager::cancelPending() {
    timer_.stop();
    if (pending_) {
        sequenceReusableAt_[pending_->seq] = clock_.elapsed() + std::max(1000, timeoutMs_);
        pending_.reset();
    }
}
void CommandManager::timeout() {
    if (!pending_) return;
    if (pending_->received || pending_->retriesLeft==0) {
        finish(State::TimedOut);
        return;
    }
    --pending_->retriesLeft;
    QString error;
    if (!transport_.send(pending_->bytes,&error)) {
        finish(State::TransportError);
        return;
    }
    timer_.start(timeoutMs_);
}
}
