#include "headwear.hpp"

#include "skull.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>
#include <cmath>

namespace daihuman {

using namespace daimodel;

namespace {

const double PI = 3.14159265358979323846;
const int AROUND = 72, LEVELS = 61;        /* the table of the stretched skin */
const double LOWEST = -PI / 3;
const double NAPE = -0.6;                  /* radians: further down a rim would creep in under the back of the head */
const int DOME = 14;                       /* rows from the last step of a profile to the crown */
const double RULER = 10;                   /* offsets of a garment count in decimetres */

/* A step of the profile: metres above the line, metres off the skin, share of the peak. */
struct Step { double up, off, peak; };

struct Cut {
    const char *name;
    double front, back;                    /* the line, in shares of the way from the eyes to the crown */
    int    stretch;                        /* rounds of evening out: wool follows a head */
    int    polish;                         /* rounds more that may cut into it: a shell is smooth and stands off */
    std::vector<Step> profile;             /* lining from the top down, rim, outside up */
    double slack;                          /* metres more at the crown */
    double peak, brim, ridge;              /* metres: over the eyes, all around, along the middle */
    V3     colour;
    bool   knitted;
};

const std::vector<Cut> &cuts() {
    static const std::vector<Cut> all = {
        { "beanie", 0.5, -0.45, 40, 0,
          { { 0.035, 0.007, 0 }, { 0.012, 0.007, 0 }, { 0.002, 0.0075, 0 }, { 0, 0.011, 0 }, { 0.003, 0.0155, 0 }, { 0.012, 0.0165, 0 },
            { 0.026, 0.0168, 0 }, { 0.04, 0.0165, 0 }, { 0.047, 0.015, 0 }, { 0.049, 0.0125, 0 }, { 0.0485, 0.0105, 0 }, { 0.058, 0.0105, 0 } },
          0.012, 0, 0, 0, v3(0.13, 0.14, 0.16), true },
        { "hard_hat", 0.62, 0.02, 60, 160,
          { { 0.05, 0.02, 0 }, { 0.02, 0.02, 0 }, { 0.001, 0.02, 0.1 }, { -0.001, 0.0215, 0.95 }, { 0.0005, 0.023, 1 }, { 0.003, 0.0235, 0.95 },
            { 0.007, 0.024, 0.3 }, { 0.012, 0.0245, 0.06 }, { 0.02, 0.0245, 0 } },
          0.001, 0.05, 0.007, 0.003, v3(0.85, 0.62, 0.08), false },
    };
    return all;
}

/* The skin above the line, stretched like wool over ears and hollows. */
class Stretched {
public:
    Stretched(const Skull &skull, const Cut &cut) : skull_(skull), far_(size_t(AROUND * LEVELS)), line_(size_t(AROUND)) {
        daipar::for_rows(int(far_.size()), [&](int i) {
            const V3 way = direction({ 2 * PI * (i % AROUND) / AROUND, level(i / AROUND) });
            far_[size_t(i)] = cut.peak > 0 ? skull.skin(way) : skull.with_ears(way);       /* a shell sits above the ears */
        }, 16);
        find_line(cut);
        const std::vector<double> skin = far_;
        for (int round = 0; round < cut.stretch; ++round) even_out(&skin);
        for (int round = 0; round < cut.polish; ++round) even_out(nullptr);
    }

    double line(int around) const { return line_[size_t(around % AROUND)]; }

    double far(int around, double up) const {
        const double at = std::max(0.0, std::min(double(LEVELS - 1), (up - LOWEST) / (0.5 * PI - LOWEST) * (LEVELS - 1)));
        const int below = std::min(LEVELS - 2, int(at));
        return cell(far_, around, below) + (at - below) * (cell(far_, around, below + 1) - cell(far_, around, below));
    }

private:
    static double level(int l) { return LOWEST + (0.5 * PI - LOWEST) * l / (LEVELS - 1); }
    static double cell(const std::vector<double> &of, int around, int l) { return of[size_t(l * AROUND + (around + AROUND) % AROUND)]; }

    /* How far a place lies above the slanted plane that cuts the head. */
    double above(const Cut &cut, int around, int l) const {
        const double high = skull_.crown() - skull_.eyes(), deep = cell(far_, 0, LEVELS / 2);
        const V3 p = skull_.at({ 2 * PI * around / AROUND, level(l) }, cell(far_, around, l));
        const double forward = std::max(0.0, std::min(1.0, 0.5 + 0.5 * (p.z - skull_.middle().z) / deep));
        return p.y - skull_.eyes() - high * (cut.back + (cut.front - cut.back) * forward);
    }

    void find_line(const Cut &cut) {
        for (int a = 0; a < AROUND; ++a) {
            int l = LEVELS - 1;
            while (l > 1 && level(l - 1) > NAPE && above(cut, a, l - 1) > 0) --l;
            const double over = above(cut, a, l), under = above(cut, a, l - 1);
            line_[size_t(a)] = level(l) - (level(l) - level(l - 1)) * std::min(1.0, over / std::max(1e-9, over - under));
        }
    }

