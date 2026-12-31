// The step: what is wanted travels from root to tip as a wave, the chain follows the
// blend of the behaviours no faster than it may, then the solver has the last word.
#include "tentacle.hpp"

namespace daifigure {
namespace {

const float WAVE_SECONDS = 0.7f;    // root to tip
const float FOLLOW = 11.f;          // 1/s towards the wanted shape
const float TURN_RATE = 2.f;        // segment turning against the tip's speed over the length
const float EASE = 7.f;             // 1/s of the target behind the order
const float OPEN_SECONDS = 0.75f;   // a coil widens before it lets go
const float CLOSE_SECONDS = 1.6f;   // and arrives wide: closing straight on would cross the post

float share(float rate, float dt) { return 1 - std::exp(-rate * dt); }

dai_vec3 limited(dai_vec3 v, float most) {
    const float l = length(v);
    return l > most ? scaled(v, most / l) : v;
}

void begin(const ChainShape &shape, const Base &base, TentacleState *s) {
    const size_t n = shape.length.size();
    s->point.assign(n + 1, base.position);
    for (size_t i = 0; i < n; ++i) s->point[i + 1] = add(s->point[i], scaled(base.along, shape.length[i]));
    s->weight.assign(n * WANT_COUNT, 0);
    for (size_t i = 0; i < n; ++i) s->weight[i * WANT_COUNT] = 1;
    s->base = base.position;
    s->target = s->point.back();
}

// Choices that must hold for as long as a behaviour lasts are made when it starts.
void start(Want want, const Base &base, const Order &order, TentacleState *s) {
    if (want == Want::reach) {
        s->target = s->point.back();
        s->bulge = unit(cross(base.along, sub(order.target, base.position)), base.side);
    } else if (want == Want::wrap) {
        s->post = order.post;
        s->loose = 1;
        // Round the post on the side the tip is already on.
        const dai_vec3 to_post = sub(order.post.centre, base.position), to_tip = sub(s->point.back(), base.position);
        s->turning = cross(to_post, to_tip).y >= 0 ? 1.f : -1.f;
    }
}

void heed(const Base &base, const Order &order, float dt, TentacleState *s) {
    Want next = order.want;
    // A coil opens first; pulled straight back it would hang on its post.
    if (s->want == Want::wrap && next != Want::wrap) {
        s->loose = std::min(1.f, s->loose + dt / OPEN_SECONDS);
        if (s->loose < 1) next = Want::wrap;
    }
    if (next != s->want) start(next, base, order, s);
    s->want = next;
    if (next == Want::path) s->path = order.path;
    if (next == Want::wrap && order.want == Want::wrap) {
        s->loose = std::max(0.f, s->loose - dt / CLOSE_SECONDS);
        s->post = order.post;
    }
    if (next != Want::reach) return;
    s->target = add(s->target, limited(scaled(sub(order.target, s->target), share(EASE, dt)), order.speed * dt));
    const dai_vec3 chord = unit(sub(s->target, base.position), base.along);
    s->bulge = unit(sub(s->bulge, scaled(chord, dot(s->bulge, chord))), unit(cross(chord, base.side), base.side));
}

// Each segment takes over what the one before it had, a little later.
void pass_on(float dt, TentacleState *s) {
    const size_t n = s->weight.size() / WANT_COUNT;
    const float k = share((float)n / WAVE_SECONDS, dt);
    for (size_t i = n; i-- > 0;)
        for (int w = 0; w < WANT_COUNT; ++w) {
            const float goal = i ? s->weight[(i - 1) * WANT_COUNT + w] : (w == (int)s->want ? 1.f : 0.f);
            s->weight[i * WANT_COUNT + w] += (goal - s->weight[i * WANT_COUNT + w]) * k;
        }
}

void blend(const ChainShape &shape, const Base &base, const Order &order, const TentacleState &s, Directions *out) {
    const size_t n = shape.length.size();
    out->assign(n, { 0, 0, 0 });
    Directions one;
    for (int w = 0; w < WANT_COUNT; ++w) {
        float most = 0;
        for (size_t i = 0; i < n; ++i) most = std::max(most, s.weight[i * WANT_COUNT + w]);
        if (most < 1e-3f) continue;
        wanted_directions((Want)w, shape, base, order, s, &one);
        for (size_t i = 0; i < n; ++i) (*out)[i] = add((*out)[i], scaled(one[i], s.weight[i * WANT_COUNT + w]));
    }
    for (size_t i = 0; i < n; ++i) (*out)[i] = unit((*out)[i], i ? (*out)[i - 1] : base.along);
}

void advance(const ChainShape &shape, const Base &base, const Order &order, const Obstacles &obstacles, float dt,
             TentacleState *s) {
    s->time += dt;
    heed(base, order, dt, s);
    pass_on(dt, s);
    Directions dirs;
    blend(shape, base, order, *s, &dirs);
    const std::vector<dai_vec3> old = s->point;
    dai_vec3 goal = base.position;
    const float k = share(FOLLOW, dt), most = order.speed * dt;
    for (size_t i = 1; i < s->point.size(); ++i) {
        goal = add(goal, scaled(dirs[i - 1], shape.length[i - 1]));
        s->point[i] = add(s->point[i], limited(scaled(sub(goal, s->point[i]), k), most));
    }
    float total = 0;
    for (float l : shape.length) total += l;
    tentacle_solve(shape, base, obstacles, old, TURN_RATE * order.speed * dt / total, 2 * most, &s->point);
}

// No wave, no easing, no obstacles: every joint on the curve now.
void place(const ChainShape &shape, const Base &base, const Order &order, float dt, TentacleState *s) {
    s->time += dt;
    s->want = Want::path;
    s->path = order.path;
    for (size_t i = 0; i < s->weight.size(); ++i) s->weight[i] = i % WANT_COUNT == (size_t)Want::path ? 1.f : 0.f;
    Directions dirs;
    wanted_directions(Want::path, shape, base, order, *s, &dirs);
    for (size_t i = 0; i < dirs.size(); ++i) s->point[i + 1] = add(s->point[i], scaled(dirs[i], shape.length[i]));
}

}  // namespace

void tentacle_step(const ChainShape &shape, const Base &base, const Order &order, const Obstacles &obstacles,
                   float dt, TentacleState *state) {
    if (state->point.size() != shape.length.size() + 1) begin(shape, base, state);
    if (shape.length.empty() || dt <= 0) return;
    // Whatever carries the root carries the whole chain.
    const dai_vec3 carried = sub(base.position, state->base);
    for (dai_vec3 &p : state->point) p = add(p, carried);
    state->target = add(state->target, carried);
    state->base = base.position;
    if (order.want == Want::path && order.exact) return place(shape, base, order, dt, state);
    advance(shape, base, order, obstacles, dt, state);
}

}  // namespace daifigure
