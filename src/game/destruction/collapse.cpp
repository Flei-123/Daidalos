// Per tick: ask the solver what fails next, give waiting pieces a body, carry
// the pictures along, break chunks that hit hard. Every step has a budget so
// that no tick pays for a whole collapse.
#include "breakable.hpp"

#include "contact.hpp"
#include "debris.hpp"

#include "../game_state.hpp"

#include "dai_vecmath.hpp"

#include <algorithm>
#include <cmath>

using namespace daimath;

namespace daigame {
namespace {

const uint32_t JUDGE_EVERY = 8;        // ticks between two waves of failures
const size_t CRUSHED_PER_WAVE = 24;
const int BODIES_PER_TICK = 1;
const size_t MOST_BODIES = 28;      // moving ones; more falling pieces turn to dust
const size_t BODIES_KEPT_FREE = 8;  // shattering leaves these for what still comes down
const float RESTS_BELOW = 0.4f;     // m/s and rad/s
const int RESTS_AFTER = 45;         // ticks
const size_t BOXES_PER_CHUNK = 6;      // it collides with
const size_t SMALLEST_FALL_CHUNK = 8, LARGEST_CHUNK = 48;
const size_t CHUNKS_OF_A_FALL = 6;     // a toppling part comes down as about this many
const float SHATTERS_AT = 6;           // m/s lost in one tick
const size_t SHATTERS_ABOVE = 6;       // pieces
const float SPLIT_SPEED = 0.5f;        // m/s the halves drift apart
const float GRIP = 0.9f;               // rubble does not slide like crates

void judge(Structure &s, int index) {
    const daidestruct::Verdict verdict = s.frame.judge();
    s.disturbed = !verdict.crushed.empty() || !verdict.loose.empty();
    const size_t crushed = std::min(verdict.crushed.size(), CRUSHED_PER_WAVE);
    for (size_t i = 0; i < crushed; ++i) crumble(s, verdict.crushed[i]);

    const size_t most = std::clamp(verdict.loose.size() / CHUNKS_OF_A_FALL, SMALLEST_FALL_CHUNK, LARGEST_CHUNK);
    for (std::vector<uint32_t> &cluster : s.frame.clusters(verdict.loose, most)) {
        FallingPieces falling;
        falling.structure = index;
        falling.pieces = std::move(cluster);
        release(s, std::move(falling));
    }
}

dai_body chunk_body(const Chunk &chunk, int motion, dai_vec3 position, dai_quat rotation) {
    std::vector<dai_compound_part> parts;
    for (const daidestruct::Piece &box : daidestruct::coarse_boxes(chunk.local, BOXES_PER_CHUNK))
        parts.push_back({ DAI_SHAPE_BOX, box.half, box.center, box.turn });
    dai_body_desc d{};
    d.shape = DAI_SHAPE_COMPOUND;
    d.motion = motion;
    d.position = position;
    d.rotation = rotation;
    d.parts = parts.data();
    d.part_count = (uint32_t)parts.size();
    d.friction_static = GRIP;
    return dai_body_create(state().world, &d);
}

void carry(const Chunk &chunk) {
    Structure &s = state().run.destruction.structures[chunk.structure];
    for (size_t k = 0; k < chunk.pieces.size(); ++k)
        dai_scene_follow_body(state().scene, s.pieces[chunk.pieces[k]].entity, chunk.body,
                              chunk.local[k].center, chunk.local[k].turn);
}

// A chunk that lies still becomes static: a ruin costs the solver nothing.
void settle_one() {
    DestructionRun &run = state().run.destruction;
    for (Chunk &chunk : run.chunks) {
        if (chunk.resting || chunk.body == DAI_INVALID_BODY || chunk.still < RESTS_AFTER) continue;
        dai_transform t{};
        dai_body_get(state().world, chunk.body, &t);
        const dai_body fixed = chunk_body(chunk, DAI_STATIC, t.position, t.rotation);
        if (fixed == DAI_INVALID_BODY) return;
        dai_body_destroy(state().world, chunk.body);
        chunk.body = fixed;
        chunk.resting = true;
        carry(chunk);
        --run.bodies;
        return;
    }
}

// One compound body around the pieces' centre; the pieces ride on it.
void give_body(const FallingPieces &falling) {
    DestructionRun &run = state().run.destruction;
    Structure &s = run.structures[falling.structure];
    if (run.bodies >= MOST_BODIES) {
        for (uint32_t i : falling.pieces) crumble(s, i);
        return;
    }
    dai_vec3 centre{};
    for (const daidestruct::Piece &p : falling.at) centre = sum(centre, p.center);
    centre = scaled(centre, 1.0f / falling.at.size());

    Chunk chunk;
    chunk.structure = falling.structure;
    chunk.pieces = falling.pieces;
    for (daidestruct::Piece p : falling.at) {
        p.center = difference(p.center, centre);
        chunk.local.push_back(p);
    }
    chunk.body = chunk_body(chunk, DAI_DYNAMIC, centre, { 0, 0, 0, 1 });
    if (chunk.body == DAI_INVALID_BODY) {
        log("kit.breakable: %s", dai_last_error(state().world));
        for (uint32_t i : falling.pieces) crumble(s, i);
        return;
    }
    chunk.velocity = falling.velocity;
    if (falling.thrown > 0)
        chunk.velocity = sum(falling.velocity, scaled(unit(difference(centre, falling.away_from)), falling.thrown));
    dai_body_set_velocity(state().world, chunk.body, chunk.velocity, falling.spin);
    carry(chunk);
    run.fallen += (uint32_t)chunk.pieces.size();
    ++run.bodies;
    run.chunks.push_back(std::move(chunk));
}

// Half of a chunk where it is now, about to become a body of its own.
FallingPieces half_of(const Chunk &chunk, size_t from, size_t to, const dai_transform &t, dai_vec3 velocity) {
    FallingPieces falling;
    falling.structure = chunk.structure;
    falling.velocity = velocity;
    falling.away_from = t.position;
    falling.thrown = SPLIT_SPEED;
    for (size_t k = from; k < to; ++k) {
        daidestruct::Piece p = chunk.local[k];
        p.center = sum(t.position, rotate(t.rotation, p.center));
        p.turn = qmul(t.rotation, p.turn);
        falling.pieces.push_back(chunk.pieces[k]);
        falling.at.push_back(p);
    }
    return falling;
}

// Both halves get their bodies in this tick: their pictures ride the old one until then.
void shatter(size_t index, dai_vec3 velocity) {
    DestructionRun &run = state().run.destruction;
    dai_transform t{};
    dai_body_get(state().world, run.chunks[index].body, &t);
    const size_t size = run.chunks[index].pieces.size(), half = size / 2;
    const FallingPieces first = half_of(run.chunks[index], 0, half, t, velocity);
    const FallingPieces second = half_of(run.chunks[index], half, size, t, velocity);
    dai_body_destroy(state().world, run.chunks[index].body);
    run.chunks[index] = Chunk{};
    --run.bodies;
    give_body(first);
    give_body(second);
}

// Where a chunk strikes: dust in proportion, and splinters off it.
void land_hard(const Chunk &chunk, dai_vec3 at, float lost) {
    const Structure &s = state().run.destruction.structures[chunk.structure];
    const float wide = std::cbrt((float)chunk.pieces.size()) * 2.0f;
    raise_dust(s, at, wide * 1.5f);
    Throw t;
    t.at = at;
    t.spread = { wide * 0.5f, 0.4f, wide * 0.5f };
    dai_scene_color(state().scene, s.pieces[chunk.pieces[0]].entity, &t.color);
    t.count = (int)std::min(chunk.pieces.size(), (size_t)12);
    t.size = 0.35f;
    t.out = std::min(8.0f, lost * 0.7f);
    t.up = t.out * 0.6f;
    throw_rubble(t);
}

void feel_impacts() {
    DestructionRun &run = state().run.destruction;
    bool shattered = false;
    for (size_t c = 0; c < run.chunks.size(); ++c) {
        Chunk &chunk = run.chunks[c];
        dai_vec3 velocity{}, spin{};
        if (chunk.body == DAI_INVALID_BODY || chunk.resting) continue;
        if (dai_body_get_velocity(state().world, chunk.body, &velocity, &spin) != DAI_OK) continue;
        const float lost = length(chunk.velocity) - length(velocity);
        chunk.velocity = velocity;
        const bool calm = length(velocity) < RESTS_BELOW && length(spin) < RESTS_BELOW;
        chunk.still = calm ? chunk.still + 1 : 0;
        if (lost < SHATTERS_AT) continue;
        dai_transform t{};
        dai_body_get(state().world, chunk.body, &t);
        land_hard(chunk, t.position, lost);
        game_shake(std::min(0.4f, lost * 0.03f), 12);
        if (!shattered && chunk.pieces.size() > SHATTERS_ABOVE && run.bodies + BODIES_KEPT_FREE < MOST_BODIES) {
            shatter(c, velocity);
            shattered = true;
        }
    }
}

}  // namespace

void update_destruction(double dt) {
    DestructionRun &run = state().run.destruction;
    update_rubble((float)dt);
    if (run.structures.empty()) return;
    if (++run.ticks % JUDGE_EVERY == 0)
        for (size_t i = 0; i < run.structures.size(); ++i)
            if (run.structures[i].disturbed) judge(run.structures[i], (int)i);
    feel_impacts();
    settle_one();
    for (int n = 0; n < BODIES_PER_TICK && !run.waiting.empty(); ++n) {
        const FallingPieces falling = std::move(run.waiting.front());
        run.waiting.pop_front();
        give_body(falling);
    }
}

}  // namespace daigame
