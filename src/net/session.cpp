// What host and guest share: the clock, the line and who is there.
#include "session.hpp"

#include <algorithm>

namespace dainet {
namespace {

const double PEER_TIMEOUT = 10.0;       // a long load must not end the room
const double JOIN_TIMEOUT = 10.0;
const int LEAVE_COPIES = 3;             // nobody acknowledges a goodbye

}  // namespace

Session::Session(const Config &config, std::unique_ptr<Transport> transport)
    : config_(config), transport_(std::move(transport)) {}

std::unique_ptr<Session> Session::host(const Config &config, std::string *error) {
    Config used = config;
    used.code = config.code.empty() ? make_code() : normalise_code(config.code);
    if (used.code.empty()) {
        if (error) *error = "not a lobby code: " + config.code;
        return nullptr;
    }
    auto transport = with_line(open_udp(used.port, LOBBY_PORTS, error), used.line);
    if (!transport) return nullptr;
    std::unique_ptr<Session> session(new Session(used, std::move(transport)));
    session->state_ = State::HOSTING;
    return session;
}

std::unique_ptr<Session> Session::join(const Config &config, std::string *error) {
    Config used = config;
    used.code = normalise_code(config.code);
    if (used.code.empty() || join_targets(used.address, used.port).empty()) {
        if (error) *error = used.code.empty() ? "not a lobby code: " + config.code : "not an address: " + used.address;
        return nullptr;
    }
    auto transport = with_line(open_udp(0, 0, error), used.line);
    if (!transport) return nullptr;
    return std::unique_ptr<Session>(new Session(used, std::move(transport)));
}

Session::~Session() {
    Message bye;
    bye.type = Type::LEAVE;
    for (const Peer &peer : peers_) {
        if (!peer.present) continue;
        bye.token = peer.token;
        for (int i = 0; i < LEAVE_COPIES; ++i) transmit(peer.address, bye);
    }
}

uint8_t Session::players() const {
    if (state_ == State::JOINED) return present_;
    if (!hosting()) return 0;
    uint8_t bits = 1;
    for (int i = 1; i < MAX_PLAYERS; ++i)
        if (peers_[i].present) bits |= (uint8_t)(1 << i);
    return bits;
}

Session::Peer *Session::peer_of(const Address &from, uint32_t token) {
    for (Peer &peer : peers_)
        if (peer.present && peer.address == from && peer.token == token) return &peer;
    return nullptr;
}

void Session::reset_peer(Peer &peer) {
    peer = Peer();
    peer.playback = Playback(config_.delay);
}

void Session::queue(Peer &peer, const Event &event) {
    if (!peer.reliable.queue(event)) reset_peer(peer);
}

void Session::send_events(Peer &peer) {
    Message m;
    m.type = Type::EVENT;
    m.token = peer.token;
    for (const auto &due : peer.reliable.due(clock_)) {
        m.seq = due.first;
        m.event = due.second;
        transmit(peer.address, m);
    }
}

void Session::receive(double dt) {
    clock_ += dt;
    Datagram datagram;
    Message m;
    while (transport_->receive(clock_, &datagram)) {
        if (!decode(datagram.bytes, &m)) continue;
        if (hosting()) host_receive(datagram.from, m);
        else guest_receive(datagram.from, m);
    }
    for (Peer &peer : peers_) {
        if (peer.present && clock_ - peer.heard > PEER_TIMEOUT) {
            reset_peer(peer);
            if (!hosting()) { state_ = State::FAILED; failure_ = "the host is gone"; }
        }
        peer.playback.update(dt);
    }
    if (hosting()) host_tick(dt);
    if (state_ == State::SEARCHING && clock_ > JOIN_TIMEOUT) {
        state_ = State::FAILED;
        failure_ = "no host answered to this code";
    }
}

void Session::send() {
    if (hosting()) host_send();
    else if (state_ == State::SEARCHING) guest_tick();
    else if (state_ == State::JOINED) guest_send();
}

void Session::set_local_pose(const Pose &pose) {
    local_ = pose;
    has_local_ = true;
}

bool Session::remote_pose(int slot, Pose *out) const {
    if (slot < 0 || slot >= MAX_PLAYERS || slot == slot_) return false;
    if (hosting()) return peers_[slot].present && peers_[slot].track.sample(peers_[slot].playback.time(), out);
    return (present_ >> slot & 1) && others_[slot].sample(peers_[0].playback.time(), out);
}

double Session::remote_time(int slot) const {
    if (slot < 0 || slot >= MAX_PLAYERS) return 0;
    return peers_[hosting() ? slot : 0].playback.time();
}

bool Session::value(uint32_t id, double *out) const {
    const auto at = values_.find(id);
    if (at == values_.end()) return false;
    *out = at->second;
    return true;
}

}  // namespace dainet
