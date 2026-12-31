// A guest's side: finding the host, sending its own moves, showing the rest.
#include "session.hpp"

namespace dainet {
namespace {

const double JOIN_SECONDS = 0.25;
const double MOVE_SECONDS = 1.0 / 30;
const size_t MAX_VALUES = 128;

}  // namespace

void Session::guest_tick() {
    if (clock_ - last_join_ < JOIN_SECONDS) return;
    last_join_ = clock_;
    Message m;
    m.type = Type::JOIN;
    m.code = config_.code;
    for (const Address &target : join_targets(config_.address, config_.port)) transmit(target, m);
}

void Session::guest_receive(const Address &from, const Message &m) {
    if (state_ == State::SEARCHING) {
        if (m.type == Type::WELCOME && m.slot > 0) guest_welcome(from, m);
        if (m.type == Type::REFUSE) {
            state_ = State::FAILED;
            failure_ = m.refusal == Refusal::FULL ? "the room is full" : "the host runs another version";
        }
        return;
    }
    Peer *host = peer_of(from, m.token);
    if (!host) return;
    host->heard = clock_;
    if (m.type == Type::SNAPSHOT) guest_snapshot(m);
    else if (m.type == Type::ACK) host->reliable.acknowledged(m.seq);
    else if (m.type == Type::LEAVE) {
        reset_peer(*host);
        present_ = 0;
        state_ = State::FAILED;
        failure_ = "the host left";
    } else if (m.type == Type::EVENT) {
        if (host->reliable.accept(m.seq)) guest_event(m.event);
        Message ack;
        ack.type = Type::ACK;
        ack.token = host->token;
        ack.seq = host->reliable.accepted();
        transmit(from, ack);
    }
}

void Session::guest_welcome(const Address &from, const Message &m) {
    Peer &host = peers_[0];
    reset_peer(host);
    host.present = true;
    host.address = from;
    host.token = m.token;
    host.heard = clock_;
    slot_ = m.slot;
    present_ = (uint8_t)(1 | 1 << slot_);
    state_ = State::JOINED;
}

void Session::guest_snapshot(const Message &m) {
    peers_[0].playback.arrived(m.time, clock_);
    present_ = m.players;
    for (const Entity &e : m.entities) {
        if (e.player) {
            if ((int)e.id != slot_) others_[e.id].push(m.time, e.pose);
        } else if (thing_tracks_.count(e.id) || thing_tracks_.size() < MAX_THINGS) {
            thing_tracks_[e.id].push(m.time, e.pose);
        }
    }
    for (int slot = 0; slot < MAX_PLAYERS; ++slot)
        if (!(present_ >> slot & 1)) others_[slot].clear();
}

void Session::guest_event(const Event &event) {
    if (event.kind == EventKind::VALUE) {
        if (values_.count(event.id) || values_.size() < MAX_VALUES) values_[event.id] = event.value;
    } else if (event.kind == EventKind::CORRECT) {
        correction_ = event.pose;
        pending_ = event.id;
    }
}

void Session::guest_send() {
    Peer &host = peers_[0];
    send_events(host);
    // A player that has not obeyed yet still sends the old correction number.
    if (!has_local_ || clock_ - last_state_ < MOVE_SECONDS - 0.001) return;
    last_state_ = clock_;
    Message m;
    m.type = Type::MOVE;
    m.token = host.token;
    m.seq = ++seq_;
    m.correction = obeyed_;
    m.time = clock_;
    m.pose = local_;
    transmit(host.address, m);
}

bool Session::take_correction(Pose *out) {
    if (pending_ == obeyed_) return false;
    obeyed_ = pending_;
    *out = correction_;
    local_ = correction_;
    return true;
}

bool Session::thing_pose(uint32_t id, Pose *out) {
    const auto at = thing_tracks_.find(id);
    return state_ == State::JOINED && at != thing_tracks_.end() && at->second.sample(peers_[0].playback.time(), out);
}

void Session::request_use(uint32_t id) {
    if (state_ != State::JOINED) return;
    Event event;
    event.kind = EventKind::USE;
    event.id = id;
    queue(peers_[0], event);
}

}  // namespace dainet
