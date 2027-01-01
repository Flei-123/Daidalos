// The people kit without its downloads: a body of one square whose files are written
// here. Sliders, clothes that follow, layers, collars, beards, and what a recipe may say.

#include "human/backs.hpp"
#include "human/body.hpp"
#include "human/catalogue.hpp"
#include "human/complexion.hpp"
#include "human/describe.hpp"
#include "human/fringe.hpp"
#include "human/garment.hpp"
#include "human/layers.hpp"
#include "human/outfit.hpp"
#include "human/pack_build.hpp"
#include "human/painting.hpp"
#include "human/posture.hpp"
#include "human/sliders.hpp"
#include "human/wearing.hpp"
#include "modelling/levels.hpp"

#include <algorithm>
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
            s.grips.push_back({ { { uint16_t(0), 1.0f } } });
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
    b.points.assign(points, v3(0.1, 0.1, -0.5));
    b.rig.published = { v3(0.1, 0.1, -5) };        /* far behind the sheets */
    b.rig.skeleton.joints[0].name = bone;
    b.rig.house = { { { uint8_t(0), 1.0f } }, { { uint8_t(0), 1.0f } } };
    b.rig.grips.assign(points, Grip{ { { uint16_t(0), 1.0f } } });
    return b;
}

void test_layers() {
    const std::vector<V3> skin(1, v3(0, 0, 1));
    Sheet shirt = flat(20, 0);
    const Body somebody = wearer(shirt.points.size(), "chest");
    const size_t middle = 10 * 21 + 10, edge = 10 * 21 + 1;
    Sheet inner = flat(20, 0.008);
    shirt.grips[middle] = { { { uint16_t(0), 0.5f }, { uint16_t(1), 0.5f } } };
    wear_over(somebody, &shirt, &inner);
    CHECK(inner.grips[middle].bones.size() == 2, "and then moves with what lies over it");
    Sheet flared = flat(20, 0.06), shoe = flat(20, 0.008), hem = flat(20, 0);
    wear_over(somebody, &shirt, &flared);
    CHECK(flared.points[middle].z < 0, "however far it stands off: %g", flared.points[middle].z);
    shoe.stiff = true;
    wear_over(somebody, &hem, &shoe);
    CHECK(shoe.points[middle].z == 0.008 && hem.points[middle].z > 0.012, "a hem falls over a shoe: %g over %g", hem.points[middle].z, shoe.points[middle].z);
    CHECK(inner.points[middle].z < 0, "what sticks out goes under: %g", inner.points[middle].z);
    const size_t before = inner.quads.size();
    inner.sight = SKIN_MARGIN;
    drop_buried(&inner);
    CHECK(inner.quads.size() < before, "what lies buried is left out");

    Body tight = somebody;
    tight.points.assign(tight.points.size(), v3(0.1, 0.1, -0.002));
    Sheet suit = flat(20, 0), hood = flat(20, 0.001);
    wear_over(tight, &suit, &hood);
    CHECK(hood.points[middle].z > -0.002 && suit.points[middle].z > hood.points[middle].z, "a hood under a tight suit stays off the skin: %g under %g",
          hood.points[middle].z, suit.points[middle].z);
    Sheet cut = flat(20, 0);
    const Quad button = { { 0, 1, 22, 21 }, { 0, 1, 22, 21 } };
    cut.quads.erase(std::remove_if(cut.quads.begin(), cut.quads.end(), [](const Quad &q) { const int row = q.v[0] / 21; return row == 1 || row == 2; }), cut.quads.end());
    cut.quads.erase(cut.quads.begin() + 3, cut.quads.begin() + 20);
    const size_t left = cut.quads.size();
    drop_shreds(flat(20, 0), &cut);
    CHECK(cut.quads.size() == left - 3, "a shred of three faces goes, the piece stays: %zu of %zu", cut.quads.size(), left);
    Sheet alone = flat(20, 0);
    alone.quads = { button };
    const Sheet same = alone;
    drop_shreds(same, &alone);
    CHECK(alone.quads.size() == 1, "a button stays");
    Sheet hair = flat(20, 0);
    const size_t broad = hair.quads.size();
    for (int i = 0; i <= 10; ++i)       // a thread 2 mm wide and 10 cm long above it
        for (double side : { 0.0, 0.002 }) hair.points.push_back(v3(i * 0.01, 0.1 + side, 0.002));
    for (uint16_t p = 21 * 21; p < 21 * 21 + 20; p = uint16_t(p + 2)) {
        const std::array<uint16_t, 4> q = { { p, uint16_t(p + 2), uint16_t(p + 3), uint16_t(p + 1) } };
        hair.quads.push_back({ q, q });
    }
    drop_threads(&hair);
    CHECK(hair.quads.size() == broad, "a thread goes, the hair stays: %zu of %zu", hair.quads.size(), broad);

    Sheet belly = flat(20, 0.02);
    press_in(shirt, wearer(belly.points.size(), "chest"), skin, &belly);
    CHECK(belly.points[middle].z < 0, "a belly stays under the shirt");
    CHECK(belly.points[edge].z > 0.019, "what stands well clear of a hem is seen there and stays");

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

/* A square from the arm (left) to the fingers (right), and what its pixel at `x` shows. */
Bitmap strip(int arm, int palm) {
    Bitmap out;
    out.width = out.height = 64;
    for (int i = 0; i < 64 * 64; ++i) {
        const uint8_t v = uint8_t(i % 64 < 16 ? arm : palm);
        out.rgba.insert(out.rgba.end(), { v, uint8_t(v * 0.7), uint8_t(v * 0.5), 255 });
    }
    return out;
}
int red(const Bitmap &b, int x) { return b.rgba[size_t(32 * 64 + x) * 4]; }

ObjMesh square() {
    ObjMesh out;
    out.points = { v3(0, 0, 0), v3(1, 0, -1), v3(1, 1, -1), v3(0, 1, 0) };
    out.uvs = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    Quad q;
    for (size_t k = 0; k < 4; ++k) { q.v[k] = uint16_t(k); q.uv[k] = uint16_t(k); }
    out.groups["body"] = { q };
    return out;
}

void test_palms() {
    const std::vector<double> held = { 0, 1, 1, 0 };
    Bitmap dark = strip(110, 235), pale = strip(225, 240);
    calm_palms(square(), held, &dark);
    calm_palms(square(), held, &pale);
    CHECK(red(dark, 62) > red(dark, 1) && red(dark, 62) < 1.35 * red(dark, 1), "a palm is a little lighter than its arm: %d beside %d", red(dark, 62), red(dark, 1));
    int step = 0;
    for (int x = 1; x < 64; ++x) step = std::max(step, std::abs(red(dark, x) - red(dark, x - 1)));
    CHECK(step < 12, "no edge at the wrist: a step of %d", step);
    CHECK(red(pale, 62) == 240, "pale skin keeps its palms: %d", red(pale, 62));
}

void test_mouth() {
    Bitmap teeth = strip(230, 230);
    shade_mouth(square(), &teeth);
    CHECK(red(teeth, 1) > 0.9 * 230, "front teeth keep their colour: %d", red(teeth, 1));
    CHECK(red(teeth, 62) < 0.5 * 230 && red(teeth, 62) > 0.2 * 230, "back teeth lie in shade: %d", red(teeth, 62));
}

void test_complexion() {
    daimodel::Skeleton eyes;
    eyes.joints = { { "eye_l", -1, v3(-0.5, 0.5, 0), 0.01 }, { "eye_r", -1, v3(1.5, 0.5, 0), 0.01 } };
    Bitmap skin = strip(180, 180);
    flush_face(square(), eyes, &skin);
    bool redder = false, changed = false;
    for (size_t i = 0; i + 3 < skin.rgba.size(); i += 4) {
        changed = changed || skin.rgba[i] != 180 || skin.rgba[i + 1] != 180;
        redder = redder || skin.rgba[i] > skin.rgba[i + 1] + 2;
    }
    CHECK(changed && redder, "a face is not one colour");
}

const daimodel::Clip *standing_of(unsigned seed, daimodel::Recipe &out) {
    Figure figure;
    figure.seed = seed;
    for (const char *name : { "hips", "spine", "chest", "head" })
        out.skeleton.joints.push_back({ name, out.skeleton.joints.empty() ? -1 : 0, v3(0, 1, 0), 0.1 });
    for (const char *name : { "thigh", "knee", "ankle", "clavicle", "shoulder", "elbow", "wrist" }) {
        out.skeleton.joints.push_back({ std::string(name) + "_l", 0, v3(-0.2, 1, 0), 0.1 });
        out.skeleton.joints.push_back({ std::string(name) + "_r", 0, v3(0.2, 1, 0), 0.1 });
    }
    std::string why;
    CHECK(add_standing(figure, 0, out, &why), "%s", why.c_str());
    return out.clips.empty() ? nullptr : &out.clips.front();
}

std::vector<float> turns_of(const daimodel::Recipe &r, const daimodel::Clip &c, const char *joint) {
    for (const daimodel::Track &t : c.tracks)
        if (t.joint == r.skeleton.find(joint)) return t.values;
    return {};
}

void test_posture() {
    daimodel::Recipe a, again, other;
    const daimodel::Clip *first = standing_of(7, a), *second = standing_of(7, again), *third = standing_of(8, other);
    if (!first || !second || !third) { CHECK(false, "a person without a pose of their own gets one"); return; }
    CHECK(first->name == "stand", "under the name films ask for");
    CHECK(turns_of(a, *first, "elbow_l") != turns_of(a, *first, "elbow_r"), "the arms are not mirror images");
    CHECK(turns_of(a, *first, "elbow_l") == turns_of(again, *second, "elbow_l"), "the same person stands the same way");
    CHECK(turns_of(a, *first, "elbow_l") != turns_of(other, *third, "elbow_l"), "another person stands another way");
    std::string why;
    CHECK(add_standing(Figure(), 0, a, &why) && a.clips.size() == 1, "a recipe's own stand stays");
}

void test_catalogue() {
    std::set<std::string> names;
    for (const Item &item : catalogue()) {
        CHECK(names.insert(std::string(kind_name(item.kind)) + "/" + item.name).second, "%s is listed twice", item.name);
        CHECK(!item.archive || find_published(item.archive) != nullptr, "%s comes from an unknown archive", item.name);
    }
    CHECK(names.size() > 100, "%zu things to choose from", names.size());
}

}  // namespace

