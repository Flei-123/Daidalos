// Particle simulation. Pure C++, no Vulkan, no engine dependency: it produces
// dai_particle structs and nothing else, so it works with any renderer backend
// and can be unit tested without a GPU.

#include "dai_particles.h"

#include "particles/air_current.hpp"
#include "particles/fair_share.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

// Same PCG the simulation uses. Per emitter, so effects replay identically
// without ever touching the deterministic tick.
struct Rng {
    uint64_t state = 0x853c49e6748fea9bULL, inc = 0xda3e39cb94b95bdbULL;
    explicit Rng(uint32_t seed = 0) { state = 0x853c49e6748fea9bULL ^ ((uint64_t)seed * 6364136223846793005ULL + 1); next(); }
    uint32_t next() {
        uint64_t old = state;
        state = old * 6364136223846793005ULL + (inc | 1);
        uint32_t xorshifted = (uint32_t)(((old >> 18u) ^ old) >> 27u);
        uint32_t rot = (uint32_t)(old >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((~rot + 1u) & 31));
    }
    float unit() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }      // [0,1)
    float sym()  { return unit() * 2.0f - 1.0f; }                             // [-1,1)
};

struct Particle {
    uint32_t frame0;
    float px, py, pz;
    float vx, vy, vz;
    float age, life;
    float rot, spin;
    uint32_t emitter;
    float seed;
    float grown;        // times the emitter's size; only flames differ
    bool resting;       // lies where it came down
};

struct Emitter {
    dai_emitter_desc d{};
    Rng rng;
    float accum = 0.0f;
    float share = 1.0f;             // of its rate, when the pool is too small for all
    bool  active = true;
    bool  alive = true;
    uint32_t living = 0;        // particles that still read its description
    float last_x = 0, last_y = 0, last_z = 0;
    float vel_x = 0, vel_y = 0, vel_z = 0;
    Emitter() : rng(0) {}
};

dai_vec3 turned(const dai_quat &q, const dai_vec3 &v) {
    if (q.x == 0 && q.y == 0 && q.z == 0) return v;
    const dai_vec3 t{ 2 * (q.y * v.z - q.z * v.y), 2 * (q.z * v.x - q.x * v.z), 2 * (q.x * v.y - q.y * v.x) };
    return { v.x + q.w * t.x + q.y * t.z - q.z * t.y, v.y + q.w * t.y + q.z * t.x - q.x * t.z,
             v.z + q.w * t.z + q.x * t.y - q.y * t.x };
}

// Equal flames spread evenly over a box stack into a block. A fire is a mound: tall
// tongues over its middle, small ones at its flanks, and no two the same height.
const float FLANK_LOSS = 0.55f;                   // share of its size a tongue at the edge loses
const float SMALLEST = 0.55f, TALLEST = 1.45f;    // by chance; squared chance, so few are tall

float tongue_size(float across, float deep, float chance) {
    const float out = std::fmin(across * across + deep * deep, 1.0f);
    return (1.0f - FLANK_LOSS * out) * (SMALLEST + (TALLEST - SMALLEST) * chance * chance);
}

dai_vec3 lerp3(dai_vec3 a, dai_vec3 b, float t) {
    return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
}

} // namespace

struct dai_particles {
    std::vector<Particle> live;
    std::vector<Emitter>  emitters;
    uint32_t cap = 4096;
    std::vector<uint32_t> order;      // scratch for depth sorting
    dai_particle_ray ray = nullptr;
    void *ray_user = nullptr;
    float seconds = 0;                // the eddies move with it
};

