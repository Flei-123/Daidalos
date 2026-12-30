// The host's side: letting guests in, checking their moves, telling them the
// world.
#include "session.hpp"

#include <algorithm>
#include <cmath>
#include <random>

namespace dainet {
namespace {

const double SNAPSHOT_SECONDS = 1.0 / 30;
const double USE_SECONDS = 1.0;         // a use nobody takes is forgotten
const size_t MAX_USES = 64;
const size_t MAX_VALUES = 128;
// A guest's distance budget fills at max_speed; this much of it can be saved up,
// which covers moves that arrive bunched.
const float BUDGET_SECONDS = 0.25f;      // a jump of more than 3 m is never a walk
const float MOVE_SLACK = 0.25f;         // metres of rounding and step-ups
const double CODE_WINDOW = 10.0;
const int WRONG_CODES_PER_WINDOW = 30;  // makes guessing a code pointless

}  // namespace

void Session::host_receive(const Address &from, const Message &m) {
    if (m.type == Type::JOIN) {
        host_join(from, m);
        return;
    }
    Peer *peer = peer_of(from, m.token);
    if (!peer) return;
    const int slot = (int)(peer - peers_.data());
    peer->heard = clock_;
    if (m.type == Type::MOVE) host_move(slot, m);
    else if (m.type == Type::ACK) peer->reliable.acknowledged(m.seq);
    else if (m.type == Type::LEAVE) reset_peer(*peer);
    else if (m.type == Type::EVENT) {
        if (peer->reliable.accept(m.seq)) host_event(slot, m.event);
        Message ack;
        ack.type = Type::ACK;
        ack.token = peer->token;
        ack.seq = peer->reliable.accepted();
        transmit(from, ack);
    }
}

void Session::host_join(const Address &from, const Message &m) {
    if (clock_ - wrong_codes_since_ > CODE_WINDOW) {
        wrong_codes_since_ = clock_;
        wrong_codes_ = 0;
    }
    if (wrong_codes_ >= WRONG_CODES_PER_WINDOW) return;
    // Silence for a wrong code: a LAN broadcast reaches every host there is.
    if (m.code != config_.code) {
        ++wrong_codes_;
        return;
    }
    Message answer;
    answer.type = Type::REFUSE;
    int slot = 0;
    for (int i = MAX_PLAYERS - 1; i > 0; --i)
        if (!peers_[i].present) slot = i;
    for (int i = 1; i < MAX_PLAYERS; ++i)
        if (peers_[i].present && peers_[i].address == from) slot = i;    // it asked again
    if (m.version != PROTOCOL_VERSION || !slot) {
        answer.refusal = m.version != PROTOCOL_VERSION ? Refusal::VERSION : Refusal::FULL;
        transmit(from, answer);
        return;
    }
    Peer &peer = peers_[slot];
    if (!peer.present) {
        const Pose spawn = peer.accepted;
        const bool placed = peer.placed;
        reset_peer(peer);
        peer.present = true;
        peer.address = from;
        std::random_device random;
        peer.token = random();
        peer.accepted = spawn;
        peer.placed = placed;
        peer.budget = config_.max_speed * BUDGET_SECONDS;
        for (const auto &value : values_) {
            Event event;
            event.kind = EventKind::VALUE;
            event.id = value.first;
            event.value = value.second;
            queue(peer, event);
        }
    }
    peer.heard = clock_;
    answer.type = Type::WELCOME;
    answer.token = peer.token;
    answer.slot = (uint8_t)slot;
    transmit(from, answer);
}

void Session::host_move(int slot, const Message &m) {
    Peer &peer = peers_[slot];
    // Old, or sent before the guest heard of the last correction.
    if (m.seq <= peer.move_seq || m.correction != peer.correction) return;
    peer.move_seq = m.seq;
    if (peer.placed) {
        float square = 0;
        for (int i = 0; i < 3; ++i) square += (m.pose.pos[i] - peer.accepted.pos[i]) * (m.pose.pos[i] - peer.accepted.pos[i]);
        const float distance = std::sqrt(square);
        const bool refused = distance > peer.budget + MOVE_SLACK ||
                             (move_allowed && !move_allowed(slot, peer.accepted.pos, m.pose.pos));
        if (refused) {
            Event correction;
            correction.kind = EventKind::CORRECT;
            correction.id = ++peer.correction;
            correction.pose = peer.accepted;
            queue(peer, correction);
            return;
        }
        peer.budget = std::max(0.0f, peer.budget - distance);
    }
    peer.placed = true;
    peer.accepted = m.pose;
    peer.playback.arrived(m.time, clock_);
    peer.track.push(m.time, m.pose);
}

void Session::host_event(int slot, const Event &event) {
    if (event.kind != EventKind::USE || uses_.size() >= MAX_USES) return;
    uses_.push_back(PendingUse{ event.id, slot, clock_ + USE_SECONDS });
}

void Session::host_tick(double dt) {
    const float full = config_.max_speed * BUDGET_SECONDS;
    for (Peer &peer : peers_) peer.budget = std::min(full, peer.budget + config_.max_speed * (float)dt);
    uses_.erase(std::remove_if(uses_.begin(), uses_.end(), [this](const PendingUse &u) { return u.expires < clock_; }),
                uses_.end());
}

void Session::host_send() {
    for (Peer &peer : peers_)
        if (peer.present) send_events(peer);
    if (clock_ - last_state_ < SNAPSHOT_SECONDS - 0.001) return;
    last_state_ = clock_;
    Message m;
    m.type = Type::SNAPSHOT;
    m.time = clock_;
    m.players = players();
    if (has_local_) m.entities.push_back(Entity{ 0, true, local_ });
    for (int slot = 1; slot < MAX_PLAYERS; ++slot) {
        Pose pose;
        if (remote_pose(slot, &pose)) m.entities.push_back(Entity{ (uint32_t)slot, true, pose });
    }
    for (const auto &thing : things_) m.entities.push_back(Entity{ thing.first, false, thing.second });
    things_.clear();        // published again every tick; what a scene change took away drops out
    for(const Peer &peer : peers_) {
        if (!peer.present) continue;
        m.token = peer.token;
        transmit(peer.address, m);
    }
}

void Session::set_spawn(int slot, const Pose &pose) {
    if (slot <= 0 || slot >= MAX_PLAYERS || peers_[slot].placed) return;
    peers_[slot].accepted = pose;
    peers_[slot].placed = true;
}

void Session::publish_thing(uint32_t id, const Pose &pose) {
    if (hosting() && (things_.count(id) || things_.size() < MAX_THINGS)) things_[id] = pose;
}

bool Session::take_use(uint32_t id, int *slot) {
    for (size_t i = 0; i < uses_.size(); ++i) {
        if (uses_[i].id != id) continue;
        if (slot) *slot = uses_[i].slot;
        uses_.erase(uses_.begin() + (std::ptrdiff_t)i);
        return true;
    }
    return false;
}

void Session::set_value(uint32_t id, double value) {
    if (!hosting()) return;
    const auto at = values_.find(id);
    if (at != values_.end() && at->second == value) return;
    if (at == values_.end() && values_.size() >= MAX_VALUES) return;
    values_[id] = value;
    Event event;
    event.kind = EventKind::VALUE;
    event.id = id;
    event.value = value;
    for (Peer &peer : peers_)
        if (peer.present) queue(peer, event);
}

}  // namespace dainet
