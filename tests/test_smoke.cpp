// Smoke, flames and sparks (docs/EFFECTS.md): what lights them, where they stop,
// what they throw a shadow on, what they bounce off and that they do it twice alike.
#include "stage.hpp"

#include "dai_particles.h"

#include <algorithm>
#include <cstring>

using namespace stage;

namespace {

const dai_vec3 WHITE = { 1, 1, 1 };

dai_particle puff(dai_vec3 at, float size, int blend) {
    dai_particle p = {};
    p.position = at;
    p.size = size;
    p.color = { 0.8f, 0.8f, 0.8f };
    p.alpha = 1;
    p.blend = blend;
    p.softness = 0;
    p.age = 0.3f;
    return p;
}

void show(Stage &s, const std::vector<dai_particle> &particles) {
    dai_render_particles(s.r, particles.data(), (uint32_t)particles.size());
}

Rgb average(const Picture &p, uint32_t x0, uint32_t x1, uint32_t y0, uint32_t y1) {
    Rgb sum;
    for (uint32_t y = y0; y < y1; ++y)
        for (uint32_t x = x0; x < x1; ++x) {
            const Rgb c = p.at(x, y);
            sum.r += c.r; sum.g += c.g; sum.b += c.b;
        }
    const double n = (double)(x1 - x0) * (y1 - y0);
    return { sum.r / n, sum.g / n, sum.b / n };
}

Rgb core(const Picture &p) { return average(p, WIDTH / 2 - 8, WIDTH / 2 + 8, HEIGHT / 2 - 8, HEIGHT / 2 + 8); }

void check_takes_light(Stage &s) {
    s.effects("");
    s.look({ 0, 0, 5 }, { 0, 0, 0 });
    show(s, { puff({ 0, 0, 0 }, 2, DAI_BLEND_SMOKE) });
    const Rgb dark = core(s.draw(1));
    s.lamps = { dai_light_point({ -3, 0, 1 }, { 1, 0.1f, 0.1f }, 30, 20) };
    const Picture lit = s.draw(1);
    s.lamps.clear();
    CHECK(dark.sum() < 6, "smoke glows by itself: %f", dark.sum());
    CHECK(core(lit).r > 15 && core(lit).r > 3 * core(lit).b, "a red lamp makes it %f %f %f", core(lit).r, core(lit).g, core(lit).b);
    const double towards = average(lit, WIDTH / 2 - 18, WIDTH / 2 - 6, HEIGHT / 2 - 8, HEIGHT / 2 + 8).r;
    const double away = average(lit, WIDTH / 2 + 6, WIDTH / 2 + 18, HEIGHT / 2 - 8, HEIGHT / 2 + 8).r;
    CHECK(towards > 1.15 * away, "the side of the lamp is not brighter: %f %f", towards, away);
}

void check_flame_shines(Stage &s) {
    dai_particle flame = puff({ 0, 0, 0 }, 2, DAI_BLEND_FLAME);
    flame.color = { 4, 4, 4 };
    show(s, { flame });
    const Rgb c = core(s.draw(1));
    CHECK(c.r > 40 && c.r > c.g && c.g > c.b, "a flame is not the colour of heat: %f %f %f", c.r, c.g, c.b);
}

// A wall cuts through the middle of a dot: sharp without softness, gone with it.
void check_soft_edge(Stage &s) {
    s.add(DAI_MESH_BOX, { 0, 0, -1.02f }, { 5, 5, 1 }, { 0, 0, 0 });
    s.lamps = { dai_light_point({ 0, 0, 4 }, WHITE, 40, 30) };
    dai_particle p = puff({ 0, 0, 0 }, 2, DAI_BLEND_SMOKE);
    show(s, { p });
    const double hard = core(s.draw(1)).sum();
    p.softness = 1;
    show(s, { p });
    const double soft = core(s.draw(1)).sum();
    s.things.clear();
    s.lamps.clear();
    CHECK(hard > 30 && soft < 0.35 * hard, "softness in front of a wall: %f of %f", soft, hard);
}

void check_shadow(Stage &s) {
    s.effects("");
    s.look({ 0, 6, 0.1f }, { 0, 0, 0 });
    dai_render_sun(s.r, { 0, 1, 0 }, WHITE, 2);
    s.add(DAI_MESH_BOX, { 0, -1, 0 }, { 8, 1, 8 }, { 0.5f, 0.5f, 0.5f });
    // in the sun above the camera, so that only its shadow is in the picture
    std::vector<dai_particle> cloud(6, puff({ 0, 8, 0 }, 3, DAI_BLEND_SMOKE));
    show(s, {});
    const double plain = core(s.draw(1)).sum();
    show(s, cloud);
    const double shaded = core(s.draw(1)).sum();
    for (dai_particle &p : cloud) p.blend = DAI_BLEND_ADD;
    show(s, cloud);
    const double sparks = core(s.draw(1)).sum();
    dai_render_sun(s.r, { 0, 1, 0 }, WHITE, 0);
    s.things.clear();
    show(s, {});
    CHECK(shaded < 0.8 * plain, "no shadow of smoke: %f of %f", shaded, plain);
    CHECK(std::fabs(sparks - plain) < 0.02 * plain, "sparks throw a shadow: %f of %f", sparks, plain);
}

// In a renderer of its own, where nothing has been computed yet.
void check_expected_is_the_same() {
    Picture drawn[2];
    for (int expected = 0; expected < 2; ++expected) {
        Stage s;
        if (!s.open()) return;
        s.look({ 0, 0, 5 }, { 0, 0, 0 });
        s.lamps = { dai_light_point({ -3, 0, 1 }, WHITE, 30, 20) };
        for (int again = 0; again < 2 * expected; ++again)
            for (int blend : { DAI_BLEND_SMOKE, DAI_BLEND_FLAME, DAI_BLEND_ADD }) dai_render_particles_expect(s.r, blend);
        show(s, { puff({ -1, 0, 0 }, 2, DAI_BLEND_SMOKE), puff({ 1, 0, 0 }, 2, DAI_BLEND_FLAME) });
        drawn[expected] = s.draw(1);
        dai_render_destroy(s.r);
    }
    CHECK(greatest_difference(drawn[0], drawn[1]) == 0, "expected particles look different");
}

int floor_below(void *, dai_vec3 from, dai_vec3 direction, float distance, dai_vec3 *point, dai_vec3 *normal) {
    if (direction.y >= 0) return 0;
    const float t = -from.y / direction.y;
    if (t < 0 || t > distance) return 0;
    *point = { from.x + direction.x * t, 0, from.z + direction.z * t };
    *normal = { 0, 1, 0 };
    return 1;
}

dai_emitter_desc sparks() {
    dai_emitter_desc d = dai_emitter_desc_default();
    d.position = { 0, 1, 0 };
    d.rate = 200;
    d.lifetime = 2;
    d.speed = 1;
    d.speed_jitter = 0.5f;
    d.spread_deg = 40;
    d.gravity = 1;
    d.turbulence = 0.5f;
    d.collides = 1;
    d.bounce = 0.4f;
    return d;
}

std::vector<dai_particle> run(bool with_floor, int steps, float late = 0) {
    dai_particles *p = dai_particles_create(1024);
    if (with_floor) dai_particles_obstacles(p, floor_below, nullptr);
    const dai_emitter_desc d = sparks();
    dai_particles_add(p, &d);
    for (int i = 0; i < steps; ++i) dai_particles_update(p, 1.0f / 60);
    std::vector<dai_particle> out(1024);
    out.resize(dai_particles_fill_at(p, out.data(), 1024, { 0, 1, 5 }, late));
    dai_particles_destroy(p);
    return out;
}

float lowest(const std::vector<dai_particle> &particles) {
    float y = 1e9f;
    for (const dai_particle &p : particles) y = std::min(y, p.position.y);
    return y;
}

void check_bounce() {
    CHECK(lowest(run(false, 120)) < -2, "nothing falls: %f", lowest(run(false, 120)));
    CHECK(lowest(run(true, 120)) > -0.05f, "sparks fall through the floor: %f", lowest(run(true, 120)));
}

void check_alike() {
    const std::vector<dai_particle> a = run(true, 90), b = run(true, 90), later = run(true, 90, 1.0f / 120);
    CHECK(a.size() > 50 && a.size() == b.size() && !std::memcmp(a.data(), b.data(), a.size() * sizeof(a[0])), "two runs differ");
    CHECK(!later.empty() && std::memcmp(a.data(), later.data(), std::min(a.size(), later.size()) * sizeof(a[0])),
          "between two updates nothing moves");
}

} // namespace

int main() {
    check_bounce();
    check_alike();
    Stage s;
    if (!s.open()) return finish("smoke");
    check_takes_light(s);
    check_flame_shines(s);
    check_soft_edge(s);
    check_shadow(s);
    dai_render_destroy(s.r);
    check_expected_is_the_same();
    return finish("test_smoke");
}
