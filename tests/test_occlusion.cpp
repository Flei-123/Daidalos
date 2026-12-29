// The culling must never hide what can be seen; these are the cases where a
// careless rasteriser would.
#include "cull/occlusion.hpp"
#include "cull/solid_box.hpp"
#include "cull/quat.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using daicull::Box;

static int checks = 0;
static void check(bool ok, const char *what) {
    ++checks;
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    std::exit(1);
}

// Camera at the origin looking down -z, 90 degrees wide and high, y down.
static const float VIEW[16] = { 1, 0, 0, 0,  0, -1, 0, 0,  0, 0, -1, -1,  0, 0, -0.1f, 0 };

static Box cube(float x, float y, float z, float hx, float hy, float hz) {
    return daicull::box_of({ x, y, z }, { 0, 0, 0, 1 }, { 0, 0, 0 }, { hx, hy, hz });
}

static daicull::Occlusion seen(std::initializer_list<Box> boxes) {
    daicull::Occlusion o;
    o.begin(VIEW, { 0, 0, 0 }, 0.1f, 256, 256);
    for (const Box &b : boxes) o.add_box(b);
    return o;
}

int main() {
    const Box wall = cube(0, 0, -5, 3, 3, 0.2f);
    const Box behind = cube(0, 0, -10, 1, 1, 1);
    check(seen({ wall }).hides(behind), "a wall hides what is behind it");
    check(!seen({ wall }).hides(cube(0, 0, -3, 0.5f, 0.5f, 0.5f)), "what stands before the wall is seen");
    check(!seen({ wall }).hides(cube(6, 0, -10, 1, 1, 1)), "what looks past the wall is seen");
    check(!seen({ wall }).hides(wall), "a box does not hide itself");
    check(!seen({}).hides(behind), "nothing hides without occluders");
    // a door opening: two halves with a gap of a few screen pixels
    const Box left = cube(-1.6f, 0, -5, 1.5f, 3, 0.2f), right = cube(1.6f, 0, -5, 1.5f, 3, 0.2f);
    check(!seen({ left, right }).hides(behind), "a gap shows what is behind");
    // a corridor wall that starts behind the eye
    const Box side = cube(1.2f, 0, -4, 0.1f, 2, 8);
    check(seen({ side }).hides(cube(5, 0, -6, 0.3f, 0.3f, 0.3f)), "a wall crossing the near plane still hides");
    check(!seen({ side }).hides(cube(0, 0, -6, 0.3f, 0.3f, 0.3f)), "the corridor itself stays");
    check(!seen({ cube(0, 0, 0, 2, 2, 2) }).hides(behind), "the box the eye is in hides nothing");

    std::vector<Box> pieces = { cube(-2, 0, -5, 1, 3, 0.2f), cube(0, 0, -5, 1, 3, 0.2f), cube(2, 0, -5, 1, 3, 0.2f) };
    daicull::join_boxes(&pieces);
    check(pieces.size() == 1 && std::fabs(pieces[0].hi.x - pieces[0].lo.x - 6) < 1e-3f, "a wall of pieces is one");
    check(seen({ pieces[0] }).hides(behind), "and has no seam");
    std::vector<Box> apart = { cube(-2, 0, -5, 0.9f, 3, 0.2f), cube(0, 0, -5, 1, 3, 0.2f) };
    daicull::join_boxes(&apart);
    check(apart.size() == 2, "a gap stays a gap");

    float p[8][3];
    for (int i = 0; i < 8; ++i) { p[i][0] = i & 1 ? 1.f : -1.f; p[i][1] = i & 2 ? 1.f : -1.f; p[i][2] = i & 4 ? 1.f : -1.f; }
    uint32_t idx[36] = { 0,2,1, 1,2,3, 4,5,6, 5,7,6, 0,1,4, 1,5,4, 2,6,3, 3,6,7, 0,4,2, 2,4,6, 1,3,5, 3,7,5 };
    dai_vec3 lo, hi;
    check(daicull::is_solid_box(&p[0][0], sizeof(p[0]), 8, idx, 36, &lo, &hi), "a box is a box");
    check(!daicull::is_solid_box(&p[0][0], sizeof(p[0]), 8, idx, 33, &lo, &hi), "an open box is not");

    daicull::Occlusion ground;
    ground.begin(VIEW, { 0, 0, 0 }, 0.1f, 256, 256);
    // a ridge ten metres away, as two triangles sharing the diagonal
    ground.add_under_surface({ -20, -20, -10 }, { 20, -20, -10 }, { 20, 6, -10 });
    ground.add_under_surface({ -20, -20, -10 }, { 20, 6, -10 }, { -20, 6, -10 });
    check(ground.hides(cube(0, 0, -20, 1, 1, 1)), "a hill hides, without a seam along its diagonal");
    check(!ground.hides(cube(0, 14, -20, 1, 1, 1)), "what looks over the hill is seen");
    std::printf("test_occlusion: %d checks passed\n", checks);
    return 0;
}
