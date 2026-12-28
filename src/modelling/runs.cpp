#include "runs.hpp"

#include "form.hpp"
#include "noise.hpp"

#include "dai_parallel.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace daimodel {

namespace {

const double kStep = 0.012;               /* metres from one point of a trail to the next */
const double kCell = 0.03;
const double kStartsWithin = 0.012;       /* of a joint or an edge */
const double kTooFlat = 0.12;             /* slope on which nothing runs */
const double kOverhang = -0.55;           /* normal.y below which it drips off */
const double kSameSide = 0.3;             /* cosine: a trail does not show on the back of a sheet */
const double kEdgeShare = 0.35;           /* of the edges that let go of water; joints all do */
const double kFaintest = 0.05;
const int    kMostSamples = 400000;
const double kSamplesPerArea = 150000;    /* a square metre; few lie in the narrow band under a joint */
const int    kRow = 256;                  /* samples one thread takes at a time */

V3 downhill(V3 normal) { return sub(v3(0, -1, 0), mul(normal, -normal.y)); }

uint64_t cell_key(int x, int y, int z) {
    return (uint64_t(uint32_t(x) & 0x1fffff) << 42) | (uint64_t(uint32_t(y) & 0x1fffff) << 21) | (uint32_t(z) & 0x1fffff);
}

int cell_of(double v, double size) { return int(std::floor(v / size)); }

uint64_t key_at(V3 p, double size) { return cell_key(cell_of(p.x, size), cell_of(p.y, size), cell_of(p.z, size)); }

/* Points spread evenly over the area of a mesh, the same ones every time. */
class AreaSampler {
public:
    explicit AreaSampler(const TriMesh &m) : m_(m) {
        for (size_t t = 0; t < m.triangle_count(); ++t) {
            area_ += 0.5 * length(face_normal(m, t));
            up_to_.push_back(area_);
        }
    }
    double area() const { return area_; }
    void point(uint32_t i, V3 *p, V3 *n) const {
        const auto draw = [&](int use) { return hash01(hash3(int(i), use, 0, 1u)); };
        const size_t t = std::min<size_t>(std::lower_bound(up_to_.begin(), up_to_.end(), draw(0) * area_) - up_to_.begin(), up_to_.size() - 1);
        const double r = std::sqrt(draw(1)), v = draw(2) * r, u = r - v;
        const uint32_t *tri = &m_.idx[t * 3];
        *p = add(mul(m_.pos[tri[0]], 1 - u - v), add(mul(m_.pos[tri[1]], u), mul(m_.pos[tri[2]], v)));
        *n = normalise(face_normal(m_, t));
    }

private:
    const TriMesh &m_;
    double area_ = 0;
    std::vector<double> up_to_;
};

} // namespace

double Luck::at(V3 p) const {
    return 1 - uneven + 2 * uneven * smoothstep(0.35, 0.68, 0.5 + fbm(mul(p, 1 / patch), 3, seed + 311u));
}

bool RunStyle::operator<(const RunStyle &o) const {
    return std::tie(length, width, spacing, wander, seed, luck.uneven, luck.patch, luck.seed) <
           std::tie(o.length, o.width, o.spacing, o.wander, o.seed, o.luck.uneven, o.luck.patch, o.luck.seed);
}

std::vector<Spring> find_springs(const Form &form) {
    if (form.mesh().empty()) return {};
    const AreaSampler sampler(form.mesh());
    const int rows = std::max(1, int(std::min(double(kMostSamples), kSamplesPerArea * sampler.area()) / kRow));
    std::vector<std::vector<Spring>> found(rows);
    daipar::for_rows(rows, [&](int row) {
        for (int i = row * kRow; i < (row + 1) * kRow; ++i) {
            Spring s;
            sampler.point(uint32_t(i), &s.p, &s.normal);
            if (s.normal.y < kOverhang || length(downhill(s.normal)) < kTooFlat) continue;
            const Place place = form.at(s.p, s.normal);
            s.joint = place.joint < kStartsWithin;
            if (s.joint || place.edge < kStartsWithin) found[row].push_back(s);
        }
    });
    std::vector<Spring> all;
    for (const std::vector<Spring> &row : found) all.insert(all.end(), row.begin(), row.end());
    return all;
}

