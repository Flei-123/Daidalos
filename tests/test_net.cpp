// src/net: the wire format against hostile bytes, ordered events, smooth
// interpolation, and a host and a guest talking over loopback.
#include "net/protocol.hpp"
#include "net/session.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <thread>

using namespace dainet;

namespace {

int g_checks = 0, g_failures = 0;
const double TICK = 1.0 / 60;

void check(bool ok, const char *what) {
    ++g_checks;
    if (ok) return;
    ++g_failures;
    std::printf("FAIL: %s\n", what);
}

Pose at(float x) {
    Pose p;
    p.pos[0] = x;
    return p;
}

void codes_and_addresses() {
    check(normalise_code(make_code()).size() == CODE_LENGTH, "a made code is a code");
    check(normalise_code(" ab2-cd3 ") == "AB2CD3", "typing is forgiven");
    check(normalise_code("AB2CD0").empty() && normalise_code("AB2").empty(), "what cannot be a code is refused");
    Address a;
    check(parse_address("10.0.0.7:5000", 1, &a) && a.port == 5000 && a.ip == 0x0A000007u, "address with port");
    check(parse_address("10.0.0.7", 9, &a) && a.port == 9, "address without port");
    check(!parse_address("10.0.0.700", 9, &a) && !parse_address("host", 9, &a) && !parse_address("1.2.3.4:x", 9, &a),
          "bad addresses are refused");
}

void hostile_bytes() {
    Message m;
    m.type = Type::SNAPSHOT;
    m.token = 7;
    m.time = 1;
    m.entities.push_back(Entity{ 1, true, at(2) });
    const std::vector<uint8_t> good = encode(m);
    Message out;
    check(decode(good, &out) && out.entities.size() == 1 && out.entities[0].pose.pos[0] == 2, "round trip");
    for (size_t cut = 0; cut < good.size(); ++cut)
        if (decode(std::vector<uint8_t>(good.begin(), good.begin() + (std::ptrdiff_t)cut), &out)) {
            check(false, "a cut datagram is refused");
            break;
        }
    std::vector<uint8_t> longer = good;
    longer.push_back(0);
    check(!decode(longer, &out), "trailing bytes are refused");
    m.entities[0].id = 99;
    check(!decode(encode(m), &out), "a player slot out of range is refused");
    m.entities[0] = Entity{ 1, true, at(std::nanf("")) };
    check(!decode(encode(m), &out), "a NaN position is refused");
    m.entities.assign(200, Entity{ 5, false, at(0) });
    check(!decode(encode(m), &out), "too many entities are refused");
    std::mt19937 random(3);
    for (int round = 0; round < 20000; ++round) {
        std::vector<uint8_t> noise = good;
        noise[random() % noise.size()] = (uint8_t)random();
        noise[random() % noise.size()] = (uint8_t)random();
        if (!decode(noise, &out)) continue;
        for (const Entity &e : out.entities)
            if (!std::isfinite(e.pose.pos[0]) || (e.player && e.id >= (uint32_t)MAX_PLAYERS)) {
                check(false, "damaged bytes never give a bad value");
                return;
            }
    }
}

void ordered_events() {
    Reliable sender, receiver;
    std::mt19937 random(5);
    for (uint32_t i = 0; i < 100; ++i) {
        Event e;
        e.id = i;
        sender.queue(e);
    }
    uint32_t expected = 0;
    bool in_order = true;
    for (double now = 0; now < 200; now += 0.3) {
        for (const auto &sent : sender.due(now))
            if (random() % 3 && receiver.accept(sent.first)) in_order = in_order && sent.second.id == expected++;
        if (random() % 3) sender.acknowledged(receiver.accepted());
    }
    check(in_order && expected == 100, "every event arrives once and in order over a lossy line");
}

void smooth_playback() {
    // 4 m/s, sent at 30 Hz, 100 ms +-20 ms late, 2 % lost.
    std::mt19937 random(9);
    std::uniform_real_distribution<double> jitter(-0.02, 0.02);
    std::vector<std::pair<double, double>> in_flight;      // arrival, sent
    Track track;
    Playback playback(0.12);
    float last = 0;
    double worst_step = 0, worst_error = 0;
    for (int tick = 0; tick < 900; ++tick) {
        const double now = tick * TICK;
        if (tick % 2 == 0 && random() % 50) in_flight.emplace_back(now + 0.1 + jitter(random), now);
        for (size_t i = 0; i < in_flight.size();) {
            if (in_flight[i].first > now) { ++i; continue; }
            playback.arrived(in_flight[i].second, now);
            track.push(in_flight[i].second, at((float)(4 * in_flight[i].second)));
            in_flight.erase(in_flight.begin() + (std::ptrdiff_t)i);
        }
        playback.update(TICK);
        Pose pose;
        if (!track.sample(playback.time(), &pose)) continue;
        if (tick > 120) {
            worst_step = std::max(worst_step, std::fabs((pose.pos[0] - last) - 4 * TICK));
            worst_error = std::max(worst_error, std::fabs(pose.pos[0] - 4 * playback.time()));
        }
        last = pose.pos[0];
    }
    std::printf("playback: step off by %.4f m, error %.4f m\n", worst_step, worst_error);
    check(worst_step < 0.2 * 4 * TICK, "every frame moves about one tick of travel");
    check(worst_error < 0.05, "what is shown is where the sender was");
}

struct Room {
    std::unique_ptr<Session> host, guest;
    void run(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            host->receive(TICK);
            guest->receive(TICK);
            host->send();
            guest->send();
            std::this_thread::sleep_for(std::chrono::microseconds(200));     // loopback delivery
        }
    }
};

