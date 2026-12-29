// The people kit without its downloads: a body of one square whose files are written
// here. Sliders, clothes that follow, layers, collars, beards, and what a recipe may say.

#include "human/backs.hpp"
#include "human/body.hpp"
#include "human/catalogue.hpp"
#include "human/fringe.hpp"
#include "human/garment.hpp"
#include "human/layers.hpp"
#include "human/outfit.hpp"
#include "human/pack_build.hpp"
#include "human/sliders.hpp"
#include "modelling/levels.hpp"

#include <cmath>
#include <cstdio>
#include <set>
#include <string>

using namespace daihuman;
using daimodel::v3;

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
        if (cond) { ++g_pass; } \
        else { ++g_fail; std::printf("  FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

namespace {

const char *const SQUARE = "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\ng body\nf 1/1 2/2 3/3 4/4\n";

Archive archive_of(const std::vector<daizip::Member> &members) {
    const std::string file = daizip::build(members);
    Archive out;
    std::string why;
    CHECK(out.open(Bytes(file.begin(), file.end()), &why), "%s", why.c_str());
    return out;
}

void test_pack() {
    const Archive core = archive_of({ { "3dobjs/base.obj", SQUARE },
                                      { "rigs/default_weights.mhw", "{\"weights\":{\"head\":[[0,1],[1,1],[2,1],[3,1]]}}" },
                                      { "targets/nose/nose-wide.target", "# grows\n1 0.5 0 0\n" } });
    Pack pack;
    std::string why;
    CHECK(build_pack(core, {}, &pack, &why), "%s", why.c_str());
    CHECK(pack.points.size() == 4 && std::fabs(pack.points[1].x - 0.1) < 1e-9, "decimetres become metres");
    CHECK(pack.shape("nose/nose-wide") != nullptr, "a target file is a shape");
    const Archive broken = archive_of({ { "3dobjs/base.obj", SQUARE }, { "rigs/default_weights.mhw", "{\"weights\":{\"head\":[[9,1]]}}" } });
    Pack none;
    CHECK(!build_pack(broken, {}, &none, &why) && why.find("head") != std::string::npos, "a weight for a missing vertex names its bone: %s", why.c_str());
}

void test_garment() {
    const Archive a = archive_of({ { "clothes/patch/patch.obj", SQUARE },
                                   { "clothes/patch/patch.mhclo", "obj_file patch.obj\nx_scale 0 1 1.0\nz_depth 60\nverts 0\n0\n1\n2\n3\ndelete_verts\n0 - 1\n" } });
    Garment g;
    std::string why;
    CHECK(read_garment(a, "clothes/patch/patch.mhclo", 4, &g, &why), "%s", why.c_str());
    CHECK(g.depth == 60 && g.covers[0] && g.covers[1] && !g.covers[2], "depth and what it covers");
    const std::vector<V3> taller = { v3(0, 0, 0), v3(0.1, 0, 0), v3(0.1, 0.3, 0), v3(0, 0.3, 0) };
    const std::vector<V3> fitted = fit(g, taller);
    CHECK(fitted.size() == 4 && std::fabs(fitted[2].y - 0.3) < 1e-6, "clothes grow with the body");
    Garment lost;
    CHECK(!read_garment(a, "clothes/patch/patch.mhclo", 2, &lost, &why), "an anchor outside the body is an error");
}

/* `n` x `n` squares of 1 cm in the xy plane, looking to +z. */
Sheet flat(int n, double z) {
    Sheet s;
    for (int y = 0; y <= n; ++y)
        for (int x = 0; x <= n; ++x) {
            s.points.push_back(v3(x * 0.01, y * 0.01, z));
            s.anchors.push_back({ { { 0, 0, 0 } }, { { 1, 0, 0 } }, v3(0, 0, 0) });
        }
    const auto at = [n](int x, int y) { return uint16_t(y * (n + 1) + x); };
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const std::array<uint16_t, 4> q = { { at(x, y), at(x + 1, y), at(x + 1, y + 1), at(x, y + 1) } };
            s.quads.push_back({ q, q });
        }
    return s;
}

/* A body that bulges 8 mm (or 20 mm) through its shirt. */
Body wearer(size_t points, const char *bone) {
    Body b;
    b.rig.bones = { "published" };
    b.rig.skeleton.joints.resize(1);
    b.rig.skeleton.joints[0].name = bone;
    b.rig.house = { { { uint8_t(0), 1.0f } } };
    b.rig.grips.assign(points, Grip{ { { uint16_t(0), 1.0f } } });
    return b;
}

void test_layers() {
    const std::vector<V3> skin(1, v3(0, 0, 1));
    const Sheet shirt = flat(20, 0);
    const size_t middle = 10 * 21 + 10, hem = 10 * 21 + 1;
    Sheet inner = flat(20, 0.008);
    tuck(shirt, skin, &inner);
    CHECK(inner.points[middle].z < 0, "what sticks out goes under: %g", inner.points[middle].z);
    const size_t before = inner.quads.size();
    drop_buried(&inner, SKIN_MARGIN);
    CHECK(inner.quads.size() < before, "what lies buried is left out");

    Sheet belly = flat(20, 0.02);
    press_in(shirt, wearer(belly.points.size(), "chest"), skin, &belly);
    CHECK(belly.points[middle].z < 0, "a belly stays under the shirt");
    CHECK(belly.points[hem].z > 0.019, "what stands well clear of a hem is seen there and stays");

    // once pressed in, and the throat was in shreds
    Sheet throat = flat(20, 0.008);
    press_in(shirt, wearer(throat.points.size(), "neck"), skin, &throat);
    CHECK(throat.points[middle].z > 0.007, "a collar never deforms the neck");
}

Bitmap black(int size) {
    Bitmap b;
    b.width = b.height = size;
    b.rgba.assign(size_t(size * size) * 4, 255);
    return b;
}

void test_fringe() {
    ObjMesh beard;
    const Sheet s = flat(10, 0);
    beard.points = s.points;
    for (const V3 &p : s.points) beard.uvs.push_back({ { float(p.x / 0.1), float(p.y / 0.1) } });
    beard.groups["beard"] = s.quads;
    Bitmap b = black(100);
    fray(beard, 0.02, &b);
    const auto alpha = [&](int x, int y) { return b.rgba[size_t(y * 100 + x) * 4 + 3]; };
    CHECK(alpha(50, 50) == 255, "the middle is whole");
    std::set<int> depths;
    for (int x = 30; x < 70; ++x) { int y = 0; while (y < 50 && alpha(x, y) < 128) ++y; depths.insert(y); }
    CHECK(alpha(50, 0) < 40 && depths.size() > 4, "strands end each at a place of their own, %zu", depths.size());
    Bitmap narrow = black(100);
    fray(beard, 1.0, &narrow);
    CHECK(narrow.rgba[(50 * 100 + 50) * 4 + 3] > 200, "a narrow moustache is not frayed away");
}

void test_backs() {
    daimodel::TriMesh m;
    const Sheet s = flat(40, 0);
    m.pos = s.points;
    m.nrm.assign(m.pos.size(), v3(0, 0, 1));
    m.morphs.push_back({ "smile", { 0, 5, 800 }, { v3(1, 0, 0), v3(2, 0, 0), v3(3, 0, 0) }, { v3(0, 0, 0), v3(0, 0, 0), v3(0, 0, 0) } });
    for (const Quad &q : s.quads) m.idx.insert(m.idx.end(), { q.v[0], q.v[1], q.v[2], q.v[0], q.v[2], q.v[3] });
    const size_t front = m.triangle_count(), points = m.pos.size();
    add_backs(Backs::HEMS, &m);
    CHECK(m.triangle_count() > front && m.triangle_count() < 2 * front, "only the hem gets an inner side");
    CHECK(m.nrm.back().z < 0, "which looks inward");
    bool rising = true;
    for (size_t i = 1; i < m.morphs[0].at.size(); ++i) rising = rising && m.morphs[0].at[i] > m.morphs[0].at[i - 1];
    CHECK(rising && m.morphs[0].at.size() == 5 && m.pos[m.morphs[0].at[3]].x == 0 && m.morphs[0].at[3] >= points, "and follows the face");
    const size_t half = daimodel::coarser(m, m.triangle_count() / 2).triangle_count();
    CHECK(half * 4 > m.triangle_count(), "further off front and back are both still there: %zu of %zu", half, m.triangle_count());
}

bool person(const char *text, Person *out, Outfit *outfit, std::string *err) {
    daijson::Document doc;
    err->clear();
    *out = Person();
    *outfit = Outfit();
    const std::string json = text;
    if (!doc.parse(json.c_str(), json.size(), err)) return false;
    return read_person(*doc.root(), out, err) && read_outfit(*doc.root(), out->build, outfit, err);
}

void test_recipe() {
    Person p, q;
    Outfit o;
    std::string err;
    CHECK(person("{}", &p, &o, &err), "an empty person is a person: %s", err.c_str());
    unsigned worn = 0;
    for (const Choice &c : o.clothes) worn |= c.item->dresses;
    CHECK((worn & WHOLE) == WHOLE && !o.notes.empty(), "nobody is left bare, and the report says so");
    CHECK(!person("{\"age\":12}", &p, &o, &err) && err.find("adults") != std::string::npos, "only adults: %s", err.c_str());
    CHECK(!person("{\"face\":{\"nose_with\":1}}", &p, &o, &err) && err.find("nose_width") != std::string::npos, "%s", err.c_str());
    CHECK(!person("{\"clothes\":[\"boot\"]}", &p, &o, &err) && err.find("boots") != std::string::npos, "%s", err.c_str());
    CHECK(!person("{\"sweat\":3}", &p, &o, &err), "sweat is 0..1");
    CHECK(person("{\"clothes\":[\"overall_orange\"]}", &p, &o, &err) && o.clothes.size() && o.clothes.back().coloured, "a colour behind the name");

    CHECK(person("{\"seed\":7,\"face\":{\"jaw\":0.9}}", &p, &o, &err) && person("{\"seed\":7,\"face\":{\"jaw\":0.9}}", &q, &o, &err), "%s", err.c_str());
    bool same = p.fine.size() == q.fine.size() && p.fine.size() > 20;
    int jaws = 0;
    for (size_t i = 0; same && i < p.fine.size(); ++i) { same = p.fine[i].second == q.fine[i].second; jaws += std::string(p.fine[i].first->name) == "jaw"; }
    CHECK(same && jaws == 1 && p.fine[0].second == 0.9, "a seed gives the same face again and leaves alone what is said");
    CHECK(person("{\"seed\":8}", &q, &o, &err) && q.fine.back().second != p.fine.back().second, "another seed, another face");
}

void test_catalogue() {
    std::set<std::string> names;
    for (const Item &item : catalogue()) {
        CHECK(names.insert(std::string(kind_name(item.kind)) + "/" + item.name).second, "%s is listed twice", item.name);
        CHECK(find_published(item.archive) != nullptr, "%s comes from an unknown archive", item.name);
    }
    CHECK(names.size() > 100, "%zu things to choose from", names.size());
}

}  // namespace

int main() {
    test_pack();
    test_garment();
    test_layers();
    test_fringe();
    test_backs();
    test_recipe();
    test_catalogue();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
