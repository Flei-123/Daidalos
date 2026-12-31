#include "assembly.hpp"

#include "export/export.hpp"
#include "recipe.hpp"

#include "dai_json_write.hpp"

#include <algorithm>

namespace daicad {
namespace {

bool read_occurrence(const Value *v, const std::string &where, size_t parts, Recipe &numbers, Occurrence &out) {
    if (!v || v->type != Value::OBJECT) return numbers.fail(where, "an object is expected");
    const Value *name = v->get("name"), *part = v->get("part"), *children = v->get("children");
    if (!name || !*name->string()) return numbers.fail(where, "\"name\" is missing");
    if (!part == !children) return numbers.fail(where, "give \"part\" or \"children\"");
    out.name = name->string();
    out.pose = rigid(numbers.point3(v, "rotate", v3(0, 0, 0), where), numbers.point3(v, "move", v3(0, 0, 0), where));
    if (part) {
        const double index = numbers.number(part, where + ".part");
        if (index < 0 || index >= (double)parts || index != std::floor(index)) return numbers.fail(where + ".part", "no such part");
        out.part = (int)index;
        return numbers.ok();
    }
    if (!children->size()) return numbers.fail(where, "an empty group");
    for (size_t i = 0; i < children->size(); ++i) {
        out.children.emplace_back();
        if (!read_occurrence(children->at(i), where + "/" + std::to_string(i), parts, numbers, out.children.back())) return false;
    }
    return numbers.ok();
}

Rigid within(const Rigid &outer, const Rigid &inner) {
    return { outer.direction(inner.cx), outer.direction(inner.cy), outer.direction(inner.cz), outer.point(inner.move) };
}

/* A placed part in world coordinates. */
struct Placed {
    std::string path;
    int  part;
    Rigid pose;
    V3   low, high;
};

void collect(const Assembly &assembly, const Occurrence &o, const Rigid &outer, const std::string &prefix, std::vector<Placed> &out) {
    const Rigid pose = within(outer, o.pose);
    for (const Occurrence &child : o.children) collect(assembly, child, pose, prefix + o.name + "/", out);
    if (o.part < 0) return;
    Placed p{ prefix + o.name, o.part, pose, v3(1e300, 1e300, 1e300), v3(-1e300, -1e300, -1e300) };
    for (const V3 &local : assembly.parts[(size_t)o.part].mesh.points) {
        const V3 v = pose.point(local);
        p.low = v3(std::min(p.low.x, v.x), std::min(p.low.y, v.y), std::min(p.low.z, v.z));
        p.high = v3(std::max(p.high.x, v.x), std::max(p.high.y, v.y), std::max(p.high.z, v.z));
    }
    out.push_back(p);
}

/* The names below the assembly's own, which every path would start with. */
std::vector<Placed> placed_parts(const Assembly &assembly) {
    std::vector<Placed> out;
    for (const Occurrence &o : assembly.root.children) collect(assembly, o, assembly.root.pose, "", out);
    return out;
}

Body body_of(const Assembly &assembly, const Placed &placed) {
    Body body = assembly.parts[(size_t)placed.part].facets;
    for (daiblock::Poly &p : body.polys) {
        for (V3 &v : p.pts) v = placed.pose.point(v);
        p.normal = placed.pose.direction(p.normal);
    }
    return body;
}

/* How deep two boxes reach into each other, as a volume. */
double shared_box(const Placed &a, const Placed &b) {
    const double x = std::min(a.high.x, b.high.x) - std::max(a.low.x, b.low.x);
    const double y = std::min(a.high.y, b.high.y) - std::max(a.low.y, b.low.y);
    const double z = std::min(a.high.z, b.high.z) - std::max(a.low.z, b.low.z);
    return x <= 0 || y <= 0 || z <= 0 ? 0 : x * y * z;
}

}  // namespace

bool build_assembly(const std::string &json, Assembly &out, std::string *error) {
    daijson::Document document;
    if (!document.parse(json.data(), json.size(), error)) return false;
    const Value *root = document.root(), *parts = root ? root->get("parts") : nullptr;
    if (!parts || !parts->size()) { *error = "an assembly has \"parts\" and \"children\""; return false; }
    out = Assembly{};
    out.parts.resize(parts->size());
    for (size_t i = 0; i < parts->size(); ++i)
        if (!build_part(daijson::Json::from(parts->at(i)).dump(), {}, out.parts[i], error)) {
            const Value *name = parts->at(i)->get("name");
            *error = std::string("part ") + (name ? name->string() : std::to_string(i).c_str()) + ": " + *error;
            return false;
        }
    Recipe numbers(nullptr, {});
    if (read_occurrence(root, "assembly", parts->size(), numbers, out.root)) return true;
    *error = numbers.error();
    return false;
}

AssemblyMeasures measure(const Assembly &assembly) {
    AssemblyMeasures out;
    for (const Placed &p : placed_parts(assembly)) {
        if (!out.placed++) { out.low = p.low; out.high = p.high; }
        out.low = v3(std::min(out.low.x, p.low.x), std::min(out.low.y, p.low.y), std::min(out.low.z, p.low.z));
        out.high = v3(std::max(out.high.x, p.high.x), std::max(out.high.y, p.high.y), std::max(out.high.z, p.high.z));
        out.grams += assembly.parts[(size_t)p.part].grams();
    }
    return out;
}

std::vector<Overlap> overlaps(const Assembly &assembly, double above) {
    const std::vector<Placed> all = placed_parts(assembly);
    std::vector<Overlap> out;
    for (size_t i = 0; i < all.size(); ++i)
        for (size_t j = i + 1; j < all.size(); ++j) {
            if (shared_box(all[i], all[j]) <= above) continue;
            Body common = body_of(assembly, all[i]);
            combine(common, body_of(assembly, all[j]), Combine::INTERSECT);
            const double volume = signed_volume(common);
            if (volume > above) out.push_back({ all[i].path, all[j].path, volume });
        }
    return out;
}

bool save_assembly(const Assembly &assembly, const std::string &path, std::string *error) {
    const std::string kind = file_kind(path);
    if (kind == "step" || kind == "stp") return write_step(assembly, path, error);
    if (kind == "glb") return write_glb(assembly, path, LIFE_SIZE, error);
    *error = "save an assembly as .step or .glb: " + path;
    return false;
}

}  // namespace daicad
