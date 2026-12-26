// Seeing and hearing.
#include "creature/creature.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace daicreature {
namespace {

const double PI = 3.14159265358979323846;
const char NOISES[] = "scene-noise";
const double KEPT_TICKS = 2;        // every listener runs once within that, whatever the script order

bool clear(const World &world, Point from, Point to, double viewer, double other) {
    const Point d = to - from;
    return !world.raycast(from, d, length(d), { viewer, other });
}

// One noise per line, its kind last. They travel through the store because every
// behaviour is a world of its own, and so a rewind rebuilds them.
std::string write_noise(const Noise &n) {
    char numbers[256];
    std::snprintf(numbers, sizeof(numbers), "%.17g %.17g %.17g %.17g %.17g %.17g %.17g ",
                  n.seq, n.tick, n.radius, n.by, n.at.x, n.at.y, n.at.z);
    return numbers + n.kind + "\n";
}

std::vector<Noise> read_noises(const std::string &board) {
    std::vector<Noise> noises;
    for (const char *line = board.c_str(); *line;) {
        Noise n;
        char *at = nullptr;
        double *const fields[] = { &n.seq, &n.tick, &n.radius, &n.by, &n.at.x, &n.at.y, &n.at.z };
        for (double *field : fields) {
            *field = std::strtod(line, &at);
            line = at;
        }
        const size_t end = board.find('\n', (size_t)(line - board.c_str()));
        if (*line != ' ' || end == std::string::npos) break;    // not written by write_noise
        n.kind.assign(line + 1, board.c_str() + end);
        noises.push_back(n);
        line = board.c_str() + end + 1;
    }
    return noises;
}

std::string posture_key(double node) { return "scene-posture-" + std::to_string((uint32_t)node); }

}  // namespace

Posture posture_of(const World &world, double node) {
    Posture p;
    int hidden = 0;
    const std::string text = world.shared(posture_key(node).c_str());
    if (std::sscanf(text.c_str(), "%lf %d", &p.top, &hidden) == 2) p.hidden = hidden != 0;
    return p;
}

void take_posture(const World &world, double node, const Posture &posture) {
    char text[64];
    std::snprintf(text, sizeof(text), "%.17g %d", posture.top, posture.hidden ? 1 : 0);
    world.share(posture_key(node).c_str(), text);
}

bool sees(const World &world, double viewer, double target, const View &view) {
    Point eye = world.position(viewer);
    const Point middle = world.position(target);
    eye.y += view.eyes;
    const Point d = middle - eye;
    const double distance = length(d);
    if (distance > view.range) return false;
    const Posture posture = posture_of(world, target);
    if (posture.hidden) return false;
    const double top = posture.top < 0 ? view.top : posture.top;
    const Point f = world.facing(viewer);
    double flat = std::sqrt((d.x * d.x + d.z * d.z) * (f.x * f.x + f.z * f.z));
    if (flat == 0) flat = 1;
    if (distance > view.near && (d.x * f.x + d.z * f.z) / flat < std::cos(view.fov * PI / 360)) return false;
    // The head too: peeking over a crate counts.
    return clear(world, eye, middle, viewer, target) ||
           clear(world, eye, { middle.x, middle.y + top, middle.z }, viewer, target);
}

void make_noise(const World &world, Noise noise) {
    noise.tick = world.tick();
    std::replace(noise.kind.begin(), noise.kind.end(), '\n', ' ');
    std::string board;
    for (const Noise &n : read_noises(world.shared(NOISES))) {
        noise.seq = n.seq;
        if (noise.tick - n.tick <= KEPT_TICKS) board += write_noise(n);
    }
    noise.seq += 1;
    world.share(NOISES, board + write_noise(noise));
}

bool hears(const World &world, double listener, double *ear, const Hearing &how, Noise *loudest) {
    Point here = world.position(listener);
    here.y += how.eyes;
    double strength = 0;
    bool found = false;
    for (const Noise &n : read_noises(world.shared(NOISES))) {
        if (n.seq <= *ear || n.by == listener) continue;
        *ear = n.seq;
        const double distance = length(n.at - here), reach = n.radius * how.hearing;
        if (distance > reach) continue;
        if (distance > reach * how.muffle && !clear(world, here, n.at, listener, n.by)) continue;
        if (reach - distance < strength) continue;
        *loudest = n;
        strength = reach - distance;
        found = true;
    }
    return found;
}

}  // namespace daicreature