void two_sessions() {
    Config config;
    config.port = 48710;
    config.line = Line{ 0.1, 0.02, 0.02, 11 };
    std::string error;
    Room room;
    room.host = Session::host(config, &error);
    check(room.host != nullptr, "a host opens");
    if (!room.host) return;
    config.code = room.host->code();
    config.address = "127.0.0.1:" + std::to_string(room.host->port());
    room.guest = Session::join(config, &error);
    check(room.guest != nullptr, "a guest asks");
    if (!room.guest) return;

    Config other = config;
    other.code = config.code == "AAAAAA" ? "BBBBBB" : "AAAAAA";
    auto stranger = Session::join(other, &error);
    for (int i = 0; i < 60; ++i) {
        stranger->receive(TICK);
        stranger->send();
    }
    room.host->set_value(1, 42);
    room.host->set_spawn(1, at(0));
    room.host->set_local_pose(at(5));
    room.guest->set_local_pose(at(0));
    room.run(120);
    check(room.guest->state() == State::JOINED && room.guest->slot() == 1, "the guest is in");
    check(room.host->players() == 3 && room.guest->players() == 3, "both see two players");
    stranger->receive(TICK);
    check(stranger->state() == State::SEARCHING, "a wrong code gets no answer");
    double value = 0;
    Pose pose;
    check(room.guest->value(1, &value) && value == 42, "a value set before joining arrives");
    check(room.guest->remote_pose(0, &pose) && pose.pos[0] == 5, "the guest sees the host");
    check(room.host->remote_pose(1, &pose) && pose.pos[0] == 0, "the host sees the guest");

    room.guest->request_use(77);
    room.run(60);
    int slot = 0;
    check(room.host->take_use(77, &slot) && slot == 1 && !room.host->take_use(77, &slot), "a use arrives once");

    room.guest->set_local_pose(at(500));
    room.run(60);
    check(room.guest->take_correction(&pose) && pose.pos[0] == 0, "a jump of 500 m is taken back");
    check(room.host->remote_pose(1, &pose) && pose.pos[0] == 0, "and the host never believed it");
    room.guest->set_local_pose(at(0.5f));
    room.run(60);
    check(room.host->remote_pose(1, &pose) && pose.pos[0] == 0.5f, "after obeying, moves count again");

    room.guest.reset();
    for (int i = 0; i < 30; ++i) {
        room.host->receive(TICK);
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    check(room.host->players() == 1, "leaving frees the slot");
}

}  // namespace

int main() {
    codes_and_addresses();
    hostile_bytes();
    ordered_events();
    smooth_playback();
    two_sessions();
    std::printf("%s: %d checks, %d failures\n", g_failures ? "FAILED" : "ok", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
