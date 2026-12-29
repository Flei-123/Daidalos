#include "garment.hpp"

#include "text_lines.hpp"

#include <algorithm>
#include <cmath>

namespace daihuman {

namespace {

bool fail(std::string *why, const std::string &what) {
    if (why) *why = what;
    return false;
}

/* "clothes/hat/../hat.png" -> "clothes/hat.png" */
std::string beside(const std::string &file, const std::string &name) {
    std::vector<std::string> parts;
    std::string word;
    for (char c : file.substr(0, file.rfind('/') + 1) + name + "/") {
        if (c != '/') { word += c; continue; }
        if (word == ".." && !parts.empty()) parts.pop_back();
        else if (!word.empty() && word != ".") parts.push_back(word);
        word.clear();
    }
    std::string out;
    for (const std::string &p : parts) out += (out.empty() ? "" : "/") + p;
    return out;
}

/* The two notations of a line: one point of the body, or a triangle and a way off it. */
bool read_anchor(Words words, size_t points, Anchor *out) {
    double n[9];
    int count = 0;
    for (; count < 9 && !words.done(); ++count) n[count] = words.number();
    if (count != 1 && count != 9) return false;
    for (int k = 0; k < (count == 1 ? 1 : 3); ++k)
        if (n[k] < 0 || n[k] >= double(points)) return false;
    if (count == 1) { out->point.fill(uint16_t(n[0])); return true; }
    for (int k = 0; k < 3; ++k) { out->point[size_t(k)] = uint16_t(n[k]); out->share[size_t(k)] = float(n[3 + k]); }
    out->off = daimodel::v3(n[6], n[7], n[8]);
    return true;
}

/* "12 - 40 55": ranges and single points. */
void read_covers(Words words, std::vector<bool> *covers) {
    long from = -1;
    bool range = false;
    while (!words.done()) {
        const std::string word = words.next();
        if (word == "-") { range = true; continue; }
        const long to = std::strtol(word.c_str(), nullptr, 10);
        for (long i = range ? from : to; i >= 0 && i <= to && size_t(i) < covers->size(); ++i) (*covers)[size_t(i)] = true;
        from = to;
        range = false;
    }
}

struct Named { std::string mesh, material; };

bool read_mhclo(const Bytes &text, size_t points, Garment *out, Named *names) {
    enum { HEAD, POINTS, COVERS } part = HEAD;
    bool ok = true;
    out->covers.assign(points, false);
    for_lines(text, [&](const char *begin, const char *end) {
        const bool number = (*begin >= '0' && *begin <= '9') || *begin == '-' || *begin == '.';
        Words words(begin, end);
        if (number) {
            if (part == POINTS) { Anchor a; ok = ok && read_anchor(words, points, &a); out->anchors.push_back(a); }
            if (part == COVERS) read_covers(words, &out->covers);
            return;
        }
        const std::string key = words.next();
        if (key == "verts") part = POINTS;
        else if (key == "delete_verts") part = COVERS;
        else if (key == "obj_file") names->mesh = words.rest();
        else if (key == "material") names->material = words.rest();
        else if (key == "z_depth") out->depth = int(words.number());
        else if (key.size() == 7 && key.compare(1, 6, "_scale") == 0 && key[0] >= 'x' && key[0] <= 'z') {
            Ruler &r = out->ruler[key[0] - 'x'];
            const double from = words.number(), to = words.number();
            ok = ok && from >= 0 && to >= 0 && from < double(points) && to < double(points);
            r.from = uint16_t(from);
            r.to = uint16_t(to);
            r.length = words.number() * 0.1;      /* decimetres */
        }
    });
    return ok && !names->mesh.empty();
}

} // namespace

bool read_look(const Archive &archive, const std::string &file, Look *out, std::string *why) {
    Bytes text;
    if (!archive.read(file, &text, why)) return false;
    for_lines(text, [&](const char *begin, const char *end) {
        Words words(begin, end);
        const std::string key = words.next();
        if (key == "diffuseTexture") out->color = beside(file, words.rest());
        else if (key == "normalmapTexture") out->normal = beside(file, words.rest());
        else if (key == "diffuseColor") { const double r = words.number(), g = words.number(); out->tint = daimodel::v3(r, g, words.number()); }
        else if (key == "transparent") out->see_through = words.next() == "True";
        else if (key == "backfaceCull") out->both_sides = words.next() == "False";
        else if (key == "roughness") out->roughness = words.number();
        else if (key == "metallic") out->metallic = words.number();
    });
    /* a few name pictures their pack does not hold */
    if (!archive.has(out->color)) out->color.clear();
    if (!archive.has(out->normal)) out->normal.clear();
    if (!out->color.empty()) out->tint = daimodel::v3(1, 1, 1);
    return true;
}

bool read_garment(const Archive &archive, const std::string &file, size_t points, Garment *out, std::string *why) {
    Bytes text;
    Named names;
    if (!archive.read(file, &text, why)) return false;
    if (!read_mhclo(text, points, out, &names)) return fail(why, file + " is damaged");
    if (!archive.read(beside(file, names.mesh), &text, why) || !read_obj(text, &out->mesh, why)) return false;
    if (out->anchors.size() < out->mesh.points.size()) return fail(why, file + " says nothing about some of its points");
    if (names.material.empty()) return true;
    const std::string material = beside(file, names.material);
    return archive.has(material) ? read_look(archive, material, &out->look, why) : true;
}

std::vector<V3> fit(const Garment &garment, const std::vector<V3> &body) {
    double scale[3];
    for (int k = 0; k < 3; ++k) {
        const Ruler &r = garment.ruler[k];
        const V3 d = daimodel::sub(body[r.from], body[r.to]);
        const double now = std::fabs(k == 0 ? d.x : k == 1 ? d.y : d.z);
        scale[k] = (r.length > 0 && now > 0 ? now / r.length : 1) * 0.1;
    }
    std::vector<V3> out(garment.mesh.points.size());
    for (size_t i = 0; i < out.size(); ++i) {
        const Anchor &a = garment.anchors[i];
        V3 p = daimodel::v3(a.off.x * scale[0], a.off.y * scale[1], a.off.z * scale[2]);
        for (size_t k = 0; k < 3; ++k) p = daimodel::add(p, daimodel::mul(body[a.point[k]], a.share[k]));
        out[i] = p;
    }
    return out;
}

} // namespace daihuman