bool says(const std::string &human, const char *part) { return human.find(part) != std::string::npos; }

void test_describe() {
    const Description granny = describe("An old woman with a white bun, glasses and a green sweater");
    for (const char *part : { "\"age\":72", "\"gender\":\"female\"", "\"hair\":\"bun\"", "\"hair_color\":\"white\"",
                              "\"clothes\":[\"glasses\",\"sweater_green\"]" })
        CHECK(says(granny.human, part), "%s lacks %s", granny.human.c_str(), part);
    CHECK(granny.ignored.empty(), "all words understood");

    const Description german = describe("Eine junge Asiatin mit rotem T-Shirt");  // english: ok
    CHECK(says(german.human, "\"gender\":\"female\"") && says(german.human, "\"ancestry\":\"asian\""), "%s", german.human.c_str());
    CHECK(says(german.human, "tshirt_female_red"), "the cut for women: %s", german.human.c_str());

    CHECK(says(describe("a bald soldier, 30 years old").human, "\"age\":30"), "a number beats the word old");
    CHECK(says(describe("a man with short grey hair").human, "short04"), "short before hair is its length");
    CHECK(!says(describe("a man with short grey hair").human, "height"), "... not the man's height");
    CHECK(describe("a pirate").ignored.size() == 1, "an unknown word is reported");
    CHECK(describe("a tall man").human == describe("A tall man.").human, "the same sentence, the same person");
    CHECK(describe("a tall man").human != describe("a tall woman").human, "another sentence, another person");
}

int main() {
    test_pack();
    test_garment();
    test_layers();
    test_fringe();
    test_backs();
    test_recipe();
    test_palms();
    test_mouth();
    test_complexion();
    test_posture();
    test_catalogue();
    test_describe();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