extern "C" {

dai_emitter_desc dai_emitter_desc_default(void) {
    dai_emitter_desc d{};
    d.direction = { 0, 1, 0 };
    d.spread_deg = 25.0f;
    d.rate = 60.0f;
    d.lifetime = 1.2f;
    d.lifetime_jitter = 0.3f;
    d.speed = 3.0f;
    d.speed_jitter = 0.35f;
    d.gravity = 1.0f;
    d.drag = 0.4f;
    d.size_start = 0.25f;
    d.size_end = 0.05f;
    d.color_start = { 1.0f, 0.75f, 0.35f };
    d.color_end = { 0.6f, 0.15f, 0.05f };
    d.alpha_start = 1.0f;
    d.alpha_end = 0.0f;
    d.spin = 1.0f;
    d.blend = DAI_BLEND_ALPHA;
    d.seed = 1;
    return d;
}

dai_particles *dai_particles_create(uint32_t max_particles) {
    dai_particles *p = new dai_particles();
    p->cap = max_particles ? max_particles : 4096;
    p->live.reserve(p->cap);
    return p;
}

void dai_particles_destroy(dai_particles *p) { delete p; }

static void fill_defaults(dai_emitter_desc *d) {
    if (d->lifetime <= 0.0f) d->lifetime = 1.0f;
    if (d->direction.x == 0 && d->direction.y == 0 && d->direction.z == 0) d->direction = { 0, 1, 0 };
}

dai_emitter dai_particles_add(dai_particles *p, const dai_emitter_desc *desc) {
    if (!p || !desc) return DAI_INVALID_EMITTER;
    Emitter e;
    e.d = *desc;
    fill_defaults(&e.d);
    e.rng = Rng(desc->seed);
    e.last_x = e.d.position.x; e.last_y = e.d.position.y; e.last_z = e.d.position.z;
    for (uint32_t i = 0; i < p->emitters.size(); ++i)
        if (!p->emitters[i].alive && !p->emitters[i].living) { p->emitters[i] = e; return i; }
    p->emitters.push_back(e);
    return (dai_emitter)(p->emitters.size() - 1);
}

void dai_particles_remove(dai_particles *p, dai_emitter e) {
    if (!p || e >= p->emitters.size()) return;
    p->emitters[e].alive = false;
    p->emitters[e].active = false;
}

void dai_particles_move(dai_particles *p, dai_emitter e, dai_vec3 pos) {
    if (!p || e >= p->emitters.size()) return;
    p->emitters[e].d.position = pos;
}

void dai_particles_enable(dai_particles *p, dai_emitter e, int on) {
    if (!p || e >= p->emitters.size()) return;
    p->emitters[e].active = on != 0;
}

void dai_particles_describe(dai_particles *p, dai_emitter e, const dai_emitter_desc *desc) {
    if (!p || !desc || e >= p->emitters.size()) return;
    p->emitters[e].d = *desc;
    fill_defaults(&p->emitters[e].d);
}

void dai_particles_obstacles(dai_particles *p, dai_particle_ray ray, void *user) {
    if (!p) return;
    p->ray = ray;
    p->ray_user = user;
}

// A particle that began `since` seconds before the end of a step of `dt`: it is put
// where the whole step brings it to its place, or every step would let go of a clump.
static void spawn_one(dai_particles *p, Emitter &e, uint32_t emitter_index, float since, float dt) {
    if (p->live.size() >= p->cap) return;

    // direction inside a cone: pick a random tilt, then a random roll around
    // the emitter axis. Uniform enough for effects, and cheap.
    dai_vec3 dir = turned(e.d.turn, e.d.direction);
    float len = std::sqrt(dir.x*dir.x + dir.y*dir.y + dir.z*dir.z);
    if (len > 1e-6f) { dir.x/=len; dir.y/=len; dir.z/=len; }
    dai_vec3 up = (std::fabs(dir.y) > 0.99f) ? dai_vec3{ 1, 0, 0 } : dai_vec3{ 0, 1, 0 };
    dai_vec3 right{ up.y*dir.z - up.z*dir.y, up.z*dir.x - up.x*dir.z, up.x*dir.y - up.y*dir.x };
    float rl = std::sqrt(right.x*right.x + right.y*right.y + right.z*right.z);
    if (rl > 1e-6f) { right.x/=rl; right.y/=rl; right.z/=rl; }
    dai_vec3 up2{ dir.y*right.z - dir.z*right.y, dir.z*right.x - dir.x*right.z, dir.x*right.y - dir.y*right.x };

    float spread = e.d.spread_deg * 3.14159265f / 180.0f;
    float tilt = spread * std::sqrt(e.rng.unit());
    float roll = e.rng.unit() * 6.2831853f;
    float st = std::sin(tilt), ct = std::cos(tilt);
    dai_vec3 d{
        dir.x * ct + (right.x * std::cos(roll) + up2.x * std::sin(roll)) * st,
        dir.y * ct + (right.y * std::cos(roll) + up2.y * std::sin(roll)) * st,
        dir.z * ct + (right.z * std::cos(roll) + up2.z * std::sin(roll)) * st,
    };

    float speed = e.d.speed * (1.0f + e.d.speed_jitter * e.rng.sym());
    Particle q{};
    q.vx = d.x * speed; q.vy = d.y * speed; q.vz = d.z * speed;
    if (e.d.inherit_velocity) { q.vx += e.vel_x; q.vy += e.vel_y; q.vz += e.vel_z; }
    q.life = e.d.lifetime * (1.0f + e.d.lifetime_jitter * e.rng.sym());
    if (q.life <= 0.01f) q.life = 0.01f;
    q.rot = e.rng.unit() * 6.2831853f;
    q.spin = e.d.spin * e.rng.sym();
    q.emitter = emitter_index;
    q.frame0 = e.d.atlas_frames > 1 ? (e.rng.next() % e.d.atlas_frames) : 0;
    q.seed = e.rng.unit();
    const dai_vec3 &box = e.d.box;
    const float across = e.rng.sym(), above = e.rng.sym(), deep = e.rng.sym();
    const dai_vec3 in_box = turned(e.d.turn, { box.x * 0.5f * across, box.y * 0.5f * above, box.z * 0.5f * deep });
    q.grown = e.d.blend == DAI_BLEND_FLAME ? tongue_size(across, deep, e.rng.unit()) : 1.0f;
    const float early = dt - since;
    q.age = -early;
    q.px = e.d.position.x + in_box.x - e.vel_x * since - q.vx * early;
    q.py = e.d.position.y + in_box.y - e.vel_y * since - q.vy * early;
    q.pz = e.d.position.z + in_box.z - e.vel_z * since - q.vz * early;
    p->live.push_back(q);
    ++e.living;
}

void dai_particles_burst(dai_particles *p, dai_emitter e, uint32_t count) {
    if (!p || e >= p->emitters.size() || !p->emitters[e].alive) return;
    for (uint32_t i = 0; i < count; ++i) spawn_one(p, p->emitters[e], e, 0, 0);
}

void dai_particles_burst_at(dai_particles *p, const dai_emitter_desc *desc, dai_vec3 position, uint32_t count) {
    if (!p || !desc) return;
    dai_emitter_desc d = *desc;
    d.position = position;
    d.rate = 0.0f;
    dai_emitter e = dai_particles_add(p, &d);
    if (e == DAI_INVALID_EMITTER) return;
    dai_particles_burst(p, e, count);
    // its place is free again once the last of its particles is gone
    dai_particles_remove(p, e);
}

static void emit(dai_particles *p, uint32_t index, float dt) {
    Emitter &e = p->emitters[index];
    if (!e.alive) return;
    e.vel_x = (e.d.position.x - e.last_x) / dt;
    e.vel_y = (e.d.position.y - e.last_y) / dt;
    e.vel_z = (e.d.position.z - e.last_z) / dt;
    e.last_x = e.d.position.x; e.last_y = e.d.position.y; e.last_z = e.d.position.z;
    if (!e.active || e.d.rate <= 0.0f) return;
    const float rate = e.d.rate * e.share;
    e.accum += rate * dt;
    while (e.accum >= 1.0f) {
        e.accum -= 1.0f;
        spawn_one(p, e, index, std::min(e.accum / rate, dt), dt);
    }
}

static void share_pool(dai_particles *p) {
    std::vector<float> demands;
    demands.reserve(p->emitters.size());
    for (const Emitter &e : p->emitters)
        demands.push_back(e.alive && e.active && e.d.rate > 0 ? e.d.rate * e.d.lifetime : 0.0f);
    const std::vector<float> shares = daiparticles::fair_shares(demands, (float)p->cap);
    for (size_t i = 0; i < shares.size(); ++i) p->emitters[i].share = shares[i];
}

static void push(const dai_emitter_desc &d, float seconds, float dt, Particle *q) {
    const float G = -9.81f;
    float damp = 1.0f - d.drag * dt;
    if (damp < 0.0f) damp = 0.0f;
    dai_vec3 air = d.wind;
    if (d.turbulence > 0.0f) {
        const dai_vec3 eddy = daiparticles::air_current({ q->px, q->py, q->pz }, seconds, d.eddy_size > 0 ? d.eddy_size : 1.0f);
        air = { air.x + eddy.x * d.turbulence, air.y + eddy.y * d.turbulence, air.z + eddy.z * d.turbulence };
    }
    q->vy += G * d.gravity * dt;
    q->vx = air.x + (q->vx - air.x) * damp;
    q->vy = air.y + (q->vy - air.y) * damp;
    q->vz = air.z + (q->vz - air.z) * damp;
}

// true: it hit something on the way of this step and is where that left it.
static bool strike(const dai_particles *p, const dai_emitter_desc &d, float dt, Particle *q) {
    const float SLIDES = 0.6f, RESTS_BELOW = 0.35f, CLEAR = 0.01f;     // share, m/s, metres
    const float speed = std::sqrt(q->vx * q->vx + q->vy * q->vy + q->vz * q->vz);
    if (!d.collides || !p->ray || speed < 1e-4f) return false;
    dai_vec3 point{}, n{};
    if (!p->ray(p->ray_user, { q->px, q->py, q->pz }, { q->vx / speed, q->vy / speed, q->vz / speed }, speed * dt,
                &point, &n)) return false;
    const float into = q->vx * n.x + q->vy * n.y + q->vz * n.z;
    if (into >= 0.0f) return false;         // on its way out of a body it began in
    q->px = point.x + n.x * CLEAR; q->py = point.y + n.y * CLEAR; q->pz = point.z + n.z * CLEAR;
    q->vx = (q->vx - n.x * into) * SLIDES - n.x * into * d.bounce;
    q->vy = (q->vy - n.y * into) * SLIDES - n.y * into * d.bounce;
    q->vz = (q->vz - n.z * into) * SLIDES - n.z * into * d.bounce;
    const float left = std::sqrt(q->vx * q->vx + q->vy * q->vy + q->vz * q->vz);
    if (left < RESTS_BELOW && n.y > 0.5f) {
        q->resting = true;
        q->vx = q->vy = q->vz = q->spin = 0;
    }
    return true;
}

void dai_particles_update(dai_particles *p, float dt) {
    if (!p || dt <= 0.0f) return;
    if (dt > 0.25f) dt = 0.25f;                  // a stalled frame must not teleport everything
    p->seconds += dt;
    share_pool(p);
    for (uint32_t i = 0; i < p->emitters.size(); ++i) emit(p, i, dt);

    for (size_t i = 0; i < p->live.size(); ) {
        Particle &q = p->live[i];
        Emitter &e = p->emitters[q.emitter];
        q.age += dt;
        if (q.age >= q.life) {
            --e.living;
            p->live[i] = p->live.back();        // swap remove: order does not matter,
            p->live.pop_back();                 // the fill step sorts anyway
            continue;
        }
        ++i;
        if (q.resting) continue;
        push(e.d, p->seconds, dt, &q);
        q.rot += q.spin * dt;
        if (strike(p, e.d, dt, &q)) continue;
        q.px += q.vx * dt; q.py += q.vy * dt; q.pz += q.vz * dt;
    }
}

uint32_t dai_particles_count(const dai_particles *p) { return p ? (uint32_t)p->live.size() : 0; }
uint32_t dai_particles_capacity(const dai_particles *p) { return p ? p->cap : 0; }
void dai_particles_clear(dai_particles *p) {
    if (!p) return;
    p->live.clear();
    for (Emitter &e : p->emitters) e.living = 0;
}

static dai_particle shown(const Particle &q, const dai_emitter_desc &d, float late) {
    const float age = q.age + late, t = age / q.life;
    dai_particle o{};
    o.position = { q.px + q.vx * late, q.py + q.vy * late, q.pz + q.vz * late };
    o.size = (d.size_start + (d.size_end - d.size_start) * t) * q.grown;
    o.color = lerp3(d.color_start, d.color_end, t);
    o.alpha = d.alpha_start + (d.alpha_end - d.alpha_start) * t;
    if (d.fade_in > 0.0f && t < d.fade_in) o.alpha *= t / d.fade_in;
    o.rotation = q.rot + q.spin * late;
    o.blend = (uint32_t)d.blend;
    if (d.atlas_frames > 1)     // walk the flipbook, or one cell, chosen at birth
        o.frame = d.atlas_animate ? (uint32_t)((float)d.atlas_frames * t) % d.atlas_frames : q.frame0;
    const float drawn = d.stretch * q.grown;
    o.axis = { q.vx * drawn, q.vy * drawn, q.vz * drawn };
    o.softness = d.softness;
    o.age = t;
    o.seconds = age;
    o.seed = q.seed;
    o.velocity = { q.vx, q.vy, q.vz };
    return o;
}

uint32_t dai_particles_fill(dai_particles *p, dai_particle *out, uint32_t max, dai_vec3 cam) {
    return dai_particles_fill_at(p, out, max, cam, 0.0f);
}

uint32_t dai_particles_fill_at(dai_particles *p, dai_particle *out, uint32_t max, dai_vec3 cam, float late) {
    if (!p || !out || !max) return 0;

    // sort back to front: alpha blended sprites are order dependent, and the
    // artefact when you skip this ("the smoke in front vanished") is the kind
    // of bug that gets blamed on the renderer for a week
    p->order.resize(p->live.size());
    for (uint32_t i = 0; i < p->order.size(); ++i) p->order[i] = i;
    const auto distance = [&](uint32_t i) {
        const Particle &q = p->live[i];
        return (q.px-cam.x)*(q.px-cam.x) + (q.py-cam.y)*(q.py-cam.y) + (q.pz-cam.z)*(q.pz-cam.z);
    };
    std::sort(p->order.begin(), p->order.end(), [&](uint32_t a, uint32_t b) {
        const float da = distance(a), db = distance(b);
        return da != db ? da > db : a < b;      // equal ones must not depend on the library's sort
    });

    uint32_t n = 0;
    for (uint32_t index : p->order) {
        const Particle &q = p->live[index];
        if (n == max) break;
        if (q.age + late < 0.0f || q.age + late >= q.life) continue;
        out[n++] = shown(q, p->emitters[q.emitter].d, late);
    }
    return n;
}

} // extern "C"
