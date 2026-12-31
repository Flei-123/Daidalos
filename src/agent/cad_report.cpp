#include "cad_report.hpp"

#include <cmath>

namespace daiagent {
namespace {

using daijson::Json;

/* Millionths are far below what can be made; more digits only read as noise. */
double rounded(double v) {
    const double r = std::round(v * 1e6) / 1e6;
    return r == 0 ? 0 : r;
}

Json point(daicad::V3 p) {
    Json out = Json::array();
    for (double v : { p.x, p.y, p.z }) out.push(rounded(v));
    return out;
}

}  // namespace

bool number_members(const daijson::Value *object, std::map<std::string, double> &out) {
    if (!object) return true;
    if (object->type != daijson::Value::OBJECT) return false;
    for (const daijson::Member &m : object->members) {
        if (m.value->type != daijson::Value::NUMBER) return false;
        out[m.key] = m.value->number;
    }
    return true;
}

Json part_report(const daicad::Part &part, const std::vector<std::string> &files) {
    const daicad::Measures &m = part.measures;
    Json out = Json::object();
    out.set("name", part.name);
    out.set("volume_mm3", rounded(m.volume));
    out.set("area_mm2", rounded(m.area));
    if (part.density > 0) out.set("mass_g", rounded(part.grams()));
    out.set("centroid_mm", point(m.centroid));
    out.set("min_mm", point(m.low));
    out.set("max_mm", point(m.high));
    out.set("size_mm", point(daicad::sub(m.high, m.low)));
    int cavities = 0;
    for (const daicad::Shell &shell : part.brep.shells) cavities += shell.cavity ? 1 : 0;
    out.set("solids", (int)part.brep.shells.size() - cavities);
    out.set("cavities", cavities);
    out.set("faces", (int)part.brep.faces.size());
    out.set("edges", (int)part.brep.edges.size());
    out.set("triangles", (int)part.mesh.triangles.size());
    Json parameters = Json::object();
    for (const auto &p : part.parameters) parameters.set(p.first, p.second);
    out.set("params", parameters);
    Json sketches = Json::array();
    for (const auto &s : part.sketches) {
        Json one = Json::object();
        one.set("at", s.first);
        one.set("degrees_of_freedom", s.second);
        sketches.push(one);
    }
    out.set("constrained_sketches", sketches);
    Json written = Json::array();
    for (const std::string &f : files) written.push(f);
    out.set("files", written);
    return out;
}

Json assembly_report(const daicad::Assembly &assembly, const double *overlaps_above, const std::vector<std::string> &files) {
    const daicad::AssemblyMeasures m = daicad::measure(assembly);
    Json out = Json::object();
    out.set("name", assembly.root.name);
    out.set("different_parts", (int)assembly.parts.size());
    out.set("placed_parts", m.placed);
    out.set("mass_g", rounded(m.grams));
    out.set("min_mm", point(m.low));
    out.set("max_mm", point(m.high));
    out.set("size_mm", point(daicad::sub(m.high, m.low)));
    if (overlaps_above) {
        Json found = Json::array();
        for (const daicad::Overlap &o : daicad::overlaps(assembly, *overlaps_above)) {
            Json one = Json::object();
            one.set("first", o.first);
            one.set("second", o.second);
            one.set("volume_mm3", rounded(o.volume));
            found.push(one);
        }
        out.set("overlaps", found);
    }
    Json written = Json::array();
    for (const std::string &f : files) written.push(f);
    out.set("files", written);
    return out;
}

}  // namespace daiagent
