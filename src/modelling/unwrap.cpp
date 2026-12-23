#include "unwrap.hpp"

#include "xatlas.h"

#include <cmath>

namespace daimodel {

namespace {

const double kFill = 0.62;   /* share of the atlas charts usually cover */
const uint32_t kPadding = 3;

double surface_area(const TriMesh &m) {
    double a = 0;
    for (size_t t = 0; t < m.triangle_count(); ++t) a += 0.5 * length(face_normal(m, t));
    return a;
}

/* Rebuilds the mesh from xatlas' vertex list (xref points at the original). */
TriMesh remapped(const TriMesh &m, const xatlas::Mesh &am, double scale) {
    TriMesh out;
    for (uint32_t i = 0; i < am.vertexCount; ++i) {
        const xatlas::Vertex &v = am.vertexArray[i];
        out.pos.push_back(m.pos[v.xref]);
        if (!m.nrm.empty()) out.nrm.push_back(m.nrm[v.xref]);
        if (!m.skin.empty()) out.skin.push_back(m.skin[v.xref]);
        out.uv.push_back(Uv{ { static_cast<float>(v.uv[0] * scale), static_cast<float>(v.uv[1] * scale) } });
    }
    out.idx.assign(am.indexArray, am.indexArray + am.indexCount);
    return out;
}

} // namespace

bool unwrap(TriMesh &m, int resolution, std::string *err) {
    std::vector<float> pos, nrm;
    for (size_t i = 0; i < m.pos.size(); ++i) {
        pos.insert(pos.end(), { float(m.pos[i].x), float(m.pos[i].y), float(m.pos[i].z) });
        if (!m.nrm.empty()) nrm.insert(nrm.end(), { float(m.nrm[i].x), float(m.nrm[i].y), float(m.nrm[i].z) });
    }
    xatlas::MeshDecl decl;
    decl.vertexCount = static_cast<uint32_t>(m.pos.size());
    decl.vertexPositionData = pos.data();
    decl.vertexPositionStride = 3 * sizeof(float);
    if (!nrm.empty()) {
        decl.vertexNormalData = nrm.data();
        decl.vertexNormalStride = 3 * sizeof(float);
    }
    decl.indexCount = static_cast<uint32_t>(m.idx.size());
    decl.indexData = m.idx.data();
    decl.indexFormat = xatlas::IndexFormat::UInt32;

    xatlas::Atlas *atlas = xatlas::Create();
    const xatlas::AddMeshError code = xatlas::AddMesh(atlas, decl);
    if (code != xatlas::AddMeshError::Success) {
        if (err) *err = std::string("unwrap: ") + xatlas::StringForEnum(code);
        xatlas::Destroy(atlas);
        return false;
    }
    xatlas::ChartOptions charts;
    charts.maxCost = 3.0f;       /* fewer, larger charts: less padding waste */
    xatlas::PackOptions pack;
    pack.padding = kPadding;
    const double area = surface_area(m);
    pack.texelsPerUnit = static_cast<float>(resolution * std::sqrt(kFill / (area > 0 ? area : 1)));
    xatlas::Generate(atlas, charts, pack);
    const bool ok = atlas->meshCount == 1 && atlas->width && atlas->height &&
                    atlas->meshes[0].indexCount == m.idx.size();
    if (ok) m = remapped(m, atlas->meshes[0], 1.0 / std::max(atlas->width, atlas->height));
    else if (err) *err = "unwrap: xatlas produced no atlas";
    xatlas::Destroy(atlas);
    return ok;
}

} // namespace daimodel
