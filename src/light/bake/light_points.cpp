#include "light_points.hpp"

#include "../../modelling/unwrap.hpp"

#include <algorithm>
#include <map>
#include <numeric>

namespace dailight {

namespace {

const uint32_t MAX_PAGE = 2048;
const uint32_t CHART_PADDING = 2;
/* One texel of air around every object: the GPU blends the four nearest. */
const uint32_t BORDER = 1;
/* A texel this close to a triangle can still be blended into its edge. */
const float REACH = 1.5f;

struct Charted {
    ChartedMesh mesh;
    uint32_t width = 0, height = 0;     /* 0 = `failure` says why there is no chart */
    uint32_t index = 0;                 /* into LightPoints::charts */
    std::string failure;
};

/* Coarser where a huge object would not fit on a page. */
bool chart(const BakeShape &shape, double density, Charted *out) {
    for (int attempt = 0; attempt < 8; ++attempt, density *= 0.5) {
        daimodel::LevelCharts charts;
        if (!daimodel::unwrap_levels(shape.levels, density, CHART_PADDING, &charts, &out->failure)) return false;
        out->width = charts.width + 2 * BORDER;
        out->height = charts.height + 2 * BORDER;
        if (std::max(out->width, out->height) > MAX_PAGE) continue;
        for (daimodel::ChartedLevel &from : charts.levels) {
            ChartedMesh::Level level;
            level.source = std::move(from.source);
            level.idx = std::move(from.idx);
            for (const daimodel::Uv &uv : from.texel) {
                level.uv.push_back((uv[0] + BORDER) / out->width);
                level.uv.push_back((uv[1] + BORDER) / out->height);
            }
            out->mesh.levels.push_back(std::move(level));
        }
        return true;
    }
    out->failure = "too large for the light map";
    return false;
}

/* Rows of rectangles, tallest first. Returns the pages it took. */
uint32_t pack(std::vector<ObjectPoints> &objects, const std::vector<uint32_t> &order, uint32_t size) {
    uint32_t page = 0, x = 0, y = 0, row = 0;
    for (uint32_t i : order) {
        ObjectPoints &o = objects[i];
        if (x + o.width > size) { x = 0; y += row; row = 0; }
        if (y + o.height > size) { ++page; x = y = row = 0; }
        o.page = page;
        o.x = x;
        o.y = y;
        x += o.width;
        row = std::max(row, o.height);
    }
    return page + 1;
}

void place(LightPoints *out) {
    std::vector<uint32_t> order;
    for (uint32_t i = 0; i < out->objects.size(); ++i)
        if (out->objects[i].width) order.push_back(i);
    if (order.empty()) return;
    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
        const ObjectPoints &l = out->objects[a], &r = out->objects[b];
        return l.height != r.height ? l.height > r.height : l.width != r.width ? l.width > r.width : a < b;
    });
    const ObjectPoints &tallest = out->objects[order[0]];
    uint32_t widest = 0;
    for (uint32_t i : order) widest = std::max(widest, out->objects[i].width);
    for (out->page_size = 64; out->page_size <= MAX_PAGE; out->page_size *= 2) {
        if (out->page_size < std::max(widest, tallest.height)) continue;
        out->pages = pack(out->objects, order, out->page_size);
        if (out->pages == 1 || out->page_size == MAX_PAGE) return;
    }
}

struct Corner { double u, v; };

double edge(const Corner &a, const Corner &b, double x, double y) {
    return (b.u - a.u) * (y - a.v) - (b.v - a.v) * (x - a.u);
}

/* The nearest point of a segment as weights of its two ends. */
double nearest_on_edge(const Corner &a, const Corner &b, double x, double y, double *t) {
    const double du = b.u - a.u, dv = b.v - a.v, len = du * du + dv * dv;
    *t = len > 0 ? std::min(1.0, std::max(0.0, ((x - a.u) * du + (y - a.v) * dv) / len)) : 0;
    const double ex = a.u + du * *t - x, ey = a.v + dv * *t - y;
    return ex * ex + ey * ey;
}

/* Barycentric weights of the point of the triangle nearest to x, y, and how far
 * away it is. Texels beside a chart take the light of its edge that way. */
double nearest_weights(const Corner c[3], double x, double y, double w[3]) {
    const double area = edge(c[0], c[1], c[2].u, c[2].v);
    if (area != 0) {
        for (int i = 0; i < 3; ++i) w[i] = edge(c[(i + 1) % 3], c[(i + 2) % 3], x, y) / area;
        if (w[0] >= 0 && w[1] >= 0 && w[2] >= 0) return 0;
    }
    double best = 1e30;
    for (int i = 0; i < 3; ++i) {
        const int j = (i + 1) % 3;
        double t;
        const double d = nearest_on_edge(c[i], c[j], x, y, &t);
        if (d >= best) continue;
        best = d;
        w[i] = 1 - t;
        w[j] = t;
        w[(i + 2) % 3] = 0;
    }
    return std::sqrt(best);
}

V3 blend(const V3 v[3], const double w[3]) {
    return add(add(mul(v[0], w[0]), mul(v[1], w[1])), mul(v[2], w[2]));
}

V3 unit_or(V3 v, V3 fallback) {
    const double len = length(v);
    return len > 1e-12 ? mul(v, 1 / len) : fallback;
}

