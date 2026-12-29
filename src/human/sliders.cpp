// The arithmetic of the large sliders: a body is a sum of extremes ("an old,
// muscular, light man"), each weighted with the product of how much the person is
// all of these. The method is the one published with Anny (arXiv 2511.03589).
#include "sliders.hpp"

#include "names.hpp"

#include <algorithm>
#include <set>
#include <cmath>

namespace daihuman {

using daimodel::Json;
using daimodel::fail;

namespace {

struct Share { const char *name; double amount; };
using Shares = std::vector<Share>;

const double YOUNG = 25;       /* years at which the young shapes are full */
const double OWN_FACE = 0.45;       /* how far a seed moves a slider at most */
const double FAR = 1.5;        /* creatures may go this far beyond a slider's end */

double between(double v, double lo, double hi) { return std::max(lo, std::min(hi, v)); }

Shares three(double v, const char *least, const char *middle, const char *most) {
    return { { least, std::max(0.0, 1 - v * 2) }, { middle, 1 - std::fabs(v * 2 - 1) }, { most, std::max(0.0, v * 2 - 1) } };
}

/* The middle of these is the body itself, so only the way off it counts. */
Shares two(double v, const char *least, const char *most) {
    return { { least, std::max(0.0, 1 - v * 2) }, { most, std::max(0.0, v * 2 - 1) } };
}

/* How much a person is of each of the extremes the body shapes were modelled for. */
struct Mixture {
    Shares gender, age, muscle, weight;
    explicit Mixture(const Build &b) {
        const double old = between((b.age - YOUNG) / (OLDEST - YOUNG), 0, 1);
        gender = { { "female", 1 - b.male }, { "male", b.male } };
        age = { { "young", 1 - old }, { "old", old } };
        muscle = three(b.muscle, "minmuscle", "averagemuscle", "maxmuscle");
        weight = three(b.weight, "minweight", "averageweight", "maxweight");
    }
};

/* Every combination of one share of each list, multiplied. */
void combine(const Pack &pack, const std::string &name, double amount, const std::vector<Shares> &lists, size_t depth,
             std::vector<Pull> *out) {
    if (amount <= 0) return;
    if (depth == lists.size()) {
        if (const Shape *shape = pack.shape(name)) out->push_back({ shape, amount });
        return;
    }
    const char *join = name.empty() || name.back() == '/' ? "" : "-";
    for (const Share &s : lists[depth]) combine(pack, name + join + s.name, amount * s.amount, lists, depth + 1, out);
}

void pull_fine(const Pack &pack, const char *pattern, double amount, std::vector<Pull> *out) {
    const std::string name = pattern;
    const size_t side = name.find('@');
    for (const char *replaced : { "l", "r" }) {
        const std::string full = side == std::string::npos ? name : name.substr(0, side) + replaced + name.substr(side + 1);
        if (const Shape *shape = pack.shape(full)) out->push_back({ shape, amount });
        if (side == std::string::npos) return;
    }
}

bool read_gender(const Json &human, Build *out, std::string *err) {
    const Json *v = human.get("gender");
    if (!v) return true;
    if (v->type == Json::NUMBER && v->number >= 0 && v->number <= 1) { out->male = v->number; return true; }
    if (std::string(v->string()) == "male") { out->male = 1; return true; }
    if (std::string(v->string()) == "female") { out->male = 0; return true; }
    return fail(err, "human.gender is \"male\", \"female\" or a number between them, 0 = female, 1 = male");
}

bool read_ancestry(const Json &human, Build *out, std::string *err) {
    const Json *v = human.get("ancestry");
    if (!v) return true;
    out->african = out->asian = out->european = 0;
    const std::vector<std::string> known = { "african", "asian", "european" };
    double *const slots[] = { &out->african, &out->asian, &out->european };
    const auto set = [&](const std::string &name, double amount) {
        for (size_t i = 0; i < known.size(); ++i)
            if (known[i] == name) { *slots[i] = std::max(0.0, amount); return true; }
        return fail(err, unknown_name("ancestry", name, known));
    };
    if (v->type == Json::STRING) return set(v->str, 1);
    for (const daijson::Member &m : v->members) if (!set(m.key, m.value->num())) return false;
    if (out->african + out->asian + out->european <= 0) return fail(err, "human.ancestry needs an amount above 0");
    return true;
}

bool read_fine(const Json &human, const char *group, const std::vector<Slider> &table, Person *out, std::string *err) {
    const Json *values = human.get(group);
    if (!values) return true;
    if (values->type != Json::OBJECT) return fail(err, std::string("human.") + group + " is an object of slider: number");
    for (const daijson::Member &m : values->members) {
        const auto found = std::find_if(table.begin(), table.end(), [&](const Slider &s) { return m.key == s.name; });
        if (found == table.end()) {
            std::vector<std::string> known;
            for (const Slider &s : table) known.push_back(s.name);
            return fail(err, unknown_name(std::string(group) + " slider", m.key, known));
        }
        if (m.value->type != Json::NUMBER) return fail(err, "human." + std::string(group) + "." + m.key + " is a number");
        out->fine.push_back({ &*found, between(m.value->number, found->low() * FAR, FAR) });
    }
    return true;
}

/* Features that would make a face look cross or sad for life. */
const std::set<std::string> LOOKS_LIKE_A_MOOD = { "brow_angle", "mouth_corners", "eye_open", "eye_open_inner", "eye_open_outer", "eye_slant", "brow_ridge" };

/* Nobody has the average face: every slider a recipe says nothing about gets a little
 * of its own, out of "seed". */
bool read_seed(const Json &human, Person *out, std::string *err) {
    const Json *v = human.get("seed");
    if (!v) return true;
    if (v->type != Json::NUMBER || v->number < 0 || v->number > 4e9) return fail(err, "human.seed is a whole number, 0 or more");
    uint32_t state = uint32_t(v->number) * 2654435761u + 1;
    for (const Slider &s : face_sliders()) {
        for (int turn = 0; turn < 3; ++turn) { state ^= state << 13; state ^= state >> 17; state ^= state << 5; }
        if (!*s.less || LOOKS_LIKE_A_MOOD.count(s.name)) continue;       /* a hump or a cleft is not for everybody */
        const bool said = std::any_of(out->fine.begin(), out->fine.end(), [&](const auto &f) { return f.first == &s; });
        if (!said) out->fine.push_back({ &s, OWN_FACE * ((state >> 8) / 8388608.0 - 1) });
    }
    return true;
}

} // namespace

bool read_share(const Json &human, const char *key, double *out, std::string *err) {
    const Json *v = human.get(key);
    if (!v) return true;
    if (v->type != Json::NUMBER || v->number < 0 || v->number > 1) return fail(err, std::string("human.") + key + " is a number 0..1, 0.5 is average");
    *out = v->number;
    return true;
}

bool read_person(const Json &human, Person *out, std::string *err) {
    Build &b = out->build;
    b.age = daimodel::number(human, "age", b.age);
    if (b.age < YOUNGEST || b.age > OLDEST) return fail(err, "human.age is 18..90, people from the kit are adults");
    b.height = daimodel::number(human, "height", b.height);
    if (b.height != 0 && (b.height < 1.2 || b.height > 2.6)) return fail(err, "human.height is 1.2..2.6 metres");
    return read_gender(human, &b, err) && read_ancestry(human, &b, err) && read_share(human, "muscle", &b.muscle, err) &&
           read_share(human, "weight", &b.weight, err) && read_share(human, "proportions", &b.proportions, err) &&
           read_share(human, "bust", &b.bust, err) && read_fine(human, "face", face_sliders(), out, err) && read_seed(human, out, err) &&
           read_fine(human, "body", body_sliders(), out, err) && read_fine(human, "creature", creature_sliders(), out, err);
}

std::vector<Pull> pulls_of(const Pack &pack, const Person &person) {
    const Build &b = person.build;
    const Mixture m(b);
    const double all = b.african + b.asian + b.european;
    const Shares ancestry = { { "african", b.african / all }, { "asian", b.asian / all }, { "caucasian", b.european / all } };
    std::vector<Pull> out;
    combine(pack, "macrodetails/", 1, { ancestry, m.gender, m.age }, 0, &out);
    combine(pack, "macrodetails/universal", 1, { m.gender, m.age, m.muscle, m.weight }, 0, &out);
    combine(pack, "macrodetails/proportions/", 1,
            { m.gender, m.age, m.muscle, m.weight, two(b.proportions, "uncommonproportions", "idealproportions") }, 0, &out);
    combine(pack, "breast/", 1, { m.gender, m.age, m.muscle, m.weight, two(b.bust, "mincup", "maxcup"), { { "averagefirmness", 1 } } }, 0, &out);
    for (const auto &fine : person.fine)
        pull_fine(pack, fine.second < 0 ? fine.first->less : fine.first->more, std::fabs(fine.second), &out);
    return out;
}

std::vector<Pull> height_pulls(const Pack &pack, const Build &build, bool taller) {
    const Mixture m(build);
    std::vector<Pull> out;
    combine(pack, "macrodetails/height/", 1, { m.gender, m.age, m.muscle, m.weight, { { taller ? "maxheight" : "minheight", 1 } } }, 0, &out);
    return out;
}

} // namespace daihuman
