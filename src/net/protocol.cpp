#include "protocol.hpp"

#include "wire.hpp"

#include <cmath>

namespace dainet {
namespace {

const uint32_t MAGIC = 0x4E494144;          // "DAIN"
const double MAX_TIME = 1e9;

void write_pose(Writer &w, const Pose &p) {
    for (float v : p.pos) w.f32(v);
    for (float v : p.rot) w.f32(v);
}

// NaN fails every comparison, so "not within" rejects it too.
bool within(double v, double limit) { return std::fabs(v) <= limit; }

Pose read_pose(Reader &r) {
    Pose p;
    for (float &v : p.pos) {
        v = r.f32();
        if (!within(v, MAX_COORDINATE)) r.ok = false;
    }
    float length = 0;
    for (float &v : p.rot) {
        v = r.f32();
        length += v * v;
    }
    if (!(length > 0.5f && length < 1.5f)) r.ok = false;    // a rotation is a unit quaternion
    return p;
}

double read_time(Reader &r) {
    const double t = r.f64();
    if (!(t >= 0 && t <= MAX_TIME)) r.ok = false;
    return t;
}

void write_event(Writer &w, const Event &e) {
    w.u8((uint8_t)e.kind);
    w.u32(e.id);
    w.f64(e.value);
    write_pose(w, e.pose);
}

void read_event(Reader &r, Event *e) {
    const uint8_t kind = r.u8();
    if (kind < (uint8_t)EventKind::USE || kind > (uint8_t)EventKind::CORRECT) r.ok = false;
    e->kind = (EventKind)kind;
    e->id = r.u32();
    e->value = r.f64();
    if (!within(e->value, 1e15)) r.ok = false;
    e->pose = read_pose(r);
}

void write_snapshot(Writer &w, const Message &m) {
    w.f64(m.time);
    w.u8(m.players);
    w.u8((uint8_t)m.entities.size());
    for (const Entity &e : m.entities) {
        w.u8(e.player ? 1 : 0);
        w.u32(e.id);
        write_pose(w, e.pose);
    }
}

void read_snapshot(Reader &r, Message *m) {
    m->time = read_time(r);
    m->players = r.u8();
    const size_t count = r.u8();
    if (count > MAX_PLAYERS + MAX_THINGS) r.ok = false;
    for (size_t i = 0; r.ok && i < count; ++i) {
        Entity e;
        e.player = r.u8() != 0;
        e.id = r.u32();
        e.pose = read_pose(r);
        if (e.player && e.id >= (uint32_t)MAX_PLAYERS) r.ok = false;
        m->entities.push_back(e);
    }
}

void write_body(Writer &w, const Message &m) {
    switch (m.type) {
    case Type::JOIN:
        w.u8(m.version);
        for (size_t i = 0; i < CODE_LENGTH; ++i) w.u8(i < m.code.size() ? (uint8_t)m.code[i] : 0);
        break;
    case Type::WELCOME: w.u8(m.slot); break;
    case Type::REFUSE: w.u8((uint8_t)m.refusal); break;
    case Type::MOVE:
        w.u32(m.seq);
        w.u32(m.correction);
        w.f64(m.time);
        write_pose(w, m.pose);
        break;
    case Type::SNAPSHOT: write_snapshot(w, m); break;
    case Type::EVENT:
        w.u32(m.seq);
        write_event(w, m.event);
        break;
    case Type::ACK: w.u32(m.seq); break;
    case Type::LEAVE: break;
    }
}

void read_body(Reader &r, Message *m) {
    switch (m->type) {
    case Type::JOIN:
        m->version = r.u8();
        for (size_t i = 0; i < CODE_LENGTH; ++i) m->code.push_back((char)r.u8());
        break;
    case Type::WELCOME:
        m->slot = r.u8();
        if (m->slot >= MAX_PLAYERS) r.ok = false;
        break;
    case Type::REFUSE: m->refusal = (Refusal)r.u8(); break;
    case Type::MOVE:
        m->seq = r.u32();
        m->correction = r.u32();
        m->time = read_time(r);
        m->pose = read_pose(r);
        break;
    case Type::SNAPSHOT: read_snapshot(r, m); break;
    case Type::EVENT:
        m->seq = r.u32();
        read_event(r, &m->event);
        break;
    case Type::ACK: m->seq = r.u32(); break;
    case Type::LEAVE: break;
    }
}

}  // namespace

std::vector<uint8_t> encode(const Message &message) {
    Writer w;
    w.u32(MAGIC);
    w.u8((uint8_t)message.type);
    w.u32(message.token);
    write_body(w, message);
    return w.bytes;
}

bool decode(const std::vector<uint8_t> &bytes, Message *out) {
    Reader r{ bytes };
    if (r.u32() != MAGIC) return false;
    const uint8_t type = r.u8();
    if (type < (uint8_t)Type::JOIN || type > (uint8_t)Type::LEAVE) return false;
    Message m;
    m.type = (Type)type;
    m.token = r.u32();
    read_body(r, &m);
    if (!r.done()) return false;
    *out = std::move(m);
    return true;
}

uint32_t name_id(const std::string &name) {
    uint32_t hash = 2166136261u;            // FNV-1a
    for (char c : name) hash = (hash ^ (uint8_t)c) * 16777619u;
    return hash;
}

}  // namespace dainet