Runs::Runs(const Form &form, const std::vector<Spring> &springs, const RunStyle &style) {
    std::unordered_map<uint64_t, std::vector<V3>> begun;
    const auto taken = [&](V3 p) {
        for (int i = 0; i < 27; ++i) {
            const V3 near = add(p, mul(v3(i % 3 - 1, i / 3 % 3 - 1, i / 9 - 1), style.spacing));
            const auto cell = begun.find(key_at(near, style.spacing));
            if (cell == begun.end()) continue;
            for (V3 q : cell->second) if (length(sub(q, p)) < style.spacing) return true;
        }
        return false;
    };
    /* another seed begins elsewhere in the list and so takes other springs */
    const size_t first = springs.empty() ? 0 : size_t(hash01(style.seed) * springs.size());
    for (size_t i = 0; i < springs.size(); ++i) {
        const Spring &s = springs[(first + i) % springs.size()];
        if (!s.joint && hash01(hash3(int(i), 3, 0, style.seed)) >= kEdgeShare) continue;
        if (taken(s.p)) continue;
        begun[key_at(s.p, style.spacing)].push_back(s.p);
        trace(form, style, s.p, s.normal, hash3(int(i), 4, 0, style.seed));
    }
}

void Runs::trace(const Form &form, const RunStyle &style, V3 at, V3 normal, uint32_t seed) {
    const auto draw = [&](int use) { return hash01(hash3(int(seed), use, 1, seed)); };
    const double long_one = draw(0) * draw(0);           /* most are short, a few run far */
    const double reach = style.length * (0.12 + 0.88 * long_one) * std::min(1.0, style.luck.at(at)), half = 0.5 * style.width * (0.25 + 0.75 * draw(1));
    const double full = std::min(1.0, (0.35 + 0.65 * draw(2)) * style.luck.at(at));
    if (full < kFaintest) return;
    const int steps = std::max(1, int(reach / kStep));
    const auto fades = [&](int step) { const double t = double(step) / steps; return full * (1 - t) * (1 - 0.4 * t); };
    ++count_;
    for (int step = 0; step < steps; ++step) {
        const V3 down = downhill(normal);
        if (normal.y < kOverhang || length(down) < kTooFlat) return;
        const V3 way = normalise(down), side = cross(normal, way);
        const double stray = style.wander * gradient_noise(v3(draw(3) * 100, step * kStep * 14, 0), seed);
        V3 next, there;
        if (!form.surface(add(at, mul(normalise(add(way, mul(side, stray))), kStep)), 2 * kStep, &next, &there)) return;
        if (dot(there, normal) < 0.2 || next.y > at.y) return;
        const double thinner = 1 - 0.55 * double(step) / steps;
        file({ at, next, normal, half * thinner, fades(step), fades(step + 1) });
        at = next;
        normal = there;
    }
}

void Runs::file(const Piece &piece) {
    const uint32_t index = uint32_t(pieces_.size());
    pieces_.push_back(piece);
    const double w = piece.width;
    const auto lo = [&](double a, double b) { return cell_of(std::min(a, b) - w, kCell); };
    const auto hi = [&](double a, double b) { return cell_of(std::max(a, b) + w, kCell); };
    for (int x = lo(piece.a.x, piece.b.x); x <= hi(piece.a.x, piece.b.x); ++x)
        for (int y = lo(piece.a.y, piece.b.y); y <= hi(piece.a.y, piece.b.y); ++y)
            for (int z = lo(piece.a.z, piece.b.z); z <= hi(piece.a.z, piece.b.z); ++z) cells_[cell_key(x, y, z)].push_back(index);
}

double Runs::strength(V3 p, V3 normal) const {
    const auto cell = cells_.find(key_at(p, kCell));
    if (cell == cells_.end()) return 0;
    double dry = 1;
    uint32_t last = ~0u;
    double of_last = 0;
    /* The pieces of one trail follow each other and overlap at their ends: only the stronger counts. */
    for (uint32_t index : cell->second) {
        const Piece &s = pieces_[index];
        if (dot(s.normal, normal) < kSameSide) continue;
        const V3 along = sub(s.b, s.a), to = sub(p, s.a);
        const double t = std::max(0.0, std::min(1.0, dot(to, along) / std::max(dot(along, along), 1e-12)));
        const double off = length(sub(to, mul(along, t))) / s.width;
        if (off >= 1) continue;
        const double here = (s.from + (s.to - s.from) * t) * (1 - off * off) * (1 - off * off);
        if (last != ~0u && index == last + 1) of_last = std::max(of_last, here);
        else { dry *= 1 - of_last; of_last = here; }
        last = index;
    }
    return 1 - dry * (1 - of_last);
}

} // namespace daimodel
