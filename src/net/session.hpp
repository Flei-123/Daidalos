// A co-op room: one host, who has the say, and its guests. Every process calls
// receive() at the start of a tick and send() at its end; all times are sums of
// tick lengths, so a run is reproducible.
//
// The host owns the world. A guest moves its own player at once (prediction) and
// the host checks every move; a refused one is answered with a correction.
#ifndef DAI_NET_SESSION_HPP
#define DAI_NET_SESSION_HPP

#include "interpolation.hpp"
#include "lobby.hpp"
#include "reliable.hpp"

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace dainet {

struct Config {
    uint16_t port = LOBBY_PORT;
    std::string code;           // host: "" makes one up; guest: the host's
    std::string address;        // guest: "" asks the LAN
    Line line;                  // tests only
    double delay = 0.12;        // how far in the past others are shown
    float max_speed = 12;       // m/s a guest may move, a fall included
};

enum class State { SEARCHING, HOSTING, JOINED, FAILED };

class Session {
public:
    static std::unique_ptr<Session> host(const Config &config, std::string *error);
    static std::unique_ptr<Session> join(const Config &config, std::string *error);
    ~Session();

    void receive(double dt);
    void send();

    State state() const { return state_; }
    const std::string &code() const { return config_.code; }
    const std::string &failure() const { return failure_; }
    int slot() const { return slot_; }          // 0 is the host
    uint8_t players() const;                    // bit per slot
    double clock() const { return clock_; }
    uint16_t port() const { return transport_->port(); }

    // ---- players ------------------------------------------------------------
    void set_local_pose(const Pose &pose);
    // Another player as it looks now; false until something is known of it.
    bool remote_pose(int slot, Pose *out) const;
    // The moment of its sender that remote_pose() shows.
    double remote_time(int slot) const;
    // host: where a guest starts; its first moves are checked against it.
    void set_spawn(int slot, const Pose &pose);
    // guest: the host refused a move, stand here.
    bool take_correction(Pose *out);
    // host: false refuses a move, a wall in the way for example.
    std::function<bool(int slot, const float from[3], const float to[3])> move_allowed;

    // ---- things, uses, values ----------------------------------------------
    void publish_thing(uint32_t id, const Pose &pose);      // host
    bool thing_pose(uint32_t id, Pose *out);                // guest
    void request_use(uint32_t id);                          // guest
    bool take_use(uint32_t id, int *slot);                  // host
    void set_value(uint32_t id, double value);              // host
    bool value(uint32_t id, double *out) const;

private:
    struct Peer {
        bool present = false;
        Address address;
        uint32_t token = 0;
        double heard = 0;
        Reliable reliable;
        Track track;
        Playback playback;
        // host's check of this guest's moves
        bool placed = false;
        Pose accepted;
        float budget = 0;
        uint32_t move_seq = 0, correction = 0;
    };
    struct PendingUse { uint32_t id; int slot; double expires; };

    Session(const Config &config, std::unique_ptr<Transport> transport);
    bool hosting() const { return state_ == State::HOSTING; }
    void transmit(const Address &to, const Message &message) { transport_->send(to, encode(message)); }
    Peer *peer_of(const Address &from, uint32_t token);
    void reset_peer(Peer &peer);
    void queue(Peer &peer, const Event &event);
    void send_events(Peer &peer);

    void host_receive(const Address &from, const Message &m);
    void host_join(const Address &from, const Message &m);
    void host_move(int slot, const Message &m);
    void host_event(int slot, const Event &event);
    void host_tick(double dt);
    void host_send();

    void guest_receive(const Address &from, const Message &m);
    void guest_welcome(const Address &from, const Message &m);
    void guest_snapshot(const Message &m);
    void guest_event(const Event &event);
    void guest_tick();
    void guest_send();

    Config config_;
    std::unique_ptr<Transport> transport_;
    State state_ = State::SEARCHING;
    std::string failure_;
    int slot_ = 0;
    double clock_ = 0, last_state_ = -1, last_join_ = -1;
    bool has_local_ = false;
    Pose local_;
    std::array<Peer, MAX_PLAYERS> peers_;       // host: by slot; guest: [0] is the host
    // host
    std::map<uint32_t, Pose> things_;
    std::vector<PendingUse> uses_;
    std::map<uint32_t, double> values_;
    double wrong_codes_since_ = 0;
    int wrong_codes_ = 0;
    // guest
    std::array<Track, MAX_PLAYERS> others_;
    std::map<uint32_t, Track> thing_tracks_;
    uint8_t present_ = 0;
    uint32_t seq_ = 0, obeyed_ = 0, pending_ = 0;
    Pose correction_;
};

}  // namespace dainet

#endif
