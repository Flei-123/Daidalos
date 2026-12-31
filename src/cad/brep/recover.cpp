#include "recover.hpp"

#include "curves.hpp"
#include "project.hpp"
#include "rim.hpp"
#include "soup.hpp"
#include "triangulate.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace daicad {
namespace {

const double SHARP_COSINE = 0.766;      /* 40 degrees; facets of a circle turn by at most 11.25 */

struct Recovery {
    const SurfaceTable &table;
    Soup     soup;
    Brep    &out;
    std::vector<int> face_of;                   /* per polygon */
    std::vector<std::vector<int>> point_surfaces;
    std::vector<std::vector<int>> rim;          /* per point: neighbours along face boundaries */
    std::vector<char> corner;
    std::map<std::pair<int, int>, std::pair<int, bool>> segment_edge;   /* mesh edge -> (edge, forward) */
    std::map<int, int> vertex_of;               /* point -> vertex */

    V3 point(int i) const { return soup.points[(size_t)i]; }

    /* Which face a polygon belongs to, before looking at what touches what. Round
     * faces are cut in halves so that none closes on itself. */
    std::tuple<int, bool, int> face_key(const Soup::Polygon &p) const {
        const Surface &s = table.surface(table.surface_of(p.tag));
        V3 middle = v3(0, 0, 0);
        for (int i : p.v) middle = add(middle, point(i));
        middle = mul(middle, 1.0 / p.v.size());
        const bool outward = dot(p.normal, s.gradient(middle)) > 0;
        const int half = s.kind == Surface::PLANE ? 0 : s.angle(middle) < PI ? 0 : 1;
        return { p.tag, outward, half };
    }

    void find_faces() {
        std::vector<std::tuple<int, bool, int>> keys;
        for (const Soup::Polygon &p : soup.polygons) keys.push_back(face_key(p));
        face_of.assign(soup.polygons.size(), -1);
        for (size_t first = 0; first < soup.polygons.size(); ++first) {
            if (face_of[first] >= 0) continue;
            Face face;
            face.surface = table.surface_of(soup.polygons[first].tag);
            face.outward = std::get<1>(keys[first]);
            const int id = (int)out.faces.size();
            out.faces.push_back(face);
            std::vector<int> open{ (int)first };
            face_of[first] = id;
            while (!open.empty()) {
                const std::vector<int> &v = soup.polygons[(size_t)open.back()].v;
                open.pop_back();
                for (size_t k = 0; k < v.size(); ++k) {
                    const int other = soup.across(v[k], v[(k + 1) % v.size()]);
                    if (face_of[(size_t)other] >= 0 || keys[(size_t)other] != keys[first]) continue;
                    face_of[(size_t)other] = id;
                    open.push_back(other);
                }
            }
        }
    }

    /* Every point's surfaces and faces, then everything moves onto the exact surfaces. */
    void snap_points(std::vector<std::set<int>> &faces_at) {
        point_surfaces.resize(soup.points.size());
        faces_at.resize(soup.points.size());
        for (size_t i = 0; i < soup.polygons.size(); ++i)
            for (int v : soup.polygons[i].v) {
                const int s = table.surface_of(soup.polygons[i].tag);
                std::vector<int> &list = point_surfaces[(size_t)v];
                if (std::find(list.begin(), list.end(), s) == list.end()) list.push_back(s);
                faces_at[(size_t)v].insert(face_of[i]);
            }
        for (size_t i = 0; i < soup.points.size(); ++i)
            if (!point_surfaces[i].empty())
                soup.points[i] = project(table.surfaces(), point_surfaces[i], soup.points[i]);
    }

    void find_corners(const std::vector<std::set<int>> &faces_at) {
        rim.resize(soup.points.size());
        for (size_t i = 0; i < soup.polygons.size(); ++i) {
            const std::vector<int> &v = soup.polygons[i].v;
            for (size_t k = 0; k < v.size(); ++k) {
                const int a = v[k], b = v[(k + 1) % v.size()];
                if (face_of[(size_t)soup.across(a, b)] != face_of[i]) rim[(size_t)a].push_back(b);
            }
        }
        corner.assign(soup.points.size(), 0);
        for (size_t i = 0; i < soup.points.size(); ++i) {
            if (rim[i].empty()) continue;
            if (faces_at[i].size() >= 3 || rim[i].size() != 2) { corner[i] = 1; continue; }
            const V3 in = sub(point((int)i), point(rim[i][0])), on = sub(point(rim[i][1]), point((int)i));
            if (dot(normalise(in), normalise(on)) < SHARP_COSINE) corner[i] = 1;
        }
    }

    int vertex(int point_id) {
        const auto found = vertex_of.find(point_id);
        if (found != vertex_of.end()) return found->second;
        out.vertices.push_back(point(point_id));
        return vertex_of[point_id] = (int)out.vertices.size() - 1;
    }

    /* The points from `from` over `to` up to the next corner. */
    std::vector<int> chain(int from, int to) const {
        std::vector<int> c{ from, to };
        while (!corner[(size_t)c.back()] && c.back() != from) {
            const std::vector<int> &n = rim[(size_t)c.back()];
            c.push_back(n[0] == c[c.size() - 2] ? n[1] : n[0]);
        }
        return c;
    }