    /* Never below `skin` where the cap is worn. */
    void even_out(const std::vector<double> *skin) {
        const std::vector<double> before = far_;
        for (int l = 0; l < LEVELS; ++l)
            for (int a = 0; a < AROUND; ++a) {
                const int up = std::min(l + 1, LEVELS - 1), down = std::max(l - 1, 0);
                const double mean = 0.25 * (cell(before, a - 1, l) + cell(before, a + 1, l) + cell(before, a, up) + cell(before, a, down));
                const bool worn = skin && level(l) > line_[size_t(a)] - (level(1) - level(0));
                far_[size_t(l * AROUND + a)] = worn ? std::max(mean, cell(*skin, a, l)) : mean;
            }
    }

    const Skull &skull_;
    std::vector<double> far_, line_;
};

struct Row { double share = 0; Step step{ 0, 0, 0 }; };        /* share of the way to the crown */

std::vector<Row> rows_of(const Cut &cut) {
    std::vector<Row> out;
    for (const Step &s : cut.profile) out.push_back({ 0, s });
    for (int i = 1; i < DOME; ++i) out.push_back({ double(i) / DOME, cut.profile.back() });
    return out;
}

V3 place(const Skull &skull, const Stretched &skin, const Cut &cut, const Row &row, int a) {
    const double around = 2 * PI * a / AROUND, line = skin.line(a);
    const double start = line + row.step.up / skin.far(a, line), up = start + (0.5 * PI - start) * row.share;
    const double loose = std::sin(0.5 * PI * row.share), far = skin.far(a, up) + row.step.off + cut.slack * loose * loose;
    V3 p = skull.at({ around, up }, far);
    const double beside = (p.x - skull.middle().x) / 0.025, ridge = cut.ridge * std::exp(-beside * beside) * std::min(1.0, row.share * 5);
    const double front = std::max(0.0, std::cos(around)), reach = cut.brim + cut.peak * front * front;
    p = add(p, mul(direction({ around, up }), ridge));
    return add(p, mul(direction({ around, -0.25 }), row.step.peak * reach));
}

/* Rows of points around the head and one on the crown; the seam is at the back. */
void lay_out(const Skull &skull, const Stretched &skin, const Cut &cut, ObjMesh *out) {
    const std::vector<Row> rows = rows_of(cut);
    const int columns = AROUND + 1;                /* of the picture: the seam has two sides */
    double crown = 0;
    for (const Row &row : rows)
        for (int c = 0; c < columns; ++c) {
            const int a = (c + AROUND / 2) % AROUND;
            const size_t r = size_t(&row - rows.data());
            if (c < AROUND) out->points.push_back(place(skull, skin, cut, row, a));
            if (c < AROUND && r + 1 == rows.size()) crown += out->points.back().y / AROUND;
            out->uvs.push_back({ { float(double(c) / AROUND), float(1 - double(r) / double(rows.size())) } });
        }
    const uint16_t top = uint16_t(out->points.size()), top_uv = uint16_t(out->uvs.size());
    out->points.push_back(v3(skull.middle().x, std::max(crown, skull.at({ 0, 0.5 * PI }, skin.far(0, 0.5 * PI) + cut.profile.back().off + cut.slack).y), skull.middle().z));
    out->uvs.push_back({ { 0.5f, 0.0f } });
    std::vector<Quad> &quads = out->groups["headwear"];
    for (int r = 0; r < int(rows.size()); ++r)
        for (int c = 0; c < AROUND; ++c) {
            const auto point = [&](int row, int column) { return uint16_t(row * AROUND + column % AROUND); };
            const auto uv = [&](int row, int column) { return uint16_t(row * columns + column); };
            if (r + 1 == int(rows.size())) quads.push_back({ { { point(r, c), point(r, c + 1), top, top } }, { { uv(r, c), uv(r, c + 1), top_uv, top_uv } } });
            else quads.push_back({ { { point(r, c), point(r, c + 1), point(r + 1, c + 1), point(r + 1, c) } }, { { uv(r, c), uv(r, c + 1), uv(r + 1, c + 1), uv(r + 1, c) } } });
        }
}

} // namespace

bool make_headwear(const Body &body, const std::string &name, Garment *out, std::string *err) {
    const auto cut = std::find_if(cuts().begin(), cuts().end(), [&](const Cut &c) { return name == c.name; });
    if (cut == cuts().end()) return fail(err, "no headwear is cut like " + name);
    const Skull skull(body);
    lay_out(skull, Stretched(skull, *cut), *cut, &out->mesh);
    /* All of it hangs on the crown: a raised brow or a bent neck does not pull at a cap. */
    for (const V3 &p : out->mesh.points) {
        Anchor a;
        a.point.fill(skull.top());
        a.off = mul(sub(p, body.points[skull.top()]), RULER);
        out->anchors.push_back(a);
    }
    out->covers.assign(body.points.size(), false);
    out->look.tint = cut->colour;
    out->look.knitted = cut->knitted;
    return true;
}

} // namespace daihuman
