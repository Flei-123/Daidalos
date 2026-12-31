#include "triangulate.hpp"

#include "modelling/flat.hpp"
#include "project.hpp"
#include "rim.hpp"

#include <set>

namespace daicad {
namespace {

struct Flattened {
    std::vector<daimodel::Point> ring;
    std::vector<int> points;
    double area;
};

/* The rim of a flat face as 2D rings, the outline first. */
std::vector<Flattened> rings_of(const Soup &soup, const std::vector<int> &face_of, const std::vector<int> &polys,
                                V3 normal) {
    const V3 x = reference_direction(normal), y = cross(normal, x);
    const int face = face_of[(size_t)polys[0]];
    std::vector<Flattened> rings;
    std::set<std::pair<int, int>> done;
    for (int p : polys) {
        const std::vector<int> &v = soup.polygons[(size_t)p].v;
        for (size_t k = 0; k < v.size(); ++k) {
            std::pair<int, int> at{ v[k], v[(k + 1) % v.size()] };
            if (face_of[(size_t)soup.across(at.first, at.second)] == face || done.count(at)) continue;
            Flattened ring;
            while (done.insert(at).second) {
                const V3 q = soup.points[(size_t)at.first];
                ring.ring.push_back({ dot(q, x), dot(q, y) });
                ring.points.push_back(at.first);
                at = next_rim(soup, face_of, at.first, at.second);
            }
            ring.area = daimodel::area(ring.ring);
            rings.push_back(ring);
        }
    }
    std::stable_sort(rings.begin(), rings.end(), [](const Flattened &a, const Flattened &b) { return a.area > b.area; });
    return rings;
}

/* False when the rim cannot be cut cleanly; the polygons are used then. */
bool cut_flat(const Soup &soup, const std::vector<int> &face_of, const std::vector<int> &polys, V3 normal, int face,
              std::vector<Triangle> &out) {
    const std::vector<Flattened> rings = rings_of(soup, face_of, polys, normal);
    if (rings.empty() || rings[0].area <= 0) return false;
    std::vector<std::vector<daimodel::Point>> shapes;
    std::vector<int> points;
    double wanted = 0;
    for (size_t i = 0; i < rings.size(); ++i) {
        if (i && rings[i].area >= 0) return false;
        shapes.push_back(rings[i].ring);
        points.insert(points.end(), rings[i].points.begin(), rings[i].points.end());
        wanted += rings[i].area;
    }
    const std::vector<uint32_t> idx = daimodel::cap(shapes);
    if (idx.empty()) return false;
    std::vector<Triangle> made;
    double got = 0;
    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        const Triangle triangle{ { points[idx[t]], points[idx[t + 1]], points[idx[t + 2]] }, face };
        const V3 a = soup.points[(size_t)triangle.v[0]];
        const double area = dot(cross(sub(soup.points[(size_t)triangle.v[1]], a), sub(soup.points[(size_t)triangle.v[2]], a)), normal) / 2;
        if (area <= 0) return false;
        got += area;
        made.push_back(triangle);
    }
    if (std::fabs(got - wanted) > 1e-6 * (1 + wanted)) return false;
    out.insert(out.end(), made.begin(), made.end());
    return true;
}

/* Fanning from one corner works unless corners lie in a row along a side. */
bool fans_from_a_corner(const Soup &soup, const std::vector<int> &v) {
    const V3 a = soup.points[(size_t)v[0]];
    for (size_t k = 1; k + 1 < v.size(); ++k) {
        const V3 b = sub(soup.points[(size_t)v[k]], a), c = sub(soup.points[(size_t)v[k + 1]], a);
        if (length(cross(b, c)) <= 1e-6 * length(b) * length(c)) return false;
    }
    return true;
}

/* Else a fan around the middle: it leaves no empty triangle. */
void fan(Soup &soup, const Soup::Polygon &p, const Surface &surface, int face, std::vector<Triangle> &out) {
    const std::vector<int> &v = p.v;
    if (v.size() == 3 || fans_from_a_corner(soup, v)) {
        for (size_t k = 1; k + 1 < v.size(); ++k) out.push_back({ { v[0], v[k], v[k + 1] }, face });
        return;
    }
    V3 middle = v3(0, 0, 0);
    for (int i : v) middle = add(middle, soup.points[(size_t)i]);
    const int centre = (int)soup.points.size();
    soup.points.push_back(project({ surface }, { 0 }, mul(middle, 1.0 / v.size())));
    for (size_t k = 0; k < v.size(); ++k) out.push_back({ { centre, v[k], v[(k + 1) % v.size()] }, face });
}

}  // namespace

void triangulate(Soup &soup, const std::vector<int> &face_of, const Brep &brep, FaceMesh &out) {
    std::vector<std::vector<int>> polys(brep.faces.size());
    for (size_t i = 0; i < soup.polygons.size(); ++i) polys[(size_t)face_of[i]].push_back((int)i);
    for (size_t f = 0; f < brep.faces.size(); ++f) {
        const Face &face = brep.faces[f];
        const Surface &surface = brep.surfaces[(size_t)face.surface];
        if (surface.kind == Surface::PLANE &&
            cut_flat(soup, face_of, polys[f], mul(surface.axis, face.outward ? 1 : -1), (int)f, out.triangles))
            continue;
        for (int p : polys[f]) fan(soup, soup.polygons[(size_t)p], surface, (int)f, out.triangles);
    }
    out.points = soup.points;
}

}  // namespace daicad