    /* A rim without any corner is closed; two of its points are made corners. */
    void cut_closed_rims() {
        std::vector<char> seen(soup.points.size(), 0);
        for (size_t i = 0; i < soup.points.size(); ++i)
            if (corner[i])
                for (int n : rim[i])
                    for (int p : chain((int)i, n)) seen[(size_t)p] = 1;
        for (size_t i = 0; i < soup.points.size(); ++i) {
            if (rim[i].empty() || seen[i]) continue;
            corner[i] = 1;
            const std::vector<int> loop = chain((int)i, rim[i][0]);
            for (int p : loop) seen[(size_t)p] = 1;
            corner[(size_t)loop[loop.size() / 2]] = 1;
        }
    }

    void add_edge(const std::vector<int> &c) {
        const int left = soup.owner.at(Soup::key(c[0], c[1])), right = soup.across(c[0], c[1]);
        std::vector<int> ids{ out.faces[(size_t)face_of[(size_t)left]].surface };
        const int other = out.faces[(size_t)face_of[(size_t)right]].surface;
        if (other != ids[0]) ids.push_back(other);
        std::vector<V3> pts;
        for (int p : c) pts.push_back(point(p));
        const int id = (int)out.edges.size();
        out.edges.push_back({ vertex(c.front()), vertex(c.back()), fit_curve(table.surfaces(), ids, pts) });
        for (size_t i = 0; i + 1 < c.size(); ++i) {
            segment_edge[{ c[i], c[i + 1] }] = { id, true };
            segment_edge[{ c[i + 1], c[i] }] = { id, false };
        }
    }

    void find_edges() {
        for (size_t i = 0; i < soup.points.size(); ++i) {
            if (!corner[i]) continue;
            for (int n : rim[i])
                if (!segment_edge.count({ (int)i, n })) add_edge(chain((int)i, n));
        }
    }

    /* Loops of every face as edge uses, the outer one first. */
    void find_loops() {
        std::vector<std::vector<std::pair<double, std::vector<EdgeUse>>>> loops(out.faces.size());
        std::set<std::pair<int, int>> done;
        for (size_t i = 0; i < soup.points.size(); ++i) {
            if (!corner[i]) continue;
            for (int n : rim[i]) {
                if (done.count({ (int)i, n })) continue;
                const int face = face_of[(size_t)soup.owner.at(Soup::key((int)i, n))];
                std::vector<EdgeUse> uses;
                V3 low = point((int)i), high = low;
                std::pair<int, int> at{ (int)i, n };
                while (done.insert(at).second) {
                    const auto &edge = segment_edge.at(at);
                    if (corner[(size_t)at.first]) uses.push_back({ edge.first, edge.second });
                    const V3 p = point(at.second);
                    low = v3(std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z));
                    high = v3(std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z));
                    at = next_rim(soup, face_of, at.first, at.second);
                }
                loops[(size_t)face].push_back({ length(sub(high, low)), uses });
            }
        }
        for (size_t f = 0; f < loops.size(); ++f) {
            /* The outline of a face spans more than any hole in it. */
            std::stable_sort(loops[f].begin(), loops[f].end(),
                             [](const auto &a, const auto &b) { return a.first > b.first; });
            for (auto &l : loops[f]) out.faces[f].loops.push_back(l.second);
        }
    }

    void find_shells() {
        std::vector<std::vector<int>> users(out.edges.size());
        for (size_t f = 0; f < out.faces.size(); ++f)
            for (const auto &loop : out.faces[f].loops)
                for (const EdgeUse &u : loop) users[(size_t)u.edge].push_back((int)f);
        std::vector<int> shell_of(out.faces.size(), -1);
        for (size_t first = 0; first < out.faces.size(); ++first) {
            if (shell_of[first] >= 0) continue;
            const int id = (int)out.shells.size();
            out.shells.push_back({});
            std::vector<int> open{ (int)first };
            shell_of[first] = id;
            while (!open.empty()) {
                const int f = open.back();
                open.pop_back();
                out.shells[(size_t)id].faces.push_back(f);
                for (const auto &loop : out.faces[(size_t)f].loops)
                    for (const EdgeUse &u : loop)
                        for (int other : users[(size_t)u.edge])
                            if (shell_of[(size_t)other] < 0) { shell_of[(size_t)other] = id; open.push_back(other); }
            }
        }
        std::vector<double> volume(out.shells.size(), 0);
        for (size_t i = 0; i < soup.polygons.size(); ++i) {
            const std::vector<int> &v = soup.polygons[i].v;
            for (size_t k = 1; k + 1 < v.size(); ++k)
                volume[(size_t)shell_of[(size_t)face_of[i]]] += dot(point(v[0]), cross(point(v[k]), point(v[k + 1])));
        }
        for (size_t s = 0; s < volume.size(); ++s) out.shells[s].cavity = volume[s] < 0;
    }
};

}  // namespace

bool recover(const Body &body, const SurfaceTable &table, Brep &out, FaceMesh &mesh, std::string *error) {
    out = Brep{};
    out.surfaces = table.surfaces();
    Recovery r{ table, {}, out, {}, {}, {}, {}, {}, {} };
    if (!r.soup.build(body, error)) return false;
    r.find_faces();
    std::vector<std::set<int>> faces_at;
    r.snap_points(faces_at);
    r.find_corners(faces_at);
    r.cut_closed_rims();
    r.find_edges();
    r.find_loops();
    r.find_shells();
    mesh = FaceMesh{};
    triangulate(r.soup, r.face_of, out, mesh);
    return true;
}

}  // namespace daicad