struct WorldTriangle {
    V3 pos[3], nrm[3], face;
};

WorldTriangle world_triangle(const daimodel::TriMesh &m, const LitPart &at, size_t t) {
    WorldTriangle w;
    for (int k = 0; k < 3; ++k) {
        const uint32_t i = m.idx[t * 3 + k];
        w.pos[k] = to_world(at, m.pos[i]);
        w.nrm[k] = turn(at.rotation, m.nrm[i]);
    }
    w.face = unit_or(cross(sub(w.pos[1], w.pos[0]), sub(w.pos[2], w.pos[0])), v3(0, 1, 0));
    return w;
}

void fill_texels(const WorldTriangle &w, const Corner c[3], const ObjectPoints &o, LightPoint *points) {
    const double reach = REACH;
    const int x0 = std::max(0, (int)std::floor(std::min({ c[0].u, c[1].u, c[2].u }) - reach));
    const int y0 = std::max(0, (int)std::floor(std::min({ c[0].v, c[1].v, c[2].v }) - reach));
    const int x1 = std::min((int)o.width - 1, (int)std::ceil(std::max({ c[0].u, c[1].u, c[2].u }) + reach));
    const int y1 = std::min((int)o.height - 1, (int)std::ceil(std::max({ c[0].v, c[1].v, c[2].v }) + reach));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            LightPoint &p = points[(size_t)y * o.width + x];
            double weight[3];
            const double distance = nearest_weights(c, x + 0.5, y + 0.5, weight);
            if (distance > reach || distance >= p.distance) continue;
            p.distance = (float)distance;
            p.position = blend(w.pos, weight);
            p.normal = unit_or(blend(w.nrm, weight), w.face);
            p.face = w.face;
        }
}

void fill_mapped(const BakeShape &shape, const LitPart &at, const ChartedMesh &charts, const ObjectPoints &o,
                 LightPoint *points) {
    for (size_t l = 0; l < shape.levels.size(); ++l) {
        const daimodel::TriMesh &m = shape.levels[l];
        const ChartedMesh::Level &chart = charts.levels[l];
        for (size_t t = 0; t < m.triangle_count(); ++t) {
            Corner c[3];
            for (int k = 0; k < 3; ++k) {
                const uint32_t i = chart.idx[t * 3 + k];
                c[k] = { chart.uv[i * 2] * (double)o.width, chart.uv[i * 2 + 1] * (double)o.height };
            }
            fill_texels(world_triangle(m, at, t), c, o, points);
        }
    }
}

void fill_triangles(const daimodel::TriMesh &m, const LitPart &at, LightPoint *points) {
    const double third[3] = { 1.0 / 3, 1.0 / 3, 1.0 / 3 };
    for (size_t t = 0; t < m.triangle_count(); ++t) {
        const WorldTriangle w = world_triangle(m, at, t);
        points[t].distance = 0;
        points[t].position = blend(w.pos, third);
        points[t].normal = points[t].face = w.face;
    }
}

/* One chart per shape, shared by its objects; a failure is remembered with it. */
void chart_objects(const BakeScene &scene, LightPoints *out) {
    std::map<uint32_t, Charted> charted;        /* by shape */
    out->objects.resize(scene.objects.size());
    for (uint32_t i = 0; i < scene.objects.size(); ++i) {
        const BakeObject &o = scene.objects[i];
        if (!o.mapped) continue;
        if (!charted.count(o.shape)) {
            Charted made;
            if (chart(scene.shapes[o.shape], scene.settings.texels_per_metre, &made)) {
                made.index = (uint32_t)out->charts.size();
                out->charts.push_back(std::move(made.mesh));
            } else made.width = made.height = 0;
            charted[o.shape] = std::move(made);
        }
        const Charted &shared = charted[o.shape];
        if (!shared.width) {
            out->skipped.push_back({ i, shared.failure });
            continue;
        }
        out->objects[i].width = shared.width;
        out->objects[i].height = shared.height;
        out->objects[i].charts = shared.index;
    }
}

} // namespace

V3 turn(const dai_quat &q, V3 v) {
    const V3 u = v3(q.x, q.y, q.z);
    return add(v, mul(cross(u, add(cross(u, v), mul(v, q.w))), 2));
}

V3 to_world(const LitPart &at, V3 p) {
    return add(turn(at.rotation, p), v3(at.position.x, at.position.y, at.position.z));
}

void build_points(const BakeScene &scene, LightPoints *out) {
    chart_objects(scene, out);
    place(out);

    size_t total = 0;
    for (size_t i = 0; i < scene.objects.size(); ++i) {
        ObjectPoints &o = out->objects[i];
        o.first = total;
        total += o.width ? o.count() : scene.shapes[scene.objects[i].shape].levels[0].triangle_count();
    }
    out->points.assign(total, LightPoint());
    for (size_t i = 0; i < scene.objects.size(); ++i) {
        const BakeObject &from = scene.objects[i];
        const ObjectPoints &o = out->objects[i];
        const BakeShape &shape = scene.shapes[from.shape];
        LightPoint *points = out->points.data() + o.first;
        if (o.width) fill_mapped(shape, from.identity, out->charts[o.charts], o, points);
        else fill_triangles(shape.levels[0], from.identity, points);
    }
}

} // namespace dailight
